#pragma once
// Checks that Orestes-One's output fits the Electra One preset's layout. Included by
// test_orestes_persistence.cpp after src/OrestesOne.cpp and memory_cases.hpp.
//
// The preset (electra-one/preset.json) has 36 controls on each of pages 1-6. Control id N
// shows NRPN N - 2, and ids 1, 38, 75, 112, 149 and 186 are the pages' label groups, so the
// NRPNs it can show are 0-220 less 36, 73, 110, 147 and 184.
//
// Code review phase 7: docs/review/phase7-electra-one.md (finding E1).
#include "test.hpp"
#include "module_fixture.hpp"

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
	test::ModuleFixture f("OrestesOne");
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
		std::unique_ptr<RSBATechModules::OrestesOne::OrestesOneModule> m(
			f.create<RSBATechModules::OrestesOne::OrestesOneModule>());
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
