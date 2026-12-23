#pragma once
// Controller protocol tests for Pylades (TouchOSC over OSC). Included by
// test_pylades_persistence.cpp after src/Pylades.cpp, whose types it uses.
//
// Inbound: OscMessage values are passed to processOscMessage(), as process() does with the
// messages OscReceiver queues. The receiver listens on every network interface, so these
// messages can come from any host on the network, not only TouchOSC.
//
// Code review phase 3: docs/review/phase3-protocol.md (findings R5-R6).
#include "test.hpp"
#include "module_fixture.hpp"

namespace pylades_protocol {

using RSBATechModules::Pylades::PyladesModule;
using TheModularMind::OscMessage;

inline OscMessage msg(const std::string& address) {
	OscMessage m;
	m.setAddress(address);
	return m;
}

inline OscMessage fader(int nprn, int value) {
	OscMessage m = msg("/fader");
	m.addIntArg(nprn);
	m.addIntArg(value);
	return m;
}

struct Fixture {
	test::ModuleFixture f{"Pylades"};
	std::unique_ptr<PyladesModule> m{f.create<PyladesModule>()};
};

TEST("Pylades protocol: /fader sets the received value") {
	Fixture x;
	CHECK(x.m->processOscMessage(fader(133, 8192)));
	CHECK_EQ(x.m->valuesNprn[133], 8192);
	CHECK(!x.m->processOscMessage(fader(133, 8192)));
}

TEST("Pylades protocol: TouchOSC commands set the matching request") {
	Fixture x;
	CHECK(x.m->processOscMessage(msg("/pylades/next")));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_NEXT));
	CHECK(x.m->processOscMessage(msg("/pylades/prev")));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_PREV));
	CHECK(x.m->processOscMessage(msg("/pylades/listmodules")));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_LIST_MODULES));
	OscMessage reset = msg("/pylades/resetparam");
	reset.addIntArg(299);
	CHECK(x.m->processOscMessage(reset));
	CHECK(x.m->cmdResetParameter);
	CHECK_EQ(x.m->cmdResetParameterNPRN, 299);
	CHECK(x.m->processOscMessage(msg("/pylades/resend")));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_RESEND_FEEDBACK));
	CHECK(x.m->processOscMessage(msg("/pylades/apply/modulemapping")));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_APPLY));
	CHECK(x.m->processOscMessage(msg("/pylades/apply/rackmapping")));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_APPLY_RACK_MAPPING));
	CHECK(x.m->processOscMessage(msg("/pylades/version")));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_VERSION_POLL));
	CHECK(!x.m->processOscMessage(msg("/pylades/unknown")));
}

TEST("Pylades protocol: /pylades/select carries the module position as y then x floats") {
	Fixture x;
	OscMessage m = msg("/pylades/select");
	m.addFloatArg(38380.f);
	m.addFloatArg(1515.f);
	CHECK(x.m->processOscMessage(m));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_SELECT));
	CHECK_EQ(x.m->selectedModulePos().x, 1515.f);
	CHECK_EQ(x.m->selectedModulePos().y, 38380.f);
}

// Regression test. The bug it caught: R5: processOscMessage() uses the NRPN from the message as an index into
// valuesNprn[300] and valuesNprnTs[300] without a range check, so any host that can reach the receive port can
// write outside the arrays. Orestes-One checks nprn > MAX_NPRN_ID; Pylades does not.
TEST("Pylades protocol: /fader with an NRPN outside 0-299 is ignored") {
	Fixture x;
	// valuesNprn[300] is the memory just after the array (valuesNprnTs[0] in the current layout).
	// Each case runs in a child process because the write corrupts the module.
	CHECK_EQ(test::runsWithoutCrash([&] {
		uint32_t ts0 = x.m->valuesNprnTs[0];
		bool changed = x.m->processOscMessage(fader(300, 12345));
		_exit(changed || x.m->valuesNprnTs[0] != ts0 ? 3 : 0);
	}), "");
	CHECK_EQ(test::runsWithoutCrash([&] { x.m->processOscMessage(fader(1 << 28, 1)); }), "");
	CHECK_EQ(test::runsWithoutCrash([&] { x.m->processOscMessage(fader(-(1 << 28), 1)); }), "");
}

// Regression test. The bug it caught: R6: processOscMessage() reads arguments with
// getArgAsInt()/getArgAsFloat(), which index the argument list without a bounds check and cast without a type
// check. A message with too few arguments reads past the list; a float where an int is expected is read as a
// huge NRPN (R5).
TEST("Pylades protocol: a message with missing or wrong-typed arguments does not crash") {
	Fixture x;
	CHECK_EQ(test::runsWithoutCrash([&] { x.m->processOscMessage(msg("/fader")); }), "");
	CHECK_EQ(test::runsWithoutCrash([&] { x.m->processOscMessage(msg("/pylades/select")); }), "");
	CHECK_EQ(test::runsWithoutCrash([&] { x.m->processOscMessage(msg("/pylades/resetparam")); }), "");
	CHECK_EQ(test::runsWithoutCrash([&] {
		OscMessage m = msg("/fader");
		m.addFloatArg(1.f);
		m.addFloatArg(0.5f);
		x.m->processOscMessage(m);
	}), "");
}

// --- Outbound: OscLink queues packets that OscSender's thread sends; a receiver on loopback checks them ---

// Turns sending on to a loopback port, as the send button does. Returns the receiver, or null if the port is taken.
inline std::unique_ptr<TheModularMind::OscReceiver> listenToSender(PyladesModule* m) {
	int port = 46000 + (int)(getpid() % 1000);
	std::unique_ptr<TheModularMind::OscReceiver> r(new TheModularMind::OscReceiver);
	if (!r->start(port)) return nullptr;
	m->ip = "127.0.0.1";
	m->txPort = std::to_string(port);
	m->sending = true;
	m->senderPower();
	return r;
}

inline bool receive(TheModularMind::OscReceiver& r, OscMessage& m) {
	for (int i = 0; i < 400; i++) {
		if (r.shift(&m)) return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	return false;
}

TEST("Pylades protocol: values, labels and a module change are sent with the same addresses and arguments") {
	Fixture x;
	auto r = listenToSender(x.m.get());
	if (!r) {
		std::printf("      (skipped: could not listen on a UDP port)\n");
		return;
	}
	std::array<std::string, RSBATechModules::MAX_PAGES> labels{{"Osc", "", "", "", "", "Env"}};
	x.m->oscLink.beginModuleChange("VCO", "VCO-1", rack::math::Vec(30, 760), 12, labels);
	CHECK(x.m->oscLink.sendValue(7, 16383, -1, false));
	x.m->oscLink.sendControlUpdate(7, "Freq", "440 Hz");
	x.m->oscLink.endModuleChange();

	OscMessage m;
	CHECK(receive(*r, m));
	CHECK_EQ(m.getAddress(), std::string("/module/changing"));
	CHECK_EQ(m.getNumArgs(), (size_t)11);
	if (m.getNumArgs() == 11) {
		CHECK_EQ(m.getArgAsString(0), std::string("VCO"));
		CHECK_EQ(m.getArgAsString(1), std::string("VCO-1"));
		CHECK_EQ(m.getArgAsFloat(2), 760.f);
		CHECK_EQ(m.getArgAsFloat(3), 30.f);
		CHECK_EQ(m.getArgAsInt(4), 12);
		CHECK_EQ(m.getArgAsString(5), std::string("Osc"));
		CHECK_EQ(m.getArgAsString(6), std::string(""));
		CHECK_EQ(m.getArgAsString(10), std::string("Env"));
	}
	CHECK(receive(*r, m));
	CHECK_EQ(m.getAddress(), std::string("/fader"));
	if (m.getNumArgs() == 2) {
		CHECK_EQ(m.getArgAsInt(0), 7);
		CHECK_EQ(m.getArgAsInt(1), 16383);
	}
	CHECK(receive(*r, m));
	CHECK_EQ(m.getAddress(), std::string("/fader/info"));
	if (m.getNumArgs() == 3) {
		CHECK_EQ(m.getArgAsInt(0), 7);
		CHECK_EQ(m.getArgAsString(1), std::string("440 Hz"));
		CHECK_EQ(m.getArgAsString(2), std::string("Freq"));
	}
	CHECK(receive(*r, m));
	CHECK_EQ(m.getAddress(), std::string("/module/end"));
}

TEST("Pylades protocol: the module list is sent as start, one message per module, end") {
	Fixture x;
	auto r = listenToSender(x.m.get());
	if (!r) {
		std::printf("      (skipped: could not listen on a UDP port)\n");
		return;
	}
	std::vector<RSBATechModules::RackMappedModuleListItem> list;
	for (int i = 0; i < 12; i++) list.push_back({"P M" + std::to_string(i), "Mod " + std::to_string(i), 380.f, (float)i});
	x.m->oscLink.sendModuleList(list);
	OscMessage m;
	CHECK(receive(*r, m));
	CHECK_EQ(m.getAddress(), std::string("/module/startmml"));
	for (int i = 0; i < 12; i++) {
		CHECK(receive(*r, m));
		CHECK_EQ(m.getAddress(), std::string("/module/mappedmodule"));
		if (m.getNumArgs() == 4) {
			CHECK_EQ(m.getArgAsString(0), "P M" + std::to_string(i));
			CHECK_EQ(m.getArgAsString(1), "Mod " + std::to_string(i));
			CHECK_EQ(m.getArgAsFloat(2), 380.f);
			CHECK_EQ(m.getArgAsFloat(3), (float)i);
		}
	}
	CHECK(receive(*r, m));
	CHECK_EQ(m.getAddress(), std::string("/module/endmml"));
}

// Decision Q5 (phase 4): Initialize turns the network off and keeps its settings. Until stage 6 the
// sockets stayed open after Initialize.
TEST("Pylades: Initialize turns receiving and sending off and keeps the IP address and ports") {
	Fixture x;
	auto r = listenToSender(x.m.get());
	if (!r) {
		std::printf("      (skipped: could not listen on a UDP port)\n");
		return;
	}
	std::string port = x.m->txPort;
	x.m->onReset();
	CHECK(!x.m->sending);
	CHECK(!x.m->receiving);
	CHECK_EQ(x.m->ip, std::string("127.0.0.1"));
	CHECK_EQ(x.m->txPort, port);
	for (int i = 0; i < 400 && x.m->oscSender.isOpen(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
	CHECK(!x.m->oscSender.isOpen());
}

TEST("Pylades protocol: nothing is sent while sending is off, even when forced") {
	Fixture x;
	CHECK(!x.m->sending);
	CHECK(!x.m->oscLink.sendValue(7, 100, -1, true));
}

} // namespace pylades_protocol
