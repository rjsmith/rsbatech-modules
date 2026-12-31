#include "MappingWidget.hpp"
#include "../MapModuleBase.hpp"
#include "../ui/OverlayMessageWidget.hpp"
#include "../ui/ViewportHelper.hpp"
#include <osdialog.h>

namespace RSBATechModules {

struct MappingChoice : MapModuleChoice<MAX_CHANNELS, MappingModule> {
	MappingChoice() {
		textOffset = Vec(6.f, 14.7f);
		color = nvgRGB(0xf0, 0xf0, 0xf0);
	}

	std::string getSlotPrefix() override {

		if (module->nprns[id].getNprn() >= 0) {
             return module->controlName(module->nprns[id].getNprn()) + " ";
        }
		else if (module->paramHandles[id].moduleId >= 0) {
			return ".... ";
		}
		else {
			return "";
		}
	}

	std::string getSlotLabel() override {
		return module->textLabel[id];
	}

	void appendContextMenu(Menu* menu) override {
		struct UnmapMidiItem : MenuItem {
			MappingModule* module;
			int id;
			void onAction(const event::Action& e) override {
				module->clearMap(id, true);
			}
		}; // struct UnmapMidiItem

		struct NprnModeMenuItem : MenuItem {
			MappingModule* module;
			int id;

			NprnModeMenuItem() {
				rightText = RIGHT_ARROW;
			}

			struct NprnModeItem : MenuItem {
				MappingModule* module;
				int id;
				NPRNMODE nprnMode;

				void onAction(const event::Action& e) override {
					module->nprns[id].nprnMode = nprnMode;
				}
				void step() override {
					rightText = module->nprns[id].nprnMode == nprnMode ? "✔" : "";
					MenuItem::step();
				}
			};

			Menu* createChildMenu() override {
				Menu* menu = new Menu;
				menu->addChild(construct<NprnModeItem>(&MenuItem::text, "Direct", &NprnModeItem::module, module, &NprnModeItem::id, id, &NprnModeItem::nprnMode, NPRNMODE::DIRECT));
				menu->addChild(construct<NprnModeItem>(&MenuItem::text, "Pickup (snap)", &NprnModeItem::module, module, &NprnModeItem::id, id, &NprnModeItem::nprnMode, NPRNMODE::PICKUP1));
				reinterpret_cast<MenuItem*>(menu->children.back())->disabled = module->rackParam[id].clockMode != RackParam::CLOCKMODE::OFF;
				menu->addChild(construct<NprnModeItem>(&MenuItem::text, "Pickup (jump)", &NprnModeItem::module, module, &NprnModeItem::id, id, &NprnModeItem::nprnMode, NPRNMODE::PICKUP2));
				reinterpret_cast<MenuItem*>(menu->children.back())->disabled = module->rackParam[id].clockMode != RackParam::CLOCKMODE::OFF;
				menu->addChild(construct<NprnModeItem>(&MenuItem::text, "Toggle", &NprnModeItem::module, module, &NprnModeItem::id, id, &NprnModeItem::nprnMode, NPRNMODE::TOGGLE));
				menu->addChild(construct<NprnModeItem>(&MenuItem::text, "Toggle + Value", &NprnModeItem::module, module, &NprnModeItem::id, id, &NprnModeItem::nprnMode, NPRNMODE::TOGGLE_VALUE));
				return menu;
			}
		}; // struct NprnModeMenuItem

		if (module->nprns[id].getNprn() >= 0) {
			menu->addChild(construct<UnmapMidiItem>(&MenuItem::text, string::f("Clear %s assignment", module->wording().transport), &UnmapMidiItem::module, module, &UnmapMidiItem::id, id));
		}
		if (module->nprns[id].getNprn() >= 0) {
			menu->addChild(new MenuSeparator());
			menu->addChild(construct<NprnModeMenuItem>(&MenuItem::text, string::f("Input mode for %s", module->wording().inputMode), &NprnModeMenuItem::module, module, &NprnModeMenuItem::id, id));
		}

		struct PresetMenuItem : MenuItem {
			MappingModule* module;
			int id;
			PresetMenuItem() {
				rightText = RIGHT_ARROW;
			}

			Menu* createChildMenu() override {
				struct PresetItem : MenuItem {
					RackParam* p;
					float min, max;
					void onAction(const event::Action& e) override {
						p->setMin(min);
						p->setMax(max);
					}
				};

				Menu* menu = new Menu;
				menu->addChild(construct<PresetItem>(&MenuItem::text, "Default", &PresetItem::p, &module->rackParam[id], &PresetItem::min, 0.f, &PresetItem::max, 1.f));
				menu->addChild(construct<PresetItem>(&MenuItem::text, "Inverted", &PresetItem::p, &module->rackParam[id], &PresetItem::min, 1.f, &PresetItem::max, 0.f));
				menu->addChild(construct<PresetItem>(&MenuItem::text, "Lower 50%", &PresetItem::p, &module->rackParam[id], &PresetItem::min, 0.f, &PresetItem::max, 0.5f));
				menu->addChild(construct<PresetItem>(&MenuItem::text, "Upper 50%", &PresetItem::p, &module->rackParam[id], &PresetItem::min, 0.5f, &PresetItem::max, 1.f));
				return menu;
			}
		}; // struct PresetMenuItem

		struct LabelMenuItem : MenuItem {
			MappingModule* module;
			int id;

			LabelMenuItem() {
				rightText = RIGHT_ARROW;
			}

			struct LabelField : ui::TextField {
				MappingModule* module;
				int id;
				void onSelectKey(const event::SelectKey& e) override {
					if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
						module->setSlotLabel(id, text);

						ui::MenuOverlay* overlay = getAncestorOfType<ui::MenuOverlay>();
						overlay->requestDelete();
						e.consume(this);
					}

					if (!e.getTarget()) {
						ui::TextField::onSelectKey(e);
					}
				}
			};

			struct ResetItem : ui::MenuItem {
				MappingModule* module;
				int id;
				void onAction(const event::Action& e) override {
					module->setSlotLabel(id, "");
				}
			};

			Menu* createChildMenu() override {
				Menu* menu = new Menu;

				LabelField* labelField = new LabelField;
				labelField->placeholder = "Label";
				labelField->text = module->textLabel[id];
				labelField->box.size.x = 180;
				labelField->module = module;
				labelField->id = id;
				menu->addChild(labelField);

				ResetItem* resetItem = new ResetItem;
				resetItem->text = "Reset";
				resetItem->module = module;
				resetItem->id = id;
				menu->addChild(resetItem);

				return menu;
			}
		}; // struct LabelMenuItem

		menu->addChild(new SlewSlider(module, id));
		menu->addChild(construct<MenuLabel>(&MenuLabel::text, "Scaling"));
		std::string l = string::f("Input %s", module->nprns[id].getNprn() >= 0 ? module->wording().slotInput : "");
		menu->addChild(construct<ScalingInputLabel>(&MenuLabel::text, l, &ScalingInputLabel::p, SlotParam(module, id)));
		menu->addChild(construct<ScalingOutputLabel>(&MenuLabel::text, "Parameter range", &ScalingOutputLabel::p, SlotParam(module, id)));
		menu->addChild(new MinSlider(module, id));
		menu->addChild(new MaxSlider(module, id));
		menu->addChild(construct<PresetMenuItem>(&MenuItem::text, "Presets", &PresetMenuItem::module, module, &PresetMenuItem::id, id));
		menu->addChild(new MenuSeparator());
		menu->addChild(construct<LabelMenuItem>(&MenuItem::text, "Custom label", &LabelMenuItem::module, module, &LabelMenuItem::id, id));

	}
};



struct MappingDisplay : MapModuleDisplay<MAX_CHANNELS, MappingModule, MappingChoice>, OverlayMessageProvider {
	void step() override {
		if (module) {
			int mapLen = module->mapLen;
			for (int id = 0; id < MAX_CHANNELS; id++) {
				choices[id]->visible = (id < mapLen);
				separators[id]->visible = (id < mapLen);
			}
		}
		MapModuleDisplay<MAX_CHANNELS, MappingModule, MappingChoice>::step();
	}

	int nextOverlayMessageId() override {
		if (module->overlayQueue.empty())
			return -1;
		return module->overlayQueue.shift();
	}

	void getOverlayMessage(int id, Message& m) override {
		ParamQuantity* paramQuantity = choices[id]->getParamQuantity();
		if (!paramQuantity) return;

		std::string label = choices[id]->getSlotLabel();
		if (label == "") label = paramQuantity->name;

		m.title = paramQuantity->getDisplayValueString() + paramQuantity->getUnit();
		m.subtitle[0] = paramQuantity->module->model->name;
		m.subtitle[1] = label;
	}
};

struct MemDisplay : OrestesLedDisplay {
	MappingModule* module;
	void step() override {
		OrestesLedDisplay::step();
		if (!module) return;
		text = string::f("%i", (int)module->library->entries.size());
	}

	virtual void onRemove(const RemoveEvent& e) override {
    	// DEBUG("Removing MemDisplay");
    }

};

MappingWidget::MappingWidget(MappingModule* module, const std::string& panelName, const MappingLayout& layout)
	: ThemedModuleWidget<MappingModule>(module, panelName), layout(layout) {
	setModule(module);
	this->module = module;
	box.size.x = 300;

	addChild(createWidget<OrestesBlackScrew>(Vec(RACK_GRID_WIDTH, 0)));
	addChild(createWidget<OrestesBlackScrew>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
	addChild(createWidget<OrestesBlackScrew>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
	addChild(createWidget<OrestesBlackScrew>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

	mapWidget = createWidget<MappingDisplay>(layout.mapPos);
	mapWidget->box.size = layout.mapSize;
	mapWidget->setModule(module);
	addChild(mapWidget);

	addChild(createParamCentered<TL1105>(Vec(40.0f, 360.0f), module, layout.paramPrev));
	addChild(createParamCentered<TL1105>(Vec(80.0f, 360.0f), module, layout.paramNext));
	addChild(createLightCentered<TinyLight<WhiteLight>>(Vec(190.f, 360.f), module, layout.lightApply));
	addChild(createParamCentered<TL1105>(Vec(210.0f, 360.f), module, layout.paramApply));

	MemDisplay* memDisplay = createWidgetCentered<MemDisplay>(Vec(260.0f, 360.f));
	memDisplay->module = module;
	addChild(memDisplay);

	if (module) {
		OverlayMessageWidget::registerProvider(mapWidget);
	}
}

MappingWidget::~MappingWidget() {
	if (learnMode != LEARN_MODE::OFF) {
		glfwSetCursor(APP->window->win, NULL);
	}

	if (module) {
   			// DEBUG("Unregistering map widget");
		OverlayMessageWidget::unregisterProvider(mapWidget);
	}
}

void MappingWidget::step() {
	ThemedModuleWidget<MappingModule>::step();
	if (module) {
		stepTransport();
		// MEM
		if (module->takeCommand(MappingModule::CMD_PREV) || expMemPrevTrigger.process(module->params[layout.paramPrev].getValue())) {
			expMemPrevModule();
		}
		if (module->takeCommand(MappingModule::CMD_NEXT) || expMemNextTrigger.process(module->params[layout.paramNext].getValue())) {
			expMemNextModule();
		}
		if (module->takeCommand(MappingModule::CMD_SELECT)) {
		    expMemSelectModule(module->selectedModulePos());
		}
		if (module->takeCommand(MappingModule::CMD_APPLY) || expMemParamTrigger.process(module->params[layout.paramApply].getValue())) {
			enableLearn(LEARN_MODE::MEM);
		}
		if (module->takeCommand(MappingModule::CMD_APPLY_RACK_MAPPING)) {
			module->expMemApplyRackMapping();
		}
		module->lights[layout.lightApply].setBrightness(learnMode == LEARN_MODE::MEM);

		// Load the mapping library here, on the UI thread, when the module asks for it
		module->loadLibraryIfNeeded();
		module->stepUi();

	
	}

	ParamWidgetContextExtender::step();

}

void MappingWidget::expMemPrevModule() {
	std::list<Widget*> modules = APP->scene->rack->getModuleContainer()->children;
	auto sort = [&](Widget* w1, Widget* w2) {
		auto t1 = std::make_tuple(w1->box.pos.y, w1->box.pos.x);
		auto t2 = std::make_tuple(w2->box.pos.y, w2->box.pos.x);
		return t1 > t2;
	};
	modules.sort(sort);
	expMemScanModules(modules);
}

void MappingWidget::expMemNextModule() {
	std::list<Widget*> modules = APP->scene->rack->getModuleContainer()->children;
	auto sort = [&](Widget* w1, Widget* w2) {
		auto t1 = std::make_tuple(w1->box.pos.y, w1->box.pos.x);
		auto t2 = std::make_tuple(w2->box.pos.y, w2->box.pos.x);
		return t1 < t2;
	};
	modules.sort(sort);
	expMemScanModules(modules);
}

void MappingWidget::expMemSelectModule(math::Vec modulePos) {
	// Build mapped module list to scan through to
	std::list<Widget*> modules = APP->scene->rack->getModuleContainer()->children;
	auto sort = [&](Widget* w1, Widget* w2) {
		auto t1 = std::make_tuple(w1->box.pos.y, w1->box.pos.x);
		auto t2 = std::make_tuple(w2->box.pos.y, w2->box.pos.x);
		return t1 < t2;
	};
	modules.sort(sort);
	std::list<Widget*>::iterator it = modules.begin();

	// Scan over all rack modules, find module at given rack position
	for (; it != modules.end(); it++) {
		ModuleWidget* mw = dynamic_cast<ModuleWidget*>(*it);
		if (modulePos.equals(mw->box.pos)) {
			Module* m = mw->module;
		    if (module->expMemTest(m)) {
		    	// Optionally move viewport to selected module
			    if (module->scrollToModule) {
			    	RSBATechModules::Rack::ViewportCenter{mw};	
			    }

		  	    // If module at matched position is mapped in extMem, we can safely apply its current mappings
			    module->expMemApply(m, mw->box.pos);
			}
		    return;
		}
	}
}

void MappingWidget::expMemScanModules(std::list<Widget*>& modules) {
	f:
	std::list<Widget*>::iterator it = modules.begin();
	// Scan for current module in the list
	if (module->expMemModuleId != -1) {
		for (; it != modules.end(); it++) {
			ModuleWidget* mw = dynamic_cast<ModuleWidget*>(*it);
			Module* m = mw->module;
			if (m->id == module->expMemModuleId) {
				it++;
				break;
			}
		}
		// Module not found
		if (it == modules.end()) {
			it = modules.begin();
		}
	}
	// Scan for next module with stored mapping
	for (; it != modules.end(); it++) {
		ModuleWidget* mw = dynamic_cast<ModuleWidget*>(*it);
		Module* m = mw->module;
		if (module->expMemTest(m)) {
			// Optionally move viewport to selected module
			if (module->scrollToModule) {
			   RSBATechModules::Rack::ViewportCenter{mw};	
			}

			module->expMemApply(m, mw->box.pos);
			return;
		}
	}
	// No module found yet -> retry from the beginning
	if (module->expMemModuleId != -1) {
		module->expMemModuleId = -1;
		goto f;
	}
}

void MappingWidget::expMemSelectLibrary() {

	osdialog_filters* filters = osdialog_filters_parse(LOAD_MIDIMAP_FILTERS);
	DEFER({
		osdialog_filters_free(filters);
	});

	std::string currentLibraryFilePath;
	if (!module->midiMapLibraryFilename.empty()) {
		currentLibraryFilePath = system::getDirectory(module->midiMapLibraryFilename);
	} else {
		currentLibraryFilePath = module->model->getUserPresetDirectory();
	}

	std::string currentLibraryFilename;
	if (!module->midiMapLibraryFilename.empty()) {
		currentLibraryFilename = system::getFilename(module->midiMapLibraryFilename);
	} else {
		currentLibraryFilename = DEFAULT_LIBRARY_FILENAME;
	}

	char* path = osdialog_file(OSDIALOG_OPEN, currentLibraryFilePath.c_str(), currentLibraryFilename.c_str(), filters);
	if (!path) {
		return;
	}
	DEFER({
		free(path);
	});


	loadMidiMapLibrary_action(path);
}

void MappingWidget::expMemCreateLibrary() {

	osdialog_filters* filters = osdialog_filters_parse(LOAD_MIDIMAP_FILTERS);
	DEFER({
		osdialog_filters_free(filters);
	});

	std::string currentLibraryFilePath;
	if (!module->midiMapLibraryFilename.empty()) {
		currentLibraryFilePath = system::getDirectory(module->midiMapLibraryFilename);
	} else {
		currentLibraryFilePath = module->model->getUserPresetDirectory();
	}

	std::string currentLibraryFilename;
	if (!module->midiMapLibraryFilename.empty()) {
		currentLibraryFilename = system::getFilename(module->midiMapLibraryFilename);
	} else {
		currentLibraryFilename = DEFAULT_LIBRARY_FILENAME;
	}

	char* path = osdialog_file(OSDIALOG_SAVE, currentLibraryFilePath.c_str(), currentLibraryFilename.c_str(), filters);
	if (!path) {
		return;
	}
	DEFER({
		free(path);
	});

	module->saveLibraryAs(path);
}

void MappingWidget::expMemCreateNewEmptyLibrary() {

	osdialog_filters* filters = osdialog_filters_parse(LOAD_MIDIMAP_FILTERS);
	DEFER({
		osdialog_filters_free(filters);
	});

	std::string currentLibraryFilePath;
	if (!module->midiMapLibraryFilename.empty()) {
		currentLibraryFilePath = system::getDirectory(module->midiMapLibraryFilename);
	} else {
		currentLibraryFilePath = module->model->getUserPresetDirectory();
	}

	std::string currentLibraryFilename = DEFAULT_LIBRARY_FILENAME;
	char* path = osdialog_file(OSDIALOG_SAVE, currentLibraryFilePath.c_str(), currentLibraryFilename.c_str(), filters);
	if (!path) {
		return;
	}
	DEFER({
		free(path);
	});

	module->createEmptyLibrary(path);
}

void MappingWidget::loadMidiMapLibrary_dialog() {
	osdialog_filters* filters = osdialog_filters_parse(LOAD_MIDIMAP_FILTERS);
	DEFER({
		osdialog_filters_free(filters);
	});

	char* path = osdialog_file(OSDIALOG_OPEN, "", NULL, filters);
	if (!path) {
		// No path selected
		return;
	}
	DEFER({
		free(path);
	});

	loadMidiMapLibrary_action(path);
}

void MappingWidget::loadMidiMapLibrary_action(std::string filename) {
	// DEBUG("Loading mapping library from file %s", filename.c_str());

	FILE* file = fopen(filename.c_str(), "r");
	if (!file) {
		WARN("Could not load file %s", filename.c_str());
		return;
	}
	DEFER({
		fclose(file);
	});

	json_error_t error;
	json_t* libraryJ = json_loadf(file, 0, &error);
	if (!libraryJ) {
		std::string message = string::f("File is not a valid JSON file. Parsing error at %s %d:%d %s", error.source, error.line, error.column, error.text);
		osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, message.c_str());
		return;
	}
	DEFER({
		json_decref(libraryJ);
	});

	json_t* currentStateJ = toJson();
	if (!module->readMappingLibraryFile(filename)) {
		json_decref(currentStateJ);
		return;
	}

	// Update library filename
	module->midiMapLibraryFilename = filename;

	// history::ModuleChange
	history::ModuleChange* h = new history::ModuleChange;
	h->name = "select mapping library";
	h->moduleId = module->id;
	h->oldModuleJ = currentStateJ;
	h->newModuleJ = toJson();
	APP->history->push(h);
}

void MappingWidget::loadMidiMapPreset_dialog(bool skipPremappedModules) {
	osdialog_filters* filters = osdialog_filters_parse(LOAD_MIDIMAP_FILTERS);
	DEFER({
		osdialog_filters_free(filters);
	});

	char* path = osdialog_file(OSDIALOG_OPEN, "", NULL, filters);
	if (!path) {
		// No path selected
		return;
	}
	DEFER({
		free(path);
	});

	loadMidiMapPreset_action(path, skipPremappedModules);
}

void MappingWidget::loadMidiMapPreset_action(std::string filename, bool skipPremappedModules) {
	INFO("Importing mappings from file %s", filename.c_str());

	FILE* file = fopen(filename.c_str(), "r");
	if (!file) {
		WARN("Could not load file %s", filename.c_str());
		return;
	}
	DEFER({
		fclose(file);
	});

	json_error_t error;
	json_t* moduleJ = json_loadf(file, 0, &error);
	if (!moduleJ) {
		std::string message = string::f("File is not a valid JSON file. Parsing error at %s %d:%d %s", error.source, error.line, error.column, error.text);
		osdialog_message(OSDIALOG_WARNING, OSDIALOG_OK, message.c_str());
		return;
	}
	DEFER({
		json_decref(moduleJ);
	});

	int imported = 0;
	module->changeLibrary("import mappings", true, [&]() {
		imported = mergeMidiMapPreset_convert(moduleJ, skipPremappedModules);
	});
	if (imported == 0)
		return;

	module->expMemSaveLibrary(true);
}

void MappingWidget::importFactoryMidiMapPreset_action(bool skipPremappedModules) {

        // Load factory default library
        // It is stored in the RSBATechModules plugin presets folder
        std::string factoryLibraryFilename = asset::plugin(this->model->plugin, system::join("presets", FACTORY_LIBRARY_FILENAME));


	if (!system::exists(factoryLibraryFilename)) {
		WARN("Factory library file %s does not exist, skipping", factoryLibraryFilename.c_str());
		return;
	}
	
	FILE* file = fopen(factoryLibraryFilename.c_str(), "r");
	if (!file) {
		WARN("Could not load factory library file %s, skipping", factoryLibraryFilename.c_str());
		return;
	}
	DEFER({
		fclose(file);
	});

	json_error_t error;
	json_t* libraryJ = json_loadf(file, 0, &error);
	DEFER({
		json_decref(libraryJ);
	});

	if (!libraryJ) {
		WARN("Factory library file is not a valid JSON file. Parsing error at %s %d:%d %s, skipping", error.source, error.line, error.column, error.text);
		return;
	}

	int imported = 0;
	module->changeLibrary("import mappings from factory library", false, [&]() {
		imported = mergeMidiMapPreset_convert(libraryJ, skipPremappedModules);
	});
	if (imported == 0)
		return;

	module->expMemSaveLibrary();
}

int MappingWidget::mergeMidiMapPreset_convert(json_t* importedPresetJ, bool skipPremappedModules) {
	return module->library->merge(importedPresetJ, skipPremappedModules);
}

void MappingWidget::extendParamWidgetContextMenu(ParamWidget* pw, Menu* menu) {
	if (!module) return;
	if (module->learningId >= 0) return;
	ParamQuantity* pq = pw->getParamQuantity();
	if (!pq) return;
	
	// This module's section in the parameter's menu. Its items carry the module's title, so the sections
	// of Orestes-One and Pylades in the same menu stay apart.
	std::string owner = module->handleTitle();

	struct BeginItem : MenuLabel {
	};

	struct EndItem : MenuEntry {
		std::string owner;
		EndItem() {
			box.size = Vec();
		}
	};

	struct MapMenuItem : MenuItem {
		MappingModule* module;
		ParamQuantity* pq;
		int currentId = -1;

		MapMenuItem() {
			rightText = RIGHT_ARROW;
		}

		Menu* createChildMenu() override {
			struct MapItem : MenuItem {
				MappingModule* module;
				int currentId;
				void onAction(const event::Action& e) override {
					module->enableLearn(currentId, true);
				}
			};

			struct MapEmptyItem : MenuItem {
				MappingModule* module;
				ParamQuantity* pq;
				void onAction(const event::Action& e) override {
					int id = module->enableLearn(-1, true);
					if (id >= 0) module->learnParam(id, pq->module->id, pq->paramId);
				}
			};

			struct RemapItem : MenuItem {
				MappingModule* module;
				ParamQuantity* pq;
				int id;
				int currentId;
				void onAction(const event::Action& e) override {
					module->learnParam(id, pq->module->id, pq->paramId, false);
				}
				void step() override {
					rightText = CHECKMARK(id == currentId);
					MenuItem::step();
				}
			};

			Menu* menu = new Menu;
			if (currentId < 0) {
				menu->addChild(construct<MapEmptyItem>(&MenuItem::text, string::f("Learn %s", module->wording().transport), &MapEmptyItem::module, module, &MapEmptyItem::pq, pq));
			}
			else {
				menu->addChild(construct<MapItem>(&MenuItem::text, string::f("Learn %s", module->wording().transport), &MapItem::module, module, &MapItem::currentId, currentId));
			}

			if (module->mapLen > 0) {
				menu->addChild(new MenuSeparator);
				for (int i = 0; i < module->mapLen; i++) {
					if (module->nprns[i].getNprn() >= 0) {
						std::string text;
						if (module->nprns[i].getNprn() >= 0) {
                            	text = string::f(module->wording().control, module->nprns[i].getNprn());
                            }
						menu->addChild(construct<RemapItem>(&MenuItem::text, text, &RemapItem::module, module, &RemapItem::pq, pq, &RemapItem::id, i, &RemapItem::currentId, currentId));
					}
				}
			}
			return menu;
		} 
	};

	std::list<Widget*>::iterator beg = menu->children.begin();
	std::list<Widget*>::iterator end = menu->children.end();
	std::list<Widget*>::iterator itCvBegin = end;
	std::list<Widget*>::iterator itCvEnd = end;
	
	for (auto it = beg; it != end; it++) {
		if (itCvBegin == end) {
			BeginItem* ml = dynamic_cast<BeginItem*>(*it);
			if (ml && ml->text == owner) { itCvBegin = it; continue; }
		}
		else {
			EndItem* ml = dynamic_cast<EndItem*>(*it);
			if (ml && ml->owner == owner) { itCvEnd = it; break; }
		}
	}

	for (int id = 0; id < module->mapLen; id++) {
		if (module->paramHandles[id].moduleId == pq->module->id && module->paramHandles[id].paramId == pq->paramId) {
			std::string midiCatId = "";
			std::list<Widget*> w;
			w.push_back(construct<MapMenuItem>(&MenuItem::text, string::f("Re-map %s", midiCatId.c_str()), &MapMenuItem::module, module, &MapMenuItem::pq, pq, &MapMenuItem::currentId, id));
			w.push_back(new SlewSlider(module, id));
			w.push_back(construct<MenuLabel>(&MenuLabel::text, "Scaling"));
			std::string l = string::f("Input %s", module->nprns[id].getNprn() >= 0 ? module->wording().paramInput : "");
			w.push_back(construct<ScalingInputLabel>(&MenuLabel::text, l, &ScalingInputLabel::p, SlotParam(module, id)));
			w.push_back(construct<ScalingOutputLabel>(&MenuLabel::text, "Parameter range", &ScalingOutputLabel::p, SlotParam(module, id)));
			w.push_back(new MinSlider(module, id));
			w.push_back(new MaxSlider(module, id));
			w.push_back(construct<CenterModuleItem>(&MenuItem::text, "Go to mapping module", &CenterModuleItem::mw, this));
			w.push_back(construct<EndItem>(&EndItem::owner, owner));

			if (itCvBegin == end) {
				menu->addChild(new MenuSeparator);
				menu->addChild(construct<BeginItem>(&MenuLabel::text, owner));
				for (Widget* wm : w) {
					menu->addChild(wm);
				}
			}
			else {
				for (auto i = w.rbegin(); i != w.rend(); ++i) {
					Widget* wm = *i;
					menu->addChild(wm);
					auto it = std::prev(menu->children.end());
					menu->children.splice(std::next(itCvBegin), menu->children, it);
				}
			}
			return;
		}
	}

}

void MappingWidget::onDeselect(const event::Deselect& e) {
	ModuleWidget::onDeselect(e);
	if (learnMode != LEARN_MODE::OFF) {
		DEFER({
			disableLearn();
		});

		// Learn module
		Widget* w = APP->event->getDraggedWidget();
		if (!w) return;
		ModuleWidget* mw = dynamic_cast<ModuleWidget*>(w);
		if (!mw) mw = w->getAncestorOfType<ModuleWidget>();
		if (!mw || mw == this) return;
		Module* m = mw->module;
		if (!m) return;

		MappingModule* module = dynamic_cast<MappingModule*>(this->module);
		switch (learnMode) {
			case LEARN_MODE::BIND_CLEAR:
				module->moduleBind(m, false, false); break;
			case LEARN_MODE::BIND_KEEP:
				module->moduleBind(m, true, false); break;
			case LEARN_MODE::BIND_AUTOMAP:
				module->moduleBind(m, false, true); 
				module->expMemSaveLibrary();
				break;	
			case LEARN_MODE::MEM:
				module->expMemApply(m, mw->box.pos); break;
			case LEARN_MODE::OFF:
				break;
		}
	}
}

void MappingWidget::onHoverKey(const event::HoverKey& e) {
	if (e.action == GLFW_PRESS) {
		switch (e.key) {
			case GLFW_KEY_D: {
				if ((e.mods & RACK_MOD_MASK) == GLFW_MOD_SHIFT) {
					enableLearn(LEARN_MODE::BIND_KEEP);
					e.consume(this);
					return;
				}
				if ((e.mods & RACK_MOD_MASK) == (GLFW_MOD_SHIFT | RACK_MOD_CTRL)) {
					enableLearn(LEARN_MODE::BIND_CLEAR);
					e.consume(this);
					return;
				}
				if ((e.mods & RACK_MOD_MASK) == (GLFW_MOD_SHIFT | GLFW_MOD_ALT)) {
					enableLearn(LEARN_MODE::BIND_AUTOMAP);
					e.consume(this);
					return;
				}
				break;
			}
			case GLFW_KEY_V: {
				if ((e.mods & RACK_MOD_MASK) == GLFW_MOD_SHIFT) {
					enableLearn(LEARN_MODE::MEM);
				}
				break;
			}
			case GLFW_KEY_ESCAPE: {
				MappingModule* module = dynamic_cast<MappingModule*>(this->module);
				disableLearn();
				module->disableLearn();
				e.consume(this);
				break;
			}
			case GLFW_KEY_SPACE: {
				if (module->learningId >= 0) {
					MappingModule* module = dynamic_cast<MappingModule*>(this->module);
					int currentLearningId = module->learningId;
					if ((e.mods & RACK_MOD_MASK) == GLFW_MOD_SHIFT) {
						module->clearMap(module->learningId, false);
					} 

					module->enableLearn(currentLearningId + 1);
					if (module->learningId == -1) disableLearn();	
					
					e.consume(this);
				}
				break;
			}
		}
	}
	ThemedModuleWidget<MappingModule>::onHoverKey(e);
}

void MappingWidget::enableLearn(LEARN_MODE mode) {
	learnMode = learnMode == LEARN_MODE::OFF ? mode : LEARN_MODE::OFF;
	APP->event->setSelectedWidget(this);
	GLFWcursor* cursor = NULL;
	if (learnMode != LEARN_MODE::OFF) {
		cursor = glfwCreateStandardCursor(GLFW_CROSSHAIR_CURSOR);
	}
	glfwSetCursor(APP->window->win, cursor);
}

void MappingWidget::disableLearn() {
	learnMode = LEARN_MODE::OFF;
	glfwSetCursor(APP->window->win, NULL);
}

void MappingWidget::appendContextMenu(Menu* menu) {
	ThemedModuleWidget<MappingModule>::appendContextMenu(menu);
	int sampleRate = int(APP->engine->getSampleRate());

	menu->addChild(new MenuSeparator());
	menu->addChild(createSubmenuItem("Preset load", "",
		[=](Menu* menu) {
			menu->addChild(createBoolPtrMenuItem(string::f("Ignore %s devices", module->wording().transport), "", &module->midiIgnoreDevices));
			menu->addChild(createBoolPtrMenuItem("Clear mapping slots", "", &module->clearMapsOnLoad));
		}
	));
	menu->addChild(RSBATechModules::Rack::createMapSubmenuItem<int>("Precision", {
			{ 2048, string::f("High (%i Hz)", sampleRate / 2048) },
			{ 4098, string::f("Medium (%i Hz)", sampleRate / 4098) },
			{ 8192, string::f("Low (%i Hz)", sampleRate / 8192) }
		},
		[=]() {
			return module->processDivision;
		},
		[=](int division) {
			module->setProcessDivision(division);
		}
	));
	menu->addChild(RSBATechModules::Rack::createMapSubmenuItem<MIDIMODE>("Mode", {
			{ MIDIMODE::MIDIMODE_DEFAULT, "Operating" },
			{ MIDIMODE::MIDIMODE_LOCATE, "Locate and indicate" }
		},
		[=]() {
			return module->midiMode;
		},
		[=](MIDIMODE midiMode) {
			module->setMode(midiMode);
		}
	));
	menu->addChild(createSubmenuItem(string::f("Re-send %s feedback", module->wording().transport), "",
		[=](Menu* menu) {
			menu->addChild(createMenuItem("Now", "", [=]() { module->requestCommand(MappingModule::CMD_RESEND_FEEDBACK); }));
			menu->addChild(createBoolPtrMenuItem("Periodically", "", &module->midiResendPeriodically));
		}
	));

	menu->addChild(new MenuSeparator());
	menu->addChild(createSubmenuItem("User interface", "",
		[=](Menu* menu) {
			menu->addChild(createBoolPtrMenuItem("Text scrolling", "", &module->textScrolling));
			menu->addChild(createBoolPtrMenuItem("Hide mapping indicators", "", &module->mappingIndicatorHidden));
			menu->addChild(createBoolPtrMenuItem("Lock mapping slots", "", &module->locked));
		}
	));
	menu->addChild(createBoolPtrMenuItem("Scroll to selected module", "", &module->scrollToModule));
	menu->addChild(createBoolPtrMenuItem("Status overlay", "", &module->overlayEnabled));
	menu->addChild(new MenuSeparator());
	menu->addChild(createSubmenuItem("Automap this rack and save", "",
		[=](Menu* menu) {
			menu->addChild(createMenuItem("Skip pre-mapped modules", "", [=]() { module->autoMapAllModules(true); }));
			menu->addChild(createMenuItem("Overwrite pre-mapped modules", "", [=]() { module->autoMapAllModules(false); }));
		}
	));
	menu->addChild(createSubmenuItem("Map module (select)", "",
		[=](Menu* menu) {
			menu->addChild(createMenuItem("Automap and save", RACK_MOD_ALT_NAME "+" RACK_MOD_SHIFT_NAME "+D", [=]() { enableLearn(LEARN_MODE::BIND_AUTOMAP); }));
			menu->addChild(createMenuItem("Clear first", RACK_MOD_CTRL_NAME "+" RACK_MOD_SHIFT_NAME "+D", [=]() { enableLearn(LEARN_MODE::BIND_CLEAR); }));
			menu->addChild(createMenuItem(string::f("Keep %s assignments", module->wording().transport), RACK_MOD_SHIFT_NAME "+D", [=]() { enableLearn(LEARN_MODE::BIND_KEEP); }));

		}
	));

	appendContextMenuMem(menu);
}

void MappingWidget::appendContextMenuMem(Menu* menu) {
	MappingModule* module = dynamic_cast<MappingModule*>(this->module);
	assert(module);

	struct MapMenuItem : MenuItem {
		MappingModule* module;
		MapMenuItem() {
			rightText = RIGHT_ARROW;
		}

		Menu* createChildMenu() override {
			struct MidimapModuleItem : MenuItem {
				MappingModule* module;
				std::string pluginSlug;
				std::string moduleSlug;
				const MemModule* midimapModule;
				MidimapModuleItem() {
					rightText = RIGHT_ARROW;
				}
				Menu* createChildMenu() override {
					struct DeleteItem : MenuItem {
						MappingModule* module;
						std::string pluginSlug;
						std::string moduleSlug;
						void onAction(const event::Action& e) override {
							module->expMemDelete(pluginSlug, moduleSlug);
							module->expMemSaveLibrary();
						}
					}; // DeleteItem

					Menu* menu = new Menu;
					menu->addChild(construct<DeleteItem>(&MenuItem::text, "Delete", &DeleteItem::module, module, &DeleteItem::pluginSlug, pluginSlug, &DeleteItem::moduleSlug, moduleSlug));
					return menu;
				}
			}; // MidimapModuleItem

			struct MidimapPluginItem: MenuItem {
				MappingModule* module;
				std::string pluginSlug;
				MidimapPluginItem() {
					rightText = RIGHT_ARROW;
				}
				// Create child menu listing all modules in this plugin
				Menu* createChildMenu() override {
					struct DeletePluginItem : MenuItem {
						MappingModule* module;
						std::string pluginSlug;
						void onAction(const event::Action& e) override {
							module->expMemPluginDelete(pluginSlug);
							module->expMemSaveLibrary();
						}
					}; // DeletePluginItem

					struct ExportPluginItem : MenuItem {
						MappingModule* module;
						std::string pluginSlug;
						void onAction(const event::Action& e) override {
							module->expMemExportPlugin(pluginSlug);
						}
					}; // ExportPluginItem


					std::list<std::pair<std::string, MidimapModuleItem*>> l; 
					for (auto& it : module->library->entries) {
						if (it.first.first == pluginSlug) {
							const MemModule* a = &it.second;
							MidimapModuleItem* midimapModuleItem = new MidimapModuleItem;
							if (a->autoMapped) {
								midimapModuleItem->text = string::f("%s (A)", a->moduleName.c_str());
							} else {
								midimapModuleItem->text = string::f("%s", a->moduleName.c_str());
							}
							
							midimapModuleItem->module = module;
							midimapModuleItem->midimapModule = a;
							midimapModuleItem->pluginSlug = it.first.first;
							midimapModuleItem->moduleSlug = it.first.second;
							l.push_back(std::pair<std::string, MidimapModuleItem*>(midimapModuleItem->text, midimapModuleItem));
						}
					}

					l.sort();
					Menu* menu = new Menu;
					menu->addChild(construct<DeletePluginItem>(&MenuItem::text, "Delete all", &DeletePluginItem::module, module, &DeletePluginItem::pluginSlug, pluginSlug));
					menu->addChild(construct<ExportPluginItem>(&MenuItem::text, "Export all...", &ExportPluginItem::module, module, &ExportPluginItem::pluginSlug, pluginSlug));
					menu->addChild(new MenuSeparator());
					for (auto it : l) {
						menu->addChild(it.second);
					}
					return menu;

				}
			}; // MidimapPluginItem

			struct PluginGroupItem : MenuItem {
				MappingModule* module;
				std::vector<LibraryPlugin> plugins;
				PluginGroupItem() {
					rightText = RIGHT_ARROW;
				}
				static void addPlugins(Menu* menu, MappingModule* module, const std::vector<LibraryPlugin>& plugins) {
					for (const LibraryPlugin& p : plugins) {
						MidimapPluginItem* midimapPluginItem = new MidimapPluginItem;
						midimapPluginItem->text = p.name;
						midimapPluginItem->module = module;
						midimapPluginItem->pluginSlug = p.slug;
						menu->addChild(midimapPluginItem);
					}
				}
				Menu* createChildMenu() override {
					Menu* menu = new Menu;
					addPlugins(menu, module, plugins);
					return menu;
				}
			}; // PluginGroupItem

			// One item per plugin slug, in submenus by first letter when there are many (L7)
			Menu* menu = new Menu;
			for (const LibraryPluginGroup& g : libraryMenuGroups(module->library->entries)) {
				if (g.label.empty()) {
					PluginGroupItem::addPlugins(menu, module, g.plugins);
				} else {
					PluginGroupItem* groupItem = new PluginGroupItem;
					groupItem->text = g.label;
					groupItem->module = module;
					groupItem->plugins = g.plugins;
					menu->addChild(groupItem);
				}
			}
			return menu;
		}
	}; // MapMenuItem

	struct SetPageLabelsItem : MenuItem {

		MappingModule* module;
		SetPageLabelsItem() {
			rightText = RIGHT_ARROW;
		}

		Menu* createChildMenu() override {
			struct PageLabelMenuItem : MenuItem {
				MappingModule* module;
				int id;

				// Set here, not once: the menu stays open after a new name is entered
				void step() override {
					const std::string& label = module->pageLabels[id];
					rightText = label.empty() ? RIGHT_ARROW : label + "  " + RIGHT_ARROW;
					MenuItem::step();
				}

				struct PageLabelField : ui::TextField {
					MappingModule* module;
					int id;
					void onSelectKey(const event::SelectKey& e) override {
						if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
							module->setPageLabel(id, text);
							ui::TextField::setText(module->pageLabels[id]);
						}

						if (!e.getTarget()) {
							ui::TextField::onSelectKey(e);
						}
					}
				};

				struct ResetItem : ui::MenuItem {
					MappingModule* module;
					int id;
					void onAction(const event::Action& e) override {
						module->setPageLabel(id, "");
					}
				};

				Menu* createChildMenu() override {
					Menu* menu = new Menu;

					PageLabelField* labelField = new PageLabelField;
					labelField->placeholder = "Label";
					labelField->text = module->pageLabels[id];
					labelField->box.size.x = 180;
					labelField->module = module;
					labelField->id = id;
					menu->addChild(labelField);
					menu->addChild(createMenuLabel("Max 20 characters"));
					ResetItem* resetItem = new ResetItem;
					resetItem->text = "Reset";
					resetItem->module = module;
					resetItem->id = id;
					menu->addChild(resetItem);

					return menu;
				}
			}; // struct PageLabelMenuItem

			Menu* menu = new Menu;
			for (int i = 0; i < MAX_PAGES; i++) {
				std::string page = "Page ";
				page += std::to_string(i + 1);
				menu->addChild(construct<PageLabelMenuItem>(&MenuItem::text, page.c_str(), &PageLabelMenuItem::module, module, &PageLabelMenuItem::id, i));
			}
			return menu;
		}
	}; // SetPageLabelsItem
	menu->addChild(construct<SetPageLabelsItem>(&SetPageLabelsItem::text, "Set control page names", &SetPageLabelsItem::module, module));

	struct SaveMenuItem : MenuItem {
		MappingModule* module;
		SaveMenuItem() {
			rightText = RIGHT_ARROW;
		}

		Menu* createChildMenu() override {
			struct SaveItem : MenuItem {
				MappingModule* module;
				std::string pluginSlug;
				std::string moduleSlug;
				void onAction(const event::Action& e) override {
					module->expMemSave(pluginSlug, moduleSlug, false);
					module->expMemSaveLibrary();
				}
			}; // SaveItem

			// Get unique list of modules in current parameter map
			typedef std::pair<std::string, std::string> ppair;
			std::list<std::pair<std::string, ppair>> list;
			std::set<ppair> s;
			for (size_t i = 0; i < MAX_CHANNELS; i++) {
				int64_t moduleId = module->paramHandles[i].moduleId;
				if (moduleId < 0) continue;
				Module* m = module->paramHandles[i].module;
				if (!m) continue;
				auto q = ppair(m->model->plugin->slug, m->model->slug);
				if (s.find(q) != s.end()) continue;
				s.insert(q);

				if (!m) continue;
				std::string l = string::f("%s %s", m->model->plugin->name.c_str(), m->model->name.c_str());
				auto p = std::pair<std::string, ppair>(l, q);
				list.push_back(p);
			}
			list.sort();

			Menu* menu = new Menu;
			for (auto it : list) {
				menu->addChild(construct<SaveItem>(&MenuItem::text, it.first, &SaveItem::module, module, &SaveItem::pluginSlug, it.second.first, &SaveItem::moduleSlug, it.second.second));
			}
			return menu;
		}
	}; // SaveMenuItem

	menu->addChild(construct<SaveMenuItem>(&MenuItem::text, "Add module to library", &SaveMenuItem::module, module));
	menu->addChild(createMenuItem("Save rack-level mapping", "", [=]() { module->expMemSaveRackMapping(); }));

	menu->addChild(createMenuItem("Clear mappings", "", [=]() { module->clearMaps_WithLock(); }));
	menu->addChild(createMenuItem("Apply module mapping", RACK_MOD_SHIFT_NAME "+V", [=]() { enableLearn(LEARN_MODE::MEM); }));
	menu->addChild(createMenuItem("Apply rack-level mapping", "", [=]() { module->expMemApplyRackMapping(); }));

	menu->addChild(new MenuSeparator());
	menu->addChild(createMenuLabel("Mapping Library"));
	menu->addChild(createBoolPtrMenuItem("Autosave changes into mapping library file", "", &module->autosaveMappingLibrary));
	menu->addChild(construct<MapMenuItem>(&MenuItem::text, "Manage library mappings", &MapMenuItem::module, module));


	menu->addChild(createSubmenuItem("Import module mappings from file", "",
		[=](Menu* menu) {
			menu->addChild(createMenuItem("Skip pre-mapped modules...", "", [=]() { loadMidiMapPreset_dialog(true); }));
			menu->addChild(createMenuItem("Overwrite pre-mapped modules...", "", [=]() { loadMidiMapPreset_dialog(false); }));
		}
	));
	menu->addChild(createSubmenuItem("Import module mappings from Factory Library", "",
		[=](Menu* menu) {
			menu->addChild(createMenuItem("Skip pre-mapped modules...", "", [=]() { importFactoryMidiMapPreset_action(true); }));
			menu->addChild(createMenuItem("Overwrite pre-mapped modules...", "", [=]() { importFactoryMidiMapPreset_action(false); }));
		}
	));

	menu->addChild(createMenuItem("Save mapping library file as...", "", [=]() { expMemCreateLibrary(); }));
	menu->addChild(createMenuItem("Change mapping library file...", "", [=]() { expMemSelectLibrary(); }));
	menu->addChild(createMenuItem("Create empty mapping library file...", "", [=]() { expMemCreateNewEmptyLibrary(); }));


	menu->addChild(createMenuLabel(system::getFilename(module->midiMapLibraryFilename)));
	
}

} // namespace RSBATechModules
