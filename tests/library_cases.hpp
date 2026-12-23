#pragma once
// What the modules do with library entries that the shipped mapping libraries never contain, but a
// hand-edited or imported file can. Shared by both modules; included by test_orestes_persistence.cpp
// and test_pylades_persistence.cpp after the module source.
//
// Code review phase 8: docs/review/phase8-libraries.md (findings L2 and L3).
#include "test.hpp"
#include "module_fixture.hpp"

namespace library {

// A module with as many parameters as a test asks for.
struct SizedModule : rack::engine::Module {
	explicit SizedModule(int params) {
		config(params, 0, 0, 0);
		for (int i = 0; i < params; i++) configParam(i, 0.f, 1.f, 0.f, "P" + std::to_string(i));
	}
};

// One library entry for PluginL/<moduleSlug>: parameter p[i] on NRPN n[i].
inline std::string entryJson(const std::string& moduleSlug, const std::vector<std::pair<int, int>>& params) {
	std::string pm;
	for (size_t i = 0; i < params.size(); i++) {
		if (i) pm += ",";
		pm += "{\"p\": " + std::to_string(params[i].first) + ", \"n\": " + std::to_string(params[i].second) +
		      ", \"nm\": 0, \"l\": \"\", \"o\": 0, \"s\": 0.0, \"m\": 0.0, \"x\": 1.0}";
	}
	return "{\"ps\": \"PluginL\", \"ms\": \"" + moduleSlug + "\", \"am\": false, \"pn\": \"PluginL\", \"mn\": \"" +
	       moduleSlug + "\", \"pm\": [" + pm + "], \"pl\": [\"\", \"\", \"\", \"\", \"\", \"\"]}";
}

// Adds a SizedModule to the engine as PluginL/<slug>, loads `entry` into a new mapping module, applies it,
// then runs `after`. Everything happens in a forked child; returns how it ended ("" if normally).
template <typename M>
std::string applyInChild(const char* slug, const std::string& moduleSlug, int params, const std::string& entry,
                         std::function<void(M*)> after) {
	return test::runsWithoutCrash([&] {
		test::ModuleFixture f(slug);
		rack::plugin::Plugin plugin;
		rack::plugin::Model model;
		plugin.slug = plugin.name = "PluginL";
		model.slug = model.name = moduleSlug;
		model.plugin = &plugin;
		SizedModule* target = new SizedModule(params);
		target->model = &model;
		target->id = 9004; // fixed id: Rack's random ids need random::init()
		APP->engine->addModule(target);
		M* m = f.create<M>();
		json_error_t error;
		json_t* entryJ = json_loads(entry.c_str(), 0, &error);
		m->midiMapJSONToMidiMap(entryJ);
		json_decref(entryJ);
		m->expMemApply(target);
		after(m);
		// The child exits here; nothing is cleaned up, so a corrupted module can't hide the result.
	});
}

template <typename M>
struct Cases {
	static void tooManyParameters(const char* slug) {
		// MAX_CHANNELS is 300. An entry with 1000 parameters, none on an NRPN (so P7 does not come into it).
		std::vector<std::pair<int, int>> params;
		for (int i = 0; i < 1000; i++) params.push_back({i, -1});
		std::string how = applyInChild<M>(slug, "Huge", 1000, entryJson("Huge", params), [](M* m) {
			if (m->mapLen > RSBATechModules::MAX_CHANNELS) _exit(3);
		});
		if (!how.empty()) test::fail(__FILE__, __LINE__, "applying an entry with 1000 parameters: " + how);
	}

	static void parameterOutOfRange(const char* slug) {
		// The module has 2 parameters; the entry maps parameter 500 on NRPN 0. Parameter 0 is on no NRPN, so
		// processMappings() skips it.
		std::string how = applyInChild<M>(slug, "Small", 2, entryJson("Small", {{0, -1}, {500, 0}}), [](M* m) {
			for (int i = 0; i < RSBATechModules::MAX_CHANNELS; i++)
				if (m->paramHandles[i].paramId == 500) _exit(3);
			m->processMappings(1.f / 48000.f, true, true);
		});
		if (!how.empty()) test::fail(__FILE__, __LINE__, "entry mapping parameter 500 of a 2-parameter module: " + how);
	}

	static void feedbackWithoutWidgets(const char* slug) {
		// Parameter 0 on NRPN 3. The fixture has no APP->scene, so feedback that looks the module up in the
		// rack's widgets crashes; feedback that uses the engine's handle doesn't.
		std::string how = applyInChild<M>(slug, "Small", 2, entryJson("Small", {{0, 3}}), [](M* m) {
			if (m->paramHandles[0].module == nullptr) _exit(3);
			m->processMappings(1.f / 48000.f, true, true);
			m->sendFeedback(0);
		});
		if (!how.empty()) test::fail(__FILE__, __LINE__, "sending feedback for a mapped parameter: " + how);
	}

	static void automapScheme(const char* slug) {
		test::ModuleFixture f(slug);
		rack::plugin::Plugin plugin;
		rack::plugin::Model model;
		plugin.slug = plugin.name = "PluginL";
		model.slug = model.name = "Big";
		model.plugin = &plugin;
		SizedModule* target = new SizedModule(230);
		target->model = &model;
		target->id = 9005; // fixed id: Rack's random ids need random::init()
		APP->engine->addModule(target);
		{
			std::unique_ptr<M> m(f.create<M>());
			m->moduleBind(target, false, true);
			for (int i = 0; i < 230; i++) {
				int expected = i < 216 ? i + i / 36 : -1;
				if (m->nprns[i].getNprn() != expected)
					test::fail(__FILE__, __LINE__, "parameter " + std::to_string(i) + " got NRPN " +
					                                   std::to_string(m->nprns[i].getNprn()) + ", expected " + std::to_string(expected));
			}
		} // the module goes first: it holds ParamHandles on the target
		APP->engine->removeModule(target);
		delete target;
	}

	static void moduleListLeftToUi(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		m->requestCommand(RSBATechModules::MappingModule::CMD_LIST_MODULES);
		m->processCommands();
		CHECK(m->hasCommand(RSBATechModules::MappingModule::CMD_LIST_MODULES));
	}
};

inline const char* name(const std::string& moduleName, const std::string& what) {
	return (new std::string(moduleName + ": " + what))->c_str();
}

template <typename M>
void registerLibraryTests(const std::string& n, const char* slug) {
	auto reg = [&](const std::string& what, const char* knownBug, void (*fn)(const char*)) {
		test::registry().push_back(test::Case{name(n, what), knownBug, [=] { fn(slug); }});
	};
	// Regression test. The bug it caught (L2): expMemApply() gave every "pm" entry its own slot, with no stop at
	// MAX_CHANNELS (300), so slot 300 onwards wrote past paramHandles[], nprns[] and the other per-slot arrays.
	reg("a library entry with more than 300 parameters is applied safely", nullptr, &Cases<M>::tooManyParameters);
	// Regression test. The bug it caught (L3): expMemApply() mapped the entry's "p" without checking it against
	// the module's parameter count; processMappings() then read module->paramQuantities[p] past the end.
	reg("a library entry for a parameter the module doesn't have is skipped", nullptr, &Cases<M>::parameterOutOfRange);
	// Regression test. The bug it caught (T1, phase 1): feedback looked the mapped module up in the rack's
	// widgets (APP->scene) on the engine thread, while the UI thread changes them.
	reg("feedback for a mapped parameter doesn't read the rack's widgets", nullptr, &Cases<M>::feedbackWithoutWidgets);
	// T1, T7 (phase 1): the module list reads the rack's widgets and the library, so the engine thread
	// leaves it to stepUi() on the UI thread.
	reg("the engine thread leaves the module list to the UI thread", nullptr, &Cases<M>::moduleListLeftToUi);
	// Decision E1 (phase 7): automap uses only the NRPNs both controller layouts have a control for.
	reg("automap gives parameter i NRPN i + i/36, and none from parameter 216", nullptr, &Cases<M>::automapScheme);
}

} // namespace library
