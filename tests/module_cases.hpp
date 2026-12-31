#pragma once
// Checks that each real module still needs on its own, now that their shared logic is tested once against
// FakeModule (test_mapping_module.cpp): the keys it saves in a patch, and that a new module's saved state
// doesn't depend on leftover memory (its own transport fields included). test_orestes_module.cpp and
// test_pylades_module.cpp call registerModuleTests<ModuleType>().
//
// Until stage 8 these were two of the parity tests (phase 4: docs/review/phase4-parity.md).
#include "test.hpp"
#include "module_fixture.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

namespace module_cases {

// Patch keys that both modules save, as of 5376ba8. A refactoring that shares the
// persistence code must keep these (old patches use them).
inline std::vector<std::string> sharedKeys() {
	return {"autosaveMidiMapLibrary", "clearMapsOnLoad", "locked", "mappingIndicatorHidden", "maps",
	        "midiIgnoreDevices", "midiMapLibraryFilename", "midiResendPeriodically", "overlayEnabled", "pageLabels",
	        "panelTheme", "processDivision", "rackMapping", "scrollToModule", "textScrolling"};
}

inline std::string join(std::vector<std::string> v) {
	std::sort(v.begin(), v.end());
	std::string s;
	for (auto& k : v) s += k + " ";
	return s;
}

inline std::vector<std::string> keysOf(json_t* obj) {
	std::vector<std::string> keys;
	const char* key;
	json_t* value;
	json_object_foreach(obj, key, value) keys.push_back(key);
	return keys;
}

// Constructs a module in memory pre-filled with `fill`, so a member that the constructor
// leaves uninitialised shows up as a difference between fills.
template <typename M>
M* constructIn(unsigned char fill, test::ModuleFixture& f) {
	void* mem = ::operator new(sizeof(M));
	std::memset(mem, fill, sizeof(M));
	M* m = new (mem) M;
	m->model = f.model;
	return m;
}

template <typename M>
void destroy(M* m) {
	m->~M();
	::operator delete(m);
}

template <typename M>
std::string savedState(unsigned char fill, const char* slug) {
	test::ModuleFixture f(slug);
	M* m = constructIn<M>(fill, f);
	json_t* j = m->dataToJson();
	char* s = json_dumps(j, JSON_SORT_KEYS);
	std::string out = s ? s : "";
	std::free(s);
	json_decref(j);
	destroy(m);
	return out;
}

template <typename M>
void savesSharedKeys(const char* slug, const std::vector<std::string>& transportKeys) {
	test::ModuleFixture f(slug);
	std::unique_ptr<M> m(f.create<M>());
	json_t* j = m->dataToJson();
	std::vector<std::string> expected = sharedKeys();
	for (auto& k : transportKeys) expected.push_back(k);
	CHECK_EQ(join(keysOf(j)), join(expected));
	json_decref(j);
}

template <typename M>
void newModuleStateIsInitialised(const char* slug) {
	std::string zero = savedState<M>(0x00, slug);
	std::string ones = savedState<M>(0xFF, slug);
	if (zero != ones) test::fail(__FILE__, __LINE__, "saved state differs:\n          0x00: " + zero + "\n          0xFF: " + ones);
}

template <typename M>
void registerModuleTests(const std::string& n, const char* slug, std::vector<std::string> transportKeys) {
	auto reg = [&](const std::string& what, std::function<void()> fn) {
		std::string* name = new std::string(n + ": " + what); // lives for the whole run
		test::registry().push_back(test::Case{name->c_str(), nullptr, fn});
	};
	reg("saves the shared patch keys plus its transport's own", [=] { savesSharedKeys<M>(slug, transportKeys); });
	// Regression test. The bug it caught: Q3 (phase 4): Pylades left "receiving" and "sending" uninitialised.
	reg("a new module's saved state doesn't depend on leftover memory", [=] { newModuleStateIsInitialised<M>(slug); });
}

} // namespace module_cases
