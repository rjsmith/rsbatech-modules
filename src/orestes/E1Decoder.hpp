#pragma once
#include "../plugin.hpp"
#include "../RSBATechModules.hpp"
#include "../mapping/MappingModule.hpp"
#include <array>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace RSBATechModules {
namespace OrestesOne {

/**
 * Decodes what the Electra One sends to Orestes-One: values as packed NRPN SysEx or as NRPN CC sequences, and
 * the preset's command SysEx. Gives them to the target module (onControllerValue(), requestCommand() and its
 * other inbound calls). Used on the engine thread.
 */
struct E1Decoder {
	MappingModule& target;

    /** NPRN Parsing */
    bool isPendingNPRN = true; // TRUE if processing a NPRN sequence, start CC 99, end CC 100
    int lastNPRNcc; // Tracks last received NPRN message
    std::array<uint8_t, 4> nprnMsg{}; // Stores raw received nprn CC values (ignoring the NULL CC commands)
    uint8_t nprnParts = 0; // Which of CC 98, 6 and 38 the pending NPRN sequence has had (bits 0, 1, 2)

	explicit E1Decoder(MappingModule& target) : target(target) {}

	bool process(midi::Message msg) {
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

                return target.onControllerValue(nprn, value);
        	}
            // Command
            case 0x01: {
                switch(msg.bytes.at(5)) {
                    // Next
                    case 0x01: {
                        // DEBUG("Received an E1 Next Command");
                        target.requestCommand(MappingModule::CMD_NEXT);
                        return true;
                    }
                    // Prev
                    case 0x02: {
                        // DEBUG("Received an E1 Prev Command");
                        target.cancelCommand(MappingModule::CMD_NEXT);
                        target.requestCommand(MappingModule::CMD_PREV);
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
                        target.requestSelect(Vec(moduleX, moduleY));
                        return true;
                    }
                    // List Mapped Modules
                    case 0x04: {
                        // DEBUG("Received an E1 List Mapped Modules Command");
                        target.requestCommand(MappingModule::CMD_LIST_MODULES);
                        return true;
                    }
                    // Reset parameter to its default
                    case 0x05: {
                        if (msg.getSize() < 8)
                            return false;
                        target.cmdResetParameter = true;
                        target.cmdResetParameterNPRN = ((int) msg.bytes.at(6) << 7) + ((int) msg.bytes.at(7));

                        // DEBUG("Received an E1 Reset Parameter Command for NPRN %d", target.cmdResetParameterNPRN);
                        return true;
                    }
                    // Re-send MIDI feedback
                    case 0x06: {
                        // DEBUG("Received an E1 Re-send MIDI Feedback Command");
                        target.requestCommand(MappingModule::CMD_RESEND_FEEDBACK);
                        return true;
                    }
                    // Apply Module
	                case 0x07: {
	                	// DEBUG("Received an E1 Apply Module Command");
	                	target.requestCommand(MappingModule::CMD_APPLY);
	                	return true;	
	                }
	                // Apply Rack Mapping
	            	case 0x08: {
	            		// DEBUG("Received an E1 Apply Rack Mapping Command");
	            		target.requestCommand(MappingModule::CMD_APPLY_RACK_MAPPING);
	            		return true;
	            	}
	            	// Version Poll
	            	case 0x09: {
	            		// DEBUG("Received an E1 Version Poll Command");
	            		target.requestCommand(MappingModule::CMD_VERSION_POLL);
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

                    return target.onControllerValue(nprn, value);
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
};

} // namespace OrestesOne
} // namespace RSBATechModules
