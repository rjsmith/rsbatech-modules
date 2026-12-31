#include "OrestesOneWidget.hpp"
#include "mapping/MappingWidget.hpp"
#include "plugin.hpp"

namespace RSBATechModules {
namespace OrestesOne {

struct OrestesOneWidget : MappingWidget {
	OrestesOneWidget(OrestesOneModule* module)
		: MappingWidget(module, "OrestesOne", MappingLayout{OrestesOneModule::PARAM_PREV, OrestesOneModule::PARAM_NEXT,
		  OrestesOneModule::PARAM_APPLY, OrestesOneModule::LIGHT_APPLY, Vec(10.0f, 178.5f), Vec(280.0f, 164.7f)}) {
		MidiWidget<>* midiInputWidget = createWidget<MidiWidget<>>(Vec(10.0f, 36.4f));
		midiInputWidget->box.size = Vec(130.0f, 67.0f);
		midiInputWidget->setMidiPort(module ? &module->midiInput : NULL, "In");
		addChild(midiInputWidget);

		MidiWidget<>* midiOutputWidget = createWidget<MidiWidget<>>(Vec(10.0f, 107.4f));
		midiOutputWidget->box.size = Vec(130.0f, 67.0f);
		midiOutputWidget->setMidiPort(module ? &module->midiOutput : NULL, "Out");
		addChild(midiOutputWidget);

		MidiWidget<>* midiCtrlOutputWidget = createWidget<MidiWidget<>>(Vec(160.0f, 107.4f));
		midiCtrlOutputWidget->box.size = Vec(130.0f, 67.0f);
		midiCtrlOutputWidget->setMidiPort(module ? &module->midiCtrlOutput : NULL, "Out");
		addChild(midiCtrlOutputWidget);
	}
};

}  // namespace OrestesOne
}  // namespace RSBATechModules

Model* modelOrestesOne = createModel<RSBATechModules::OrestesOne::OrestesOneModule, RSBATechModules::OrestesOne::OrestesOneWidget>("OrestesOne");
