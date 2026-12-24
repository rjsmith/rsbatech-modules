#pragma once
#include "plugin.hpp"
#include "MapModuleBase.hpp"
#include "mapping/MappingLibrary.hpp"
#include "mapping/ControllerLink.hpp"
#include "mapping/MappingModule.hpp"
#include "orestes/E1Link.hpp"
#include "orestes/E1Decoder.hpp"
#include "components/MenuLabelEx.hpp"
#include "components/SubMenuSlider.hpp"
#include "components/MidiWidget.hpp"
#include "ui/ParamWidgetContextExtender.hpp"
#include "ui/OverlayMessageWidget.hpp"

#include <osdialog.h>
#include <vector>
#include <iomanip>
#include <sstream>
#include <string>
#include <array>

namespace RSBATechModules {
namespace OrestesOne {

struct OrestesOneModule : MappingModule {
	/** [Stored to Json] */
	midi::InputQueue midiInput;
	/** [Stored to Json] */
	midi::Output midiOutput;

	/** [Stored to Json] */
	midi::Output midiCtrlOutput;

	E1Link e1Link{midiOutput, midiCtrlOutput};
	E1Decoder decoder{*this};

	enum ParamIds {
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
		LIGHT_APPLY,
		NUM_LIGHTS
	};



	OrestesOneModule() : MappingModule(e1Link) {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configParam<BufferedTriggerParamQuantity>(PARAM_PREV, 0.f, 1.f, 0.f, "Scan for previous module mapping");
		configParam<BufferedTriggerParamQuantity>(PARAM_NEXT, 0.f, 1.f, 0.f, "Scan for next module mapping");
		configParam<BufferedTriggerParamQuantity>(PARAM_APPLY, 0.f, 1.f, 0.f, "Apply mapping");
		onReset();
	}

	bool receiveMessages(const ProcessArgs& args) override {
		// Aquire new MIDI messages from the queue
		midi::Message msg;
		bool midiReceived = false;
		while (midiInput.tryPop(&msg, args.frame)) {
			bool r = decoder.process(msg);
			midiReceived = midiReceived || r;
		}
		return midiReceived;
	}

	void transportReset() override {
		midiInput.reset();
		midiOutput.reset();
		midiCtrlOutput.reset();
	}

	void transportToJson(json_t* rootJ) override {
		json_object_set_new(rootJ, "midiInput", midiInput.toJson());
		json_object_set_new(rootJ, "midiOutput", midiOutput.toJson());
		json_object_set_new(rootJ, "midiCtrlOutput", midiCtrlOutput.toJson());
	}

	void transportFromJson(json_t* rootJ) override {
		json_t* midiInputJ = json_object_get(rootJ, "midiInput");
		if (midiInputJ) midiInput.fromJson(midiInputJ);
		json_t* midiOutputJ = json_object_get(rootJ, "midiOutput");
		if (midiOutputJ) midiOutput.fromJson(midiOutputJ);
		json_t* midiCtrlOutputJ = json_object_get(rootJ, "midiCtrlOutput");
		if (midiCtrlOutputJ) midiCtrlOutput.fromJson(midiCtrlOutputJ);
	}

	std::string handleTitle() override {
		return "ORESTES-ONE";
	}

	std::string controlName(int nprn) override {
		return string::f("nprn%03d", nprn);
	}

	const Wording& wording() override {
		static const Wording w = {"MIDI", "NPRN", "MIDI NPRN", "MIDI NPRN", "NPRN %03d"};
		return w;
	}



	/* Delete all mapped modules belonging to same plugin, add to undo history */


};


} // namespace OrestesOne
} // namespace Orestes
