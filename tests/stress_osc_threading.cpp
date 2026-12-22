// Threading stress tests for the OSC classes (src/osc/). Built and run only by `make tsan`,
// under ThreadSanitizer. They reproduce code-review phase 1 findings
// (docs/review/phase1-threading.md). They are expected to produce ThreadSanitizer
// reports, or to crash, until those findings are fixed, which is why `make test` leaves them out.
//
// Each test copies the thread pattern Pylades uses:
//   - engine thread: process() calls OscReceiver::shift() and OscSender::sendBundle()
//   - UI thread: PyladesWidget::step() calls receiverPower()/senderPower(), i.e. start()/stop()
//   - OSC listener thread: started by OscReceiver::start(), detached
#include "test.hpp"
#include "../src/plugin.hpp" // by path: Rack also has a plugin.hpp on the include path
#include "osc/OscSender.hpp"
#include "osc/OscReceiver.hpp"

#include <atomic>
#include <chrono>
#include <thread>
#include <unistd.h>

using namespace TheModularMind;

namespace {

int testPort(int offset) {
	return 48000 + (int)(getpid() % 500) * 2 + offset;
}

OscBundle valueBundle(int nprn, int value) {
	OscMessage m;
	m.setAddress("/fader");
	m.addIntArg(nprn);
	m.addIntArg(value);
	OscBundle b;
	b.addMessage(m);
	return b;
}

void sleepMs(int ms) {
	std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

} // namespace

TEST("stress: OscSender stop/start on the UI thread while the engine thread sends") {
	// Finding T5: sendSocket (a std::unique_ptr) is reset by stop()/start() on the UI thread
	// while sendBundle() reads it on the engine thread.
	OscSender sender;
	std::string host = "127.0.0.1";
	int port = testPort(0);
	sender.start(host, port);

	std::atomic<bool> running{true};
	std::thread engine([&] {
		int i = 0;
		while (running) sender.sendBundle(valueBundle(i++ % 300, i % 16384));
	});
	for (int i = 0; i < 200; i++) {
		sender.stop();
		sender.start(host, port);
	}
	running = false;
	engine.join();
}

TEST("stress: OscReceiver restarted on the UI thread while packets arrive") {
	// Finding T4: stop() deletes the socket after Break(), which does not wake the listener
	// thread's select(); the detached listener thread then continues inside the deleted socket.
	OscReceiver receiver;
	OscSender sender;
	std::string host = "127.0.0.1";
	int port = testPort(1);
	sender.start(host, port);

	std::atomic<bool> running{true};
	std::thread traffic([&] {
		while (running) {
			sender.sendBundle(valueBundle(1, 1));
			sleepMs(1);
		}
	});
	std::thread engine([&] {
		OscMessage m;
		while (running) receiver.shift(&m);
	});
	for (int i = 0; i < 50; i++) {
		receiver.start(port);
		sleepMs(5);
		receiver.stop();
	}
	running = false;
	traffic.join();
	engine.join();
}

TEST("stress: OscReceiver destroyed while its listener thread runs (module deleted)") {
	// Finding T4: ~PyladesModule destroys oscReceiver; the detached listener thread still holds
	// `this` and the socket.
	OscSender sender;
	std::string host = "127.0.0.1";
	int port = testPort(1);
	sender.start(host, port);

	for (int i = 0; i < 20; i++) {
		OscReceiver* receiver = new OscReceiver;
		receiver->start(port);
		sender.sendBundle(valueBundle(1, 1));
		sleepMs(2);
		delete receiver;
		sender.sendBundle(valueBundle(1, 1)); // wakes the listener's select(), if it is still running
		sleepMs(2);
	}
}
