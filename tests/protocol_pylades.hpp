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
	CHECK(x.m->oscProcessNext);
	CHECK(x.m->processOscMessage(msg("/pylades/prev")));
	CHECK(x.m->oscProcessPrev);
	CHECK(x.m->processOscMessage(msg("/pylades/listmodules")));
	CHECK(x.m->oscProcessListMappedModules);
	OscMessage reset = msg("/pylades/resetparam");
	reset.addIntArg(299);
	CHECK(x.m->processOscMessage(reset));
	CHECK(x.m->oscProcessResetParameter);
	CHECK_EQ(x.m->oscProcessResetParameterNPRN, 299);
	CHECK(x.m->processOscMessage(msg("/pylades/resend")));
	CHECK(x.m->oscProcessResendOSCFeedback);
	CHECK(x.m->processOscMessage(msg("/pylades/apply/modulemapping")));
	CHECK(x.m->oscProcessApply);
	CHECK(x.m->processOscMessage(msg("/pylades/apply/rackmapping")));
	CHECK(x.m->oscProcessApplyRackMapping);
	CHECK(x.m->processOscMessage(msg("/pylades/version")));
	CHECK(x.m->oscVersionPoll);
	CHECK(!x.m->processOscMessage(msg("/pylades/unknown")));
}

TEST("Pylades protocol: /pylades/select carries the module position as y then x floats") {
	Fixture x;
	OscMessage m = msg("/pylades/select");
	m.addFloatArg(38380.f);
	m.addFloatArg(1515.f);
	CHECK(x.m->processOscMessage(m));
	CHECK(x.m->oscProcessSelect);
	CHECK_EQ(x.m->oscSelectedModulePos.x, 1515.f);
	CHECK_EQ(x.m->oscSelectedModulePos.y, 38380.f);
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

} // namespace pylades_protocol
