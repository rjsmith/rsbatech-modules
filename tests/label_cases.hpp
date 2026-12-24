#pragma once
// Slot and page label edits, for both modules: undo, the character-based cut, and that a mapped slot stays
// mapped. Included by test_orestes_persistence.cpp and test_pylades_persistence.cpp after the module source.
//
// Also the slot menu items (src/RSBATechModulesWidget.hpp), which find their module again by id (M5,
// docs/review/phase5-memory.md).
//
// Code review findings U4 (docs/review/phase6-ui-build.md) and T11 (docs/review/phase1-threading.md).
#include "test.hpp"
#include "module_fixture.hpp"
#include "../src/components/MenuLabelEx.hpp"
#include "../src/components/SubMenuSlider.hpp"
#include "../src/RSBATechModulesWidget.hpp"

#include <algorithm>

namespace labels {

struct TargetModule : rack::engine::Module {
	TargetModule() {
		config(4, 0, 0, 0);
		for (int i = 0; i < 4; i++) configParam(i, 0.f, 1.f, 0.f, "P" + std::to_string(i));
	}
};

// A module in the engine (undo finds it there by id), with slot 0 mapped to the target's parameter 3.
template <typename M>
struct InEngine {
	test::ModuleFixture f;
	rack::plugin::Plugin plugin;
	rack::plugin::Model model;
	TargetModule* target;
	M* m;

	explicit InEngine(const char* slug) : f(slug) {
		plugin.slug = plugin.name = "PluginT";
		model.slug = model.name = "Target";
		model.plugin = &plugin;
		target = new TargetModule;
		target->model = &model;
		target->id = 9200; // fixed ids: Rack's random ids need random::init()
		APP->engine->addModule(target);
		// Undo restores the module with Module::fromJson(), which looks its model up in Rack's plugin list
		f.plugin->models.push_back(f.model);
		rack::plugin::plugins.push_back(f.plugin);
		m = f.create<M>();
		m->id = 9201;
		APP->engine->addModule(m);
		m->learnParam(0, target->id, 3);
		APP->history->clear();
	}

	~InEngine() {
		APP->history->clear(); // its actions name these modules
		APP->engine->removeModule(m);
		APP->engine->removeModule(target);
		delete m; // before the target: it holds a ParamHandle on it
		delete target;
		auto& ps = rack::plugin::plugins;
		ps.erase(std::remove(ps.begin(), ps.end(), f.plugin), ps.end());
		f.plugin->models.clear(); // the fixture deletes its model itself
	}
};

template <typename M>
struct Cases {
	static void slotLabelUndo(const char* slug) {
		InEngine<M> x(slug);
		x.m->setSlotLabel(0, "Cutoff");
		CHECK_EQ(x.m->textLabel[0], std::string("Cutoff"));
		x.m->setSlotLabel(0, "Cutoff"); // unchanged: no undo step
		CHECK(APP->history->canUndo());
		APP->history->undo();
		CHECK_EQ(x.m->textLabel[0], std::string(""));
		CHECK(!APP->history->canUndo());
		APP->history->redo();
		CHECK_EQ(x.m->textLabel[0], std::string("Cutoff"));
	}

	static void slotLabelKeepsMapping(const char* slug) {
		InEngine<M> x(slug);
		x.m->setSlotLabel(0, "Cutoff");
		CHECK_EQ(x.m->paramHandles[0].moduleId, x.target->id);
		CHECK_EQ(x.m->paramHandles[0].paramId, 3);
		CHECK(x.m->paramHandles[0].module == x.target);
	}

	static void pageLabelUndoAndCut(const char* slug) {
		InEngine<M> x(slug);
		std::string twentyFive;
		for (int i = 0; i < 25; i++) twentyFive += "\xc3\xa9";
		x.m->setPageLabel(1, twentyFive);
		CHECK_EQ(x.m->pageLabels[1], twentyFive.substr(0, 40)); // 20 characters, 2 bytes each
		APP->history->undo();
		CHECK_EQ(x.m->pageLabels[1], std::string(""));
		APP->history->redo();
		CHECK_EQ(x.m->pageLabels[1].size(), (size_t)40);
	}

	static void menuItemOutlivesModule(const char* slug) {
		InEngine<M> x(slug);
		M* other = x.f.template create<M>();
		other->id = 9202;
		APP->engine->addModule(other);
		RSBATechModules::MinSlider::MinQuantity q;
		q.p = RSBATechModules::SlotParam(other, 0);
		RSBATechModules::ScalingOutputLabel label;
		label.p = RSBATechModules::SlotParam(other, 0);
		q.setValue(0.25f);
		CHECK_EQ(other->rackParam[0].getMin(), 0.25f);
		CHECK_EQ(q.getValue(), 0.25f);
		label.step();
		CHECK(!label.rightText.empty());

		APP->engine->removeModule(other);
		delete other;
		label.rightText = "";
		q.setValue(0.5f); // no module: nothing happens
		CHECK_EQ(q.getValue(), 0.f);
		label.step();
		CHECK_EQ(label.rightText, std::string(""));
	}
};

inline const char* name(const std::string& moduleName, const std::string& what) {
	return (new std::string(moduleName + ": " + what))->c_str();
}

template <typename M>
void registerLabelTests(const std::string& n, const char* slug) {
	auto reg = [&](const std::string& what, void (*fn)(const char*)) {
		test::registry().push_back(test::Case{name(n, what), nullptr, [=] { fn(slug); }});
	};
	// Regression tests. The bug they caught (U4, phase 6): label edits had no undo step, and page labels were
	// cut to 20 bytes.
	reg("a slot label edit is one undo step", &Cases<M>::slotLabelUndo);
	reg("a page label is cut to 20 characters, as one undo step", &Cases<M>::pageLabelUndoAndCut);
	// T11 (phase 1): the label is changed while the slot is unmapped, and the slot is mapped again after.
	reg("a slot label edit keeps the slot's mapping", &Cases<M>::slotLabelKeepsMapping);
	// M5 (phase 5): a menu item read its slot through a pointer into the module, after the module was deleted.
	reg("a slot menu item does nothing once its module is gone", &Cases<M>::menuItemOutlivesModule);
}

} // namespace labels
