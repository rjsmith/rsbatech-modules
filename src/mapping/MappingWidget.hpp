#pragma once
// The widget both modules share: the slot display, every menu, learn modes, hotkeys and the library commands.
// Each module's widget derives from it and adds its transport's panel controls (stepTransport() for their
// per-frame work). The wording comes from MappingModule::wording().
#include "../plugin.hpp"
#include "MappingModule.hpp"
#include "../components/MenuLabelEx.hpp"
#include "../components/SubMenuSlider.hpp"
#include "../RSBATechModulesWidget.hpp"
#include "../ui/ParamWidgetContextExtender.hpp"
#include "../components.hpp"

namespace RSBATechModules {

struct MappingDisplay;

/** Where a module puts the controls the shared widget adds */
struct MappingLayout {
	int paramPrev;
	int paramNext;
	int paramApply;
	int lightApply;
	math::Vec mapPos;
	math::Vec mapSize;
};

struct MappingWidget : ThemedModuleWidget<MappingModule>, ParamWidgetContextExtender {
	MappingModule* module;
	MappingDisplay* mapWidget;
	MappingLayout layout;

	dsp::SchmittTrigger expMemPrevTrigger;
	dsp::SchmittTrigger expMemNextTrigger;
	dsp::SchmittTrigger expMemParamTrigger;

	enum class LEARN_MODE {
		OFF = 0,
		BIND_CLEAR = 1,
		BIND_KEEP = 2,
		MEM = 3,
		BIND_AUTOMAP = 4
	};

	LEARN_MODE learnMode = LEARN_MODE::OFF;

	MappingWidget(MappingModule* module, const std::string& panelName, const MappingLayout& layout);

	~MappingWidget();

	/** The module's own per-frame work for its panel controls, called from step() with a module */
	virtual void stepTransport() {}

    virtual void onRemove(const RemoveEvent& e) override {
    	// DEBUG("Removing MappingWidget");
    }

	void step() override;

	void expMemPrevModule();

	void expMemNextModule();

	void expMemSelectModule(math::Vec modulePos);

	void expMemScanModules(std::list<Widget*>& modules);

	/**
	 * Sets the current mapping library file and reads a module mapping JSON file into the internal midiMap
	 */
	void expMemSelectLibrary();

	void expMemCreateLibrary();

	void expMemCreateNewEmptyLibrary();

	void loadMidiMapLibrary_dialog();

	void loadMidiMapLibrary_action(std::string filename);

	void loadMidiMapPreset_dialog(bool skipPremappedModules);

	void loadMidiMapPreset_action(std::string filename, bool skipPremappedModules);

	void importFactoryMidiMapPreset_action(bool skipPremappedModules);

	/**
	 * Merge module midiMap entries from the importedPresetJ into the current midiMap of this module.
	 * Entries from the imported presetJ will overwrite matching entries in the existing midiMap.	 * 
	 */
	int mergeMidiMapPreset_convert(json_t* importedPresetJ, bool skipPremappedModules);

	void extendParamWidgetContextMenu(ParamWidget* pw, Menu* menu) override;

	void onDeselect(const event::Deselect& e) override;

	void onHoverKey(const event::HoverKey& e) override;

	void enableLearn(LEARN_MODE mode);

	void disableLearn();

	void appendContextMenu(Menu* menu) override;

	void appendContextMenuMem(Menu* menu);
};

} // namespace RSBATechModules
