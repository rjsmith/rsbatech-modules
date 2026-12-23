#pragma once
// Memory ownership tests shared by OrestesOneModule and PyladesModule. Each module's test file
// includes this after its module's .cpp and calls registerMemoryTests<ModuleType>("Name", "ModelSlug").
//
// Heap leaks are measured with malloc_zone_statistics() (macOS): the bytes in use before and after
// an operation, repeated or on a large library so a leak stands out from allocator noise. JSON
// leaks are counted exactly with jansson's json_set_alloc_funcs().
//
// Code review phase 5: docs/review/phase5-memory.md (findings M1-M3).
#include "test.hpp"
#include "module_fixture.hpp"
#include "persistence_cases.hpp"

#include <memory>
#ifdef __APPLE__
#include <malloc/malloc.h>
#endif

// The heap-size tests need the system allocator. AddressSanitizer and ThreadSanitizer replace it
// (ASan also holds freed memory in quarantine), so those builds leave the tests out.
#define MEMORY_HEAP_TESTS 1
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#undef MEMORY_HEAP_TESTS
#define MEMORY_HEAP_TESTS 0
#endif
#endif
#if !defined(__APPLE__)
#undef MEMORY_HEAP_TESTS
#define MEMORY_HEAP_TESTS 0
#endif

namespace memory {

using rack::system::join;

// Bytes currently allocated by this process, or 0 where that isn't available.
inline long heapInUse() {
#ifdef __APPLE__
	malloc_statistics_t s;
	malloc_zone_statistics(NULL, &s);
	return long(s.size_in_use);
#else
	return 0;
#endif
}

inline std::string factoryLibraryPath() {
	return join(join(REPO_ROOT, "presets"), "factory-midimap-library.json");
}

// Counts jansson allocations that have not been freed.
static long liveJson = 0;
static void* countingMalloc(size_t n) { liveJson++; return std::malloc(n); }
static void countingFree(void* p) { if (p) liveJson--; std::free(p); }

struct JsonCounter {
	json_malloc_t oldMalloc;
	json_free_t oldFree;
	JsonCounter() {
		json_get_alloc_funcs(&oldMalloc, &oldFree);
		liveJson = 0;
		json_set_alloc_funcs(countingMalloc, countingFree);
	}
	~JsonCounter() { json_set_alloc_funcs(oldMalloc, oldFree); }
};

// A module with some parameters, standing in for a mapped module in the rack.
struct DummyModule : rack::engine::Module {
	DummyModule() {
		config(4, 0, 0, 0);
		for (int i = 0; i < 4; i++) configParam(i, 0.f, 1.f, 0.f, "P" + std::to_string(i));
	}
};

struct DummyInRack {
	rack::plugin::Plugin plugin;
	rack::plugin::Model model;
	DummyModule* module;
	DummyInRack(int64_t id, const std::string& pluginSlug, const std::string& modelSlug) {
		plugin.slug = pluginSlug;
		plugin.name = pluginSlug;
		model.slug = modelSlug;
		model.name = modelSlug;
		model.plugin = &plugin;
		module = new DummyModule;
		module->model = &model;
		module->id = id; // Rack's random ids need random::init(), which the test runner doesn't call
		APP->engine->addModule(module);
	}
	~DummyInRack() {
		APP->engine->removeModule(module);
		delete module;
	}
};

template <typename M>
struct Cases {
	static void destroyFreesLibrary(const char* slug) {
		test::ModuleFixture f(slug);
		auto run = [&] {
			M* m = f.create<M>();
			CHECK(m->readMappingLibraryFile(factoryLibraryPath()));
			delete m;
		};
		run(); // warm up: first-time allocations in Rack and the C++ library
		long before = heapInUse();
		run();
		long leaked = heapInUse() - before;
		if (leaked > 256 * 1024)
			test::fail(__FILE__, __LINE__, "destroying a module with the factory library loaded leaked " +
			                                   std::to_string(leaked / 1024) + " KB");
	}

	static void reloadFreesOldLibrary(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		CHECK(m->readMappingLibraryFile(factoryLibraryPath()));
		CHECK(m->readMappingLibraryFile(factoryLibraryPath()));
		long before = heapInUse();
		for (int i = 0; i < 3; i++) CHECK(m->readMappingLibraryFile(factoryLibraryPath()));
		long leaked = heapInUse() - before;
		if (leaked > 256 * 1024)
			test::fail(__FILE__, __LINE__, "reloading the factory library 3 times leaked " + std::to_string(leaked / 1024) + " KB");
	}

	static void saveWithNothingMappedDoesNotLeak(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		m->expMemSave("Fundamental", "VCO", false);
		long before = heapInUse();
		for (int i = 0; i < 20000; i++) m->expMemSave("Fundamental", "VCO", false);
		long leaked = heapInUse() - before;
		CHECK_EQ(m->midiMap.size(), (size_t)0);
		if (leaked > 512 * 1024)
			test::fail(__FILE__, __LINE__, "20000 saves with nothing mapped leaked " + std::to_string(leaked / 1024) + " KB");
	}

	static void saveKeepsOnlyThatModule(const char* slug) {
		test::ModuleFixture f(slug);
		DummyInRack vco(9001, "PluginA", "VCO");
		DummyInRack lfo(9002, "PluginB", "LFO");
		M* m = f.create<M>();
		m->learnParam(0, vco.module->id, 0);
		m->learnParam(1, vco.module->id, 1);
		m->learnParam(2, lfo.module->id, 3);
		m->expMemSave("PluginA", "VCO", false);
		auto it = m->midiMap.find(std::make_pair(std::string("PluginA"), std::string("VCO")));
		CHECK(it != m->midiMap.end());
		if (it != m->midiMap.end()) {
			CHECK_EQ(it->second->paramMap.size(), (size_t)2);
			CHECK_EQ(it->second->moduleName, std::string("VCO"));
			CHECK_EQ(it->second->pluginName, std::string("PluginA"));
		}
		delete m; // before the dummies: it holds ParamHandles on them
	}

	static void jsonRoundTripFreesEverything(const char* slug) {
		test::ModuleFixture f(slug);
		std::string lib = join(f.userDir, "lib.json");
		f.writeFile(lib, persistence::libraryText());
		std::string patch = persistence::patchText(lib, persistence::rackParamText(5));
		std::unique_ptr<M> m(f.create<M>());
		{
			JsonCounter counter;
			json_error_t error;
			json_t* patchJ = json_loads(patch.c_str(), 0, &error);
			m->dataFromJson(patchJ);
			json_decref(patchJ);
			json_t* savedJ = m->dataToJson();
			json_decref(savedJ);
			m->expMemSaveLibrary();
			CHECK(m->readMappingLibraryFile(lib));
			CHECK_EQ(liveJson, 0L);
		}
	}
};

template <typename M>
void registerMemoryTests(const std::string& n, const char* slug) {
	auto reg = [&](const std::string& what, const char* knownBug, void (*fn)(const char*)) {
		std::string* name = new std::string(n + " memory: " + what); // lives for the whole run
		test::registry().push_back(test::Case{name->c_str(), knownBug, [=] { fn(slug); }});
	};
	reg("patch load/save and library save/load free all their JSON", nullptr, &Cases<M>::jsonRoundTripFreesEverything);
	reg("saving one module's mapping saves only that module's parameters", "M3: expMemSave() skips a slot only "
	    "if its plugin differs AND its module slug matches, so slots mapped to other modules are saved into "
	    "this module's library entry, and the entry takes the last such module's names.",
	    &Cases<M>::saveKeepsOnlyThatModule);
	if (!MEMORY_HEAP_TESTS) return;
	reg("reloading the library frees the old one", nullptr, &Cases<M>::reloadFreesOldLibrary);
	reg("destroying a module frees its mapping library", "M1: the destructor only removes the ParamHandles; "
	    "midiMap holds raw MemModule pointers and is never cleared, so the whole library (about 1.1 MB with "
	    "the factory library) leaks each time a module is deleted, or a patch is closed or loaded.",
	    &Cases<M>::destroyFreesLibrary);
	reg("saving with nothing mapped does not leak", "M2: expMemSave() allocates the MemModule first and "
	    "returns early, without deleting it, when no parameter is mapped.",
	    &Cases<M>::saveWithNothingMappedDoesNotLeak);
}

} // namespace memory
