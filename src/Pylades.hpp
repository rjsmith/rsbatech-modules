#pragma once
#include "plugin.hpp"
#include "RSBATechModules.hpp"
#include "osc/OscSender.hpp"
#include "osc/OscReceiver.hpp"
#include "MapModuleBase.hpp"
#include "mapping/MappingLibrary.hpp"
#include "mapping/ControllerLink.hpp"
#include "mapping/MappingModule.hpp"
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

static const std::string RXPORT_DEFAULT = "8881";
static const std::string TXPORT_DEFAULT = "8880";
static const std::string OSCMSG_FADER = "/fader";
static const std::string OSCMSG_PREV_MODULE = "/pylades/prev";
static const std::string OSCMSG_NEXT_MODULE = "/pylades/next";
static const std::string OSCMSG_SELECT_MODULE = "/pylades/select";
static const std::string OSCMSG_LIST_MODULES = "/pylades/listmodules";
static const std::string OSCMSG_RESET_PARAM = "/pylades/resetparam";
static const std::string OSCMSG_RESEND = "/pylades/resend";
static const std::string OSCMSG_APPLY_MODULE = "/pylades/apply/modulemapping";
static const std::string OSCMSG_APPLY_RACK_MAPPING = "/pylades/apply/rackmapping";
static const std::string OSCMSG_VERSION_POLL = "/pylades/version";


struct PyladesModule : MappingModule {

/**
 * The link to TouchOSC. Builds each OSC packet in the calling thread's own buffer, without allocating,
 * and queues it for oscSender's thread to send.
 */
struct OscLink : ControllerLink {
	public:

    OscLink(PyladesModule& module): moduleRef(module) {
		forgetSentValues();
	}

	void forgetSentValues() override {
		std::fill_n(lastNPRNValuesSent.begin(), MAX_CHANNELS, -1);
	}

	/**
	 * Send fader value, and optionally rich display value and name
	 */
    void sendControlUpdate(int id, const std::string& name, const std::string& displayValue) override {
        if (!moduleRef.sending) return;
        queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/fader/info")
			  << (osc::int32) id // controller id
			  << displayValue.c_str() // displayValue
			  << name.c_str() // parameter display name
			  << osc::EndMessage;
		});
   }

   /**
    * Inform TouchOSC that a change module action is starting
    */
   void beginModuleChange(const std::string& moduleName, const std::string& moduleDisplayName, math::Vec pos, int maxNprnId, const std::array<std::string, MAX_PAGES>& pageLabels) override {
		if (!moduleRef.sending) return;
		queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/module/changing")
			  << moduleName.c_str()
			  << moduleDisplayName.c_str()
			  << pos.y
			  << pos.x
			  << (osc::int32) maxNprnId;
		    for (const std::string& it : pageLabels) {
		    	p << it.c_str();
		    }
			p << osc::EndMessage;
		});
   }

 	/**
 	 * Inform TouchOSC that a change module sequence has completed
 	 */
   void endModuleChange() override {
   		if (!moduleRef.sending) return;
		queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/module/end") << osc::EndMessage;
		});
   }

   /**
    * Sends a series of messages to TouchOSC to transmit the list of mapped modules in the current Rack patch.
    */
   void sendModuleList(const std::vector<RackMappedModuleListItem>& modules) override {

		if (moduleRef.sending) {
			
	        // 1. Send a startmml message
			queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
				p << osc::BeginMessage("/module/startmml") << osc::EndMessage;
			});

	        // 2. Send a OscMessage for each mapped module, 10 to a bundle
	        for (size_t first = 0; first < modules.size(); first += 10) {
				queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
					for (size_t i = first; i < modules.size() && i < first + 10; i++) {
						const RackMappedModuleListItem& m = modules[i];
						p << osc::BeginMessage("/module/mappedmodule")
						  << m.getModuleKey().c_str()
						  << m.getModuleDisplayName().c_str()
						  << m.getY()
						  << m.getX()
						  << osc::EndMessage;
					}
				});
	        }

	        // 3. Finish with a endMappedModuleList OscMessage
			queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
				p << osc::BeginMessage("/module/endmml") << osc::EndMessage;
			});

	    } else {
	    	WARN("Cannot send module list whilst not connected");
	    }
   }

    void sendVersion(const std::string& o1Version) override {
    	if (!moduleRef.sending) return;
		queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/pylades/version") << o1Version.c_str() << osc::EndMessage;
		});
    } 

    bool sendValue(int nprn, int value, int valueNprnIn, bool force) override {

		if (!moduleRef.sending || ((value == lastNPRNValuesSent[nprn] || value == valueNprnIn) && !force)) {
			return false;
		}
    	// DEBUG("Sending value %d nprn %d valueNprnIn %d lastNPRNValuesSent %d force %d", value, nprn, valueNprnIn, lastNPRNValuesSent[nprn], force);

		lastNPRNValuesSent[nprn] = value;

		queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/fader") << (osc::int32) nprn << (osc::int32) value << osc::EndMessage;
		});
		return true;

    }

private:
	std::array<int, MAX_CHANNELS> lastNPRNValuesSent{};
	/** One packet buffer per thread that sends */
	char packetBuffers[TheModularMind::OscSender::NUM_PRODUCERS][TheModularMind::OscSender::MAX_PACKET_SIZE];
	PyladesModule& moduleRef;

	/** Builds one bundle, as TouchOSC has always received them, and queues it */
	template <class F>
	void queueBundle(TheModularMind::OscSender::Producer producer, F addMessages) {
		try {
			osc::OutboundPacketStream p(packetBuffers[producer], TheModularMind::OscSender::MAX_PACKET_SIZE);
			p << osc::BeginBundleImmediate;
			addMessages(p);
			p << osc::EndBundle;
			moduleRef.oscSender.send(producer, p);
		} catch (osc::Exception& e) {
			WARN("OSC message not sent: %s", e.what());
		}
	}

};

	TheModularMind::OscReceiver oscReceiver;
	TheModularMind::OscSender oscSender;
	std::string ip = "localhost";
	std::string rxPort = RXPORT_DEFAULT;
	std::string txPort = TXPORT_DEFAULT;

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

    OscLink oscLink = OscLink(*this);

	/** [Stored to JSON] */
	bool receiving = false;
	/** [Stored to JSON] */
	bool sending = false;
	bool oscReceived = false;
    /** NPRN Parsing */
    bool isPendingNPRN = true; // TRUE if processing a NPRN sequence, start CC 99, end CC 100
    int lastNPRNcc; // Tracks last received NPRN message
    std::array<uint8_t, 4> nprnMsg{}; // Stores raw received nprn CC values (ignoring the NULL CC commands)
	dsp::ClockDivider lightDivider;

	PyladesModule() : MappingModule(oscLink) {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configParam(PARAM_RECV, 0.0f, 1.0f, 0.0f, "Enable Receiver");
		configParam(PARAM_SEND, 0.0f, 1.0f, 0.0f, "Enable Sender");
		configParam<BufferedTriggerParamQuantity>(PARAM_PREV, 0.f, 1.f, 0.f, "Scan for previous module mapping");
		configParam<BufferedTriggerParamQuantity>(PARAM_NEXT, 0.f, 1.f, 0.f, "Scan for next module mapping");
		configParam<BufferedTriggerParamQuantity>(PARAM_APPLY, 0.f, 1.f, 0.f, "Apply mapping");
		lightDivider.setDivision(2048);
		onReset();
	}

	bool receiveMessages(const ProcessArgs& args) override {
		// Aquire new OSC message from the Receiver
		TheModularMind::OscMessage rxMessage;
		oscReceived = false;
		while(oscReceiver.shift(&rxMessage)) {
			bool r = processOscMessage(rxMessage);
			oscReceived = oscReceived || r;
		}
		return oscReceived;
	}

	void processLights(bool received) override {
		// This block from Oscelot https://github.com/The-Modular-Mind/oscelot
		// Process lights
		if (lightDivider.process() || received) {
			if (receiving) {
				if (received) {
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

			if (sending && oscSender.isOpen()) {
				if (feedbackSent) {
					// Blue
					lights[LIGHT_SEND].setBrightness(0.0f);
					lights[LIGHT_SEND + 1].setBrightness(0.0f);
					lights[LIGHT_SEND + 2].setBrightness(1.0f);
					feedbackSent = false;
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

	}

	/** Initialize turns receiving and sending off and keeps the IP address and ports (decision Q5) */
	void transportReset() override {
		receiving = false;
		sending = false;
		receiverPower();
		senderPower();
	}

	void transportToJson(json_t* rootJ) override {
		json_object_set_new(rootJ, "receiving", json_boolean(receiving));
		json_object_set_new(rootJ, "sending", json_boolean(sending));
		json_object_set_new(rootJ, "ip", json_string(ip.c_str()));
		json_object_set_new(rootJ, "txPort", json_string(txPort.c_str()));
		json_object_set_new(rootJ, "rxPort", json_string(rxPort.c_str()));
	}

	void transportFromJson(json_t* rootJ) override {
		receiving = json_boolean_value(json_object_get(rootJ, "receiving"));
		sending = json_boolean_value(json_object_get(rootJ, "sending"));
		ip = jsonString(json_object_get(rootJ, "ip"), ip);
		txPort = jsonString(json_object_get(rootJ, "txPort"), txPort);
		rxPort = jsonString(json_object_get(rootJ, "rxPort"), rxPort);
		receiverPower();
		senderPower();
	}

	std::string handleTitle() override {
		return "PYLADES";
	}

	std::string controlName(int nprn) override {
		return string::f("FDR%03d", nprn);
	}

	const Wording& wording() override {
		static const Wording w = {"OSC", "OSC", "Value", "OSC", "OSC %03d"};
		return w;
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
			oscSender.start(ip, port);
			requestCommand(CMD_RESEND_FEEDBACK);
		} else {
			oscSender.stop();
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
			return onControllerValue(nprn, value);
		} else if (address == OSCMSG_NEXT_MODULE) {
			// DEBUG("Received an OSC Next Command");
            requestCommand(CMD_NEXT);
            return true;
		} else if (address == OSCMSG_PREV_MODULE) {
            // DEBUG("Received an OSC Prev Command");
            cancelCommand(CMD_NEXT);
            requestCommand(CMD_PREV);
            return true;
		} else if (address == OSCMSG_SELECT_MODULE) {
            // DEBUG ("Received an OSC Module Select Command");
            if (msg.getArgType(0) != osc::FLOAT_TYPE_TAG || msg.getArgType(1) != osc::FLOAT_TYPE_TAG)
                return false;
            float moduleY = msg.getArgAsFloat(0);
            float moduleX = msg.getArgAsFloat(1);
            requestSelect(Vec(moduleX, moduleY));
            return true;
		} else if (address == OSCMSG_LIST_MODULES) {
            // DEBUG("Received an OSC List Mapped Modules Command");
            requestCommand(CMD_LIST_MODULES);
            return true;
        } else if (address == OSCMSG_RESET_PARAM) {
        	// DEBUG("Received an OSC Reset Parameter Command for id %d", cmdResetParameterNPRN);
 			if (msg.getArgType(0) != osc::INT32_TYPE_TAG)
 				return false;
 			cmdResetParameter = true;
            cmdResetParameterNPRN = msg.getArgAsInt(0);            
            return true;
        } else if (address == OSCMSG_RESEND) {
        	// DEBUG("Received an OSC Re-send OSC Feedback Command");
            requestCommand(CMD_RESEND_FEEDBACK);
            return true;
        } else if (address == OSCMSG_APPLY_MODULE) {
        	// Remotely switch on the "apply" mode, so next mouse click will apply mapped settings for selected module
        	// DEBUG("Received an OSC Apply Module Command");
	        requestCommand(CMD_APPLY);
	        return true;	
        } else if (address == OSCMSG_APPLY_RACK_MAPPING) {
        	// DEBUG("Received an OSC Apply Rack Mapping Command");
	        requestCommand(CMD_APPLY_RACK_MAPPING);
	        return true;
        } else if (address == OSCMSG_VERSION_POLL) {
        	// DEBUG("Received an OSC Version Poll Command");
	        requestCommand(CMD_VERSION_POLL);
	        return true;
		} else {
			WARN("Discarding unknown OSC message. OSC message had address: %s and %i args", msg.getAddress().c_str(), (int)msg.getNumArgs());
			return false;
		};


	};


	/* Delete all mapped modules belonging to same plugin, add to undo history */


};


}
}