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
