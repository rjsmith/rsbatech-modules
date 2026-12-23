#pragma once
#include "OscBundle.hpp"
#include "oscpack/ip/UdpSocket.h"
#include "oscpack/osc/OscOutboundPacketStream.h"
#include "oscpack/osc/OscTypes.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

/*
This file was originally copied from https://github.com/The-Modular-Mind/oscelot.

Modifications:

* Removed some FATAL logging, and changed others to WARN
* Sending moved to a sender thread (code review T2, T5, U2). Callers queue finished OSC packets on a
  lock-free queue; the sender thread owns the socket, looks up the host and sends. No allocation, socket
  call or host lookup happens on the caller's thread.

*/

namespace TheModularMind {

/**
 * A lock-free queue of OSC packets for one producer thread and one consumer thread. Each packet is
 * tagged with a sequence number, so packets from several queues can be sent in the order they were made.
 */
class OscPacketQueue {
   public:
	static const size_t CAPACITY = 1 << 16;

	/** Producer. False, and nothing queued, if there is no room. */
	bool push(uint32_t seq, const char *data, uint32_t size) {
		size_t t = tail.load(std::memory_order_relaxed);
		if (CAPACITY - (t - head.load(std::memory_order_acquire)) < HEADER + size) return false;
		write(t, &seq, 4);
		write(t + 4, &size, 4);
		write(t + HEADER, data, size);
		tail.store(t + HEADER + size, std::memory_order_release);
		return true;
	}

	/** Consumer. The sequence number of the oldest packet; false if the queue is empty. */
	bool front(uint32_t &seq) const {
		size_t h = head.load(std::memory_order_relaxed);
		if (h == tail.load(std::memory_order_acquire)) return false;
		read(h, &seq, 4);
		return true;
	}

	/** Consumer. Copies the oldest packet to out, which must hold any packet pushed, removes it and returns its size. */
	uint32_t pop(char *out) {
		size_t h = head.load(std::memory_order_relaxed);
		uint32_t size;
		read(h + 4, &size, 4);
		read(h + HEADER, out, size);
		head.store(h + HEADER + size, std::memory_order_release);
		return size;
	}

   private:
	static const size_t HEADER = 8;
	char buffer[CAPACITY];
	std::atomic<size_t> head{0};  // read position, moved by the consumer
	std::atomic<size_t> tail{0};  // write position, moved by the producer

	void write(size_t pos, const void *src, size_t n) {
		size_t i = pos % CAPACITY;
		size_t first = std::min(n, CAPACITY - i);
		std::memcpy(buffer + i, src, first);
		std::memcpy(buffer, (const char *)src + first, n - first);
	}

	void read(size_t pos, void *dst, size_t n) const {
		size_t i = pos % CAPACITY;
		size_t first = std::min(n, CAPACITY - i);
		std::memcpy(dst, buffer + i, first);
		std::memcpy((char *)dst + first, buffer, n - first);
	}
};

/**
 * Sends OSC packets to one host and port from its own thread.
 *
 * Each thread that sends uses its own Producer. The sender thread sends the packets of all producers
 * oldest first, about once a millisecond. While stopped, or if the host can't be found, it drops them.
 */
class OscSender {
   public:
	enum Producer { ENGINE, UI, NUM_PRODUCERS };
	/** The largest packet that can be sent */
	static const int MAX_PACKET_SIZE = 8192;

	OscSender() {}

	~OscSender() {
		running = false;
		if (thread.joinable()) thread.join();
	}

	/** Called from the UI thread. The sender thread looks up the host and opens the socket. */
	void start(const std::string &host, int port) {
		configure(true, host, port);
		if (!thread.joinable()) {
			running = true;
			thread = std::thread([this] { this->run(); });
		}
	}

	/** Called from the UI thread */
	void stop() { configure(false, "", 0); }

	/** True while the sender thread has a socket to send to */
	bool isOpen() const { return open; }

	/** Queues a packet. Call it from one thread per producer. False if the packet was dropped. */
	bool send(Producer producer, const osc::OutboundPacketStream &packet) {
		if (packet.Size() > (size_t)MAX_PACKET_SIZE) return false;
		return queues[producer].push(seq++, packet.Data(), (uint32_t)packet.Size());
	}

   private:
	OscPacketQueue queues[NUM_PRODUCERS];
	std::atomic<uint32_t> seq{0};
	std::thread thread;
	std::atomic<bool> running{false};
	std::atomic<bool> open{false};

	// Requested settings, shared by the UI thread and the sender thread only
	std::mutex configMutex;
	bool wantOpen = false;
	std::string host;
	int port = 0;
	std::atomic<bool> configChanged{false};

	void configure(bool wantOpen, const std::string &host, int port) {
		std::lock_guard<std::mutex> lock(configMutex);
		this->wantOpen = wantOpen;
		this->host = host.empty() ? "localhost" : host;
		this->port = port;
		configChanged = true;
	}

	void run() {
		std::unique_ptr<UdpTransmitSocket> socket;
		char packet[MAX_PACKET_SIZE];
		while (running) {
			if (configChanged.exchange(false)) {
				socket.reset();
				open = false;
				bool wanted;
				std::string h;
				int p;
				{
					std::lock_guard<std::mutex> lock(configMutex);
					wanted = wantOpen;
					h = host;
					p = port;
				}
				if (wanted) socket.reset(openSocket(h, p));
				open = socket != nullptr;
			}
			// Send the queued packets oldest first, or drop them if there is no socket
			Producer producer;
			while (oldest(producer)) {
				uint32_t size = queues[producer].pop(packet);
				if (socket) socket->Send(packet, size);
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	bool oldest(Producer &producer) {
		bool found = false;
		uint32_t best = 0;
		for (int i = 0; i < NUM_PRODUCERS; i++) {
			uint32_t s;
			if (queues[i].front(s) && (!found || (int32_t)(s - best) < 0)) {
				found = true;
				best = s;
				producer = (Producer)i;
			}
		}
		return found;
	}

	static UdpTransmitSocket *openSocket(const std::string &host, int port) {
		try {
			IpEndpointName name = IpEndpointName(host.c_str(), port);
			if (!name.address) {
				WARN("Bad hostname: %s", host.c_str());
				return nullptr;
			}
			UdpTransmitSocket *socket = new UdpTransmitSocket(name);
			INFO("Started OSC Sender to %s port %i", host.c_str(), port);
			return socket;
		} catch (std::exception &e) {
			WARN("OscSender couldn't start with %s:%i because of: %s", host.c_str(), port, e.what());
			return nullptr;
		}
	}
};
}  // namespace TheModularMind
