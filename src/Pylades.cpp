#include "plugin.hpp"
#include "Pylades.hpp"
#include "MapModuleBase.hpp"
#include "mapping/MappingLibrary.hpp"
#include "digital/ScaledMapParam.hpp"
#include "components/MenuLabelEx.hpp"
#include "components/SubMenuSlider.hpp"
#include "ui/ParamWidgetContextExtender.hpp"
#include "ui/OverlayMessageWidget.hpp"
#include <osdialog.h>
#include <vector>
#include <iomanip>
#include <sstream>
#include <string>
#include <array>

namespace RSBATechModules {
namespace Pylades {



struct PyladesModule : Module {

struct OscOutput {
	public:

    OscOutput(PyladesModule& module): moduleRef(module) {
		reset();
		b.reserve(1, 2);
	}

	void reset() {
		std::fill_n(lastNPRNValuesSent.begin(), MAX_CHANNELS, -1);
    	b.clear();
	}

	/**
	 * Send fader value, and optionally rich display value and name
	 */
    void sendOscControlUpdate(int id, const char* name, const char* displayValue) {
        
        if (moduleRef.sending) {
	        TheModularMind::OscBundle feedbackBundle;
			TheModularMind::OscMessage infoMessage;

			infoMessage.setAddress("/fader/info");
			infoMessage.addIntArg(id); // controller id
			infoMessage.addStringArg(displayValue); // displayValue
		    infoMessage.addStringArg(name); // parameter display name
			feedbackBundle.addMessage(infoMessage);
		

			moduleRef.oscSender.sendBundle(feedbackBundle);	
        }
		

   }

   /**
    * Inform TouchOSC that a change module action is starting
    */
   void changeOSCModule(const char* moduleName, const char* moduleDisplayName, float moduleY, float moduleX, int maxNprnId, const std::array<std::string, MAX_PAGES>& pageLabels) {

		if (moduleRef.sending) {
	   		TheModularMind::OscBundle feedbackBundle;
			TheModularMind::OscMessage infoMessage;

			infoMessage.setAddress("/module/changing");
			infoMessage.addStringArg(moduleName);
			infoMessage.addStringArg(moduleDisplayName);
			infoMessage.addFloatArg(moduleY);
			infoMessage.addFloatArg(moduleX);
			infoMessage.addIntArg(maxNprnId);
		    for (auto it: pageLabels) {
		    	if (!it.empty()) {
		    		infoMessage.addStringArg(it.c_str());
		    	} else {
		    		infoMessage.addStringArg("");
		    	}
		    }	

			feedbackBundle.addMessage(infoMessage);
			moduleRef.oscSender.sendBundle(feedbackBundle);

		}
   }

 	/**
 	 * Inform TouchOSC that a change module sequence has completed
 	 */
   void endChangeE1Module() {

   		if (moduleRef.sending) {
	       	TheModularMind::OscBundle feedbackBundle;
			TheModularMind::OscMessage infoMessage;

			infoMessage.setAddress("/module/end");
			feedbackBundle.addMessage(infoMessage);
		
			moduleRef.oscSender.sendBundle(feedbackBundle);
		}

   }

   /**
    * Sends a series of lua commands to TouchOSC to transmit the list of mapped modules in the current Rack patch.
    * Pass a begin() and end() of a list or vector of MappedModule objects.
    */
   template <class Iterator>
   void sendModuleList(Iterator begin, Iterator end, int numMappedModules) {

		if (moduleRef.sending) {
			
	        // 1. Send a startmml message
	        sendStartMappedModuleList();

	        TheModularMind::OscBundle modulesBundle;
	        modulesBundle.reserve(1,10);
	        int bundleMessageCount = 0;
	        // 2. Loop over iterator, Send a OscMessage for each mapped module
	        for (Iterator it = begin; it != end; ++it) {
	            mappedModuleInfo(*it, modulesBundle);
	            bundleMessageCount++;
	            if (bundleMessageCount == 10) {
	            	// flush bundle
	            	moduleRef.oscSender.sendBundle(modulesBundle);
	            	modulesBundle.clear();
	            	bundleMessageCount = 0;
	            } 
	        }
	        // Flush last module bundle
	        if (bundleMessageCount > 0) {
	        	moduleRef.oscSender.sendBundle(modulesBundle);
	        }

	        // 3. Finish with a endMappedModuleList OscMessage
	        sendEndMappedModuleList();

	    } else {
	    	WARN("Cannot send module list whilst not connected");
	    }
   }

    void sendStartMappedModuleList() {
    	TheModularMind::OscBundle moduleBundle;
    	TheModularMind::OscMessage moduleMessage;
		moduleMessage.setAddress("/module/startmml");
		moduleBundle.addMessage(moduleMessage);
		moduleRef.oscSender.sendBundle(moduleBundle);
    }
    void mappedModuleInfo(RackMappedModuleListItem& m, TheModularMind::OscBundle& mappedModulesBundle) {
		TheModularMind::OscMessage moduleMessage;
		moduleMessage.setAddress("/module/mappedmodule");
		moduleMessage.addStringArg(m.getModuleKey());
		moduleMessage.addStringArg(m.getModuleDisplayName());
		moduleMessage.addFloatArg(m.getY());
		moduleMessage.addFloatArg(m.getX());
		mappedModulesBundle.addMessage(moduleMessage);
    }
    void sendEndMappedModuleList() {
    	TheModularMind::OscBundle moduleBundle;
       	TheModularMind::OscMessage moduleMessage;
       	moduleMessage.setAddress("/module/endmml");
		moduleBundle.addMessage(moduleMessage);
		moduleRef.oscSender.sendBundle(moduleBundle);
    }
    
    void sendPyladesVersion(std::string o1Version) {

    	if (moduleRef.sending) {
	    	TheModularMind::OscBundle feedbackBundle;
			TheModularMind::OscMessage infoMessage;

			infoMessage.setAddress("/pylades/version");
			infoMessage.addStringArg(o1Version);
			feedbackBundle.addMessage(infoMessage);
		
			moduleRef.oscSender.sendBundle(feedbackBundle);
		}

    } 

    bool setPackedNPRNValue(int value, int nprn, int valueNprnIn, bool force = false) {

		if ((value == lastNPRNValuesSent[nprn] || value == valueNprnIn || !moduleRef.sending) && !force) {
			return false;
		}
    	// DEBUG("Sending value %d nprn %d valueNprnIn %d lastNPRNValuesSent %d force %d", value, nprn, valueNprnIn, lastNPRNValuesSent[nprn], force);

		lastNPRNValuesSent[nprn] = value;

		TheModularMind::OscBundle valueBundle;
		TheModularMind::OscMessage valueMessage;
	
		valueMessage.setAddress("/fader");
		valueMessage.addIntArg(nprn);
		valueMessage.addIntArg(value);
		valueBundle.addMessage(valueMessage);

		moduleRef.oscSender.sendBundle(valueBundle);
		return true;

    }

private:
	std::array<int, MAX_CHANNELS> lastNPRNValuesSent{};
	// Assume can re-use a single OscBundle, maybe not thread safe ?
    TheModularMind::OscBundle b;
	PyladesModule& moduleRef;

};

	TheModularMind::OscReceiver oscReceiver;
	TheModularMind::OscSender oscSender;
	std::string ip = "localhost";
	std::string rxPort = RXPORT_DEFAULT;
	std::string txPort = TXPORT_DEFAULT;



	/** [Stored to JSON] */
	int panelTheme = 0;

	enum ParamIds {
		PARAM_RECV, PARAM_SEND, 
		PARAM_APPLY,
		PARAM_PREV,
		PARAM_NEXT,
		NUM_PARAMS
	};
	enum InputIds {
		NUM_INPUTS
	};
	enum OutputIds {
		NUM_OUTPUTS
	};
	enum LightIds {
		ENUMS(LIGHT_RECV, 3), 
		ENUMS(LIGHT_SEND, 3),
		LIGHT_APPLY,
		NUM_LIGHTS
	};

	struct OscNPRNAdapter {
        PyladesModule* module;
        int id;
        int current = -1;
        uint32_t lastTs = 0;

        /** [Stored to Json] */
        int nprn;
        /** [Stored to Json] */
        NPRNMODE nprnMode;

        bool process() {
            int previous = current;

            // If Pylades has received a new OSC fader message since the one stored in this adapter, replace it
            if (module->valuesNprnTs[nprn] > lastTs) {
                current = module->valuesNprn[nprn];
                lastTs = module->ts;
            }

            return current >= 0 && current != previous;
        }

        int getValue() {
            return current;
        }

        void setValue(int value, bool sendOnly) {
            if (nprn == -1) return;
            if (module->oscOutput.setPackedNPRNValue(value, nprn, module->valuesNprn[nprn], current == -1)) {
            	// Assume OSC client will assign its control to the value we just sent, without waiting to find out if it did
            	module->valuesNprn[nprn] = -1;
            }
            if (!sendOnly) current = value;
        }

        void reset() {
            nprn = -1;
            current = -1;

        }

        void resetValue() {
            current = -1;
        }

        int getNprn() {
            return nprn;
        }

        void setNprn(int nprn) {
            this->nprn = nprn;
            current = -1;
        }

        bool get14bit() {
            return true;
        }

        void set14bit(bool value) {
            module->rackParam[id].setLimits(0, CONTROLLER_VALUE_MAX, -1);
        }
    };

    OscOutput oscOutput = OscOutput(*this); 

	/** Number of maps */
	int mapLen = 0;
	/** Models the state of each external NPRN control, and wraps sending an updated parameter value via OSC */
    OscNPRNAdapter nprns[MAX_CHANNELS];
	/** [Stored to JSON] */
	int midiOptions[MAX_CHANNELS];
	/** [Stored to JSON] */
	bool oscIgnoreDevices;
	/** [Stored to JSON] */
	bool clearMapsOnLoad;

	/** [Stored to JSON] */
	bool receiving = false;
	/** [Stored to JSON] */
	bool sending = false;

    // Flags to indicate command received from E1 to be processed in widget tick() thread
    bool oscProcessNext;
    bool oscProcessPrev;
    bool oscProcessSelect;
    bool oscProcessApply;
    bool oscProcessApplyRackMapping;
    math::Vec oscSelectedModulePos;
    bool oscProcessResendOSCFeedback;
    bool oscVersionPoll;
	bool oscReceived = false;
	bool oscSent = false;

    // E1 Process flags
    int sendOSCEndMessage = 0;
    bool oscProcessListMappedModules;
    // Re-usable list of mapped modules
    std::vector< RackMappedModuleListItem > oscMappedModuleList;
    size_t INITIAL_MAPPED_MODULE_LIST_SIZE = 100;
    bool oscProcessResetParameter;
    int oscProcessResetParameterNPRN;

	/** [Stored to Json] The mapped param handle of each channel */
	ParamHandleIndicator paramHandles[MAX_CHANNELS];

    /** NPRN Parsing */
    bool isPendingNPRN = true; // TRUE if processing a NPRN sequence, start CC 99, end CC 100
    int lastNPRNcc; // Tracks last received NPRN message
    std::array<uint8_t, 4> nprnMsg{}; // Stores raw received nprn CC values (ignoring the NULL CC commands)

	/** Channel ID of the learning session */
	int learningId;
	/** Wether multiple slots or just one slot should be learned */
	bool learnSingleSlot = false;
	/** Whether the NPRN has been set during the learning session */
    bool learnedNprn;
    int learnedNprnLast = -1;
	/** Whether the param has been set during the learning session */
	bool learnedParam;

	/** [Stored to Json] */
	bool textScrolling = true;
	/** [Stored to Json] */
	std::string textLabel[MAX_CHANNELS];
	/** [Stored to Json] */
	bool locked;
	/** [Stored to Json] */
	bool scrollToModule;

	NVGcolor mappingIndicatorColor = nvgRGB(0xff, 0xff, 0x40);
	/** [Stored to Json] */
	bool mappingIndicatorHidden = false;

	uint32_t ts = 0;

	/** The parameter value of each NPRN control as received via OSC (values in range 0 .. ) */
    int valuesNprn[MAX_NPRN_ID+1];
    uint32_t valuesNprnTs[MAX_NPRN_ID+1];
	
	MIDIMODE midiMode = MIDIMODE::MIDIMODE_DEFAULT;

	/** Track last channel values */
	int lastValueIn[MAX_CHANNELS];
	int lastValueInIndicate[MAX_CHANNELS];
	int lastValueOut[MAX_CHANNELS];

	dsp::RingBuffer<int, 8> overlayQueue;
	/** [Stored to Json] */
	bool overlayEnabled;

	/** [Stored to Json] */
	RackParam rackParam[MAX_CHANNELS];
	/** [Stored to Json] */
	bool oscResendPeriodically;
	dsp::ClockDivider midiResendDivider;

	dsp::ClockDivider processDivider;
	/** [Stored to Json] */
	int processDivision;
	dsp::ClockDivider indicatorDivider;
	dsp::ClockDivider lightDivider;

	/** [Stored to Json] */
    std::array<std::string, MAX_PAGES> pageLabels = {"", "", "", "", "", ""}; // Current mapped module control page labels

	// MEM-
	// Pointer of the MEM's attribute
	int64_t expMemModuleId = -1;

	/** [Stored to JSON] */
	std::string midiMapLibraryFilename;
	/** Set when the library has to be (re)loaded from midiMapLibraryFilename: loadLibraryIfNeeded() does it
	 *  on the UI thread. */
	bool libraryNeedsLoading = true;
	/** [Stored to JSON] */
	bool autosaveMappingLibrary = true;

	/** Internal module midiMap. Not saved to module Json. */
	std::shared_ptr<MappingLibrary> library = std::make_shared<MappingLibrary>();

	/** [Stored to JSON] 
	 * Stores rack-level mapping e.g. for Patchmaster mappings
	 * Used to switch between this mapping and a module mapping in midiMap
	 */
	MemModule rackMapping = MemModule();


	PyladesModule() {
		panelTheme = pluginSettings.panelThemeDefault;

		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configParam(PARAM_RECV, 0.0f, 1.0f, 0.0f, "Enable Receiver");
		configParam(PARAM_SEND, 0.0f, 1.0f, 0.0f, "Enable Sender");
		configParam<BufferedTriggerParamQuantity>(PARAM_PREV, 0.f, 1.f, 0.f, "Scan for previous module mapping");
		configParam<BufferedTriggerParamQuantity>(PARAM_NEXT, 0.f, 1.f, 0.f, "Scan for next module mapping");
		configParam<BufferedTriggerParamQuantity>(PARAM_APPLY, 0.f, 1.f, 0.f, "Apply mapping");

		for (int id = 0; id < MAX_CHANNELS; id++) {
			paramHandles[id].color = mappingIndicatorColor;
			APP->engine->addParamHandle(&paramHandles[id]);
			rackParam[id].setLimits(0, CONTROLLER_VALUE_MAX, -1);
			nprns[id].module = this;
			nprns[id].id = id;
		}
		indicatorDivider.setDivision(2048);
		lightDivider.setDivision(2048);
		midiResendDivider.setDivision(APP->engine->getSampleRate() / 2);
		onReset();
		oscMappedModuleList.reserve(INITIAL_MAPPED_MODULE_LIST_SIZE);
	}

	~PyladesModule() {
		for (int id = 0; id < MAX_CHANNELS; id++) {
			APP->engine->removeParamHandle(&paramHandles[id]);
		}
	}

	void onReset() override {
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
		oscOutput.reset();
		
		oscIgnoreDevices = false;
		oscResendPeriodically = false;
		midiResendDivider.reset();
		processDivision = 4098;
		processDivider.setDivision(processDivision);
		processDivider.reset();
		overlayEnabled = true;
		clearMapsOnLoad = false;
		
		oscProcessNext = false;
		oscProcessPrev = false;
		oscProcessSelect = false;
		oscProcessApply = false;
		oscProcessApplyRackMapping = false;
		oscProcessListMappedModules = false;
		oscProcessResetParameter = false;
		oscVersionPoll = false;
		midiMapLibraryFilename.clear();
		libraryNeedsLoading = true;
		autosaveMappingLibrary = true;
		// Let go of the library rather than clear it: other modules may share it (P5)
		library = std::make_shared<MappingLibrary>();
		rackMapping.reset();
	}

	void resetMap() {
		library->entries.clear();
	}

	void onSampleRateChange() override {
		midiResendDivider.setDivision(APP->engine->getSampleRate() / 2);
	}

	bool isValidPort(std::string port) {
		bool isValid = false;
		try {
			if (port.length() > 0) {
				int portNumber = std::stoi(port);
				isValid = portNumber > 1023 && portNumber <= 65535;
			}
		} catch (const std::exception& ex) {
			isValid = false;
		}
		return isValid;
	}

	void receiverPower() {
		if (receiving) {
			if (!isValidPort(rxPort)) rxPort = RXPORT_DEFAULT;
			int port = std::stoi(rxPort);
			receiving = oscReceiver.start(port);
			if (receiving) INFO("Started OSC Receiver on port: %i", port);
		} else {
			oscReceiver.stop();
		}
	}

	void senderPower() {
		if (sending) {
			if (!isValidPort(txPort)) txPort = TXPORT_DEFAULT;
			int port = std::stoi(txPort);
			sending = oscSender.start(ip, port);
			if (sending) {
				INFO("Started OSC Sender on port: %i", port);
				oscResendFeedback();
			}
		} else {
			oscSender.stop();
		}
	}

	/**
	 * Reads current parameter values for current mapped parameters and sends info via OSC
	 */
    void sendOSCFeedback(int id) {

       if (id >= mapLen) return;
       // Update E1 control with mapped parameter name and value
       if (paramHandles[id].moduleId < 0) return;

       ModuleWidget* mw = APP->scene->rack->getModule(paramHandles[id].moduleId);
       if (!mw) return;

       Module* m = mw->getModule();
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
       oscOutput.sendOscControlUpdate(nprns[id].getNprn(), paramName.c_str(), ss.str().c_str());
    }

    void process(const ProcessArgs &args) override {
		ts++;

		// Aquire new OSC message from the Receiver
		TheModularMind::OscMessage rxMessage;
		oscReceived = false;
		while(oscReceiver.shift(&rxMessage)) {
			bool r = processOscMessage(rxMessage);
			oscReceived = oscReceived || r;
		}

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

		if (oscProcessResendOSCFeedback || (oscResendPeriodically && midiResendDivider.process())) {
			oscResendFeedback();
		}


		// This block from Oscelot https://github.com/The-Modular-Mind/oscelot
		// Process lights
		if (lightDivider.process() || oscReceived) {
			if (receiving) {
				if (oscReceived) {
					// Blue
					lights[LIGHT_RECV].setBrightness(0.0f);
					lights[LIGHT_RECV + 1].setBrightness(0.0f);
					lights[LIGHT_RECV + 2].setBrightness(1.0f);
				} else {
					// Green
					lights[LIGHT_RECV].setBrightness(0.0f);
					lights[LIGHT_RECV + 1].setBrightness(1.0f);
					lights[LIGHT_RECV + 2].setBrightness(0.0f);
				}
			} else {
				// Grey
				lights[LIGHT_RECV].setBrightness(0.028f);
				lights[LIGHT_RECV + 1].setBrightness(0.028f);
				lights[LIGHT_RECV + 2].setBrightness(0.028f);
			}

			if (sending) {
				if (oscSent) {
					// Blue
					lights[LIGHT_SEND].setBrightness(0.0f);
					lights[LIGHT_SEND + 1].setBrightness(0.0f);
					lights[LIGHT_SEND + 2].setBrightness(1.0f);
					oscSent = false;
				} else {
					// Green
					lights[LIGHT_SEND].setBrightness(0.0f);
					lights[LIGHT_SEND + 1].setBrightness(1.0f);
					lights[LIGHT_SEND + 2].setBrightness(0.0f);
				}
			} else {
				// Grey
				lights[LIGHT_SEND].setBrightness(0.028f);
				lights[LIGHT_SEND + 1].setBrightness(0.028f);
				lights[LIGHT_SEND + 2].setBrightness(0.028f);
			}
		}


        // Only step channels when some OSC message has been received. Additionally
        // step channels for parameter changes made within VCVRack at a lower frequency.
        bool stepParameterChange = processDivider.process();
        if (stepParameterChange || oscReceived) {
            processMappings(args.sampleTime, stepParameterChange, oscReceived);
            processOscCommands();
        }

	}

	void processMappings(float sampleTime, bool stepParameterChange, bool midiReceived) {
		float st = sampleTime * float(processDivision);

		for (int id = 0; id < mapLen; id++) {
			int nprn = nprns[id].getNprn();
			if (nprn < 0)
				continue;

			// Get Module
			Module* module = paramHandles[id].module;
			if (!module)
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

 
                    if (!oscProcessResetParameter && nprn >= 0 && nprns[id].process()) {
					    // Check if NPRN value has been set and changed
						switch (nprns[id].nprnMode) {
							case NPRNMODE::DIRECT:
								if (lastValueIn[id] != nprns[id].getValue()) {
									lastValueIn[id] = nprns[id].getValue();
									t = nprns[id].getValue();
								} else {
									// DEBUG("Skipping changing rack value %d", lastValueIn[id]);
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
					if (oscProcessResetParameter && nprn == oscProcessResetParameterNPRN) {
                        rackParam[id].setValueToDefault();
                        oscProcessResetParameterNPRN = -1;
                        lastValueOut[id] = -1;
                        nprns[id].resetValue(); // Forces NPRN adapter to emit NPRN message out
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
						if (!oscProcessResetParameter && nprn >= 0 && nprns[id].nprnMode == NPRNMODE::DIRECT)
                        							lastValueIn[id] = v;
				        
						// Send enriched parameter feedback to OSC
						// But only at the "processDivider" rate to control data rate sent to OSC.
						// This means the displayed parameter values sent to OSC will lag the actual parameter value whilst
						// the parameter is being changed (either from OSC or from the VCVRack GUI).
						// Users can adjust the Pylades "Precision" to balance that lag with stability of the OSC client (reducing data traffic)
						if (stepParameterChange) {
							// Send manually altered parameter change out to OSC
							nprns[id].setValue(v, lastValueIn[id] < 0);
							lastValueOut[id] = v;
							oscSent = true;
							sendOSCFeedback(id);
                        	oscProcessResetParameter = false;
                       		 // If we are broadcasting parameter updates when switching modules,
                       		 // record that we have now sent this parameter
                        	if (sendOSCEndMessage > 0) sendOSCEndMessage--;
                        }
					}
				} break;

				case MIDIMODE::MIDIMODE_LOCATE: {
					bool indicate = false;
					if ((nprn >= 0 && nprns[id].getValue() >= 0) && lastValueInIndicate[id] != nprns[id].getValue()) {
						lastValueInIndicate[id] = nprns[id].getValue();
						indicate = true;
					}
					if (indicate) {
						ModuleWidget* mw = APP->scene->rack->getModule(paramQuantity->module->id);
						paramHandles[id].indicate(mw);
					}
				} break;
			}
		}

		// Send end of mapping message, when switching between saved module mappings
		// NB: Module parameters may get processed in multiple process() calls, so we need to wait until all the module parameters
		// have been send to OSC before sending the final endChangeE1Module command to the OSC.
        if (sendOSCEndMessage == 1) {
          // Send end module mapping message to OSC
          endChangeE1Module();
          sendOSCEndMessage = 0;
        }
	}

	/**
	 * Parses OSC commands sent from TouchOSC.
	 * 
	 * Processing for the non-fader commands are deferred to later in the process() function
	 * 
	 * OSC Messages and arguments
	 * 
	 * /fader (updated fader value from TouchOSC)
	 * ======
	 * [0] 		Controller Id (int)
	 * [1]		Value (int, 0-16383 14 bit integer)
	 * 
	 * /pylades/next (jump to next mapped module to right of current selected module in rack)
	 * =============
	 * []
	 * 
	 * /pylades/prev (jump to next mapped module to left of current selected module in rack)
	 * =============
	 * []
	 * 
	 * /pylades/select (jump to select mapped module)
	 * ===============
	 * [0]		Module Y (row) rack co-ordinate (float)
	 * [1]		Module X (column) rack co-ordinate (float)
	 * 
	 * /pylades/listmodules (return list of mapped modules in the rack)
	 * ====================
	 * []
	 * 
	 * /pylades/resetparam (resets mapped parameter to its default value)
	 * ===================
	 * [0] 		Controller Id (int)
	 * 
	 * /pylades/resend (re-sends info on current mapped parameters)
	 * ===============
	 * []
	 * 
	 */ 
	bool processOscMessage(TheModularMind::OscMessage msg) {

		std::string address = msg.getAddress();

		// DEBUG("OSC message %s", address.c_str());

		if (address == OSCMSG_FADER) {
			if (msg.getArgType(0) != osc::INT32_TYPE_TAG || msg.getArgType(1) != osc::INT32_TYPE_TAG)
				return false;
			int nprn = msg.getArgAsInt(0);
			int value = msg.getArgAsInt(1);
			// Guard to limit max recognised NPRN Parameter Id
			if (nprn < 0 || nprn > MAX_NPRN_ID)
				return false;
			if (learningId >= 0 && learnedNprnLast != nprn && valuesNprn[nprn] != value) {                    
	            nprns[learningId].setNprn(nprn);
	            nprns[learningId].nprnMode = NPRNMODE::DIRECT;
	            nprns[learningId].set14bit(true);
	            learnedNprn = true;
	            learnedNprnLast = nprn;
	            commitLearn();
	            updateMapLen();
	            refreshParamHandleText(learningId);
	        }
	        oscReceived = valuesNprn[nprn] != value;
	        // DEBUG("oscReceived %d valuesNprn[nprn] %d value %d", oscReceived, valuesNprn[nprn], value);
	        valuesNprn[nprn] = value;
	        valuesNprnTs[nprn] = ts;
			return oscReceived;
		} else if (address == OSCMSG_NEXT_MODULE) {
			// DEBUG("Received an OSC Next Command");
            oscProcessNext = true;
            return true;
		} else if (address == OSCMSG_PREV_MODULE) {
            // DEBUG("Received an OSC Prev Command");
            oscProcessNext = false;
            oscProcessPrev = true;
            return true;
		} else if (address == OSCMSG_SELECT_MODULE) {
            // DEBUG ("Received an OSC Module Select Command");
            if (msg.getArgType(0) != osc::FLOAT_TYPE_TAG || msg.getArgType(1) != osc::FLOAT_TYPE_TAG)
                return false;
            oscProcessSelect = true;
            float moduleY = msg.getArgAsFloat(0);
            float moduleX = msg.getArgAsFloat(1);
            oscSelectedModulePos = Vec(moduleX, moduleY);
            return true;
		} else if (address == OSCMSG_LIST_MODULES) {
            // DEBUG("Received an OSC List Mapped Modules Command");
            oscProcessListMappedModules = true;
            return true;
        } else if (address == OSCMSG_RESET_PARAM) {
        	// DEBUG("Received an OSC Reset Parameter Command for id %d", oscProcessResetParameterNPRN);
 			if (msg.getArgType(0) != osc::INT32_TYPE_TAG)
 				return false;
 			oscProcessResetParameter = true;
            oscProcessResetParameterNPRN = msg.getArgAsInt(0);            
            return true;
        } else if (address == OSCMSG_RESEND) {
        	// DEBUG("Received an OSC Re-send OSC Feedback Command");
            oscProcessResendOSCFeedback = true;
            return true;
        } else if (address == OSCMSG_APPLY_MODULE) {
        	// Remotely switch on the "apply" mode, so next mouse click will apply mapped settings for selected module
        	// DEBUG("Received an OSC Apply Module Command");
	        oscProcessApply = true;
	        return true;	
        } else if (address == OSCMSG_APPLY_RACK_MAPPING) {
        	// DEBUG("Received an OSC Apply Rack Mapping Command");
	        oscProcessApplyRackMapping = true;
	        return true;
        } else if (address == OSCMSG_VERSION_POLL) {
        	// DEBUG("Received an OSC Version Poll Command");
	        oscVersionPoll = true;
	        return true;
		} else {
			WARN("Discarding unknown OSC message. OSC message had address: %s and %i args", msg.getAddress().c_str(), (int)msg.getNumArgs());
			return false;
		};


	};

 	/**
     * Additional process() handlers for commands received from OSC
     */
    void processOscCommands() {

        if (oscProcessListMappedModules) {
            oscProcessListMappedModules = false;
            sendE1MappedModulesList();
            return;
        }

        if (oscProcessResendOSCFeedback) {
            oscProcessResendOSCFeedback = false;
        }

        if (oscVersionPoll) {
        	// Send the Pylades plugin version to TouchOSC
        	std::string o1PluginVersion = model->plugin->version;
        	oscOutput.sendPyladesVersion(o1PluginVersion);
        	oscVersionPoll = false;
        }

    }

   /**
     * Build list of mapped Rack modules and transmit to E1
     */
    void sendE1MappedModulesList() {

        oscMappedModuleList.clear();

        // Get list of all modules in current Rack, sorted by module y then x position
        std::list<Widget*> modules = APP->scene->rack->getModuleContainer()->children;
        auto sort = [&](Widget* w1, Widget* w2) {
            auto t1 = std::make_tuple(w1->box.pos.y, w1->box.pos.x);
            auto t2 = std::make_tuple(w2->box.pos.y, w2->box.pos.x);
            return t1 < t2;
        };
        modules.sort(sort);
        std::list<Widget*>::iterator it = modules.begin();

        oscMappedModuleList.clear();
        int count = 0;
        // Scan over all rack modules, determine if each is parameter-mapped
        for (; it != modules.end(); it++) {
            ModuleWidget* mw = dynamic_cast<ModuleWidget*>(*it);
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
                oscMappedModuleList.push_back(item);
                count++;
            }
        }
        oscOutput.sendModuleList(oscMappedModuleList.begin(), oscMappedModuleList.end(), count);

    }

	void oscResendFeedback() {
		for (int i = 0; i < MAX_CHANNELS; i++) {
			lastValueOut[i] = -1;
			nprns[i].resetValue();
		}
	}

	void changeOSCModule(const char* moduleName, const char* moduleDisplayName, float moduleY, float moduleX, int maxNprnId, const std::array<std::string, MAX_PAGES>& pageLabels) {
	    // DEBUG("changeOSCModule to %s", moduleName);
	    oscOutput.changeOSCModule(moduleName, moduleDisplayName, moduleY, moduleX, maxNprnId, pageLabels);
	}

	void endChangeE1Module() {
	    // DEBUG("endChangeE1Module");
	    oscOutput.endChangeE1Module();
    }

	void clearMap(int id, bool midiOnly = false) {
		learningId = -1;
		nprns[id].reset();
		midiOptions[id] = 0;
		rackParam[id].reset();
		if (!midiOnly) {
			textLabel[id] = "";
			APP->engine->updateParamHandle(&paramHandles[id], -1, 0, true);
			updateMapLen();
			refreshParamHandleText(id);
		}
	}

	void clearMaps_WithLock() {
		learningId = -1;
		for (int id = 0; id < MAX_CHANNELS; id++) {
			nprns[id].reset();
			textLabel[id] = "";
			midiOptions[id] = 0;
			rackParam[id].reset();
			APP->engine->updateParamHandle(&paramHandles[id], -1, 0, true);
			refreshParamHandleText(id);
		}
		mapLen = 1;
		expMemModuleId = -1;

		for (int i = 0; i < MAX_PAGES; i++) {
            pageLabels[i].clear();
        }
	}

	void clearMaps_NoLock() {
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

	void updateMapLen() {
		// Find last nonempty map
		int id;
		for (id = MAX_CHANNELS - 1; id >= 0; id--) {
			if (nprns[id].getNprn() >= 0 || paramHandles[id].moduleId >= 0)
				break;
		}
		mapLen = id + 1;
		// Add an empty "Mapping..." slot
		if (mapLen < MAX_CHANNELS) {
			mapLen++;
		}
	}

		void commitLearn() {
		if (learningId < 0)
			return;
		if (!learnedNprn)
			return;
		if (!learnedParam && paramHandles[learningId].moduleId < 0)
			return;
		// Reset learned state
		learnedNprn = false;
		learnedParam = false;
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

		// Find next incomplete map
		while (!learnSingleSlot && ++learningId < MAX_CHANNELS) {
			if (nprns[learningId].getNprn() < 0 || paramHandles[learningId].moduleId < 0)
				return;
		}
		learningId = -1;
	}

	int enableLearn(int id, bool learnSingle = false) {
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

	void disableLearn() {
		learningId = -1;
	}

	void disableLearn(int id) {
		if (learningId == id) {
			learningId = -1;
		}
	}

	void learnParam(int id, int64_t moduleId, int paramId, bool resetMidiSettings = true) {
		APP->engine->updateParamHandle(&paramHandles[id], moduleId, paramId, true);
		rackParam[id].reset(resetMidiSettings);
		learnedParam = true;
		commitLearn();
		updateMapLen();
	}

	void learnParamAutomap(int id, int64_t moduleId, int paramId) {
		APP->engine->updateParamHandle(&paramHandles[id], moduleId, paramId, true);
		rackParam[id].reset(true);
		learnedParam = true;
		if (id <= MAX_NPRN_ID) {
			learnedNprn = true;
			nprns[id].setNprn(id);
		}
		commitLearn();
		updateMapLen();
	}

	void moduleBind(Module* m, bool keepCcAndNote, bool autoMap = false) {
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

    /**
     * Creates a new module mapping for every module in the current rack.
     * Optionally skips modules which already have a mapping definition loaded into Pylades midiMap
     */
    void autoMapAllModules(bool skipPremappedModules) {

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

	void refreshParamHandleText(int id) {
		std::string text = "PYLADES";
		if (nprns[id].getNprn() >= 0) {
        	text += string::f(" FDR%03d", nprns[id].getNprn());
        }
		paramHandles[id].text = text;
	}

	void expMemSave(std::string pluginSlug, std::string moduleSlug, bool autoMapped) {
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

	/**
	 * Makes a change to the library and records an undo step holding the entries it changed (P4).
	 * forceSave: the caller saves the library even when autosave is off, so undo and redo save it too.
	 */
	template <typename F>
	void changeLibrary(const std::string& name, bool forceSave, F change) {
		std::map<MappingKey, MemModule> was = library->entries;
		change();
		bool saves = forceSave || autosaveMappingLibrary;
		LibraryChange* h = LibraryChange::between(name, library, saves ? midiMapLibraryFilename : "", was);
		if (h) APP->history->push(h);
	}

	void expMemDelete(std::string pluginSlug, std::string moduleSlug) {
		changeLibrary("delete module mappings", false, [&]() {
			library->entries.erase(MappingKey(pluginSlug, moduleSlug));
		});
	}

	/* Delete all mapped modules belonging to same plugin, add to undo history */
	void expMemPluginDelete(std::string pluginSlug) {
		changeLibrary("delete plugin mappings", false, [&]() {
			library->erasePlugin(pluginSlug);
		});
	}

	/**
	 * Store current mapping parameters as restorable rack-level mapping
	 */
	void expMemSaveRackMapping() {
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


	void expMemApply(Module* m, math::Vec pos = Vec(0,0)) {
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
		changeOSCModule(m->model->name.c_str(), m->model->getFullName().c_str(), pos.y, pos.x, maxNprnId, map->pageLabels);

		clearMaps_WithLock();
		oscOutput.reset();

		expMemModuleId = m->id;
		int i = 0;
		sendOSCEndMessage = 1;
		for (const MemParam& it : map->paramMap) {
			// Skip what the library can't map safely: more slots than MAX_CHANNELS (L2), and parameters
			// this module doesn't have (L3, e.g. after a plugin update removed some)
			if (i >= MAX_CHANNELS) break;
			if (it.paramId < 0 || it.paramId >= (int)m->params.size()) continue;
			learnParam(i, m->id, it.paramId);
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

			// If this parameter is mapped to a MIDI controller, increment the sendOSCEndMessage counter so
			// the process() code can figure out when it has sent all mapped parameters for the module to the E1
		    if (nprns[i].getNprn() >= 0) sendOSCEndMessage++;

			i++;
		}
		for (int i = 0; i < MAX_PAGES; i++) {
			pageLabels[i] = map->pageLabels[i];
		}

		updateMapLen();

	}

	void expMemApplyRackMapping() {

		if (rackMapping.paramMap.empty()) return;

		// Send message to E1 to prep for new rack mappings before new values sent
        int maxNprnId = 0;
        for (const MemParam& it : rackMapping.paramMap) {
        	if (it.nprn > maxNprnId) {
        		maxNprnId = it.nprn;
        	}
        }
		changeOSCModule("RackMapping", "Rack Mapping", 0, 0, maxNprnId, rackMapping.pageLabels);
		clearMaps_WithLock();
		oscOutput.reset();
		expMemModuleId = -1;

		int i = 0;
		sendOSCEndMessage = 1;
		for (const MemParam& it : rackMapping.paramMap) {
			learnParam(i,it.moduleId, it.paramId);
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

			// If this parameter is mapped to a MIDI controller, increment the sendOSCEndMessage counter so
			// the process() code can figure out when it has sent all mapped parameters for the module to the E1
		    if (nprns[i].getNprn() >= 0) sendOSCEndMessage++;

			i++;
		}
		for (int i = 0; i < MAX_PAGES; i++) {
			pageLabels[i] = rackMapping.pageLabels[i];
		}

		updateMapLen();

	}

	void expMemExportPlugin(std::string pluginSlug) {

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

	void exportPluginMidiMap_action(char* path, std::string pluginSlug) {
		// DEBUG("Exporting midimaps for plugin %s to file %s", pluginSlug.c_str(), path);
		library->writeFile(path, pluginSlug, JSON_INDENT(4));
	}

	bool expMemTest(Module* m) {
		if (!m) return false;
		return findModuleInMidiMap(m->model->plugin->slug, m->model->slug);
	}
	bool findModuleInMidiMap(std::string pluginSlug, std::string moduleSlug) {
		return library->find(pluginSlug, moduleSlug) != nullptr;
	}

	/**
	 * Re-writes the internal midiMap into the current mapping library file,
	 * overwriting existing file contents
	 */ 
	void expMemSaveLibrary(bool force = false) {

		if (midiMapLibraryFilename.empty()) {
			return;
		}
		if (!force && !autosaveMappingLibrary) {
			return;
		}
		saveMappingLibraryFile(midiMapLibraryFilename);

	}

	/**
	 * Determines if module is excluded from automapping
	 */
    bool isModuleAutomappable(Module* m) {
		if (!m) return false;
		auto p = std::pair<std::string, std::string>(m->model->plugin->slug, m->model->slug);
		auto it = AUTOMAP_EXCLUDED_MODULES.find(p);
		return (it == AUTOMAP_EXCLUDED_MODULES.end());
	}

	json_t* dataToJson() override {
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

		json_object_set_new(rootJ, "midiResendPeriodically", json_boolean(oscResendPeriodically));
		json_object_set_new(rootJ, "midiIgnoreDevices", json_boolean(oscIgnoreDevices));
		
		// OSC connection
		json_object_set_new(rootJ, "receiving", json_boolean(receiving));
		json_object_set_new(rootJ, "sending", json_boolean(sending));
		json_object_set_new(rootJ, "ip", json_string(ip.c_str()));
		json_object_set_new(rootJ, "txPort", json_string(txPort.c_str()));
		json_object_set_new(rootJ, "rxPort", json_string(rxPort.c_str()));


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
		json_object_set_new(rootJ, "rackMapping", rackMappingJJ);

		// Only persist the location of the module mapping json file in module / preset state
		// Avoids saving (potentially large) full mapping library json in rack autosave patch.json
		json_object_set_new(rootJ, "midiMapLibraryFilename", json_string(midiMapLibraryFilename.c_str()));
		json_object_set_new(rootJ, "autosaveMidiMapLibrary", json_boolean(autosaveMappingLibrary));

		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {		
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
		
		json_t* oscResendPeriodicallyJ = json_object_get(rootJ, "midiResendPeriodically");
		if (oscResendPeriodicallyJ) oscResendPeriodically = json_boolean_value(oscResendPeriodicallyJ);

		if (!oscIgnoreDevices) {
			json_t* oscIgnoreDevicesJ = json_object_get(rootJ, "midiIgnoreDevices");
			if (oscIgnoreDevicesJ)	oscIgnoreDevices = json_boolean_value(oscIgnoreDevicesJ);
			receiving = json_boolean_value(json_object_get(rootJ, "receiving"));
			sending = json_boolean_value(json_object_get(rootJ, "sending"));
			ip = jsonString(json_object_get(rootJ, "ip"), ip);
			txPort = jsonString(json_object_get(rootJ, "txPort"), txPort);
			rxPort = jsonString(json_object_get(rootJ, "rxPort"), rxPort);
			receiverPower();
			senderPower();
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

	/** Loads the mapping library, if dataFromJson() or onReset() asked for it. Called from the widget's step(). */
	void loadLibraryIfNeeded() {
		if (!libraryNeedsLoading) return;
		libraryNeedsLoading = false;
		loadMappingLibrary(midiMapLibraryFilename);
	}

	/**
	 * Loads the mapping library at path. If it can't be read, uses the user's default library, and if there is
	 * none yet, creates it from the factory library. A file that failed to load is never saved over (P3): if the
	 * default library itself can't be read, the factory library is used without a file, so changes aren't saved.
	 */
	void loadMappingLibrary(std::string path) {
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

	/** Uses a new library loaded from the factory library, which ships in the plugin's presets folder. The
	 *  library is empty if that can't be read. */
	bool loadFactoryLibrary() {
		std::string factoryLibraryFilename = asset::plugin(this->model->plugin, system::join("presets", FACTORY_LIBRARY_FILENAME));
		library = std::make_shared<MappingLibrary>();
		if (library->readFile(factoryLibraryFilename)) {
			INFO("Loaded factory library file %s", factoryLibraryFilename.c_str());
			return true;
		}
		WARN("Could not load factory library file %s", factoryLibraryFilename.c_str());
		return false;
	}

	/** Uses the library in filename, shared with other modules that use it (P5). False, and the current library
	 *  kept, if it can't be read. */
	bool readMappingLibraryFile(std::string filename) {
		std::shared_ptr<MappingLibrary> l = MappingLibrary::open(filename);
		if (!l) return false;
		library = l;
		return true;
	}

	/** Saves a copy of the library to a new file and uses that from now on. Modules that share the old file
	 *  keep it. */
	void saveLibraryAs(std::string path) {
		library = std::make_shared<MappingLibrary>(*library);
		MappingLibrary::share(path, library);
		midiMapLibraryFilename = path;
		expMemSaveLibrary(true);
	}

	/** Starts a new, empty library in a new file. */
	void createEmptyLibrary(std::string path) {
		library = std::make_shared<MappingLibrary>();
		MappingLibrary::share(path, library);
		midiMapLibraryFilename = path;
		expMemSaveLibrary(true);
	}

	/** Adds or replaces one library entry from its JSON */
	void midiMapJSONToMidiMap(json_t* midiMapJJ) {
		library->addFromJson(midiMapJJ);
	}

	/**
	 * Co-ordinates saving internal midimap state as a mapping library json file
	 */
	bool saveMappingLibraryFile(std::string filename) {
		return library->writeFile(filename);
	}

	void setProcessDivision(int d) {
		processDivision = d;
		processDivider.setDivision(d);
		processDivider.reset();
	}

	void setMode(MIDIMODE midiMode) {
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

};






}
}