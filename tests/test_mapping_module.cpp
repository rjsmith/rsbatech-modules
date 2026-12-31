// The logic both modules share (src/mapping/MappingModule), tested once against FakeModule, which has no
// transport. Each module's own test file checks its transport and its saved keys.
#include "fake_module.hpp"
#include "persistence_cases.hpp"
#include "memory_cases.hpp"
#include "library_cases.hpp"
#include "label_cases.hpp"

#include <memory>

using test::FakeModule;

static int registered = (persistence::registerPersistenceTests<FakeModule>("MappingModule", "Fake"),
                         memory::registerMemoryTests<FakeModule>("MappingModule", "Fake"),
                         library::registerLibraryTests<FakeModule>("MappingModule", "Fake"),
                         labels::registerLabelTests<FakeModule>("MappingModule", "Fake"), 0);

// The checks below ran on both modules as parity tests (phase 4) until stage 8.

TEST("MappingModule: controller values are received, and a repeated value is not a change") {
	test::ModuleFixture f("Fake");
	std::unique_ptr<FakeModule> m(f.create<FakeModule>());
	CHECK(m->receive(5, 100));
	CHECK(!m->receive(5, 100));
	CHECK(m->receive(5, 101));
	CHECK(m->receive(299, 16383));
	CHECK(m->receive(0, 0));
	CHECK_EQ(m->valuesNprn[5], 101);
	CHECK_EQ(m->valuesNprn[299], 16383);
	CHECK_EQ(m->valuesNprn[0], 0);
	CHECK_EQ(m->valuesNprn[1], -1);
}

// Decision Q4 (phase 4): after sending a value, assume the controller's control has taken it.
TEST("MappingModule: after sending a value, the controller's last value is forgotten") {
	test::ModuleFixture f("Fake");
	std::unique_ptr<FakeModule> m(f.create<FakeModule>());
	CHECK(m->receive(5, 100));
	m->nprns[0].setNprn(5);
	m->nprns[0].setValue(200, false);
	CHECK_EQ(m->fakeLink.count("sendValue 5 200"), 1);
	CHECK_EQ(m->valuesNprn[5], -1);
}

TEST("MappingModule: a controller value is learned on the UI thread") {
	test::ModuleFixture f("Fake");
	std::unique_ptr<FakeModule> m(f.create<FakeModule>());
	CHECK_EQ(m->enableLearn(0), 0);
	CHECK(m->receive(5, 100));
	// The engine thread only records the request
	CHECK_EQ(m->nprns[0].getNprn(), -1);
	CHECK_EQ((int)m->learnNprnRequest, 5);
	m->stepUi();
	CHECK_EQ(m->nprns[0].getNprn(), 5);
	CHECK_EQ((int)m->learnNprnRequest, -1);
	CHECK(m->paramHandles[0].text.find(m->controlName(5)) != std::string::npos);
}

// Regression test. The bug it caught: Q2 (phase 4): Pylades' full scale was 16384.
TEST("MappingModule: a mapped parameter's full scale is 14-bit (16383)") {
	test::ModuleFixture f("Fake");
	std::unique_ptr<FakeModule> m(f.create<FakeModule>());
	// After construction, and after a mapping is set up (set14bit), as expMemApply() does
	CHECK_EQ(m->rackParam[0].getLimitMax(), 16383);
	m->nprns[0].set14bit(true);
	CHECK_EQ(m->rackParam[0].getLimitMax(), 16383);
}

// Regression test. The bug it caught: Q1 (phase 4): Orestes-One's Initialize left "scroll to module" on.
TEST("MappingModule: Initialize resets scroll-to-module") {
	test::ModuleFixture f("Fake");
	std::unique_ptr<FakeModule> m(f.create<FakeModule>());
	m->scrollToModule = true;
	m->onReset();
	CHECK(!m->scrollToModule);
}

TEST("MappingModule: a changed page name is sent once, also by undo, redo and clearing the mappings") {
	labels::InEngine<FakeModule> x("Fake");
	test::FakeLink& link = x.m->fakeLink;
	x.m->pageLabels[0] = "Loaded"; // as a patch does, before the widget's first step
	x.m->stepUi();
	CHECK_EQ(link.count("sendPageLabel"), 0);

	x.m->setPageLabel(1, "Env");
	x.m->stepUi();
	x.m->stepUi();
	CHECK_EQ(link.count("sendPageLabel"), 1);
	CHECK_EQ(link.calls.back(), std::string("sendPageLabel 1 Env"));
	APP->history->undo();
	x.m->stepUi();
	CHECK_EQ(link.count("sendPageLabel"), 2);
	CHECK_EQ(link.calls.back(), std::string("sendPageLabel 1 "));
	APP->history->redo();
	x.m->stepUi();
	CHECK_EQ(link.count("sendPageLabel"), 3);
	CHECK_EQ(link.calls.back(), std::string("sendPageLabel 1 Env"));

	link.calls.clear();
	x.m->clearMaps_WithLock();
	x.m->stepUi();
	CHECK_EQ(link.count("sendPageLabel"), 2);
	CHECK_EQ(link.count("sendPageLabel 0 "), 1);
	CHECK_EQ(link.count("sendPageLabel 1 "), 1);
}

TEST("MappingModule: applying a mapping sends its page names only with the module change") {
	labels::InEngine<FakeModule> x("Fake");
	test::FakeLink& link = x.m->fakeLink;
	x.m->stepUi();
	x.m->setPageLabel(0, "Mine");
	x.m->stepUi();
	link.calls.clear();

	json_t* entryJ = json_loads(R"({"ps": "PluginT", "ms": "Target", "am": false, "pn": "PluginT", "mn": "Target",
		"pm": [{"p": 0, "n": 0, "nm": 0, "l": "", "o": 0, "s": 0.0, "m": 0.0, "x": 1.0}],
		"pl": ["Osc", "", "", "", "", ""]})", 0, nullptr);
	x.m->midiMapJSONToMidiMap(entryJ);
	json_decref(entryJ);
	x.m->expMemApply(x.target);
	x.m->stepUi();
	CHECK_EQ(x.m->pageLabels[0], std::string("Osc"));
	CHECK_EQ(link.count("beginModuleChange"), 1);
	CHECK_EQ(link.count("sendPageLabel"), 0);

	x.m->rackMapping.paramMap.push_back(x.m->library->find("PluginT", "Target")->paramMap.front());
	x.m->rackMapping.paramMap.back().moduleId = x.target->id;
	x.m->rackMapping.pageLabels[0] = "Rack";
	x.m->expMemApplyRackMapping();
	x.m->stepUi();
	CHECK_EQ(x.m->pageLabels[0], std::string("Rack"));
	CHECK_EQ(link.count("beginModuleChange"), 2);
	CHECK_EQ(link.count("sendPageLabel"), 0);
}

// Regression test. The bug it caught: the count of values sent in a step was reset after each one, so
// MAX_FEEDBACK_PER_STEP had no effect.
TEST("MappingModule: a module change's values are spread over steps, and the end is sent after the last") {
	labels::InEngine<FakeModule> x("Fake");
	test::FakeLink& link = x.m->fakeLink;
	library::SizedModule big(70);
	big.model = &x.model;
	big.id = 9203;
	APP->engine->addModule(&big);
	std::string pm;
	for (int i = 0; i < 70; i++) {
		if (i) pm += ",";
		pm += rack::string::f("{\"p\": %d, \"n\": %d, \"nm\": 0, \"l\": \"\", \"o\": 0, \"s\": 0.0, \"m\": 0.0, \"x\": 1.0}", i, i);
	}
	std::string entry = R"({"ps": "PluginT", "ms": "Target", "am": false, "pn": "PluginT", "mn": "Target", "pm": [)" + pm +
	                    R"(], "pl": ["", "", "", "", "", ""]})";
	json_t* entryJ = json_loads(entry.c_str(), 0, nullptr);
	x.m->midiMapJSONToMidiMap(entryJ);
	json_decref(entryJ);
	x.m->expMemApply(&big);
	const int sent[] = {32, 64, 71}; // parameter 0 is sent twice
	for (int step = 0; step < 3; step++) {
		CHECK_EQ(link.count("endModuleChange"), 0);
		x.m->processMappings(0.f, true, false);
		CHECK_EQ(link.count("sendValue"), sent[step]);
		CHECK_EQ(link.count("flushValues"), step + 1);
		// A value that changes again during the change is sent again, and doesn't upset the end message
		if (step == 0) big.params[0].setValue(0.5f);
	}
	CHECK_EQ(link.calls.back(), std::string("endModuleChange"));
	APP->engine->removeModule(&big);
}

namespace {
// Maps the target's parameter `param` to `nprn` as its only library mapping, and applies it
void applyOne(labels::InEngine<FakeModule>& x, int param, int nprn) {
	std::string entry = rack::string::f(R"({"ps": "PluginT", "ms": "Target", "am": false, "pn": "PluginT", "mn": "Target",
		"pm": [{"p": 0, "n": -1, "nm": 0, "l": "", "o": 0, "s": 0.0, "m": 0.0, "x": 1.0},
		       {"p": %d, "n": %d, "nm": 0, "l": "", "o": 0, "s": 0.0, "m": 0.0, "x": 1.0}],
		"pl": ["", "", "", "", "", ""]})", param, nprn);
	json_t* entryJ = json_loads(entry.c_str(), 0, nullptr);
	x.m->midiMapJSONToMidiMap(entryJ);
	json_decref(entryJ);
	x.m->expMemApply(x.target);
}
// Runs process() for `seconds`, stepping the mappings each time
void run(FakeModule* m, float seconds) {
	rack::engine::Module::ProcessArgs args;
	args.sampleRate = 100.f;
	args.sampleTime = 0.01f;
	args.frame = 0;
	for (int i = 0; i < (int)(seconds * 100.f + 0.5f); i++) m->process(args);
}
} // namespace

// Regression test. The bug it caught: the last value the controller sent for the previous mapping was sent back
// to it after the parameter's own value, so the control moved to the wrong place.
TEST("MappingModule: a module change forgets the values the controller sent before it") {
	labels::InEngine<FakeModule> x("Fake");
	x.m->setProcessDivision(1);
	// As left by a value the link didn't send back, because it was the controller's own
	x.m->ts = 5;
	x.m->receive(7, 93);
	x.target->params[2].setValue(0.5f);
	applyOne(x, 2, 7);
	run(x.m, 0.1f);
	CHECK_EQ(x.target->params[2].getValue(), 0.5f);
	CHECK_EQ(x.m->fakeLink.count("sendValue 7 8191"), 1);
	CHECK_EQ(x.m->fakeLink.count("sendValue 7 "), 1);
	CHECK_EQ(x.m->fakeLink.count("endModuleChange"), 1);
}

// Regression test. The bug it caught: a control moved while the controller was resetting its controls to 0 sent a
// value near 0, which was set on the new module.
TEST("MappingModule: controller values are ignored until just after a module change") {
	labels::InEngine<FakeModule> x("Fake");
	x.m->setProcessDivision(1);
	x.target->params[2].setValue(0.5f);
	applyOne(x, 2, 7);
	CHECK(!x.m->receive(7, 12)); // while it changes
	run(x.m, 0.1f);
	CHECK(!x.m->receive(7, 14)); // just after
	CHECK_EQ(x.m->fakeLink.count("sendValue 7 8191"), 1);
	run(x.m, 0.3f);
	CHECK_EQ(x.target->params[2].getValue(), 0.5f);
	// The control gets its value back, once
	CHECK_EQ(x.m->fakeLink.count("sendValue 7 8191"), 2);
	// After that, the controller works as usual
	CHECK(x.m->receive(7, 16383));
	run(x.m, 0.02f);
	CHECK_EQ(x.target->params[2].getValue(), 1.f);
}
