#pragma once
#include "../plugin.hpp"
#include "../RSBATechModules.hpp"
#include "../mapping/ControllerLink.hpp"
#include "../osc/OscSender.hpp"
#include <array>
#include <string>

namespace RSBATechModules {
namespace Pylades {

/**
 * The link to TouchOSC. Builds each OSC packet in the calling thread's own buffer, without allocating,
 * and queues it for oscSender's thread to send.
 */
struct OscLink : ControllerLink {
	public:

    OscLink(TheModularMind::OscSender& sender, const bool& sending) : sender(sender), sending(sending) {
		forgetSentValues();
	}

	void forgetSentValues() override {
		std::fill_n(lastNPRNValuesSent.begin(), MAX_CHANNELS, -1);
	}

	/**
	 * Send fader value, and optionally rich display value and name
	 */
    void sendControlUpdate(int id, const std::string& name, const std::string& displayValue) override {
        if (!sending) return;
        queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/fader/info")
			  << (osc::int32) id // controller id
			  << displayValue.c_str() // displayValue
			  << name.c_str() // parameter display name
			  << osc::EndMessage;
		});
   }

   /**
    * Inform TouchOSC that a change module action is starting
    */
   void beginModuleChange(const std::string& moduleName, const std::string& moduleDisplayName, math::Vec pos, int maxNprnId, const std::array<std::string, MAX_PAGES>& pageLabels) override {
		if (!sending) return;
		queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/module/changing")
			  << moduleName.c_str()
			  << moduleDisplayName.c_str()
			  << pos.y
			  << pos.x
			  << (osc::int32) maxNprnId;
		    for (const std::string& it : pageLabels) {
		    	p << it.c_str();
		    }
			p << osc::EndMessage;
		});
   }

   /**
    * Renames one control page. TouchOSC shows the page number for an empty name.
    */
   void sendPageLabel(int page, const std::string& label) override {
		if (!sending) return;
		queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/page/label")
			  << (osc::int32) (page + 1)
			  << label.c_str()
			  << osc::EndMessage;
		});
   }

 	/**
 	 * Inform TouchOSC that a change module sequence has completed
 	 */
   void endModuleChange() override {
   		if (!sending) return;
		queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/module/end") << osc::EndMessage;
		});
   }

   /**
    * Sends a series of messages to TouchOSC to transmit the list of mapped modules in the current Rack patch.
    */
   void sendModuleList(const std::vector<RackMappedModuleListItem>& modules) override {

		if (sending) {
			
	        // 1. Send a startmml message
			queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
				p << osc::BeginMessage("/module/startmml") << osc::EndMessage;
			});

	        // 2. Send a OscMessage for each mapped module, 10 to a bundle
	        for (size_t first = 0; first < modules.size(); first += 10) {
				queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
					for (size_t i = first; i < modules.size() && i < first + 10; i++) {
						const RackMappedModuleListItem& m = modules[i];
						p << osc::BeginMessage("/module/mappedmodule")
						  << m.getModuleKey().c_str()
						  << m.getModuleDisplayName().c_str()
						  << m.getY()
						  << m.getX()
						  << osc::EndMessage;
					}
				});
	        }

	        // 3. Finish with a endMappedModuleList OscMessage
			queueBundle(TheModularMind::OscSender::UI, [&](osc::OutboundPacketStream& p) {
				p << osc::BeginMessage("/module/endmml") << osc::EndMessage;
			});

	    } else {
	    	WARN("Cannot send module list whilst not connected");
	    }
   }

    void sendVersion(const std::string& o1Version) override {
    	if (!sending) return;
		queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/pylades/version") << o1Version.c_str() << osc::EndMessage;
		});
    } 

    bool sendValue(int nprn, int value, int valueNprnIn, bool force) override {

		if (!sending || ((value == lastNPRNValuesSent[nprn] || value == valueNprnIn) && !force)) {
			return false;
		}
    	// DEBUG("Sending value %d nprn %d valueNprnIn %d lastNPRNValuesSent %d force %d", value, nprn, valueNprnIn, lastNPRNValuesSent[nprn], force);

		lastNPRNValuesSent[nprn] = value;

		queueBundle(TheModularMind::OscSender::ENGINE, [&](osc::OutboundPacketStream& p) {
			p << osc::BeginMessage("/fader") << (osc::int32) nprn << (osc::int32) value << osc::EndMessage;
		});
		return true;

    }

private:
	std::array<int, MAX_CHANNELS> lastNPRNValuesSent{};
	/** One packet buffer per thread that sends */
	char packetBuffers[TheModularMind::OscSender::NUM_PRODUCERS][TheModularMind::OscSender::MAX_PACKET_SIZE];
	TheModularMind::OscSender& sender;
	/** The module's sending switch */
	const bool& sending;

	/** Builds one bundle, as TouchOSC has always received them, and queues it */
	template <class F>
	void queueBundle(TheModularMind::OscSender::Producer producer, F addMessages) {
		try {
			osc::OutboundPacketStream p(packetBuffers[producer], TheModularMind::OscSender::MAX_PACKET_SIZE);
			p << osc::BeginBundleImmediate;
			addMessages(p);
			p << osc::EndBundle;
			sender.send(producer, p);
		} catch (osc::Exception& e) {
			WARN("OSC message not sent: %s", e.what());
		}
	}

};

} // namespace Pylades
} // namespace RSBATechModules
