// MemModule / MemParam (src/RSBATechModules.hpp): one stored module mapping in the library.
#include "test.hpp"
#include "RSBATechModules.hpp"

using namespace RSBATechModules;

TEST("MemParam: defaults mark the param as unmapped") {
	MemParam p;
	CHECK_EQ(p.paramId, -1);
	CHECK_EQ(p.nprn, -1);
	CHECK_EQ(p.moduleId, (int64_t)-1);
	CHECK_EQ(p.min, 0.f);
	CHECK_EQ(p.max, 1.f);
	CHECK_EQ(p.label, std::string(""));
}

TEST("MemModule: page labels start empty") {
	MemModule m;
	for (int i = 0; i < MAX_PAGES; i++) CHECK(m.pageLabels[i].empty());
}

TEST("MemModule: reset() empties the param map") {
	MemModule m;
	m.paramMap.push_back(new MemParam);
	m.paramMap.push_back(new MemParam);

	m.reset();
	CHECK(m.paramMap.empty());
}

// Regression test. The bug it caught: reset() runs `for (auto it : pageLabels) it.clear();`, which clears
// copies. Effect: loading a patch with no rackMapping.pageLabels keeps the previous rack page labels.
TEST("MemModule: reset() clears the page labels") {
	MemModule m;
	m.pageLabels[0] = "Osc";
	m.pageLabels[5] = "Filter";

	m.reset();
	CHECK(m.pageLabels[0].empty());
	CHECK(m.pageLabels[5].empty());
}
