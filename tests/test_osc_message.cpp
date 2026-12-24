// OscArg*, OscMessage and OscBundle (src/osc/): the in-memory OSC messages Pylades builds and receives.
#include "test.hpp"
#include "../src/plugin.hpp" // by path: Rack also has a plugin.hpp on the include path
#include "osc/OscBundle.hpp"

using namespace TheModularMind;

TEST("OscArg: each argument type reports its OSC type tag and value") {
	OscArgInt32 i(42);
	OscArgFloat f(0.5f);
	OscArgString s("hello");
	OscArg nil;

	CHECK(i.getType() == osc::INT32_TYPE_TAG);
	CHECK(f.getType() == osc::FLOAT_TYPE_TAG);
	CHECK(s.getType() == osc::STRING_TYPE_TAG);
	CHECK(nil.getType() == osc::NIL_TYPE_TAG);
	CHECK_EQ(i.get(), 42);
	CHECK_EQ(f.get(), 0.5f);
	CHECK_EQ(s.get(), std::string("hello"));
}

TEST("OscMessage: arguments keep their order and type") {
	OscMessage m;
	m.setAddress("/fader/info");
	m.addIntArg(7);
	m.addStringArg("50 %");
	m.addFloatArg(0.25f);

	CHECK_EQ(m.getAddress(), std::string("/fader/info"));
	CHECK_EQ(m.getNumArgs(), (size_t)3);
	CHECK(m.getArgType(0) == osc::INT32_TYPE_TAG);
	CHECK(m.getArgType(1) == osc::STRING_TYPE_TAG);
	CHECK(m.getArgType(2) == osc::FLOAT_TYPE_TAG);
	CHECK_EQ(m.getArgAsInt(0), 7);
	CHECK_EQ(m.getArgAsString(1), std::string("50 %"));
	CHECK_EQ(m.getArgAsFloat(2), 0.25f);
}

TEST("OscMessage: an out-of-range argument index reports NIL") {
	OscMessage m;
	m.addIntArg(1);
	CHECK(m.getArgType(1) == osc::NIL_TYPE_TAG);
}

TEST("OscMessage: copies are deep and independent") {
	OscMessage a;
	a.setAddress("/a");
	a.setRemoteEndpoint("10.0.0.2", 9000);
	a.addIntArg(1);
	a.addStringArg("x");

	OscMessage b(a);
	a.clear();
	CHECK_EQ(b.getAddress(), std::string("/a"));
	CHECK_EQ(b.getRemoteHost(), std::string("10.0.0.2"));
	CHECK_EQ(b.getRemotePort(), 9000);
	CHECK_EQ(b.getNumArgs(), (size_t)2);
	CHECK_EQ(b.getArgAsString(1), std::string("x"));
}

TEST("OscMessage: assignment replaces the previous contents") {
	OscMessage a;
	a.setAddress("/a");
	a.addIntArg(1);
	OscMessage b;
	b.setAddress("/b");
	b.addIntArg(2);
	b.addIntArg(3);

	b = a;
	CHECK_EQ(b.getAddress(), std::string("/a"));
	CHECK_EQ(b.getNumArgs(), (size_t)1);
	CHECK_EQ(b.getArgAsInt(0), 1);

	OscMessage& self = b;
	b = self; // self-assignment keeps the contents
	CHECK_EQ(b.getNumArgs(), (size_t)1);
}

TEST("OscMessage: clear() resets address, endpoint and arguments") {
	OscMessage m;
	m.setAddress("/a");
	m.setRemoteEndpoint("h", 1);
	m.addFloatArg(1.f);
	m.clear();
	CHECK_EQ(m.getAddress(), std::string(""));
	CHECK_EQ(m.getRemoteHost(), std::string(""));
	CHECK_EQ(m.getRemotePort(), 0);
	CHECK_EQ(m.getNumArgs(), (size_t)0);
}

TEST("OscBundle: holds messages and nested bundles in order") {
	OscMessage m1, m2;
	m1.setAddress("/one");
	m2.setAddress("/two");
	OscBundle inner;
	inner.addMessage(m2);

	OscBundle b;
	b.addMessage(m1);
	b.addBundle(inner);
	CHECK_EQ(b.getMessageCount(), 1);
	CHECK_EQ(b.getBundleCount(), 1);
	CHECK_EQ(b.getMessageAt(0).getAddress(), std::string("/one"));
	CHECK_EQ(b.getBundleAt(0).getMessageAt(0).getAddress(), std::string("/two"));

	b.clear();
	CHECK_EQ(b.getMessageCount(), 0);
	CHECK_EQ(b.getBundleCount(), 0);
}

TEST("OscBundle: a copy is independent of the original") {
	OscMessage m;
	m.setAddress("/one");
	OscBundle a;
	a.addMessage(m);

	OscBundle b(a);
	a.clear();
	CHECK_EQ(b.getMessageCount(), 1);
}

// Regression test. The bug it caught: OscBundle::copy() appends to the existing messages and bundles without
// clearing them first, so `b = a` gives b's old contents plus a's. No current caller assigns to a non-empty
// bundle.
TEST("OscBundle: assignment replaces the previous contents") {
	OscMessage m1, m2;
	m1.setAddress("/a");
	m2.setAddress("/b");
	OscBundle a, b;
	a.addMessage(m1);
	b.addMessage(m2);

	b = a;
	CHECK_EQ(b.getMessageCount(), 1);
}

// Regression test. The bug it caught: reserve() swaps its arguments: messages get numBundles and bundles get
// numMessages. Pylades calls reserve(1, 10) and reserve(1, 2), so it reserves 1 message. Only a performance
// cost.
TEST("OscBundle: reserve(numBundles, numMessages) reserves room for numMessages messages") {
	// The capacity is private. Adding 10 messages after reserving room for 10 must not
	// reallocate, so the first message must stay at the same address.
	OscBundle b;
	b.reserve(1, 10);
	b.addMessage(OscMessage());
	const OscMessage* first = &b.getMessageAt(0);
	for (int i = 1; i < 10; i++) b.addMessage(OscMessage());
	CHECK(first == &b.getMessageAt(0));
}
