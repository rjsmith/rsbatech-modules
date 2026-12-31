// Controller protocol tests for Orestes-One (Electra One over MIDI).
//
// Inbound: midi::Message values are passed to an E1Decoder, as the module's process() does; its target is a
// FakeModule. Outbound: a stand-in midi::OutputDevice records what E1Link sends.
//
// Code review phase 3: docs/review/phase3-protocol.md (findings R1-R4).
#include "test.hpp"
#include "module_fixture.hpp"
#include "fake_module.hpp"
#include "../src/orestes/E1Link.hpp"
#include "../src/orestes/E1Decoder.hpp"

#include <initializer_list>

namespace orestes_protocol {

using RSBATechModules::OrestesOne::E1Decoder;
using RSBATechModules::OrestesOne::E1Link;
using RSBATechModules::MAX_NPRN_ID;
using RSBATechModules::MAX_PAGES;
using RSBATechModules::RackMappedModuleListItem;

inline rack::midi::Message bytes(std::initializer_list<int> b) {
	rack::midi::Message m;
	m.bytes.clear();
	for (int x : b) m.bytes.push_back(uint8_t(x));
	return m;
}

inline rack::midi::Message cc(int number, int value) {
	rack::midi::Message m;
	m.setStatus(0xb);
	m.setNote(number);
	m.setValue(value);
	return m;
}

// SysEx from the E1 preset: F0 00 7F 7F <type> <data...> F7
inline rack::midi::Message sysex(std::initializer_list<int> data) {
	rack::midi::Message m = bytes({0xF0, 0x00, 0x7F, 0x7F});
	for (int x : data) m.bytes.push_back(uint8_t(x));
	m.bytes.push_back(0xF7);
	return m;
}

// Appends a length-prefixed string, as the E1 preset sends module positions.
inline void addString(rack::midi::Message& m, const std::string& s) {
	m.bytes.insert(m.bytes.end() - 1, uint8_t(s.size()));
	m.bytes.insert(m.bytes.end() - 1, s.begin(), s.end());
}

// Records the messages an Output sends. Detaches itself before the Output is destroyed.
struct Recorder : rack::midi::OutputDevice {
	rack::midi::Output& out;
	std::vector<std::vector<uint8_t>> sent;
	explicit Recorder(rack::midi::Output& out) : out(out) { out.outputDevice = this; }
	~Recorder() { out.outputDevice = nullptr; }
	void sendMessage(const rack::midi::Message& message) override { sent.push_back(message.bytes); }
	// The Lua command of an Execute Lua SysEx (F0 00 21 45 08 0D <command> F7), or "" if it is not one.
	static std::string lua(const std::vector<uint8_t>& b) {
		const uint8_t head[] = {0xF0, 0x00, 0x21, 0x45, 0x08, 0x0D};
		if (b.size() < 7 || !std::equal(head, head + 6, b.begin()) || b.back() != 0xF7) return "";
		return std::string(b.begin() + 6, b.end() - 1);
	}
};

inline bool sevenBitBody(const std::vector<uint8_t>& b) {
	for (size_t i = 1; i + 1 < b.size(); i++)
		if (b[i] & 0x80) return false;
	return !b.empty() && b.front() == 0xF0 && b.back() == 0xF7;
}

// True if s is a call whose arguments are numbers or well-formed Lua "..." strings, e.g. f("a\"b", 1, 2).
inline bool wellFormedLuaCall(const std::string& s) {
	size_t i = s.find('(');
	if (i == std::string::npos) return false;
	i++;
	const size_t n = s.size();
	while (i < n) {
		while (i < n && s[i] == ' ') i++;
		if (i < n && s[i] == '"') {
			for (i++; i < n && s[i] != '"'; i++) {
				if (s[i] == '\n' || s[i] == '\r') return false;
				if (s[i] == '\\') i++;
			}
			if (i >= n) return false;
			i++;
		} else {
			while (i < n && s[i] != ',' && s[i] != ')' && s[i] != '"') i++;
			if (i < n && s[i] == '"') return false;
		}
		while (i < n && s[i] == ' ') i++;
		if (i >= n) return false;
		if (s[i] == ')') return i == n - 1;
		if (s[i] != ',') return false;
		i++;
	}
	return false;
}

struct Fixture {
	test::ModuleFixture f{"Fake"};
	std::unique_ptr<test::FakeModule> m{f.create<test::FakeModule>()};
	E1Decoder decoder{*m};
};

// --- Inbound ---

TEST("Orestes-One protocol: packed NRPN SysEx sets the received value") {
	Fixture x;
	CHECK(x.decoder.process(sysex({0x00, 0x01, 0x05, 0x40, 0x00})));
	CHECK_EQ(x.m->valuesNprn[133], 8192);
	// The same value again is not a change
	CHECK(!x.decoder.process(sysex({0x00, 0x01, 0x05, 0x40, 0x00})));
}

TEST("Orestes-One protocol: NRPN as a CC 99/98/6/38/101/100 sequence sets the received value") {
	Fixture x;
	bool changed = false;
	for (auto msg : {cc(99, 1), cc(98, 5), cc(6, 64), cc(38, 1), cc(101, 127), cc(100, 127)})
		changed = x.decoder.process(msg);
	CHECK(changed);
	CHECK_EQ(x.m->valuesNprn[133], 8193);
}

// Regression test. The bug it caught: R8 (phase 3): a CC sequence without CC 98, 6 or 38 committed the
// previous sequence's bytes for the missing parts.
TEST("Orestes-One protocol: an incomplete CC NRPN sequence is dropped") {
	Fixture x;
	for (auto msg : {cc(99, 1), cc(98, 5), cc(6, 64), cc(38, 1), cc(100, 127)})
		x.decoder.process(msg);
	CHECK_EQ(x.m->valuesNprn[133], 8193);
	bool changed = false;
	for (auto msg : {cc(99, 1), cc(98, 6), cc(6, 2), cc(100, 127)}) // no CC 38
		changed = x.decoder.process(msg) || changed;
	CHECK(!changed);
	CHECK_EQ(x.m->valuesNprn[134], -1);
	// The next complete sequence is still received
	for (auto msg : {cc(99, 1), cc(98, 6), cc(6, 2), cc(38, 3), cc(100, 127)})
		changed = x.decoder.process(msg);
	CHECK(changed);
	CHECK_EQ(x.m->valuesNprn[134], 259);
}

// Regression test. The bug it caught: R8 (phase 3): every system message (status 0xF), not only SysEx,
// went to the SysEx parser.
TEST("Orestes-One protocol: only SysEx goes to the SysEx parser") {
	Fixture x;
	CHECK(!x.decoder.process(bytes({0xF2, 0x00, 0x7F, 0x7F, 0x00, 0x01, 0x05, 0x40, 0x00, 0xF7})));
	CHECK_EQ(x.m->valuesNprn[133], -1);
	CHECK(!x.decoder.process(bytes({0xF8})));
}

TEST("Orestes-One protocol: NRPN above 299 is ignored") {
	Fixture x;
	CHECK(!x.decoder.process(sysex({0x00, 0x02, 0x2C, 0x7F, 0x7F}))); // 300
	CHECK(!x.decoder.process(sysex({0x00, 0x7F, 0x7F, 0x7F, 0x7F}))); // 16383
	bool changed = false;
	for (auto msg : {cc(99, 2), cc(98, 44), cc(6, 1), cc(38, 1), cc(100, 127)})
		changed = x.decoder.process(msg);
	CHECK(!changed);
	for (int i = 0; i <= MAX_NPRN_ID; i++) CHECK_EQ(x.m->valuesNprn[i], -1);
}

TEST("Orestes-One protocol: SysEx with another manufacturer id is ignored") {
	Fixture x;
	rack::midi::Message m = bytes({0xF0, 0x00, 0x21, 0x45, 0x00, 0x01, 0x05, 0x40, 0x00, 0xF7});
	CHECK(!x.decoder.process(m));
	CHECK_EQ(x.m->valuesNprn[133], -1);
}

TEST("Orestes-One protocol: E1 commands set the matching request") {
	Fixture x;
	CHECK(x.decoder.process(sysex({0x01, 0x01})));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_NEXT));
	CHECK(x.decoder.process(sysex({0x01, 0x02})));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_PREV));
	CHECK(x.decoder.process(sysex({0x01, 0x04})));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_LIST_MODULES));
	CHECK(x.decoder.process(sysex({0x01, 0x05, 0x02, 0x2B})));
	CHECK(x.m->cmdResetParameter);
	CHECK_EQ(x.m->cmdResetParameterNPRN, 299);
	CHECK(x.decoder.process(sysex({0x01, 0x07})));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_APPLY));
	CHECK(x.decoder.process(sysex({0x01, 0x08})));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_APPLY_RACK_MAPPING));
	CHECK(x.decoder.process(sysex({0x01, 0x09})));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_VERSION_POLL));
	CHECK(!x.decoder.process(sysex({0x01, 0x0A})));
}

TEST("Orestes-One protocol: module select carries the module position as y then x strings") {
	Fixture x;
	rack::midi::Message m = sysex({0x01, 0x03});
	addString(m, "38380");
	addString(m, "1515");
	CHECK(x.decoder.process(m));
	CHECK(x.m->hasCommand(RSBATechModules::MappingModule::CMD_SELECT));
	CHECK_EQ(x.m->selectedModulePos().x, 1515.f);
	CHECK_EQ(x.m->selectedModulePos().y, 38380.f);
}

// Regression test. The bug it caught: R1: parseE1SysEx() checks only that the message has 7 bytes, then reads
// bytes 7 and 8 with at(); a shorter message throws std::out_of_range on the engine thread, which ends Rack.
TEST("Orestes-One protocol: a short packed NRPN or reset SysEx does not crash") {
	Fixture x;
	CHECK_EQ(test::runsWithoutCrash([&] { x.decoder.process(sysex({0x00, 0x01, 0x05})); }), "");
	CHECK_EQ(test::runsWithoutCrash([&] { x.decoder.process(sysex({0x01, 0x05})); }), "");
}

// Regression test. The bug it caught: R2: floatFromSysEx() trusts the length byte, reading past the end of a
// short message, and std::stof() throws on an empty or non-numeric string, which ends Rack.
TEST("Orestes-One protocol: a module select with a bad position does not crash") {
	Fixture x;
	CHECK_EQ(test::runsWithoutCrash([&] {
		rack::midi::Message m = sysex({0x01, 0x03});
		addString(m, "");
		addString(m, "");
		x.decoder.process(m);
	}), "");
	CHECK_EQ(test::runsWithoutCrash([&] {
		rack::midi::Message m = sysex({0x01, 0x03});
		addString(m, "ab");
		addString(m, "10");
		x.decoder.process(m);
	}), "");
}

// --- Outbound ---

TEST("Orestes-One protocol: a parameter value is sent as packed NRPN SysEx") {
	rack::midi::Output port;
	E1Link out(port, port);
	Recorder rec(port);
	out.sendValue(299, 16383, -1, false);
	out.flushValues(false);
	CHECK_EQ(rec.sent.size(), 1u);
	if (rec.sent.size() == 1)
		CHECK(rec.sent[0] == std::vector<uint8_t>({0xF0, 0x00, 0x7F, 0x7F, 0x00, 0x02, 0x2B, 0x7F, 0x7F, 0xF7}));
	// Unchanged, or equal to what the E1 last sent: not sent again unless forced
	out.sendValue(299, 16383, -1, false);
	out.sendValue(299, 5, 5, false);
	out.flushValues(false);
	CHECK_EQ(rec.sent.size(), 1u);
	out.sendValue(299, 16383, -1, true);
	out.flushValues(false);
	CHECK_EQ(rec.sent.size(), 2u);
}

// Regression test. The bug it caught: the E1 keeps about 15 SysEx messages for the preset's script while
// changeE1Module() runs, and drops the rest, so a module's later sliders stayed at 0.
TEST("Orestes-One protocol: a module change's values, or many at once, are one Lua command") {
	rack::midi::Output values, ctrl;
	E1Link out(values, ctrl);
	Recorder recValues(values), recCtrl(ctrl);
	out.sendValue(7, 8191, -1, true);
	out.sendValue(299, 0, -1, true);
	out.flushValues(true);
	out.flushValues(true); // nothing left to send
	CHECK_EQ(recValues.sent.size(), 0u);
	CHECK_EQ(recCtrl.sent.size(), 1u);
	if (recCtrl.sent.size() != 1) return;
	CHECK(sevenBitBody(recCtrl.sent[0]));
	CHECK_EQ(Recorder::lua(recCtrl.sent[0]),
	         std::string("for p,v in pairs({[7]=8191,[299]=0,}) do parameterMap.set(1,PT_VIRTUAL,p,v) end"));

	for (int i = 0; i < 8; i++) out.sendValue(i, 1, -1, true);
	out.flushValues(false);
	CHECK_EQ(recValues.sent.size(), 8u);
	CHECK_EQ(recCtrl.sent.size(), 1u);
	for (int i = 0; i < 9; i++) out.sendValue(i, 2, -1, true);
	out.flushValues(false);
	CHECK_EQ(recValues.sent.size(), 8u);
	CHECK_EQ(recCtrl.sent.size(), 2u);
}

TEST("Orestes-One protocol: the version reply is a Lua o1Version() call") {
	rack::midi::Output port;
	E1Link out(port, port);
	Recorder rec(port);
	out.sendVersion("2.1.10-abc1234");
	CHECK_EQ(rec.sent.size(), 1u);
	if (rec.sent.size() == 1) CHECK_EQ(Recorder::lua(rec.sent[0]), std::string("o1Version(\"2.1.10-abc1234\")"));
}

TEST("Orestes-One protocol: a control update is 7-bit SysEx with the E1 control id and JSON") {
	rack::midi::Output port;
	E1Link out(port, port);
	Recorder rec(port);
	out.sendControlUpdate(200, "Fr\xC3\xA9q \"A\"", "1.0 kHz");
	CHECK_EQ(rec.sent.size(), 1u);
	if (rec.sent.size() != 1) return;
	const std::vector<uint8_t>& b = rec.sent[0];
	CHECK(sevenBitBody(b));
	CHECK(std::vector<uint8_t>(b.begin(), b.begin() + 8) == std::vector<uint8_t>({0xF0, 0x00, 0x21, 0x45, 0x14, 0x07, 202 & 0x7F, 202 >> 7}));
	json_error_t error;
	std::string text(b.begin() + 8, b.end() - 1);
	json_t* j = json_loads(text.c_str(), 0, &error);
	CHECK(j != nullptr);
	if (!j) return;
	CHECK_EQ(std::string(json_string_value(json_object_get(j, "name"))), std::string("Fr\xC3\xA9q \"A\""));
	CHECK_EQ(std::string(json_string_value(json_object_get(json_object_get(j, "value"), "text"))), std::string("1.0 kHz"));
	json_decref(j);
}

TEST("Orestes-One protocol: Lua commands for module change and module list are 7-bit SysEx") {
	rack::midi::Output port;
	E1Link out(port, port);
	Recorder rec(port);
	std::array<std::string, MAX_PAGES> labels{{"Osc", "", "Filt\xC3\xA9r", "", "", ""}};
	out.beginModuleChange("", "VCO \xE2\x80\x93 Analog", rack::math::Vec(1515, 38380), 12, labels);
	out.endModuleChange();
	std::vector<RackMappedModuleListItem> list{{"Fundamental-VCO", "VCO", 38380, 1515}};
	out.sendModuleList(list);
	CHECK_EQ(rec.sent.size(), 7u);
	for (auto& b : rec.sent) {
		CHECK(sevenBitBody(b));
		CHECK(wellFormedLuaCall(Recorder::lua(b)));
	}
	if (rec.sent.size() != 7u) return;
	CHECK_EQ(Recorder::lua(rec.sent[0]), std::string("changeE1Module(\"VCO  Analog\", 38380, 1515, 12)"));
	CHECK_EQ(Recorder::lua(rec.sent[1]), std::string("changePageLabel(\"Osc\", 1)"));
	CHECK_EQ(Recorder::lua(rec.sent[2]), std::string("changePageLabel(\"Filtr\", 3)"));
	CHECK_EQ(Recorder::lua(rec.sent[3]), std::string("endChangeE1Module()"));
	CHECK_EQ(Recorder::lua(rec.sent[4]), std::string("startMML()"));
	CHECK_EQ(Recorder::lua(rec.sent[5]), std::string("mappedMI(\"VCO\", 38380, 1515)"));
	CHECK_EQ(Recorder::lua(rec.sent[6]), std::string("endMML()"));
}

// Regression test. The bug it caught: R3: changeE1Module(), changePageLabel() and mappedMI() put module names
// and page labels into a Lua "..." string with string::f() and no escaping, so a quote or backslash broke the
// command or ran other Lua on the E1.
TEST("Orestes-One protocol: quotes, backslashes and line breaks in names are escaped in Lua commands") {
	rack::midi::Output port;
	E1Link out(port, port);
	Recorder rec(port);
	std::array<std::string, MAX_PAGES> labels{{"Say \"hi\"", "back\\", "two\nlines", "", "", ""}};
	out.beginModuleChange("", "Mod \"X\"", rack::math::Vec(2, 1), 3, labels);
	std::vector<RackMappedModuleListItem> list{{"k", "dir\\", 1, 2}, {"k2", "123456789012345\"", 3, 4}};
	out.sendModuleList(list);
	for (auto& b : rec.sent) {
		std::string cmd = Recorder::lua(b);
		if (!wellFormedLuaCall(cmd)) test::fail(__FILE__, __LINE__, "not a well-formed Lua call: " + cmd);
	}
	CHECK_EQ(rec.sent.size(), 8u);
	if (rec.sent.size() != 8u) return;
	CHECK_EQ(Recorder::lua(rec.sent[0]), std::string("changeE1Module(\"Mod \\\"X\\\"\", 1, 2, 3)"));
	CHECK_EQ(Recorder::lua(rec.sent[1]), std::string("changePageLabel(\"Say \\\"hi\\\"\", 1)"));
	CHECK_EQ(Recorder::lua(rec.sent[2]), std::string("changePageLabel(\"back\\\\\", 2)"));
	CHECK_EQ(Recorder::lua(rec.sent[3]), std::string("changePageLabel(\"two lines\", 3)"));
	CHECK_EQ(Recorder::lua(rec.sent[5]), std::string("mappedMI(\"dir\\\\\", 1, 2)"));
	// The quote is the 16th character, so it is cut off before escaping rather than leaving a stray backslash.
	CHECK_EQ(Recorder::lua(rec.sent[6]), std::string("mappedMI(\"123456789012345\", 3, 4)"));
}

TEST("Orestes-One protocol: a page name is sent by itself, and an empty one as the preset's own name") {
	rack::midi::Output port;
	E1Link out(port, port);
	Recorder rec(port);
	out.sendPageLabel(0, "Say \"hi\"");
	out.sendPageLabel(2, "Filt\xC3\xA9r");
	out.sendPageLabel(5, "");
	CHECK_EQ(rec.sent.size(), 3u);
	if (rec.sent.size() != 3u) return;
	for (auto& b : rec.sent) CHECK(sevenBitBody(b));
	CHECK_EQ(Recorder::lua(rec.sent[0]), std::string("changePageLabel(\"Say \\\"hi\\\"\", 1)"));
	CHECK_EQ(Recorder::lua(rec.sent[1]), std::string("changePageLabel(\"Filtr\", 3)"));
	CHECK_EQ(Recorder::lua(rec.sent[2]), std::string("changePageLabel(\"Page 6\", 6)"));
}

// Counts jansson allocations that have not been freed.
static long liveJsonAllocs = 0;
static void* countingMalloc(size_t n) { liveJsonAllocs++; return std::malloc(n); }
static void countingFree(void* p) { if (p) liveJsonAllocs--; std::free(p); }

// Regression test. The bug it caught: R4: sendE1ControlUpdate() never frees the string from json_dumps() and
// never calls json_decref(rootJ), so every control update sent to the E1 leaks, on the engine thread.
TEST("Orestes-One protocol: a control update frees its JSON") {
	rack::midi::Output port;
	E1Link out(port, port);
	Recorder rec(port);
	json_malloc_t oldMalloc;
	json_free_t oldFree;
	json_get_alloc_funcs(&oldMalloc, &oldFree);
	liveJsonAllocs = 0;
	json_set_alloc_funcs(countingMalloc, countingFree);
	for (int i = 0; i < 100; i++) out.sendControlUpdate(i, "Cutoff", "440 Hz");
	json_set_alloc_funcs(oldMalloc, oldFree);
	CHECK_EQ(liveJsonAllocs, 0L);
}

} // namespace orestes_protocol

// --- The Electra One preset's layout ---
//
// Checks that automap's NRPNs fit the Electra One preset (until stage 8, e1_preset_cases.hpp).
// The preset (electra-one/preset.json) has 36 controls on each of pages 1-6. Control id N
// shows NRPN N - 2, and ids 1, 38, 75, 112, 149 and 186 are the pages' label groups, so the
// NRPNs it can show are 0-220 less 36, 73, 110, 147 and 184.
//
// Code review phase 7: docs/review/phase7-electra-one.md (finding E1).

namespace e1_preset {

inline bool e1PresetShows(int nprn) {
	return nprn >= 0 && nprn <= 220 && (nprn + 2) % 37 != 1;
}

// A module with 40 parameters, one more than fits on the preset's first page.
struct WideModule : rack::engine::Module {
	WideModule() {
		config(40, 0, 0, 0);
		for (int i = 0; i < 40; i++) configParam(i, 0.f, 1.f, 0.f, "P" + std::to_string(i));
	}
};

// Regression test. The bug it caught: E1 (phase 7): automap set NRPN = parameter index, so a module's 37th
// parameter got NRPN 36, which the E1 preset has no control for (and 223-299 landed on its module-grid and
// settings controls).
TEST("Orestes-One E1 preset: automap only gives NRPNs the preset has a control for") {
	test::ModuleFixture f("Fake");
	rack::plugin::Plugin plugin;
	rack::plugin::Model model;
	plugin.slug = plugin.name = "PluginW";
	model.slug = model.name = "Wide";
	model.plugin = &plugin;
	WideModule* target = new WideModule;
	target->model = &model;
	target->id = 9003; // fixed id: Rack's random ids need random::init()
	APP->engine->addModule(target);
	{
		std::unique_ptr<test::FakeModule> m(f.create<test::FakeModule>()); // automap is shared
		m->moduleBind(target, false, true);
		for (int i = 0; i < 40; i++) {
			int nprn = m->nprns[i].getNprn();
			if (!e1PresetShows(nprn))
				test::fail(__FILE__, __LINE__, "parameter " + std::to_string(i) + " got NRPN " + std::to_string(nprn) +
				                                   ", which has no control on the E1 preset");
		}
	} // the module goes first: it holds ParamHandles on the target
	APP->engine->removeModule(target);
	delete target;
}

} // namespace e1_preset
