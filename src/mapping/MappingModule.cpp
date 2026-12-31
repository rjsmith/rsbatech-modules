#include "MappingModule.hpp"
#include "../ui/OverlayMessageWidget.hpp"
#include <osdialog.h>
#include <sstream>

namespace RSBATechModules {

MappingModule::MappingModule(ControllerLink& link) : link(&link) {
	panelTheme = pluginSettings.panelThemeDefault;
	for (int id = 0; id < MAX_CHANNELS; id++) {
		paramHandles[id].color = mappingIndicatorColor;
		APP->engine->addParamHandle(&paramHandles[id]);
		rackParam[id].setLimits(0, CONTROLLER_VALUE_MAX, -1);
		nprns[id].attach(&link, valuesNprn, valuesNprnTs, &ts, &rackParam[id]);
	}
	indicatorDivider.setDivision(2048);
	midiResendDivider.setDivision(APP->engine->getSampleRate() / 2);
	mappedModuleList.reserve(INITIAL_MAPPED_MODULE_LIST_SIZE);
}

MappingModule::~MappingModule() {
	for (int id = 0; id < MAX_CHANNELS; id++) {
		APP->engine->removeParamHandle(&paramHandles[id]);
	}
}

void MappingModule::learnNprn(int nprn) {
	int id = learningId;
	if (id < 0 || learnedNprnLast == nprn)
		return;
	SlotMapping was = unmapSlot(id);
	nprns[id].setNprn(nprn);
	nprns[id].nprnMode = NPRNMODE::DIRECT;
	nprns[id].set14bit(true);
	remapSlot(id, was);
	learnedNprn = true;
	learnedNprnLast = nprn;
	commitLearn();
	updateMapLen();
	refreshParamHandleText(id);
}

MappingModule::SlotMapping MappingModule::unmapSlot(int id) {
	SlotMapping was = {paramHandles[id].moduleId, paramHandles[id].paramId};
	if (was.moduleId >= 0) {
		// Takes the engine's exclusive lock: when it returns, process() sees the slot as unmapped
		APP->engine->updateParamHandle(&paramHandles[id], -1, 0, true);
	}
	return was;
}

void MappingModule::remapSlot(int id, SlotMapping was) {
	if (was.moduleId >= 0) {
		APP->engine->updateParamHandle(&paramHandles[id], was.moduleId, was.paramId, true);
	}
}

void MappingModule::setSlotLabel(int id, const std::string& label) {
	if (id < 0 || id >= MAX_CHANNELS || textLabel[id] == label) return;
	json_t* oldJ = toJson();
	// sendFeedback() reads the label on the engine thread (T11)
	SlotMapping was = unmapSlot(id);
	textLabel[id] = label;
	remapSlot(id, was);
	history::ModuleChange* h = new history::ModuleChange;
	h->name = "change slot label";
	h->moduleId = this->id;
	h->oldModuleJ = oldJ;
	h->newModuleJ = toJson();
	APP->history->push(h);
}

void MappingModule::setPageLabel(int page, const std::string& label) {
	std::string cut = utf8Prefix(label, MAX_PAGE_LABEL_CHARS);
	if (page < 0 || page >= MAX_PAGES || pageLabels[page] == cut) return;
	json_t* oldJ = toJson();
	pageLabels[page] = cut;
	history::ModuleChange* h = new history::ModuleChange;
	h->name = "change page label";
	h->moduleId = this->id;
	h->oldModuleJ = oldJ;
	h->newModuleJ = toJson();
	APP->history->push(h);
}

bool MappingModule::onControllerValue(int nprn, int value) {
	// Guard to limit max recognised NPRN Parameter Id
	if (nprn < 0 || nprn > MAX_NPRN_ID) {
		return false;
	}
	if (moduleChange != CHANGE_NONE || ignoreValuesTime > 0.f) {
		ignoredNprns[nprn] = true;
		return false;
	}
	// Learn: stepUi() does it on the UI thread, because it changes the slot's text (T3)
	if (learningId >= 0 && valuesNprn[nprn] != value) {
		learnNprnRequest = nprn;
	}
	bool received = valuesNprn[nprn] != value;
	valuesNprn[nprn] = value;
	valuesNprnTs[nprn] = ts;
	return received;
}

void MappingModule::onReset() {
	learningId = -1;
	learnedNprn = false;
	learnedParam = false;
	// Use NoLock because we're already in an Engine write-lock if Engine::resetModule().
	// We also might be in the MIDIMap() constructor, which could cause problems, but when constructing, all ParamHandles will point to no Modules anyway.
	clearMaps_NoLock();
	mapLen = 1;
	for (int i = 0; i <= MAX_NPRN_ID; i++) {
	    valuesNprn[i] = -1;
	    valuesNprnTs[i] = 0;
	}
	for (int i = 0; i < MAX_CHANNELS; i++) {
		lastValueIn[i] = -1;
		lastValueOut[i] = -1;
		nprns[i].nprnMode = NPRNMODE::DIRECT;
		textLabel[i] = "";
		midiOptions[i] = 0;
		rackParam[i].reset();
	}
    for (int i = 0; i < MAX_PAGES; i++) {
        pageLabels[i].clear();
    }
	locked = false;
	scrollToModule = false;
	link->forgetSentValues();
	midiIgnoreDevices = false;
	midiResendPeriodically = false;
	midiResendDivider.reset();
	processDivision = 4098;
	processDivider.setDivision(processDivision);
	processDivider.reset();
	overlayEnabled = true;
	clearMapsOnLoad = false;
	
	commands = 0;
	cmdResetParameter = false;
	midiMapLibraryFilename.clear();
	libraryNeedsLoading = true;
	autosaveMappingLibrary = true;
	// Let go of the library rather than clear it: other modules may share it (P5)
	library = std::make_shared<MappingLibrary>();
	rackMapping.reset();
	transportReset();
}

void MappingModule::resetMap() {
	library->entries.clear();
}

void MappingModule::onSampleRateChange() {
	midiResendDivider.setDivision(APP->engine->getSampleRate() / 2);
}

void MappingModule::sendFeedback(int id) {

   if (id >= mapLen) return;
   // Update E1 control with mapped parameter name and value
   // The engine keeps the mapped module in the handle: no need to look in the rack's widgets (T1)
   Module* m = paramHandles[id].module;
   if (!m) return;
   //idx of parameter in target module
   int paramId = paramHandles[id].paramId;
   if (paramId >= (int)m->params.size()) return;

   ParamQuantity* paramQuantity = m->paramQuantities[paramId];
   std::stringstream ss;
   ss << paramQuantity->getDisplayValueString() << " " << paramQuantity->getUnit();
   std::string paramName;
   if (textLabel[id].empty()) {
   		paramName = paramQuantity->getLabel();
   } else {
   		paramName = textLabel[id];
   }
   link->sendControlUpdate(nprns[id].getNprn(), paramName, ss.str());
}

void MappingModule::process(const ProcessArgs &args) {
	ts++;
	processModuleChange(args.sampleTime);

	// Take the messages the controller sent
	bool received = receiveMessages(args);

	// Handle indicators - blinking
	if (indicatorDivider.process()) {
		float t = indicatorDivider.getDivision() * args.sampleTime;
		for (int i = 0; i < mapLen; i++) {
			paramHandles[i].color = mappingIndicatorHidden ? color::BLACK_TRANSPARENT : mappingIndicatorColor;
			if (paramHandles[i].moduleId >= 0) {
				paramHandles[i].process(t, learningId == i);
			}
		}
	}

	if (takeCommand(CMD_RESEND_FEEDBACK) || (midiResendPeriodically && midiResendDivider.process())) {
		resendFeedback();
	}

	processLights(received);

    // Only step channels when some midi event has been received. Additionally
    // step channels for parameter changes made manually at a lower frequency . Notice
    // that midi allows about 1000 messages per second, so checking for changes more often
    // won't lead to higher precision on midi output.
    bool stepParameterChange = processDivider.process();
    if (stepParameterChange || received) {
        processMappings(args.sampleTime, stepParameterChange, received);
        processCommands();
    }

}

void MappingModule::processModuleChange(float sampleTime) {
	if (forgetReceivedValues.exchange(false)) {
		std::fill_n(valuesNprn, MAX_NPRN_ID + 1, -1);
	}
	if (moduleChange != CHANGE_NONE) {
		ignoreValuesTime = IGNORE_AFTER_CHANGE;
		return;
	}
	if (ignoreValuesTime <= 0.f) return;
	ignoreValuesTime -= sampleTime;
	if (ignoreValuesTime > 0.f) return;
	for (int id = 0; id < mapLen; id++) {
		// An unmapped slot's adapter belongs to the UI thread (T8)
		if (paramHandles[id].moduleId < 0 || nprns[id].getNprn() < 0) continue;
		if (ignoredNprns[nprns[id].getNprn()]) {
			lastValueOut[id] = -1;
			nprns[id].resetValue();
		}
	}
	ignoredNprns.fill(false);
}

void MappingModule::processMappings(float sampleTime, bool stepParameterChange, bool midiReceived) {
	float st = sampleTime * float(processDivision);
	// Feedback sent in this step, at most MAX_FEEDBACK_PER_STEP
	int feedbackSent = 0;
	int change = moduleChange;
	// A slot still has to send its first value of the module change
	bool valuesLeft = false;

	for (int id = 0; id < mapLen; id++) {
		// Get Module. Check it first: the UI thread resets a slot while it is unmapped (T8)
		Module* module = paramHandles[id].module;
		if (!module)
			continue;

		int nprn = nprns[id].getNprn();
		if (nprn < 0)
			continue;

		// Get ParamQuantity
		int paramId = paramHandles[id].paramId;
		if (paramId < 0 || paramId >= (int)module->paramQuantities.size())
			continue;
		ParamQuantity* paramQuantity = module->paramQuantities[paramId];
		if (!paramQuantity)
			continue;

		if (!paramQuantity->isBounded())
			continue;

		switch (midiMode) {
			case MIDIMODE::MIDIMODE_DEFAULT: {
				rackParam[id].paramQuantity = paramQuantity;
				int t = -1;

 
                if (!cmdResetParameter && nprn >= 0 && nprns[id].process()) {
				    // Check if NPRN value has been set and changed
					switch (nprns[id].nprnMode) {
						case NPRNMODE::DIRECT:
							if (lastValueIn[id] != nprns[id].getValue()) {
								lastValueIn[id] = nprns[id].getValue();
								t = nprns[id].getValue();
							}
							break;
						case NPRNMODE::PICKUP1:
							if (lastValueIn[id] != nprns[id].getValue()) {
								if (rackParam[id].isNear(lastValueIn[id])) {
									rackParam[id].resetFilter();
									t = nprns[id].getValue();
								}
								lastValueIn[id] = nprns[id].getValue();
							}
							break;
						case NPRNMODE::PICKUP2:
							if (lastValueIn[id] != nprns[id].getValue()) {
								if (rackParam[id].isNear(lastValueIn[id], nprns[id].getValue())) {
									rackParam[id].resetFilter();
									t = nprns[id].getValue();
								}
								lastValueIn[id] = nprns[id].getValue();
							}
							break;
						case NPRNMODE::TOGGLE:
							if (nprns[id].getValue() > 0 && (lastValueIn[id] == -1 || lastValueIn[id] >= 0)) {
								t = rackParam[id].getLimitMax();
								lastValueIn[id] = -2;
							}
							else if (nprns[id].getValue() == 0 && lastValueIn[id] == -2) {
								t = rackParam[id].getLimitMax();
								lastValueIn[id] = -3;
							}
							else if (nprns[id].getValue() > 0 && lastValueIn[id] == -3) {
								t = rackParam[id].getLimitMin();
								lastValueIn[id] = -4;
							}
							else if (nprns[id].getValue() == 0 && lastValueIn[id] == -4) {
								t = rackParam[id].getLimitMin();
								lastValueIn[id] = -1;
							}
							break;
						case NPRNMODE::TOGGLE_VALUE:
							if (nprns[id].getValue() > 0 && (lastValueIn[id] == -1 || lastValueIn[id] >= 0)) {
								t = nprns[id].getValue();
								lastValueIn[id] = -2;
							}
							else if (nprns[id].getValue() == 0 && lastValueIn[id] == -2) {
								t = rackParam[id].getValue();
								lastValueIn[id] = -3;
							}
							else if (nprns[id].getValue() > 0 && lastValueIn[id] == -3) {
								t = rackParam[id].getLimitMin();
								lastValueIn[id] = -4;
							}
							else if (nprns[id].getValue() == 0 && lastValueIn[id] == -4) {
								t = rackParam[id].getLimitMin();
								lastValueIn[id] = -1;
							}
							break;
					}
				}

		        int v;

				// Set a new value for the mapped parameter
				if (cmdResetParameter && nprn == cmdResetParameterNPRN) {
                    rackParam[id].setValueToDefault();
                    cmdResetParameterNPRN = -1;
                    lastValueOut[id] = -1;
                    nprns[id].resetValue(); // Forces NPRN adapter to emit NPRM message out

                } else if (t >= 0) {
					rackParam[id].setValue(t);
					if (overlayEnabled && overlayQueue.capacity() > 0) overlayQueue.push(id);
				}

				// Apply value on the mapped parameter (respecting slew and scale)
				rackParam[id].process(st);

				// Retrieve the current value of the parameter (ignoring slew and scale)
				v = rackParam[id].getValue();

				// Midi feedback
				if (lastValueOut[id] != v) {

					if (!cmdResetParameter && nprn >= 0 && nprns[id].nprnMode == NPRNMODE::DIRECT)
                    							lastValueIn[id] = v;
			        

					// Send enriched parameter feedback to E1
					// But only at the "processDivider" rate to control data rate sent to E1.
					// This means the displayed parameter values on E1 will lag the actual parameter value whilst
					// the parameter is being chnaged (either from E1 or from the VCVRack GUI).
					// Users can adjust the Oresets-One "Precision" to balance that lag with stability of E1 (reducing data traffic)
					if (stepParameterChange && feedbackSent < MAX_FEEDBACK_PER_STEP) {
						feedbackSent++;
						// Send manually altered parameter change out to MIDI
					    nprns[id].setValue(v, lastValueIn[id] < 0);
						lastValueOut[id] = v;
						// DEBUG("Sending MIDI feedback for %d, value %d", id, v);
						sendFeedback(id);
                    	cmdResetParameter = false;
                    }
					else if (lastValueOut[id] == -1) {
						valuesLeft = true;
					}
				}
			} break;

			case MIDIMODE::MIDIMODE_LOCATE: {
				bool indicate = false;
				if ((nprn >= 0 && nprns[id].getValue() >= 0) && lastValueInIndicate[id] != nprns[id].getValue()) {
					lastValueInIndicate[id] = nprns[id].getValue();
					indicate = true;
				}
				// stepUi() shows it, on the UI thread, which owns the rack's widgets (T1)
				if (indicate && !locateQueue.full()) {
					locateQueue.push(id);
				}
			} break;
		}
	}

	link->flushValues(change != CHANGE_NONE);

	// Send end of mapping message, when switching between saved module mappings
	// NB: Module parameters may get processed in multiple process() calls, so we need to wait until all the module parameters
	// have been send to E1 before sending the final endChangeE1Module command to the E1.
    if (change == CHANGE_MAPPED && stepParameterChange && !valuesLeft) {
      // Send end module mapping message to E1
      endChangeE1Module();
      // Unless the UI thread has started another change since
      moduleChange.compare_exchange_strong(change, CHANGE_NONE);
    }
}

void MappingModule::processCommands() {

    if (takeCommand(CMD_VERSION_POLL)) {
    	// Send the OrestesOne plugin version to E1
    	std::string o1PluginVersion = model->plugin->version;
    	link->sendVersion(o1PluginVersion);
    }

}

void MappingModule::sendMappedModulesList() {

    mappedModuleList.clear();

    // Get list of all modules in current Rack, sorted by module y then x position
    std::list<Widget*> modules = APP->scene->rack->getModuleContainer()->children;
    auto sort = [&](Widget* w1, Widget* w2) {
        auto t1 = std::make_tuple(w1->box.pos.y, w1->box.pos.x);
        auto t2 = std::make_tuple(w2->box.pos.y, w2->box.pos.x);
        return t1 < t2;
    };
    modules.sort(sort);
    std::list<Widget*>::iterator it = modules.begin();

    mappedModuleList.clear();
    // Scan over all rack modules, determine if each is parameter-mapped
    for (; it != modules.end(); it++) {
        ModuleWidget* mw = dynamic_cast<ModuleWidget*>(*it);
        if (!mw || !mw->module) continue;
        Module* m = mw->module;
        if (expMemTest(m)) {
            // Add module to mapped module list
            // If there more than one instance of  mapped module in the rack, it will appear in the list multiple times
            auto key = string::f("%s %s", m->model->plugin->slug.c_str(), m->model->slug.c_str());
            RackMappedModuleListItem item = {
                key,
                m->model->name,
                mw->box.pos.y,
                mw->box.pos.x
            };
            mappedModuleList.push_back(item);
        }
    }

    link->sendModuleList(mappedModuleList);

}

void MappingModule::stepUi() {
	// The controller moved a control while a slot was learning
	int nprn = learnNprnRequest.exchange(-1);
	if (nprn >= 0) {
		learnNprn(nprn);
	}
	// The controller asked for the list of mapped modules
	if (takeCommand(CMD_LIST_MODULES)) {
		sendMappedModulesList();
	}
	// Locate mode: show and blink the mapped parameters the controller moved
	while (!locateQueue.empty()) {
		int id = locateQueue.shift();
		ModuleWidget* mw = paramHandles[id].moduleId >= 0 ? APP->scene->rack->getModule(paramHandles[id].moduleId) : nullptr;
		paramHandles[id].indicate(mw);
	}
	// Send the page names that changed: edited, cleared, undone or loaded from a preset
	for (int i = 0; i < MAX_PAGES; i++) {
		if (pageLabels[i] == sentPageLabels[i]) continue;
		if (sentPageLabelsValid) link->sendPageLabel(i, pageLabels[i]);
		sentPageLabels[i] = pageLabels[i];
	}
	sentPageLabelsValid = true;
}

void MappingModule::resendFeedback() {
	for (int i = 0; i < MAX_CHANNELS; i++) {
		lastValueOut[i] = -1;
		// An unmapped slot's adapter belongs to the UI thread (T8)
		if (paramHandles[i].moduleId >= 0) {
			nprns[i].resetValue();
		}
	}
}

void MappingModule::endChangeE1Module() {
    // DEBUG("endChangeE1Module");
    link->endModuleChange();
}

void MappingModule::clearMap(int id, bool midiOnly) {
	learningId = -1;
	// Reset the slot only while process() can't use it (T8); with midiOnly, map the parameter again after
	int64_t moduleId = paramHandles[id].moduleId;
	int paramId = paramHandles[id].paramId;
	unmapSlot(id);
	nprns[id].reset();
	midiOptions[id] = 0;
	rackParam[id].reset();
	if (!midiOnly) {
		textLabel[id] = "";
		updateMapLen();
		refreshParamHandleText(id);
	} else if (moduleId >= 0) {
		APP->engine->updateParamHandle(&paramHandles[id], moduleId, paramId, true);
	}
}

void MappingModule::clearMaps_WithLock() {
	learningId = -1;
	for (int id = 0; id < MAX_CHANNELS; id++) {
		// Reset the slot only while process() can't use it (T8)
		unmapSlot(id);
		nprns[id].reset();
		textLabel[id] = "";
		midiOptions[id] = 0;
		rackParam[id].reset();
		refreshParamHandleText(id);
	}
	mapLen = 1;
	expMemModuleId = -1;

    for (int i = 0; i < MAX_PAGES; i++) {
        pageLabels[i].clear();
    }
}

void MappingModule::clearMaps_NoLock() {
	learningId = -1;
	for (int id = 0; id < MAX_CHANNELS; id++) {
		nprns[id].reset();
		textLabel[id] = "";
		midiOptions[id] = 0;
		rackParam[id].reset();
		APP->engine->updateParamHandle_NoLock(&paramHandles[id], -1, 0, true);
		refreshParamHandleText(id);
	}
	mapLen = 1;
	expMemModuleId = -1;

    for (int i = 0; i < MAX_PAGES; i++) {
        pageLabels[i].clear();
    }
}

void MappingModule::updateMapLen() {
	// Find last nonempty map
	int id;
	for (id = MAX_CHANNELS - 1; id >= 0; id--) {
		if (nprns[id].getNprn() >= 0 || paramHandles[id].moduleId >= 0)
			break;
	}
	int len = id + 1;
	// Add an empty "Mapping..." slot
	if (len < MAX_CHANNELS) {
		len++;
	}
	mapLen = len;
}

void MappingModule::commitLearn() {
	if (learningId < 0)
		return;
	if (!learnedNprn)
		return;
	if (!learnedParam && paramHandles[learningId].moduleId < 0)
		return;
	// Reset learned state
	learnedNprn = false;
	learnedParam = false;
	// Write the slot's settings while process() can't use it (T8, T11)
	SlotMapping was = unmapSlot(learningId);
	// Copy modes from the previous slot
	if (learningId > 0) {
		nprns[learningId].nprnMode = nprns[learningId - 1].nprnMode;
		nprns[learningId].set14bit(true);
		midiOptions[learningId] = midiOptions[learningId - 1];
		rackParam[learningId].setSlew(rackParam[learningId - 1].getSlew());
		rackParam[learningId].setMin(rackParam[learningId - 1].getMin());
		rackParam[learningId].setMax(rackParam[learningId - 1].getMax());
		rackParam[learningId].clockMode = rackParam[learningId - 1].clockMode;
		rackParam[learningId].clockSource = rackParam[learningId - 1].clockSource;
	}
	textLabel[learningId] = "";
	remapSlot(learningId, was);

	// Find next incomplete map
	while (!learnSingleSlot && ++learningId < MAX_CHANNELS) {
		if (nprns[learningId].getNprn() < 0 || paramHandles[learningId].moduleId < 0)
			return;
	}
	learningId = -1;
}

int MappingModule::enableLearn(int id, bool learnSingle) {
	if (id == -1) {
		// Find next incomplete map
		while (++id < MAX_CHANNELS) {
			if (nprns[id].getNprn() < 0 && paramHandles[id].moduleId < 0)
				break;
		}
		if (id == MAX_CHANNELS) {
			return -1;
		}
	}

	if (id == mapLen) {
		disableLearn();
		return -1;
	}
	if (learningId != id) {
		learningId = id;
		learnedNprn = false;
		learnedNprnLast = -1;
		learnedParam = false;
		learnSingleSlot = learnSingle;
	}
	return id;
}

void MappingModule::disableLearn() {
	learningId = -1;
}

void MappingModule::disableLearn(int id) {
	if (learningId == id) {
		learningId = -1;
	}
}

void MappingModule::learnParam(int id, int64_t moduleId, int paramId, bool resetMidiSettings) {
	// Reset the slot only while process() can't use it (T8)
	unmapSlot(id);
	rackParam[id].reset(resetMidiSettings);
	mapSlot(id, moduleId, paramId);
}

void MappingModule::mapSlot(int id, int64_t moduleId, int paramId) {
	APP->engine->updateParamHandle(&paramHandles[id], moduleId, paramId, true);
	learnedParam = true;
	commitLearn();
	updateMapLen();
}

void MappingModule::learnParamAutomap(int id, int64_t moduleId, int paramId) {
	int nprn = id < AUTOMAP_MAX_PARAMS ? id + id / AUTOMAP_PAGE_CONTROLS : -1;
	// Reset the slot only while process() can't use it (T8)
	unmapSlot(id);
	rackParam[id].reset(true);
	if (nprn >= 0) {
		nprns[id].setNprn(nprn);
	}
	APP->engine->updateParamHandle(&paramHandles[id], moduleId, paramId, true);
	learnedParam = true;
	if (nprn >= 0) {
		learnedNprn = true;
	}
	commitLearn();
	updateMapLen();
}

void MappingModule::moduleBind(Module* m, bool keepCcAndNote, bool autoMap) {
	if (!m) return;
	if (!keepCcAndNote || autoMap) {
		clearMaps_WithLock();
	}
	else {
		// Clean up some additional mappings on the end
		for (int i = int(m->params.size()); i < mapLen; i++) {
			APP->engine->updateParamHandle(&paramHandles[i], -1, -1, true);
		}
	}
	for (size_t i = 0; i < m->params.size() && i < MAX_CHANNELS; i++) {
		if (autoMap) {
			learnParamAutomap(int(i), m->id, int(i));
		} else {
			learnParam(int(i), m->id, int(i));
		}
	}

	if (autoMap) {
		// Also auto - save the module mapping in the midiMap
		std::string pluginSlug = m->model->plugin->slug;
        std::string moduleSlug = m->model->slug;

		expMemSave(pluginSlug, moduleSlug, true);

	}
	updateMapLen();
}

void MappingModule::autoMapAllModules(bool skipPremappedModules) {

	// Get snapshot of current state, and of the library, which automapping adds to
	json_t* currentStateJ = toJson();
	std::map<MappingKey, MemModule> was = library->entries;

	// Iterate over every module in the rack
    std::list<Widget*> modules = APP->scene->rack->getModuleContainer()->children;
    modules.sort();
    std::list<Widget*>::iterator it = modules.begin();

    // Scan over all rack modules
    for (; it != modules.end(); it++) {
        ModuleWidget* mw = dynamic_cast<ModuleWidget*>(*it);
        Module* m = mw->module;

        std::string pluginSlug = m->model->plugin->slug;
        std::string moduleSlug = m->model->slug;

        // if module is bypassed, skip
        if (m->isBypassed()) {
        	// DEBUG("Skipping %s isBypassed", m->model->slug.c_str());
        	continue;
        }

    	// If module is in automap black list, skip (e.g. Patchmaster)
    	if (!isModuleAutomappable(m)) {
    		// DEBUG("Skipping %s as excluded", m->model->slug.c_str());
    		continue;
    	}

    	// If module is already mapped in the midiMap, and skipPremappedModules = true, skip
    	if (skipPremappedModules && expMemTest(m)) {
    		// DEBUG("Skipping %s as pre-mapped", m->model->slug.c_str());
    		continue;
    	}

    	// Bind & save module parameters in midimap
    	// DEBUG("Binding %s", m->model->slug.c_str());
    	moduleBind(m, false, true);
    }

    // Update saved mapping library file
    expMemSaveLibrary();

	// history::ModuleChange, plus the library change (P4)
	history::ModuleChange* mc = new history::ModuleChange;
	mc->name = "automap all modules";
	mc->moduleId = this->id;
	mc->oldModuleJ = currentStateJ;
	mc->newModuleJ = toJson();
	history::ComplexAction* h = new history::ComplexAction;
	h->name = mc->name;
	h->push(mc);
	LibraryChange* lc = LibraryChange::between(mc->name, library, autosaveMappingLibrary ? midiMapLibraryFilename : "", was);
	if (lc) h->push(lc);
	APP->history->push(h);

}

void MappingModule::refreshParamHandleText(int id) {
	std::string text = handleTitle();
	if (nprns[id].getNprn() >= 0) {
    	text += " " + controlName(nprns[id].getNprn());
    }
	paramHandles[id].text = text;
}

void MappingModule::expMemSave(std::string pluginSlug, std::string moduleSlug, bool autoMapped) {
	MemModule m;
	Module* module = NULL;
	bool hasParameters = false;
	for (size_t i = 0; i < MAX_CHANNELS; i++) {
		if (paramHandles[i].moduleId < 0) continue;
		if (paramHandles[i].module->model->plugin->slug != pluginSlug || paramHandles[i].module->model->slug != moduleSlug) continue;
		hasParameters = true;
		module = paramHandles[i].module;
		MemParam p;
		p.paramId = paramHandles[i].paramId;
		p.nprn = nprns[i].getNprn();
		p.nprnMode = nprns[i].nprnMode;
		p.label = textLabel[i];
		p.midiOptions = midiOptions[i];
		p.slew = rackParam[i].getSlew();
		p.min = rackParam[i].getMin();
		p.max = rackParam[i].getMax();
		m.paramMap.push_back(p);
	}

	if (!hasParameters) {
		return; // No mapped parameters, so do not add to map
	}

	m.pluginName = module->model->plugin->name;
	m.moduleName = module->model->name;
	m.autoMapped = autoMapped; // Manually saving module map, so assume is no longer considered auto-mapped
    for (size_t i = 0; i < MAX_PAGES; i++) {
        m.pageLabels[i] = pageLabels[i];   
    }
	library->entries[MappingKey(pluginSlug, moduleSlug)] = m;
}

void MappingModule::expMemDelete(std::string pluginSlug, std::string moduleSlug) {
	changeLibrary("delete module mappings", false, [&]() {
		library->entries.erase(MappingKey(pluginSlug, moduleSlug));
	});
}

void MappingModule::expMemPluginDelete(std::string pluginSlug) {
	changeLibrary("delete plugin mappings", false, [&]() {
		library->erasePlugin(pluginSlug);
	});
}

void MappingModule::expMemSaveRackMapping() {
	rackMapping.reset();
	for (size_t i = 0; i < MAX_CHANNELS; i++) {
		if (nprns[i].getNprn() >= 0 || paramHandles[i].moduleId >= 0) {
            MemParam p;
            p.paramId = paramHandles[i].paramId;
            p.nprn = nprns[i].getNprn();
            p.nprnMode = nprns[i].nprnMode;
            p.label = textLabel[i];
            p.midiOptions = midiOptions[i];
            p.slew = rackParam[i].getSlew();
            p.min = rackParam[i].getMin();
            p.max = rackParam[i].getMax();
            p.moduleId = paramHandles[i].moduleId;
            rackMapping.paramMap.push_back(p);    
        }
	}
    for (size_t i = 0; i < MAX_PAGES; i++) {
        rackMapping.pageLabels[i] = pageLabels[i];
    }
}

void MappingModule::expMemApply(Module* m, math::Vec pos) {
	if (!m) return;
	const MemModule* map = library->find(m->model->plugin->slug, m->model->slug);
	if (!map) return;

    // Send message to E1 to prep for new mappings before new values sent
    int maxNprnId = 0;
    for (const MemParam& it : map->paramMap) {
    	if (validNprn(it.nprn) > maxNprnId) {
    		maxNprnId = it.nprn;
    	}
    }
	link->beginModuleChange(m->model->name, m->model->getFullName(), pos, maxNprnId, map->pageLabels);

	// Before any slot is mapped, so that none takes a value the controller sent for the old mapping
	moduleChange = CHANGE_MAPPING;
	forgetReceivedValues = true;
	clearMaps_WithLock();
	link->forgetSentValues();

	expMemModuleId = m->id;
	int i = 0;
	for (const MemParam& it : map->paramMap) {
		// Skip what the library can't map safely: more slots than MAX_CHANNELS (L2), and parameters
		// this module doesn't have (L3, e.g. after a plugin update removed some)
		if (i >= MAX_CHANNELS) break;
		if (it.paramId < 0 || it.paramId >= (int)m->params.size()) continue;
		// Write the slot's settings while it is unmapped, then map it (T8, T11)
		unmapSlot(i);
		rackParam[i].reset(true);
		nprns[i].setNprn(validNprn(it.nprn));
		nprns[i].nprnMode = it.nprnMode;
		nprns[i].set14bit(true);
		textLabel[i] = it.label;
		midiOptions[i] = it.midiOptions;
		rackParam[i].setSlew(it.slew);
		rackParam[i].setMin(it.min);
		rackParam[i].setMax(it.max);
		// Force next processMappings() call to process all mappings after module controls have been switched
		lastValueOut[i] = -1;
		mapSlot(i, m->id, it.paramId);

		i++;
	}
    for (int i = 0; i < MAX_PAGES; i++) {
        pageLabels[i] = map->pageLabels[i];
    }
    // beginModuleChange() sent them
    sentPageLabels = pageLabels;
    sentPageLabelsValid = true;

	updateMapLen();
	moduleChange = CHANGE_MAPPED;

}

void MappingModule::expMemApplyRackMapping() {

	if (rackMapping.paramMap.empty()) return;

	// Send message to E1 to prep for new rack mappings before new values sent
    int maxNprnId = 0;
    for (const MemParam& it : rackMapping.paramMap) {
    	if (it.nprn > maxNprnId) {
    		maxNprnId = it.nprn;
    	}
    }
	link->beginModuleChange("RackMapping", "Rack Mapping", Vec(0, 0), maxNprnId, rackMapping.pageLabels);
	// Before any slot is mapped, so that none takes a value the controller sent for the old mapping
	moduleChange = CHANGE_MAPPING;
	forgetReceivedValues = true;
	clearMaps_WithLock();
	link->forgetSentValues();
	expMemModuleId = -1;

	int i = 0;
	for (const MemParam& it : rackMapping.paramMap) {
		// Write the slot's settings while it is unmapped, then map it (T8, T11)
		unmapSlot(i);
		rackParam[i].reset(true);
		nprns[i].setNprn(it.nprn);
		nprns[i].nprnMode = it.nprnMode;
		nprns[i].set14bit(true);
		textLabel[i] = it.label;
		midiOptions[i] = it.midiOptions;
		rackParam[i].setSlew(it.slew);
		rackParam[i].setMin(it.min);
		rackParam[i].setMax(it.max);
		// Force next processMappings() call to process all mappings after module controls have been switched
		lastValueOut[i] = -1;
		mapSlot(i, it.moduleId, it.paramId);

		i++;
	}
    for (int i = 0; i < MAX_PAGES; i++) {
        pageLabels[i] = rackMapping.pageLabels[i];
    }
    // beginModuleChange() sent them
    sentPageLabels = pageLabels;
    sentPageLabelsValid = true;

	updateMapLen();
	moduleChange = CHANGE_MAPPED;

}

void MappingModule::expMemExportPlugin(std::string pluginSlug) {

	osdialog_filters* filters = osdialog_filters_parse(SAVE_JSON_FILTERS);
	DEFER({
		osdialog_filters_free(filters);
	});

	std::string filename = pluginSlug + ".json";
	char* path = osdialog_file(OSDIALOG_SAVE, "", filename.c_str(), filters);
	if (!path) {
		// No path selected
		return;
	}
	DEFER({
		free(path);
	});

	exportPluginMidiMap_action(path, pluginSlug);
}

void MappingModule::exportPluginMidiMap_action(char* path, std::string pluginSlug) {
	// DEBUG("Exporting midimaps for plugin %s to file %s", pluginSlug.c_str(), path);
	library->writeFile(path, pluginSlug, JSON_INDENT(4));
}

bool MappingModule::expMemTest(Module* m) {
	if (!m) return false;
	return findModuleInMidiMap(m->model->plugin->slug, m->model->slug);
}

bool MappingModule::findModuleInMidiMap(std::string pluginSlug, std::string moduleSlug) {
	return library->find(pluginSlug, moduleSlug) != nullptr;
}

void MappingModule::expMemSaveLibrary(bool force) {

	if (midiMapLibraryFilename.empty()) return;
	if (!force && !autosaveMappingLibrary) return;

	saveMappingLibraryFile(midiMapLibraryFilename);

}

bool MappingModule::isModuleAutomappable(Module* m) {
	if (!m) return false;
	auto p = std::pair<std::string, std::string>(m->model->plugin->slug, m->model->slug);
	auto it = AUTOMAP_EXCLUDED_MODULES.find(p);
	return (it == AUTOMAP_EXCLUDED_MODULES.end());
}

json_t* MappingModule::dataToJson() {
	json_t* rootJ = json_object();
	json_object_set_new(rootJ, "panelTheme", json_integer(panelTheme));

	json_object_set_new(rootJ, "textScrolling", json_boolean(textScrolling));
	json_object_set_new(rootJ, "mappingIndicatorHidden", json_boolean(mappingIndicatorHidden));
	json_object_set_new(rootJ, "locked", json_boolean(locked));
	json_object_set_new(rootJ, "processDivision", json_integer(processDivision));
	json_object_set_new(rootJ, "overlayEnabled", json_boolean(overlayEnabled));
	json_object_set_new(rootJ, "clearMapsOnLoad", json_boolean(clearMapsOnLoad));
	json_object_set_new(rootJ, "scrollToModule", json_boolean(scrollToModule));

	json_t* mapsJ = json_array();
	for (int id = 0; id < mapLen; id++) {
		json_t* mapJ = json_object();
		json_object_set_new(mapJ, "nprn", json_integer(nprns[id].getNprn()));
        json_object_set_new(mapJ, "nprnMode", json_integer((int)nprns[id].nprnMode));
		json_object_set_new(mapJ, "moduleId", json_integer(paramHandles[id].moduleId));
		json_object_set_new(mapJ, "paramId", json_integer(paramHandles[id].paramId));
		json_object_set_new(mapJ, "label", json_string(textLabel[id].c_str()));
		json_object_set_new(mapJ, "midiOptions", json_integer(midiOptions[id]));
		json_object_set_new(mapJ, "slew", json_real(rackParam[id].getSlew()));
		json_object_set_new(mapJ, "min", json_real(rackParam[id].getMin()));
		json_object_set_new(mapJ, "max", json_real(rackParam[id].getMax()));
		json_object_set_new(mapJ, "clockMode", json_integer((int)rackParam[id].clockMode));
		json_object_set_new(mapJ, "clockSource", json_integer(rackParam[id].clockSource));
		json_array_append_new(mapsJ, mapJ);
	}
	json_object_set_new(rootJ, "maps", mapsJ);
    json_t* pageLabelsJ = json_array();
    for (int page = 0; page < MAX_PAGES; page++) {
        json_array_append_new(pageLabelsJ, json_string(pageLabels[page].c_str()));
    }
    json_object_set_new(rootJ, "pageLabels", pageLabelsJ);

	json_object_set_new(rootJ, "midiResendPeriodically", json_boolean(midiResendPeriodically));
	json_object_set_new(rootJ, "midiIgnoreDevices", json_boolean(midiIgnoreDevices));
	transportToJson(rootJ);


	json_t* rackMappingJJ = json_object();		
	json_t* paramMapJ = json_array();
	for (const MemParam& p : rackMapping.paramMap) {
        if (p.paramId >= 0 && p.nprn >= 0 && p.nprn <= MAX_NPRN_ID && p.moduleId > 0) {
            json_t* paramMapJJ = json_object();
            json_object_set_new(paramMapJJ, "paramId", json_integer(p.paramId));
            json_object_set_new(paramMapJJ, "nprn", json_integer(p.nprn));
            json_object_set_new(paramMapJJ, "nprnMode", json_integer((int)p.nprnMode));
            json_object_set_new(paramMapJJ, "label", json_string(p.label.c_str()));
            json_object_set_new(paramMapJJ, "midiOptions", json_integer(p.midiOptions));
            json_object_set_new(paramMapJJ, "slew", json_real(p.slew));
            json_object_set_new(paramMapJJ, "min", json_real(p.min));
            json_object_set_new(paramMapJJ, "max", json_real(p.max));
            json_object_set_new(paramMapJJ, "moduleId", json_integer(p.moduleId));
            json_array_append_new(paramMapJ, paramMapJJ);
        }
		
	}
	json_object_set_new(rackMappingJJ, "paramMap", paramMapJ);
    json_t* rackMappingPageLabelsJ = json_array();
    for (int page = 0; page < MAX_PAGES; page++) {
        json_array_append_new(rackMappingPageLabelsJ, json_string(rackMapping.pageLabels[page].c_str()));
    }
    json_object_set_new(rackMappingJJ, "pageLabels", rackMappingPageLabelsJ);
	// json_t* rackMappingJ = rackMappingToJson(rackMapping);
	json_object_set_new(rootJ, "rackMapping", rackMappingJJ);

	// Only persist the location of the module mapping json file in module / preset state
	// Avoids saving (potentially large) full mapping library json in rack autosave patch.json
	json_object_set_new(rootJ, "midiMapLibraryFilename", json_string(midiMapLibraryFilename.c_str()));
	json_object_set_new(rootJ, "autosaveMidiMapLibrary", json_boolean(autosaveMappingLibrary));

	return rootJ;
}

void MappingModule::dataFromJson(json_t* rootJ) {
	json_t* panelThemeJ = json_object_get(rootJ, "panelTheme");
	if (panelThemeJ) panelTheme = json_integer_value(panelThemeJ);

	json_t* textScrollingJ = json_object_get(rootJ, "textScrolling");
	if (textScrollingJ) textScrolling = json_boolean_value(textScrollingJ);
	json_t* mappingIndicatorHiddenJ = json_object_get(rootJ, "mappingIndicatorHidden");
	if (mappingIndicatorHiddenJ) mappingIndicatorHidden = json_boolean_value(mappingIndicatorHiddenJ);
	json_t* lockedJ = json_object_get(rootJ, "locked");
	if (lockedJ) locked = json_boolean_value(lockedJ);
	json_t* processDivisionJ = json_object_get(rootJ, "processDivision");
	if (processDivisionJ) setProcessDivision(json_integer_value(processDivisionJ));
	json_t* overlayEnabledJ = json_object_get(rootJ, "overlayEnabled");
	if (overlayEnabledJ) overlayEnabled = json_boolean_value(overlayEnabledJ);
	json_t* clearMapsOnLoadJ = json_object_get(rootJ, "clearMapsOnLoad");
	if (clearMapsOnLoadJ) clearMapsOnLoad = json_boolean_value(clearMapsOnLoadJ);

	if (clearMapsOnLoad) {
		// Use NoLock because we're already in an Engine write-lock.
		clearMaps_NoLock();
	}

	json_t* scrollToModuleJ = json_object_get(rootJ, "scrollToModule");
	if (scrollToModuleJ) scrollToModule = json_boolean_value(scrollToModuleJ);

	json_t* mapsJ = json_object_get(rootJ, "maps");
	if (mapsJ) {
		json_t* mapJ;
		size_t mapIndex;
		json_array_foreach(mapsJ, mapIndex, mapJ) {
			if (mapIndex >= MAX_CHANNELS) {
				continue;
			}

			json_t* nprnJ = json_object_get(mapJ, "nprn");
			json_t* nprnModeJ = json_object_get(mapJ, "nprnMode");
			json_t* moduleIdJ = json_object_get(mapJ, "moduleId");
			json_t* paramIdJ = json_object_get(mapJ, "paramId");
			json_t* labelJ = json_object_get(mapJ, "label");
			json_t* midiOptionsJ = json_object_get(mapJ, "midiOptions");
			json_t* slewJ = json_object_get(mapJ, "slew");
			json_t* minJ = json_object_get(mapJ, "min");
			json_t* maxJ = json_object_get(mapJ, "max");
			json_t* clockModeJ = json_object_get(mapJ, "clockMode");
			json_t* clockSourceJ = json_object_get(mapJ, "clockSource");

			if (!nprnJ) {
				nprns[mapIndex].setNprn(-1);
				APP->engine->updateParamHandle_NoLock(&paramHandles[mapIndex], -1, 0, true);
				continue;
			}
			if (!(moduleIdJ || paramIdJ)) {
				APP->engine->updateParamHandle_NoLock(&paramHandles[mapIndex], -1, 0, true);
			}

			nprns[mapIndex].setNprn(nprnJ ? validNprn(json_integer_value(nprnJ)) : -1);
			nprns[mapIndex].nprnMode = (NPRNMODE)json_integer_value(nprnModeJ);
			nprns[mapIndex].set14bit(true);
			midiOptions[mapIndex] = json_integer_value(midiOptionsJ);
			int64_t moduleId = moduleIdJ ? json_integer_value(moduleIdJ) : -1;
			int paramId = paramIdJ ? json_integer_value(paramIdJ) : 0;
			if (moduleId >= 0) {
				//moduleId = idFix(moduleId);
				if (moduleId != paramHandles[mapIndex].moduleId || paramId != paramHandles[mapIndex].paramId) {
					APP->engine->updateParamHandle_NoLock(&paramHandles[mapIndex], moduleId, paramId, false);
					refreshParamHandleText(mapIndex);
				}
			}
			if (labelJ) textLabel[mapIndex] = jsonString(labelJ);
			if (slewJ) rackParam[mapIndex].setSlew(json_real_value(slewJ));
			if (minJ) rackParam[mapIndex].setMin(json_real_value(minJ));
			if (maxJ) rackParam[mapIndex].setMax(json_real_value(maxJ));
			if (clockModeJ) rackParam[mapIndex].clockMode = (RackParam::CLOCKMODE)json_integer_value(clockModeJ);
			if (clockSourceJ) rackParam[mapIndex].clockSource = json_integer_value(clockSourceJ);
		}
	}

	updateMapLen();
	//idFixClearMap();
	
    json_t* pageLabelsJ = json_object_get(rootJ, "pageLabels");
    if (pageLabelsJ) {
        json_t* pageLabelJ;
        size_t pageLabelsIndex;
        json_array_foreach(pageLabelsJ, pageLabelsIndex, pageLabelJ) {
            if (pageLabelsIndex >= MAX_PAGES) continue;
            pageLabels[pageLabelsIndex] = jsonString(pageLabelJ);
        }
    } else {
        for (int i = 0; i < MAX_PAGES; i++) {
            pageLabels[i].clear();
        }
    }

	json_t* midiResendPeriodicallyJ = json_object_get(rootJ, "midiResendPeriodically");
	if (midiResendPeriodicallyJ) midiResendPeriodically = json_boolean_value(midiResendPeriodicallyJ);

	if (!midiIgnoreDevices) {
		json_t* midiIgnoreDevicesJ = json_object_get(rootJ, "midiIgnoreDevices");
		if (midiIgnoreDevicesJ)	midiIgnoreDevices = json_boolean_value(midiIgnoreDevicesJ);
		transportFromJson(rootJ);
	}

	// Rack Mapping
	json_t* rackMappingJ = json_object_get(rootJ, "rackMapping");
	if (rackMappingJ) {

		rackMapping.reset();
		json_t* paramMapJ = json_object_get(rackMappingJ, "paramMap");
		size_t j;
		json_t* paramMapJJ;
		json_array_foreach(paramMapJ, j, paramMapJJ) {
			MemParam p;
			p.paramId = json_integer_value(json_object_get(paramMapJJ, "paramId"));
            p.moduleId = json_integer_value(json_object_get(paramMapJJ, "moduleId"));
            p.nprn = json_integer_value(json_object_get(paramMapJJ, "nprn"));
            if (p.nprn >= 0 && p.nprn <= MAX_NPRN_ID && p.paramId >= 0 && p.moduleId > 0) {
                p.nprnMode = (NPRNMODE)json_integer_value(json_object_get(paramMapJJ, "nprnMode"));
                p.label = jsonString(json_object_get(paramMapJJ, "label"));
                p.midiOptions = json_integer_value(json_object_get(paramMapJJ, "midiOptions"));
                json_t* slewJ = json_object_get(paramMapJJ, "slew");
                if (slewJ) p.slew = json_real_value(slewJ);
                json_t* minJ = json_object_get(paramMapJJ, "min");
                if (minJ) p.min = json_real_value(minJ);
                json_t* maxJ = json_object_get(paramMapJJ, "max");
                if (maxJ) p.max = json_real_value(maxJ);
                rackMapping.paramMap.push_back(p);
            }
			
		}
        json_t* pageLabelsJ = json_object_get(rackMappingJ, "pageLabels");
        if (pageLabelsJ) {
            json_t* pageLabelJ;
            size_t pageLabelsIndex;
            json_array_foreach(pageLabelsJ, pageLabelsIndex, pageLabelJ) {
                if (pageLabelsIndex >= MAX_PAGES) continue;
                rackMapping.pageLabels[pageLabelsIndex] = jsonString(pageLabelJ);
            }
        }
	}

	json_t* autosaveMappingLibraryJ = json_object_get(rootJ, "autosaveMidiMapLibrary");
	if (autosaveMappingLibraryJ) autosaveMappingLibrary = json_boolean_value(autosaveMappingLibraryJ);

	// Only note the library file here. dataFromJson() can run while Rack holds the engine lock (undo, module
	// presets), so the library is read later, on the UI thread, by loadLibraryIfNeeded() (P8).
	json_t* midiMapLibraryFilenameJ = json_object_get(rootJ, "midiMapLibraryFilename");
	if (midiMapLibraryFilenameJ) midiMapLibraryFilename = jsonString(midiMapLibraryFilenameJ);
	libraryNeedsLoading = true;
}

void MappingModule::loadLibraryIfNeeded() {
	if (!libraryNeedsLoading) return;
	libraryNeedsLoading = false;
	loadMappingLibrary(midiMapLibraryFilename);
}

void MappingModule::loadMappingLibrary(std::string path) {
	std::string userPresetPath = this->model->getUserPresetDirectory();
	std::string defaultPath = system::join(userPresetPath, DEFAULT_LIBRARY_FILENAME);
	if (!path.empty() && path != defaultPath) {
		if (readMappingLibraryFile(path)) {
			midiMapLibraryFilename = path;
			return;
		}
		WARN("Mapping library %s could not be read, using the default library instead", path.c_str());
	}
	midiMapLibraryFilename.clear();
	if (system::exists(defaultPath)) {
		if (readMappingLibraryFile(defaultPath)) {
			midiMapLibraryFilename = defaultPath;
			return;
		}
		WARN("Default mapping library %s could not be read. Using the factory library; changes are not saved until another library is chosen", defaultPath.c_str());
		loadFactoryLibrary();
		return;
	}
	// No default library yet: create it from the factory library
	if (loadFactoryLibrary()) {
		system::createDirectories(userPresetPath); // NB: no-op if model preset folder already exists
		INFO("Factory library loaded, saving it as the default library %s", defaultPath.c_str());
		if (saveMappingLibraryFile(defaultPath)) {
			MappingLibrary::share(defaultPath, library);
			midiMapLibraryFilename = defaultPath;
		}
	}
}

bool MappingModule::loadFactoryLibrary() {
	std::string factoryLibraryFilename = asset::plugin(this->model->plugin, system::join("presets", FACTORY_LIBRARY_FILENAME));
	library = std::make_shared<MappingLibrary>();
	if (library->readFile(factoryLibraryFilename)) {
		INFO("Loaded factory library file %s", factoryLibraryFilename.c_str());
		return true;
	}
	WARN("Could not load factory library file %s", factoryLibraryFilename.c_str());
	return false;
}

bool MappingModule::readMappingLibraryFile(std::string filename) {
	std::shared_ptr<MappingLibrary> l = MappingLibrary::open(filename);
	if (!l) return false;
	library = l;
	return true;
}

void MappingModule::saveLibraryAs(std::string path) {
	library = std::make_shared<MappingLibrary>(*library);
	MappingLibrary::share(path, library);
	midiMapLibraryFilename = path;
	expMemSaveLibrary(true);
}

void MappingModule::createEmptyLibrary(std::string path) {
	library = std::make_shared<MappingLibrary>();
	MappingLibrary::share(path, library);
	midiMapLibraryFilename = path;
	expMemSaveLibrary(true);
}

void MappingModule::midiMapJSONToMidiMap(json_t* midiMapJJ) {
	library->addFromJson(midiMapJJ);
}

bool MappingModule::saveMappingLibraryFile(std::string filename) {
	return library->writeFile(filename);
}

void MappingModule::setProcessDivision(int d) {
	processDivision = d;
	processDivider.setDivision(d);
	processDivider.reset();
}

void MappingModule::setMode(MIDIMODE midiMode) {
	if (this->midiMode == midiMode)
		return;
	this->midiMode = midiMode;
	switch (midiMode) {
		case MIDIMODE::MIDIMODE_LOCATE:
			for (int i = 0; i < MAX_CHANNELS; i++)
				lastValueInIndicate[i] = std::max(0, lastValueIn[i]);
			break;
		default:
			break;
	}
}

} // namespace RSBATechModules
