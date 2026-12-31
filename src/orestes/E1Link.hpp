#pragma once
#include "../plugin.hpp"
#include "../RSBATechModules.hpp"
#include "../mapping/ControllerLink.hpp"
#include <array>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace RSBATechModules {
namespace OrestesOne {

/**
 * The link to the Electra One: packed NRPN values on one MIDI output, control updates and Lua commands on the other.
 */
struct E1Link : ControllerLink {
	midi::Output& valueOutput;
	midi::Output& ctrlOutput;
	std::array<int, MAX_CHANNELS> lastNPRNValues{};
	/** The most values sendValue() can take in one step and still have them sent as packed NRPNs. The E1 keeps
	 *  about 15 SysEx messages for the preset's script while it is busy, and drops the rest. */
	static const size_t MAX_PACKED_VALUES = 8;
	/** NRPN and value of each value sendValue() took, for flushValues() to send. Engine thread only. */
	std::vector<std::pair<int, int>> pendingValues;
	/** Message buffer for sends from the engine thread */
	midi::Message m;
	/** Message buffer for beginModuleChange(), sendPageLabel() and sendModuleList(), which are called from the UI thread */
	midi::Message uiMessage;

	E1Link(midi::Output& valueOutput, midi::Output& ctrlOutput) : valueOutput(valueOutput), ctrlOutput(ctrlOutput) {
		forgetSentValues();
		m.bytes.reserve(512);
		uiMessage.bytes.reserve(512);
		pendingValues.reserve(MAX_CHANNELS);
	}

	void forgetSentValues() override {
		std::fill_n(lastNPRNValues.begin(), MAX_CHANNELS, -1);
	}

    void sendControlUpdate(int id, const std::string& name, const std::string& displayValue) override {
        // See https://docs.electra.one/developers/midiimplementation.html#control-update

        // E1 VCVRack preset controls NPRM parameter numbers are offset by 2 from their preset controller Id
        int e1ControllerId = id + 2;

        m.bytes.clear();
        m.bytes.resize(0);
        // SysEx header byte
        m.bytes.push_back(0xF0);
        // SysEx header byte
        // Electra One MIDI manufacturer Id
        m.bytes.push_back(0x00);
        m.bytes.push_back(0x21);
        m.bytes.push_back(0x45);
        // Update runtime command
        m.bytes.push_back(0x14);
        // Control
        m.bytes.push_back(0x07);
        // controlId LSB
        m.bytes.push_back(e1ControllerId & 0x7F);
        // controlId MSB
        m.bytes.push_back(e1ControllerId >> 7);

        // Build control-update-json-data
        // {"name":name,"value":{"id":"value","text":displayValue}}
        json_t* valueJ = json_object();
        json_object_set_new(valueJ, "text", json_string(displayValue.c_str()));
        json_object_set_new(valueJ, "visible", json_boolean(true));
        json_t* rootJ = json_object();
        json_object_set_new(rootJ, "name", json_string(name.c_str()));
        json_object_set_new(rootJ, "value", valueJ);
        // Write the JSON straight into the message, without allocating a string
        size_t start = m.bytes.size();
        size_t jsonSize = json_dumpb(rootJ, NULL, 0, JSON_COMPACT | JSON_ENSURE_ASCII);
        m.bytes.resize(start + jsonSize);
        json_dumpb(rootJ, (char*) m.bytes.data() + start, jsonSize, JSON_COMPACT | JSON_ENSURE_ASCII);
        json_decref(rootJ);

        // SysEx closing byte
        m.bytes.push_back(0xf7);
        // DEBUG("Sending control update e1 ctrl %id, value %s", id, displayValue);
        ctrlOutput.sendMessage(m);

   }

   /**
    * Inform E1 that a change module action is starting
    */
   void beginModuleChange(const std::string& key, const std::string& moduleDisplayName, math::Vec pos, int maxNprnId, const std::array<std::string, MAX_PAGES>& pageLabels) override {
        // Truncate module name to keep string length less than 128 characters
        auto raw = string::f("changeE1Module(%s, %g, %g, %d)", luaString(moduleDisplayName, 50).c_str(), pos.y, pos.x, maxNprnId);
        sendE1ExecuteLua(uiMessage, raw.c_str());

        // Send page labels, if any defined, as separate lua command messages
        for (int i = 0; i < MAX_PAGES; i++) {
            if (!pageLabels[i].empty()) sendPageLabel(i, pageLabels[i]);
        }   

   }

   /**
    * Renames one control page. "Page N" is the preset's own name for a page without a label.
    */
   void sendPageLabel(int page, const std::string& label) override {
        std::string name = label.empty() ? string::f("Page %d", page + 1) : label;
        auto raw = string::f("changePageLabel(%s, %d)", luaString(name, 100).c_str(), page + 1);
        sendE1ExecuteLua(uiMessage, raw.c_str());
   }

 	/**
 	 * Inform E1 that a change module sequence has completed
 	 */
   void endModuleChange() override {
         sendE1ExecuteLua(m, "endChangeE1Module()");
   }

   /**
    * Sends a series of lua commands to E1 to transmit the list of mapped modules in the current Rack patch.
    */
   void sendModuleList(const std::vector<RackMappedModuleListItem>& modules) override {

        // 1. Send a startMappedModuleList lua command
        startMappedModuleList();

        // 2. Send a mappedModuleInfo lua command for each module
        for (const RackMappedModuleListItem& it : modules) {
            mappedModuleInfo(it);
        }

        // 3. Finish with a endMappedModuleList lua command
        endMappedModuleList();
   }

    void startMappedModuleList() {
        sendE1ExecuteLua(uiMessage, "startMML()");
    }

    void mappedModuleInfo(const RackMappedModuleListItem& module) {
        // Truncate module display name to ensure entire string is less than 80 characters
        // to workround an Electra One issue in the beta 3.7 firmware.  This may get fixed, but
        // truncating a module disply name to max 30 characters makes sense as a longer string will not display very well 
        // on the E1 module grid buttons.
        auto raw = string::f("mappedMI(%s, %g, %g)", luaString(module.getModuleDisplayName(), 15).c_str(), module.getY(), module.getX());
        sendE1ExecuteLua(uiMessage, raw.c_str());
    }

    void endMappedModuleList() {
         sendE1ExecuteLua(uiMessage, "endMML()");
    }

    void sendVersion(const std::string& o1Version) override {
        auto raw = string::f("o1Version(%s)", luaString(o1Version).c_str());
        sendE1ExecuteLua(m, raw.c_str());

    } 

    bool sendValue(int nprn, int value, int valueNprnIn, bool force) override {
		if ((value == lastNPRNValues[nprn] || value == valueNprnIn) && !force)
			return false;
		lastNPRNValues[nprn] = value;
		pendingValues.push_back({nprn, value});
		return true;
    }

    /**
     * Sends the values sendValue() took: a few as packed NRPNs, which are quick for the E1. Many at once, or
     * any during a module change, as one Lua command. The E1 runs that after the commands before it, such as
     * changeE1Module(), and doesn't drop it while its script is busy.
     */
    void flushValues(bool moduleChanging) override {
		if (pendingValues.empty()) return;
		if (moduleChanging || pendingValues.size() > MAX_PACKED_VALUES) {
			std::string lua = "for p,v in pairs({";
			for (const std::pair<int, int>& it : pendingValues)
				lua += string::f("[%d]=%d,", it.first, it.second);
			lua += "}) do parameterMap.set(1,PT_VIRTUAL,p,v) end";
			sendE1ExecuteLua(m, lua.c_str());
		}
		else {
			for (const std::pair<int, int>& it : pendingValues)
				sendPackedValue(it.first, it.second);
		}
		pendingValues.clear();
    }

    /**
     * Packs a 14 bit NPRN parameter update to E1 encoded in a single 9-byte output Sysex message
     * 
 	 * Byte(s)
     * =======
     * [0 ]        0xF0 SysEx header byte
     * [1-3]       0x00 0x7F 0x7F Placeholder MIDI Manufacturer Id
     * [4]         0x01 Control update
     * [5]         NPRN id MSB (0-127)
     * [6]         NPRN id LSB (0-127)
     * [7]         Value MSB (0-127)
     * [8]         Value LSB (0-127)
     * [9]       0xF7 SysEx end byte
     */
    void sendPackedValue(int nprn, int value) {
  		m.bytes.clear();
        // SysEx header byte
        m.bytes.push_back(0xF0);
        // SysEx header byte
        // Custom MIDI manufacturer Id
        m.bytes.push_back(0x00);
        m.bytes.push_back(0x7F);
        m.bytes.push_back(0x7F);
        // Packed NPRN
        m.bytes.push_back(0x00);
        // controlId MSB
 		m.bytes.push_back(nprn >> 7);
        // controlId LSB
        m.bytes.push_back(nprn & 0x7F);
      	// value MSB
 		m.bytes.push_back(value >> 7);
        // value LSB
        m.bytes.push_back(value & 0x7F);
        // SysEx closing byte
 		m.bytes.push_back(0xf7);

 		// DEBUG("Sending bytes %s", hexStr(m.bytes.data(), m.getSize()).data());
        valueOutput.sendMessage(m);
    }
    

   /**
    * Execute a Lua command on the Electra One
    * @see https://docs.electra.one/developers/midiimplementation.html#execute-lua-command
    */
   void sendE1ExecuteLua(midi::Message& m, const char* luaCommand) {
        // DEBUG("Execute Lua %s", luaCommand);

        m.bytes.clear();
        // SysEx header byte
        m.bytes.push_back(0xF0);
        // SysEx header byte
        // Electra One MIDI manufacturer Id
        m.bytes.push_back(0x00);
        m.bytes.push_back(0x21);
        m.bytes.push_back(0x45);
        // Execute stringstreamcommand
        m.bytes.push_back(0x8);
        // Lua command
        m.bytes.push_back(0xD);
        for( char* it = (char*)luaCommand; *it; ++it )
                  m.bytes.push_back((uint8_t)*it);
        // SysEx closing byte
        m.bytes.push_back(0xf7);

        // DEBUG("Sending bytes %s", hexStr(m.bytes.data(), m.getSize()).data());
        ctrlOutput.sendMessage(m);


   }

    std::string hexStr(const uint8_t *data, int len)
    {
        std::stringstream ss;
        ss << std::hex;

        for( int i(0) ; i < len; ++i )
             ss << std::setw(2) << std::setfill('0') << (int)data[i];

        return ss.str();
    }

    /**
     * Quotes text as a Lua string literal for an execute Lua command: keeps at most maxLength characters
     * of text, drops non-ASCII bytes, escapes \ and ", and turns control characters into spaces.
     * Truncates before escaping, so an escape is never cut in half.
     */
    static std::string luaString(const std::string& text, size_t maxLength = std::string::npos)
    {
        std::string s = "\"";
        for (unsigned char c : text.substr(0, maxLength)) {
            if (c >= 128) continue;
            if (c == '\\' || c == '"') s += '\\';
            s += (c < 32 || c == 127) ? ' ' : (char) c;
        }
        return s + "\"";
    }

};

} // namespace OrestesOne
} // namespace RSBATechModules
