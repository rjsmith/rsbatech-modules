#pragma once
#include "../plugin.hpp"
#include "../RSBATechModules.hpp"
#include "../mapping/MappingModule.hpp"
#include "../osc/OscSender.hpp"
#include "../osc/OscReceiver.hpp"
#include <string>

namespace RSBATechModules {
namespace Pylades {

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

/**
 * Decodes what TouchOSC sends to Pylades: fader values and the layout's commands. Gives them to the target
 * module (onControllerValue(), requestCommand() and its other inbound calls). Used on the engine thread.
 */
struct OscDecoder {
	MappingModule& target;

	explicit OscDecoder(MappingModule& target) : target(target) {}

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
	bool process(TheModularMind::OscMessage msg) {

		std::string address = msg.getAddress();

		// DEBUG("OSC message %s", address.c_str());

		if (address == OSCMSG_FADER) {
			if (msg.getArgType(0) != osc::INT32_TYPE_TAG || msg.getArgType(1) != osc::INT32_TYPE_TAG)
				return false;
			int nprn = msg.getArgAsInt(0);
			int value = msg.getArgAsInt(1);
			return target.onControllerValue(nprn, value);
		} else if (address == OSCMSG_NEXT_MODULE) {
			// DEBUG("Received an OSC Next Command");
            target.requestCommand(MappingModule::CMD_NEXT);
            return true;
		} else if (address == OSCMSG_PREV_MODULE) {
            // DEBUG("Received an OSC Prev Command");
            target.cancelCommand(MappingModule::CMD_NEXT);
            target.requestCommand(MappingModule::CMD_PREV);
            return true;
		} else if (address == OSCMSG_SELECT_MODULE) {
            // DEBUG ("Received an OSC Module Select Command");
            if (msg.getArgType(0) != osc::FLOAT_TYPE_TAG || msg.getArgType(1) != osc::FLOAT_TYPE_TAG)
                return false;
            float moduleY = msg.getArgAsFloat(0);
            float moduleX = msg.getArgAsFloat(1);
            target.requestSelect(Vec(moduleX, moduleY));
            return true;
		} else if (address == OSCMSG_LIST_MODULES) {
            // DEBUG("Received an OSC List Mapped Modules Command");
            target.requestCommand(MappingModule::CMD_LIST_MODULES);
            return true;
        } else if (address == OSCMSG_RESET_PARAM) {
        	// DEBUG("Received an OSC Reset Parameter Command for id %d", target.cmdResetParameterNPRN);
 			if (msg.getArgType(0) != osc::INT32_TYPE_TAG)
 				return false;
 			target.cmdResetParameter = true;
            target.cmdResetParameterNPRN = msg.getArgAsInt(0);            
            return true;
        } else if (address == OSCMSG_RESEND) {
        	// DEBUG("Received an OSC Re-send OSC Feedback Command");
            target.requestCommand(MappingModule::CMD_RESEND_FEEDBACK);
            return true;
        } else if (address == OSCMSG_APPLY_MODULE) {
        	// Remotely switch on the "apply" mode, so next mouse click will apply mapped settings for selected module
        	// DEBUG("Received an OSC Apply Module Command");
	        target.requestCommand(MappingModule::CMD_APPLY);
	        return true;	
        } else if (address == OSCMSG_APPLY_RACK_MAPPING) {
        	// DEBUG("Received an OSC Apply Rack Mapping Command");
	        target.requestCommand(MappingModule::CMD_APPLY_RACK_MAPPING);
	        return true;
        } else if (address == OSCMSG_VERSION_POLL) {
        	// DEBUG("Received an OSC Version Poll Command");
	        target.requestCommand(MappingModule::CMD_VERSION_POLL);
	        return true;
		} else {
			WARN("Discarding unknown OSC message. OSC message had address: %s and %i args", msg.getAddress().c_str(), (int)msg.getNumArgs());
			return false;
		}
	}
};

} // namespace Pylades
} // namespace RSBATechModules
