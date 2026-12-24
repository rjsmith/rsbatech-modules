#include "plugin.hpp"
#include "OrestesOne.hpp"
#include "MapModuleBase.hpp"
#include "mapping/MappingLibrary.hpp"
#include "mapping/ControllerLink.hpp"
#include "mapping/MappingModule.hpp"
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

/**
 * The link to the Electra One: packed NRPN values on one MIDI output, control updates and Lua commands on the other.
 */
struct E1Link : ControllerLink {
	midi::Output& valueOutput;
	midi::Output& ctrlOutput;
	std::array<int, MAX_CHANNELS> lastNPRNValues{};
	/** Message buffer for sends from the engine thread */
	midi::Message m;
	/** Message buffer for beginModuleChange() and sendModuleList(), which are called from the UI thread */
	midi::Message uiMessage;

	E1Link(midi::Output& valueOutput, midi::Output& ctrlOutput) : valueOutput(valueOutput), ctrlOutput(ctrlOutput) {
		forgetSentValues();
		m.bytes.reserve(512);
		uiMessage.bytes.reserve(512);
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
            std::string pageLabel = pageLabels[i];
            if (!pageLabel.empty()) {
                auto raw = string::f("changePageLabel(%s, %d)", luaString(pageLabel, 100).c_str(), i + 1);
                sendE1ExecuteLua(uiMessage, raw.c_str());
            } 
        }   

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
    bool sendValue(int nprn, int value, int valueNprnIn, bool force) override {
		if ((value == lastNPRNValues[nprn] || value == valueNprnIn) && !force)
			return false;
		lastNPRNValues[nprn] = value;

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
        return true;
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


struct OrestesOneModule : MappingModule {
	/** [Stored to Json] */
	midi::InputQueue midiInput;
	/** [Stored to Json] */
	midi::Output midiOutput;

	/** [Stored to Json] */
	midi::Output midiCtrlOutput;

	E1Link e1Link{midiOutput, midiCtrlOutput};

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


    /** NPRN Parsing */
    bool isPendingNPRN = true; // TRUE if processing a NPRN sequence, start CC 99, end CC 100
    int lastNPRNcc; // Tracks last received NPRN message
    std::array<uint8_t, 4> nprnMsg{}; // Stores raw received nprn CC values (ignoring the NULL CC commands)
    uint8_t nprnParts = 0; // Which of CC 98, 6 and 38 the pending NPRN sequence has had (bits 0, 1, 2)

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
			bool r = midiProcessMessage(msg);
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

	bool midiProcessMessage(midi::Message msg) {
		switch (msg.getStatus()) {
			// cc
			case 0xb: {
			    if (isPendingNPRN) {
			        return midiNPRN(msg);
			    } else {
				    return midiCc(msg);
				}
			}
			// sysex (status 0xF0 only, not the other system messages)
			case 0xf: {
			  if (msg.bytes[0] != 0xF0) return false;
			  return parseE1SysEx(msg);
			}
			default: {
				return false;
			}
		}
	}


    /**
     * Parses VCVRack E1 Sysex sent from the Electra One
     * Message Format:
     *
     * Byte(s)
     * =======
     * [0 ]       	 0xF0 SysEx header byte
     * [1-3]       	0x00 0x7F 0x7F Placeholder MIDI Manufacturer Id
     * 
     * Packed NPRN
     * ===========
     * [4]			0x00 Packed NPRN
     * [5]         	NPRN id MSB (0-127)
     * [6]         	NPRN id LSB (0-127)
     * [7]			value id MSB (0-127)
     * [8]			value id LSB (0-127)
     * [9]       	0xF7 SysEx end byte
     * 
     * Commands
     * ========
     * [4]         	0x01 Command
     * [...]
     * [end]       	0xF7 SysEx end byte
     * ---
     * Command: Next
     * [5]         	0x01 Next mapped module
     *
     * Command: Prev
     * [5]         	0x02 Prev mapped module
     *
     * Command: Select
     * [5]         	0x03 Select mapped module
     * [6-x]      	Module rack y position as a length byte + ascii string byte array,
     * [x+1-y]     	Module rack x position as a length byte + ascii string byte array
     *
     * Command: List mapped modules
     * [5]         	0x04 List mapped modules
     *
     * Command: Reset mapped parameter to its default
     * [5]         	0x05 Reset Parameter
     * [6]         	NPRN id MSB (0-127)
     * [7]         	NPRN id LSB (0-127)
     * 
     * Command: Re-send MIDI feedback
     * [5]			0x06 Re-send MIDI
     *
     * Command: Apply module mapping
     * [5]			0x07 Re-send MIDI
     * 
     * Command: Apply rack mapping
     * [5]			0x08 Re-send MIDI
     * 
     * Command: Version Poll
     * [5]			0x09 Version Poll
     * 
     */
    bool parseE1SysEx(midi::Message msg) {
        if (msg.getSize() < 7)
            return false;
        // Check this is one of our SysEx messages from our E1 preset
        if (msg.bytes.at(1) != 0x00 || msg.bytes.at(2) != 0x7f || msg.bytes.at(3) != 0x7f)
            return false;

        switch(msg.bytes.at(4)) {
        	// Packed NPRN
        	case 0x00: {
				if (msg.getSize() < 9)
					return false;
				int nprn = (msg.bytes.at(5) << 7) + msg.bytes.at(6);
                int value = (msg.bytes.at(7) << 7) + msg.bytes.at(8);
                isPendingNPRN = false;

                return onControllerValue(nprn, value);
        	}
            // Command
            case 0x01: {
                switch(msg.bytes.at(5)) {
                    // Next
                    case 0x01: {
                        // DEBUG("Received an E1 Next Command");
                        requestCommand(CMD_NEXT);
                        return true;
                    }
                    // Prev
                    case 0x02: {
                        // DEBUG("Received an E1 Prev Command");
                        cancelCommand(CMD_NEXT);
                        requestCommand(CMD_PREV);
                        return true;
                    }
                    // Module Select
                    case 0x03: {
                        // DEBUG ("Received an E1 Module Select Command");
                        // Two length-prefixed number strings from byte 6: y, then x
                        size_t pos = 6;
                        float moduleY, moduleX;
                        if (!floatFromSysEx(msg.bytes, pos, moduleY) || !floatFromSysEx(msg.bytes, pos, moduleX))
                            return false;
                        requestSelect(Vec(moduleX, moduleY));
                        return true;
                    }
                    // List Mapped Modules
                    case 0x04: {
                        // DEBUG("Received an E1 List Mapped Modules Command");
                        requestCommand(CMD_LIST_MODULES);
                        return true;
                    }
                    // Reset parameter to its default
                    case 0x05: {
                        if (msg.getSize() < 8)
                            return false;
                        cmdResetParameter = true;
                        cmdResetParameterNPRN = ((int) msg.bytes.at(6) << 7) + ((int) msg.bytes.at(7));

                        // DEBUG("Received an E1 Reset Parameter Command for NPRN %d", cmdResetParameterNPRN);
                        return true;
                    }
                    // Re-send MIDI feedback
                    case 0x06: {
                        // DEBUG("Received an E1 Re-send MIDI Feedback Command");
                        requestCommand(CMD_RESEND_FEEDBACK);
                        return true;
                    }
                    // Apply Module
	                case 0x07: {
	                	// DEBUG("Received an E1 Apply Module Command");
	                	requestCommand(CMD_APPLY);
	                	return true;	
	                }
	                // Apply Rack Mapping
	            	case 0x08: {
	            		// DEBUG("Received an E1 Apply Rack Mapping Command");
	            		requestCommand(CMD_APPLY_RACK_MAPPING);
	            		return true;
	            	}
	            	// Version Poll
	            	case 0x09: {
	            		// DEBUG("Received an E1 Version Poll Command");
	            		requestCommand(CMD_VERSION_POLL);
                        return true;
	            	}
                    default: {
                        return false;
                    }
                }
            }
            default: {
                return false;
            }
        }

    }

    /** Reads the length-prefixed number string at bytes[pos] into `out` and moves pos past it. False if the
     *  message is too short or the string is not a number. */
    bool floatFromSysEx(const std::vector<uint8_t>& bytes, size_t& pos, float& out) {
        if (pos >= bytes.size())
            return false;
        size_t strLen = bytes[pos];
        if (pos + 1 + strLen > bytes.size())
            return false;
        std::string s(bytes.begin() + pos + 1, bytes.begin() + pos + 1 + strLen);
        pos += 1 + strLen;
        char* end = nullptr;
        out = std::strtof(s.c_str(), &end);
        return !s.empty() && *end == '\0';
    }

    /**
     * Builds a 14 bit controllerId and 14Bit Value from a series of received CC messages following the NPRN standard
     *
     * See http://www.philrees.co.uk/nrpnq.htm
     * [1]. CC 99 NPRN Parameter Order high order 7 bits (MSB)
     * [2]. CC 98 NPRN Parameter Order low order 7 bitss (LSB)
     * [3]. CC 6 Parameter Value high order 7 bits (MSB)
     * [4]. CC 38 Parameter Value low order 7 bits (LSB)
     * [5]. CC 101 Null (127)
     * [6]. CC 100 Null (127)
     */
    bool midiNPRN(midi::Message msg) {
        uint8_t cc = msg.getNote();
        uint8_t value = msg.getValue();
        switch (cc) {
            case 99:
                // Start of a NPRN sequence: forget any earlier one, finished or not
                std::fill_n(nprnMsg.begin(), 4, 0);
                nprnParts = 0;
                nprnMsg[0] = value;
                isPendingNPRN = true;
                break;
            case 98:
                if (isPendingNPRN) { nprnMsg[1] = value; nprnParts |= 1; }
                break;
            case 6:
                if (isPendingNPRN) { nprnMsg[2] = value; nprnParts |= 2; }
                break;
            case 38:
                if (isPendingNPRN) { nprnMsg[3] = value; nprnParts |= 4; }
                break;
            case 101:
                // Ignore
                break;
            case 100:
                if (isPendingNPRN) {
                    int nprn = (nprnMsg[0] << 7) + nprnMsg[1];
                    int value = (nprnMsg[2] << 7) + nprnMsg[3];
                    isPendingNPRN = false;

                    // A sequence without CC 98, 6 or 38 is incomplete: drop it
                    if (nprnParts != 7) {
                    	return false;
                    }

                    return onControllerValue(nprn, value);
                }

        }
        return false;
    }

	bool midiCc(midi::Message msg) {
		uint8_t cc = msg.getNote();
		if (cc == 99 && !isPendingNPRN) {
		    // Start of a new NPRN message sequence
		    return midiNPRN(msg);
		}
		return false;
	}


	/* Delete all mapped modules belonging to same plugin, add to undo history */


};


} // namespace OrestesOne
} // namespace Orestes
