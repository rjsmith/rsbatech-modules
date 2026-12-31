#pragma once
#include "plugin.hpp"
#include "digital/ScaledMapParam.hpp"
#include <array>

namespace RSBATechModules {

static const int MAX_CHANNELS = 300;
static const int MAX_NPRN_ID = 299; // 0 to MAX_NPRN_ID
static const int MAX_PAGES = 6;
/** Full scale of a 14-bit controller value (0 to CONTROLLER_VALUE_MAX), in both modules. */
static const int CONTROLLER_VALUE_MAX = 16383;
/** Most parameters whose value and display text are sent to the controller in one mapping step. A resend of
 *  every mapping (up to 300) is spread over several steps, so it doesn't overrun one audio block. */
static const int MAX_FEEDBACK_PER_STEP = 32;
/** Automap gives parameter i the i-th NRPN that both controller layouts (Electra One and TouchOSC) show: they have
 *  36 controls a page on 6 pages, and NRPNs 36, 73, 110, 147 and 184 are the pages' label groups. So parameter i
 *  gets NRPN i + i / 36, and parameters from 216 on get none (decision E1). */
static const int AUTOMAP_PAGE_CONTROLS = 36;
static const int AUTOMAP_MAX_PARAMS = 6 * AUTOMAP_PAGE_CONTROLS;
/** Page labels are cut to this many characters */
static const size_t MAX_PAGE_LABEL_CHARS = 20;

/** The first maxChars characters of a UTF-8 string, never splitting a character (U4) */
inline std::string utf8Prefix(const std::string& s, size_t maxChars) {
	size_t chars = 0;
	for (size_t i = 0; i < s.size(); i++) {
		if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
			if (chars == maxChars) return s.substr(0, i);
			chars++;
		}
	}
	return s;
}

static const char LOAD_MIDIMAP_FILTERS[] = "VCV Rack module preset (.vcvm):vcvm, JSON (.json):json";
static const char SAVE_JSON_FILTERS[] = "JSON (.json):json";

#define MIDIOPTION_VELZERO_BIT 0

enum class NPRNMODE {
	DIRECT = 0,
	PICKUP1 = 1,
	PICKUP2 = 2,
	TOGGLE = 3,
	TOGGLE_VALUE = 4
};

static const std::set<std::pair<std::string, std::string>> AUTOMAP_EXCLUDED_MODULES {
	std::pair<std::string, std::string>("RSBATechModules", "OrestesOne"),
	std::pair<std::string, std::string>("MindMeldModular", "PatchMaster")
};

static const std::string DEFAULT_LIBRARY_FILENAME = "midimap-library.json";
static const std::string FACTORY_LIBRARY_FILENAME = "factory-midimap-library.json";

/** A JSON string's value, or `fallback` when the value is missing or is not a string. */
inline std::string jsonString(json_t* j, const std::string& fallback = "") {
	const char* s = json_string_value(j);
	return s ? s : fallback;
}

/** The NRPN if it is in 0..MAX_NPRN_ID, otherwise -1 (unmapped). */
inline int validNprn(json_int_t nprn) {
	return (nprn >= 0 && nprn <= MAX_NPRN_ID) ? (int)nprn : -1;
}

struct MemParam {
	int paramId = -1;
    int nprn = -1;
    NPRNMODE nprnMode;
	std::string label = "";
	int midiOptions = 0;
	float slew = 0.f;
	float min = 0.f;
	float max = 1.f;
	int64_t moduleId = -1; // Only used for storing rack mapping parameters

	bool operator==(const MemParam& o) const {
		return paramId == o.paramId && nprn == o.nprn && nprnMode == o.nprnMode && label == o.label
			&& midiOptions == o.midiOptions && slew == o.slew && min == o.min && max == o.max && moduleId == o.moduleId;
	}
};

/** One module's mapping. Holds its parameters by value, so copies are safe (M4). */
struct MemModule {
	std::string pluginName;
	std::string moduleName;
	bool autoMapped = false;
	std::list<MemParam> paramMap;
	std::array<std::string, MAX_PAGES> pageLabels = {"", "", "", "", "", ""};
	void reset() {
		paramMap.clear();
		for (auto& it : pageLabels) it.clear();
	}
	bool operator==(const MemModule& o) const {
		return pluginName == o.pluginName && moduleName == o.moduleName && autoMapped == o.autoMapped
			&& paramMap == o.paramMap && pageLabels == o.pageLabels;
	}

};

struct RackMappedModuleListItem {
    public:
        RackMappedModuleListItem(
            const std::string &moduleKey,
            const std::string &moduleDisplayName,
            const float moduleY,
            const float moduleX) : m_moduleKey(moduleKey), m_moduleDisplayName(moduleDisplayName), m_y(moduleY), m_x(moduleX) {}
        const std::string &getModuleKey() const { return m_moduleKey; }
        const std::string &getModuleDisplayName() const { return m_moduleDisplayName; }
        float getY() const { return m_y; }
        float getX() const { return m_x; }
    private:
        std::string m_moduleKey; // Uniquely identifies the module type (plugin + model)
        std::string m_moduleDisplayName; // Module display name
        float m_y; // Module instance rack y position
        float m_x; // Module instance rack x position
};

enum MIDIMODE {
	MIDIMODE_DEFAULT = 0,
	MIDIMODE_LOCATE = 1
};

struct RackParam : ScaledMapParam<int> {
	enum class CLOCKMODE {
		OFF = 0,
		ARM = 1,
		ARM_DEFERRED_FEEDBACK = 2
	};

	CLOCKMODE clockMode = CLOCKMODE::OFF;
	int clockSource = 0;

	int setValueDeffered = 0;
	int getValueLast = 0;
	bool resetToDefault = false;

	void reset(bool resetSettings = true) override {
		if (resetSettings) {
			clockMode = CLOCKMODE::OFF;
			clockSource = 0;
		}
		resetToDefault = false;
		ScaledMapParam<int>::reset(resetSettings);
	}

	void setValue(int i) override {
		switch (clockMode) {
			case CLOCKMODE::OFF:
				ScaledMapParam<int>::setValue(i);
				break;
			case CLOCKMODE::ARM:
			case CLOCKMODE::ARM_DEFERRED_FEEDBACK:
				setValueDeffered = i;
				break;
		}
	}

	int getValue() override {
		switch (clockMode) {
			case CLOCKMODE::OFF:
				return ScaledMapParam<int>::getValue();
			case CLOCKMODE::ARM:
				return setValueDeffered;
			case CLOCKMODE::ARM_DEFERRED_FEEDBACK:
				return getValueLast;
		}
		return 0;
	}

	void tick(int clock) {
		if (clockMode != CLOCKMODE::OFF && clockSource == clock) {
			ScaledMapParam<int>::setValue(setValueDeffered);
		}
		if (clockMode == CLOCKMODE::ARM_DEFERRED_FEEDBACK) {
			getValueLast = ScaledMapParam<int>::getValue();
		}
	}

	bool isNear(int value, int jump = -1) {
		if (value == -1) return false;
		int p = getValue();
		int delta3p = (limitMaxT - limitMinT + 1) * 3 / 100;
		bool r = p - delta3p <= value && value <= p + delta3p;

		if (jump >= 0) {
			int delta7p = (limitMaxT - limitMinT + 1) * 7 / 100;
			r = r && p - delta7p <= jump && jump <= p + delta7p;
		}

		return r;
	}

    void setValueToDefault() {
	    Param* param = paramQuantity->getParam();
        if (param) {
            resetToDefault = true;
        }
	}

	void process(float sampleTime = -1.f, bool force = false) override {
        if (resetToDefault) {
            paramQuantity->reset();
            resetToDefault = false;
            return;
        }
        ScaledMapParam<int>::process(sampleTime, force);
    }
};

}