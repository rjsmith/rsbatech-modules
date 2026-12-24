#pragma once
#include "plugin.hpp"
#include <atomic>
#include <chrono>
#include <thread>
#include "oscpack/osc/OscPacketListener.h"

/*
This file was copied from https://github.com/The-Modular-Mind/oscelot

Modifications:

Downgraded FATAL logging to WARN level
Replaced OscMessage std::queue with VCVRack dsp::RingBuffer
stop() breaks out of the listener thread's Run() and joins the thread before it deletes the socket (T4)
start() asks the consumer, shift(), to drop the old messages instead of clearing the queue itself (T6)

*/

namespace TheModularMind {

struct OscReceiver : public osc::OscPacketListener {
   public:
	int port;

	OscReceiver() {}

	~OscReceiver() { stop(); }

	/** Called from the UI thread */
	bool start(int port) {
		stop();
		this->port = port;
		// shift(), which owns the queue's read side, drops the messages queued before now. The listener
		// thread is stopped, so nothing else moves the queue's end.
		flushEnd = queue.end.load();
		flushRequested = true;

		try {
			IpEndpointName name(IpEndpointName::ANY_ADDRESS, port);
			listenSocket.reset(new UdpListeningReceiveSocket(name, this));
		} catch (std::exception &e) {
			WARN("OscReceiver couldn't create receiver on port %i, %s", port, e.what());
			return false;
		}

		stopping = false;
		listenerDone = false;
		listenThread = std::thread([this] { this->listenerProcess(); });
		return true;
	}

	void listenerProcess() {
		while (!stopping) {
			try {
				listenSocket->Run();
			} catch (std::exception &e) {
				WARN("OscReceiver error: %s", e.what());
			}
		}
		listenerDone = true;
	}

	/** Called from the UI thread. Returns when the listener thread has finished and the socket is closed. */
	void stop() {
		if (!listenThread.joinable()) {
			listenSocket.reset();
			return;
		}
		stopping = true;
		// Run() clears its break flag when it starts, so a break that comes before that is lost: repeat it
		while (!listenerDone) {
			listenSocket->AsynchronousBreak();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		listenThread.join();
		listenSocket.reset();
	}

	/** Called from the engine thread */
	bool shift(OscMessage *message) {
		if (flushRequested.exchange(false) && queue.start < flushEnd) queue.start = flushEnd.load();
		if (!message) return false;
		if (!queue.empty()) {
			*message = queue.shift();
			return true;
		}
		return false;
	}

   protected:
	/// process incoming OSC message and add it to the queue
	virtual void ProcessMessage(const osc::ReceivedMessage &receivedMessage, const IpEndpointName &remoteEndpoint) override {
		if (!queue.full()) {
			OscMessage msg;
			char endpointHost[IpEndpointName::ADDRESS_STRING_LENGTH];

			remoteEndpoint.AddressAsString(endpointHost);
			msg.setAddress(receivedMessage.AddressPattern());
			msg.setRemoteEndpoint(endpointHost, remoteEndpoint.port);

			for (auto arg = receivedMessage.ArgumentsBegin(); arg != receivedMessage.ArgumentsEnd(); ++arg) {
				if (arg->IsInt32()) {
					msg.addIntArg(arg->AsInt32Unchecked());
				} else if (arg->IsFloat()) {
					msg.addFloatArg(arg->AsFloatUnchecked());
				} else if (arg->IsString()) {
					msg.addStringArg(arg->AsStringUnchecked());
				} else {
					WARN("OscReceiver ProcessMessage(): argument in message %s is an unknown type %d", receivedMessage.AddressPattern(), arg->TypeTag());
					break;
				}
			}
			queue.push(msg);
		}
	}

   private:
	std::unique_ptr<UdpListeningReceiveSocket> listenSocket;
	dsp::RingBuffer<OscMessage, 512> queue;
	std::thread listenThread;
	std::atomic<bool> stopping{false};
	std::atomic<bool> listenerDone{false};
	std::atomic<bool> flushRequested{false};
	std::atomic<size_t> flushEnd{0};
};
}  // namespace TheModularMind