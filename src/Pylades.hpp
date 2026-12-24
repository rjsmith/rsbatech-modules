#pragma once
#include "plugin.hpp"
#include "RSBATechModules.hpp"
#include "osc/OscSender.hpp"
#include "osc/OscReceiver.hpp"
#include "MapModuleBase.hpp"
#include "mapping/MappingLibrary.hpp"
#include "mapping/ControllerLink.hpp"
#include "mapping/MappingModule.hpp"
#include "pylades/OscLink.hpp"
#include "pylades/OscDecoder.hpp"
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

struct PyladesModule : MappingModule {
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

    OscLink oscLink{oscSender, sending};
    OscDecoder decoder{*this};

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
			bool r = decoder.process(rxMessage);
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




	/* Delete all mapped modules belonging to same plugin, add to undo history */


};


}
}