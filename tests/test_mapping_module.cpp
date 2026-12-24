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
