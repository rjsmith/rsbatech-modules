// OscReceiver and OscSender (src/osc/): decoding OSC packets into the receive queue, and one
// send-and-receive round trip over the loopback interface.
#include "test.hpp"
#include "../src/plugin.hpp" // by path: Rack also has a plugin.hpp on the include path
// Same order as Pylades.hpp: OscReceiver.hpp relies on OscSender.hpp being included first.
#include "osc/OscSender.hpp"
#include "osc/OscReceiver.hpp"
#include "osc/oscpack/osc/OscOutboundPacketStream.h"

#include <chrono>
#include <thread>
#include <unistd.h>

using namespace TheModularMind;

namespace {

const IpEndpointName FROM(127, 0, 0, 1, 9000);

// Feed a packet to the receiver as if it had arrived on its socket.
void deliver(OscReceiver& r, const osc::OutboundPacketStream& p) {
	r.ProcessPacket(p.Data(), (int)p.Size(), FROM);
}

} // namespace

TEST("OscReceiver: a message is queued with its address, sender and arguments") {
	OscReceiver r;
	char buf[1024];
	osc::OutboundPacketStream p(buf, sizeof(buf));
	p << osc::BeginMessage("/fader") << (osc::int32)12 << 0.75f << "label" << osc::EndMessage;
	deliver(r, p);

	OscMessage m;
	CHECK(r.shift(&m));
	CHECK_EQ(m.getAddress(), std::string("/fader"));
	CHECK_EQ(m.getRemoteHost(), std::string("127.0.0.1"));
	CHECK_EQ(m.getRemotePort(), 9000);
	CHECK_EQ(m.getNumArgs(), (size_t)3);
	CHECK_EQ(m.getArgAsInt(0), 12);
	CHECK_EQ(m.getArgAsFloat(1), 0.75f);
	CHECK_EQ(m.getArgAsString(2), std::string("label"));
	CHECK(!r.shift(&m)); // queue is now empty
}

TEST("OscReceiver: messages inside nested bundles are queued in order") {
	OscReceiver r;
	char buf[1024];
	osc::OutboundPacketStream p(buf, sizeof(buf));
	p << osc::BeginBundleImmediate
	  << osc::BeginMessage("/one") << osc::EndMessage
	  << osc::BeginBundleImmediate
	  << osc::BeginMessage("/two") << osc::EndMessage
	  << osc::EndBundle
	  << osc::BeginMessage("/three") << osc::EndMessage
	  << osc::EndBundle;
	deliver(r, p);

	OscMessage m;
	const char* expected[] = {"/one", "/two", "/three"};
	for (const char* address : expected) {
		CHECK(r.shift(&m));
		CHECK_EQ(m.getAddress(), std::string(address));
	}
	CHECK(!r.shift(&m));
}

TEST("OscReceiver: arguments after an unsupported type are dropped, the message is kept") {
	OscReceiver r;
	char buf[1024];
	osc::OutboundPacketStream p(buf, sizeof(buf));
	p << osc::BeginMessage("/x") << (osc::int32)1 << 2.0 /* double */ << (osc::int32)3 << osc::EndMessage;
	deliver(r, p);

	OscMessage m;
	CHECK(r.shift(&m));
	CHECK_EQ(m.getNumArgs(), (size_t)1);
	CHECK_EQ(m.getArgAsInt(0), 1);
}

TEST("OscReceiver: when the queue is full, newer messages are dropped") {
	OscReceiver r;
	char buf[256];
	for (int i = 0; i < 600; i++) {
		osc::OutboundPacketStream p(buf, sizeof(buf));
		p << osc::BeginMessage("/n") << (osc::int32)i << osc::EndMessage;
		deliver(r, p);
	}

	OscMessage m;
	int count = 0, last = -1;
	while (r.shift(&m)) {
		last = m.getArgAsInt(0);
		count++;
	}
	CHECK_EQ(count, 512);
	CHECK_EQ(last, 511);
}

TEST("OscReceiver: shift() with a null message does nothing") {
	OscReceiver r;
	CHECK(!r.shift(nullptr));
}

TEST("OscSender: without a socket, sending does nothing") {
	OscSender s;
	CHECK(!s.hasSocket());
	OscMessage m;
	m.setAddress("/a");
	s.sendMessage(m); // must not crash
	s.sendBundle(OscBundle());
}

TEST("OscSender -> OscReceiver: a bundle round-trips over loopback") {
	// The receiver is deliberately never stopped: OscReceiver::stop() deletes the socket
	// while its detached listener thread may still be inside Run() (see the code review).
	OscReceiver* r = new OscReceiver;
	int port = 47000 + (int)(getpid() % 1000);
	if (!r->start(port)) {
		std::printf("      (skipped round trip: could not listen on UDP port %d)\n", port);
		return;
	}

	OscSender s;
	std::string host = "127.0.0.1";
	CHECK(s.start(host, port));

	OscMessage info;
	info.setAddress("/fader/info");
	info.addIntArg(5);
	info.addStringArg("1.2 kHz");
	info.addFloatArg(0.5f);
	OscBundle b;
	b.addMessage(info);
	s.sendBundle(b);

	OscMessage got;
	bool received = false;
	for (int i = 0; i < 200 && !received; i++) {
		received = r->shift(&got);
		if (!received) std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	CHECK(received);
	if (received) {
		CHECK_EQ(got.getAddress(), std::string("/fader/info"));
		CHECK_EQ(got.getNumArgs(), (size_t)3);
		CHECK_EQ(got.getArgAsInt(0), 5);
		CHECK_EQ(got.getArgAsString(1), std::string("1.2 kHz"));
		CHECK_EQ(got.getArgAsFloat(2), 0.5f);
	}
}
