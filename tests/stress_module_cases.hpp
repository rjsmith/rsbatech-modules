#pragma once
// Threading stress tests for the modules, shared by both. Built only by `make tsan` (STRESS_TESTS), under
// ThreadSanitizer, because each module .cpp can be compiled into the runner only once: test_orestes_persistence.cpp
// and test_pylades_persistence.cpp include this after the module source.
//
// They copy how Rack runs a module: the engine thread calls process() from Engine::stepBlock(), under the
// engine's shared lock, and the controller's values arrive there; the UI thread learns and clears slots, saves
// the patch (dataToJson(), autosave) and runs the widget's step (stepUi()). Code review phase 1 findings T1, T3,
// T7, T8 and T9 (docs/review/phase1-threading.md), fixed in stage 6: they should run without reports.
#include "test.hpp"
#include "module_fixture.hpp"

#include <atomic>
#include <functional>
#include <thread>

namespace stress {

// A module with as many parameters as a test asks for.
struct TargetModule : rack::engine::Module {
	explicit TargetModule(int params) {
		config(params, 0, 0, 0);
		for (int i = 0; i < params; i++) configParam(i, 0.f, 1.f, 0.f, "P" + std::to_string(i));
	}
};

// Runs a function in process(), so it runs on the engine thread under the engine's shared lock, as a controller
// message the module receives would.
struct FeederModule : rack::engine::Module {
	std::function<void()> fn;
	void process(const ProcessArgs& args) override { fn(); }
};

template <typename M>
struct Cases {
	static void uiWhileEngineRuns(const char* slug) {
		using MM = RSBATechModules::MappingModule;
		const int PARAMS = 40;
		test::ModuleFixture f(slug);
		rack::plugin::Plugin plugin;
		rack::plugin::Model model;
		plugin.slug = plugin.name = "PluginS";
		model.slug = model.name = "Target";
		model.plugin = &plugin;
		TargetModule* target = new TargetModule(PARAMS);
		target->model = &model;
		target->id = 9100; // fixed ids: Rack's random ids need random::init()
		APP->engine->addModule(target);
		M* m = f.create<M>();
		m->id = 9101;
		APP->engine->addModule(m);
		m->moduleBind(target, false, true);
		FeederModule* feeder = new FeederModule;
		feeder->model = &model;
		feeder->id = 9102;
		int step = 0;
		feeder->fn = [&] {
			// A new value on one of the first NRPNs each step, so process() maps and sends feedback
			m->onControllerValue(step % 50, (step * 37) % 16384);
			step++;
		};
		APP->engine->addModule(feeder);
		// A library entry for the target, with labels, for expMemApply() on the UI thread
		std::string pm;
		for (int i = 0; i < 20; i++) {
			if (i) pm += ",";
			pm += "{\"p\": " + std::to_string(i) + ", \"n\": " + std::to_string(i) +
			      ", \"nm\": 0, \"l\": \"Label " + std::to_string(i) + "\", \"o\": 0, \"s\": 0.0, \"m\": 0.0, \"x\": 1.0}";
		}
		std::string entry = "{\"ps\": \"PluginS\", \"ms\": \"Target\", \"am\": false, \"pn\": \"PluginS\", \"mn\": \"Target\", "
		                    "\"pm\": [" + pm + "], \"pl\": [\"\", \"\", \"\", \"\", \"\", \"\"]}";
		json_error_t error;
		json_t* entryJ = json_loads(entry.c_str(), 0, &error);
		m->midiMapJSONToMidiMap(entryJ);
		json_decref(entryJ);

		std::atomic<bool> running{true};
		rack::Context* context = rack::contextGet();
		std::thread engine([&] {
			rack::contextSet(context); // APP is per thread
			while (running) APP->engine->stepBlock(32);
		});
		for (int k = 0; k < 300; k++) {
			int id = k % 10;
			m->enableLearn(id); // T3: the next value is learned by stepUi()
			m->stepUi();
			m->learnParam(id, target->id, k % PARAMS);
			m->clearMap((k + 5) % 10, k % 2 == 0); // T8
			json_t* j = m->dataToJson(); // autosave
			json_decref(j);
			m->requestCommand(MM::CMD_RESEND_FEEDBACK | MM::CMD_VERSION_POLL); // T9
			m->requestSelect(rack::math::Vec(k, k));
			m->stepUi();
			if (k % 50 == 49) m->moduleBind(target, false, true);
			if (k % 25 == 12) m->expMemApply(target); // library apply: sets labels (T11)
			m->setSlotLabel(k % 10, "Label " + std::to_string(k)); // T11
			m->setPageLabel(k % 6, "Page " + std::to_string(k));
		}
		running = false;
		engine.join();
		APP->history->clear(); // its actions name these modules

		APP->engine->removeModule(feeder);
		APP->engine->removeModule(m);
		APP->engine->removeModule(target);
		delete feeder;
		delete m; // the module goes before the target: it holds ParamHandles on it
		delete target;
	}
};

template <typename M>
void registerStressTests(const std::string& name, const char* slug) {
	const char* n = (new std::string("stress: " + name + ": learning, clearing and saving on the UI thread while the engine runs the module"))->c_str();
	test::registry().push_back(test::Case{n, nullptr, [=] { Cases<M>::uiWhileEngineRuns(slug); }});
}

} // namespace stress
