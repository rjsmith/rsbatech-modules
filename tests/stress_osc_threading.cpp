// Threading stress tests for the OSC classes (src/osc/). Built and run only by `make tsan`,
// under ThreadSanitizer. They reproduce code-review phase 1 findings T4 and T5
// (docs/review/phase1-threading.md), fixed in stage 5; they should run without reports.
//
// Each test copies the thread pattern Pylades uses:
//   - engine thread: process() calls OscReceiver::shift() and OscSender::send(ENGINE, ...)
//   - UI thread: PyladesWidget::step() calls receiverPower()/senderPower(), i.e. start()/stop(),
//     and a module change calls OscSender::send(UI, ...)
//   - OSC listener thread, started by OscReceiver::start(), and OscSender's sender thread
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

// Sends one /fader bundle, built in buf, as OscLink does.
void sendValue(OscSender& sender, OscSender::Producer producer, char (&buf)[256], int nprn, int value) {
	osc::OutboundPacketStream p(buf, sizeof(buf));
	p << osc::BeginBundleImmediate << osc::BeginMessage("/fader") << (osc::int32)nprn << (osc::int32)value
	  << osc::EndMessage << osc::EndBundle;
	sender.send(producer, p);
}

void sleepMs(int ms) {
	std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

} // namespace

TEST("stress: OscSender stop/start on the UI thread while the engine thread sends") {
	// Finding T5: the socket was reset by stop()/start() on the UI thread while the engine
	// thread sent on it. Now only the sender thread touches the socket.
	OscSender sender;
	std::string host = "127.0.0.1";
	int port = testPort(0);
	sender.start(host, port);

	std::atomic<bool> running{true};
	std::thread engine([&] {
		char buf[256];
		int i = 0;
		while (running) {
			sendValue(sender, OscSender::ENGINE, buf, i % 300, i % 16384);
			i++;
		}
	});
	char buf[256];
	for (int i = 0; i < 200; i++) {
		sender.stop();
		sendValue(sender, OscSender::UI, buf, 0, i);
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
		char buf[256];
		while (running) {
			sendValue(sender, OscSender::ENGINE, buf, 1, 1);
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

	char buf[256];
	for (int i = 0; i < 20; i++) {
		OscReceiver* receiver = new OscReceiver;
		receiver->start(port);
		sendValue(sender, OscSender::ENGINE, buf, 1, 1);
		sleepMs(2);
		delete receiver;
		sendValue(sender, OscSender::ENGINE, buf, 1, 1); // wakes the listener's select(), if it is still running
		sleepMs(2);
	}
}
