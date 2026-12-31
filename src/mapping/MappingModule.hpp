#pragma once
#include "../RSBATechModules.hpp"
#include "MappingLibrary.hpp"
#include "ControllerLink.hpp"
#include "../components/ParamHandleIndicator.hpp"
#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace RSBATechModules {

/**
 * What Orestes-One and Pylades share: mapping Rack parameters to controller NRPNs, learning, the mapping
 * library, applying module and rack mappings, page labels, the controller's commands, and saving and
 * loading. A module adds its transport: it decodes what its controller sends and calls
 * onControllerValue(), sets the cmd* flags, and gives a ControllerLink for what is sent back.
 */
struct MappingModule : Module {
	/** What this module sends to its controller. Set by the module's constructor. */
	ControllerLink* link;

	/** [Stored to JSON] */
	int panelTheme = 0;

	/** Set when a value or label has been sent to the controller; a module may show it on a light */
	bool feedbackSent = false;

	/** Number of maps; the UI thread changes it while process() reads it */
	std::atomic<int> mapLen{0};
    NprnAdapter nprns[MAX_CHANNELS];
	/** [Stored to JSON] */
	int midiOptions[MAX_CHANNELS];
	/** [Stored to JSON] */
	bool midiIgnoreDevices;
	/** [Stored to JSON] */
	bool clearMapsOnLoad;

    // Flags to indicate command received from the controller to be processed in widget tick() thread
    /** Commands from the controller. The decoders set them on the engine thread; the widget's step() and
     *  process() take them. One atomic bit set, so a command can't be lost or half-read (T9). */
    enum Command : uint32_t {
        CMD_NEXT = 1 << 0,
        CMD_PREV = 1 << 1,
        CMD_SELECT = 1 << 2,
        CMD_APPLY = 1 << 3,
        CMD_APPLY_RACK_MAPPING = 1 << 4,
        CMD_LIST_MODULES = 1 << 5,
        CMD_RESEND_FEEDBACK = 1 << 6,
        CMD_VERSION_POLL = 1 << 7,
    };
    std::atomic<uint32_t> commands{0};
    /** The rack position CMD_SELECT asks for. Stored before CMD_SELECT is set. */
    std::atomic<float> selectedModuleX{0.f};
    std::atomic<float> selectedModuleY{0.f};

    void requestCommand(uint32_t command) { commands.fetch_or(command); }
    void cancelCommand(uint32_t command) { commands.fetch_and(~command); }
    /** True if the command was requested; it is cleared */
    bool takeCommand(uint32_t command) { return commands.fetch_and(~command) & command; }
    bool hasCommand(uint32_t command) const { return commands & command; }
    void requestSelect(math::Vec pos) {
        selectedModuleX = pos.x;
        selectedModuleY = pos.y;
        requestCommand(CMD_SELECT);
    }
    math::Vec selectedModulePos() const { return math::Vec(selectedModuleX, selectedModuleY); }

    /** A module change in progress. Set on the UI thread; process() sends the values, then the end message */
    enum MODULE_CHANGE { CHANGE_NONE, CHANGE_MAPPING, CHANGE_MAPPED };
    std::atomic<int> moduleChange{CHANGE_NONE};
    /** Set on the UI thread by a module change: process() forgets the values the controller sent for the old mapping */
    std::atomic<bool> forgetReceivedValues{false};
    /** The controller's values are ignored during a module change and for this many seconds after it: a control
     *  moved while the controller resets its controls sends a value that has nothing to do with the new module */
    static constexpr float IGNORE_AFTER_CHANGE = 0.25f;
    float ignoreValuesTime = 0.f;
    /** The NPRNs whose values were ignored: their controls get the parameter's value again */
    std::array<bool, MAX_NPRN_ID + 1> ignoredNprns{};
    // Re-usable list of mapped modules
    std::vector< RackMappedModuleListItem > mappedModuleList;
    size_t INITIAL_MAPPED_MODULE_LIST_SIZE = 100;
    bool cmdResetParameter;
    int cmdResetParameterNPRN;

	/** [Stored to Json] The mapped param handle of each channel */
	ParamHandleIndicator paramHandles[MAX_CHANNELS];


	/** Channel ID of the learning session. Set on the UI thread, read by the engine thread. */
	std::atomic<int> learningId{-1};
	/** An NRPN the controller moved while a slot was learning, for stepUi() to learn (T3); -1 if none */
	std::atomic<int> learnNprnRequest{-1};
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

	/** The value of each NPRN parameter, assuming use range 0 .. MAX_NPRN_ID */
    int valuesNprn[MAX_NPRN_ID+1];
    uint32_t valuesNprnTs[MAX_NPRN_ID+1];
	
	MIDIMODE midiMode = MIDIMODE::MIDIMODE_DEFAULT;

	/** Track last channel values */
	int lastValueIn[MAX_CHANNELS];
	int lastValueInIndicate[MAX_CHANNELS];
	int lastValueOut[MAX_CHANNELS];

	dsp::RingBuffer<int, 8> overlayQueue;
	/** Slots for stepUi() to show in locate mode; pushed by the engine thread */
	dsp::RingBuffer<int, 64> locateQueue;
	/** [Stored to Json] */
	bool overlayEnabled;

	/** [Stored to Json] */
	RackParam rackParam[MAX_CHANNELS];
	/** [Stored to Json] */
	bool midiResendPeriodically;
	dsp::ClockDivider midiResendDivider;

	dsp::ClockDivider processDivider;
	/** [Stored to Json] */
	int processDivision;
	dsp::ClockDivider indicatorDivider;

    /** [Stored to Json] */
    std::array<std::string, MAX_PAGES> pageLabels = {"", "", "", "", "", ""}; // Current mapped module control page labels
    /** The page labels the controller has, for stepUi() to send the ones that change. UI thread only. */
    std::array<std::string, MAX_PAGES> sentPageLabels;
    /** False until the first stepUi(), which takes the labels a patch loaded as sent */
    bool sentPageLabelsValid = false;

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


	/** The module's link must outlive this base, so pass a member of the module */
	explicit MappingModule(ControllerLink& link);
	~MappingModule();

	// --- What a module provides ---

	/** Reads what the controller sent since the last call. True if a value changed. */
	virtual bool receiveMessages(const ProcessArgs& args) = 0;
	/** Called from process() after the messages are read */
	virtual void processLights(bool received) {}
	/** The module's own part of Initialize */
	virtual void transportReset() {}
	/** The module's own patch keys */
	virtual void transportToJson(json_t* rootJ) {}
	virtual void transportFromJson(json_t* rootJ) {}
	/** The text that starts a mapped parameter's handle label, e.g. "ORESTES-ONE" */
	virtual std::string handleTitle() = 0;
	/** The name of an NRPN control in a handle label, e.g. "nprn005" */
	virtual std::string controlName(int nprn) = 0;
	/** The words the shared widget's menus use for this module's transport */
	struct Wording {
		const char* transport;  // "Clear %s assignment", "Learn %s", "Ignore %s devices", ...
		const char* inputMode;  // "Input mode for %s"
		const char* slotInput;  // a slot menu's "Input %s" label
		const char* paramInput; // a parameter menu's "Input %s" label
		const char* control;    // a parameter menu's name for the control, with its NRPN
	};
	virtual const Wording& wording() = 0;

	/** Takes a value the controller sent to an NRPN control, and learns it if a slot is learning.
	 *  False if the value is unchanged or the NRPN is out of range. */
	bool onControllerValue(int nprn, int value);
	/** Learns an NRPN for the learning slot. UI thread. */
	void learnNprn(int nprn);
	/** A slot's parameter, as unmapSlot() found it */
	struct SlotMapping {
		int64_t moduleId;
		int paramId;
	};
	/** Unmaps slot id's parameter under the engine's lock, so process() leaves the slot alone (T8, T11).
	 *  Returns what it was mapped to, for remapSlot(). */
	SlotMapping unmapSlot(int id);
	/** Maps slot id to the parameter unmapSlot() returned, if it was mapped */
	void remapSlot(int id, SlotMapping was);
	/** Sets a slot's label, as one undo step. UI thread. */
	void setSlotLabel(int id, const std::string& label);
	/** Sets a page label, cut to MAX_PAGE_LABEL_CHARS characters, as one undo step. UI thread. */
	void setPageLabel(int page, const std::string& label);

	void onReset() override;

	void resetMap();

	void onSampleRateChange() override;

	void sendFeedback(int id);

	void process(const ProcessArgs &args) override;

	/** Forgets, or stops ignoring, the controller's values around a module change. Engine thread. */
	void processModuleChange(float sampleTime);

	void processMappings(float sampleTime, bool stepParameterChange, bool midiReceived);

    /**
     * Additional process() handlers for commands received from E1
     */
	void processCommands();

    /**
     * Build list of mapped Rack modules and transmit to E1
     */
	/** Builds the list of mapped modules from the rack's widgets and sends it. UI thread only. */
	void sendMappedModulesList();
	/** The work the engine thread asks the UI thread to do: the module list and locate mode (T1, T7).
	 *  Called from the widget's step(). */
	void stepUi();

	void resendFeedback();

	void endChangeE1Module();

	void clearMap(int id, bool midiOnly = false);

	void clearMaps_WithLock();

	void clearMaps_NoLock();

	void updateMapLen();

	void commitLearn();

	int enableLearn(int id, bool learnSingle = false);

	void disableLearn();

	void disableLearn(int id);

	void learnParam(int id, int64_t moduleId, int paramId, bool resetMidiSettings = true);
	/** Maps unmapped slot id, once its settings are written: process() sees only a complete slot (T8, T11) */
	void mapSlot(int id, int64_t moduleId, int paramId);

	void learnParamAutomap(int id, int64_t moduleId, int paramId);

	void moduleBind(Module* m, bool keepCcAndNote, bool autoMap = false);

    /**
     * Creates a new module mapping for every module in the current rack.
     * Optionally skips modules which already have a mapping definition loaded into Orestes-One midiMap
     */
	void autoMapAllModules(bool skipPremappedModules);

	void refreshParamHandleText(int id);

	void expMemSave(std::string pluginSlug, std::string moduleSlug, bool autoMapped);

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

	void expMemDelete(std::string pluginSlug, std::string moduleSlug);

	void expMemPluginDelete(std::string pluginSlug);

	/**
	 * Store current mapping parameters as restorable rack-level mapping
	 */
	void expMemSaveRackMapping();

	void expMemApply(Module* m, math::Vec pos = Vec(0,0));

	void expMemApplyRackMapping();

	void expMemExportPlugin(std::string pluginSlug);

	void exportPluginMidiMap_action(char* path, std::string pluginSlug);

	bool expMemTest(Module* m);

	bool findModuleInMidiMap(std::string pluginSlug, std::string moduleSlug);

	/**
	 * Re-writes the internal midiMap into the current mapping library file,
	 * overwriting existing file contents
	 */ 
	void expMemSaveLibrary(bool force = false);

	/**
	 * Determines if module is excluded from automapping
	 */
	bool isModuleAutomappable(Module* m);

	json_t* dataToJson() override;

	void dataFromJson(json_t* rootJ) override;

	/** Loads the mapping library, if dataFromJson() or onReset() asked for it. Called from the widget's step(). */
	void loadLibraryIfNeeded();

	/**
	 * Loads the mapping library at path. If it can't be read, uses the user's default library, and if there is
	 * none yet, creates it from the factory library. A file that failed to load is never saved over (P3): if the
	 * default library itself can't be read, the factory library is used without a file, so changes aren't saved.
	 */
	void loadMappingLibrary(std::string path);

	/** Uses a new library loaded from the factory library, which ships in the plugin's presets folder. The
	 *  library is empty if that can't be read. */
	bool loadFactoryLibrary();

	/** Uses the library in filename, shared with other modules that use it (P5). False, and the current library
	 *  kept, if it can't be read. */
	bool readMappingLibraryFile(std::string filename);

	/** Saves a copy of the library to a new file and uses that from now on. Modules that share the old file
	 *  keep it. */
	void saveLibraryAs(std::string path);

	/** Starts a new, empty library in a new file. */
	void createEmptyLibrary(std::string path);

	/** Adds or replaces one library entry from its JSON */
	void midiMapJSONToMidiMap(json_t* midiMapJJ);

	/**
	 * Co-ordinates saving internal midimap state as a mapping library json file
	 */
	bool saveMappingLibraryFile(std::string filename);

	void setProcessDivision(int d);

	void setMode(MIDIMODE midiMode);
};

} // namespace RSBATechModules
