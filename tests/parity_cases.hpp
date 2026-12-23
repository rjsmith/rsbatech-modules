#pragma once
// Parity tests: the same checks run on OrestesOneModule and PyladesModule, which are near-copies
// that differ only in transport. Each module's test file includes its module's .cpp, defines a
// traits struct for the transport-specific parts, and calls registerParityTests<M, Traits>().
//
// Traits must provide:
//   static RackParam& param(M*, int id)            the module's mapped-parameter scaler
//   static bool receive(M*, int nprn, int value)   feed one controller value in, as process() does
//   static std::vector<std::string> transportKeys() patch keys that only this module saves
//   static void enableSending(M*)                  turn the link to the controller on, if it can be off
//
// Code review phase 4: docs/review/phase4-parity.md (findings Q1-Q4).
#include "test.hpp"
#include "module_fixture.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

namespace parity {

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

template <typename M, typename T>
struct Cases {
	static void savesSharedKeys(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		json_t* j = m->dataToJson();
		std::vector<std::string> expected = sharedKeys();
		for (auto& k : T::transportKeys()) expected.push_back(k);
		CHECK_EQ(join(keysOf(j)), join(expected));
		json_decref(j);
	}

	static void receivesValuesTheSameWay(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		CHECK(T::receive(m.get(), 5, 100));
		CHECK(!T::receive(m.get(), 5, 100));
		CHECK(T::receive(m.get(), 5, 101));
		CHECK(T::receive(m.get(), 299, 16383));
		CHECK(T::receive(m.get(), 0, 0));
		CHECK_EQ(m->valuesNprn[5], 101);
		CHECK_EQ(m->valuesNprn[299], 16383);
		CHECK_EQ(m->valuesNprn[0], 0);
		CHECK_EQ(m->valuesNprn[1], -1);
	}

	static void forgetsControllerValueAfterSending(const char* slug) {
		// Decision Q4 (phase 4): after sending a value, assume the controller's control has taken it
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		T::enableSending(m.get());
		CHECK(T::receive(m.get(), 5, 100));
		m->nprns[0].setNprn(5);
		m->nprns[0].setValue(200, false);
		CHECK_EQ(m->valuesNprn[5], -1);
	}

	static void learnsOnTheUiThread(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		CHECK_EQ(m->enableLearn(0), 0);
		CHECK(T::receive(m.get(), 5, 100));
		// The engine thread only records the request
		CHECK_EQ(m->nprns[0].getNprn(), -1);
		CHECK_EQ((int)m->learnNprnRequest, 5);
		m->stepUi();
		CHECK_EQ(m->nprns[0].getNprn(), 5);
		CHECK_EQ((int)m->learnNprnRequest, -1);
		CHECK(m->paramHandles[0].text.find(m->controlName(5)) != std::string::npos);
	}

	static void fullScaleIs14Bit(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		// After construction, and after a mapping is set up (set14bit), as expMemApply() does
		CHECK_EQ(T::param(m.get(), 0).getLimitMax(), 16383);
		m->nprns[0].set14bit(true);
		CHECK_EQ(T::param(m.get(), 0).getLimitMax(), 16383);
	}

	static void initializeResetsScrollToModule(const char* slug) {
		test::ModuleFixture f(slug);
		std::unique_ptr<M> m(f.create<M>());
		m->scrollToModule = true;
		m->onReset();
		CHECK(!m->scrollToModule);
	}

	static void newModuleStateIsInitialised(const char* slug) {
		std::string zero = savedState<M>(0x00, slug);
		std::string ones = savedState<M>(0xFF, slug);
		if (zero != ones) test::fail(__FILE__, __LINE__, "saved state differs:\n          0x00: " + zero + "\n          0xFF: " + ones);
	}
};

// Each *Bug argument is nullptr when the module is expected to pass, or the KNOWN_BUG reason.
template <typename M, typename T>
void registerParityTests(const std::string& n, const char* slug, const char* fullScaleBug, const char* scrollBug,
                         const char* uninitBug) {
	auto reg = [&](const std::string& what, const char* knownBug, void (*fn)(const char*)) {
		std::string* name = new std::string(n + " parity: " + what); // lives for the whole run
		test::registry().push_back(test::Case{name->c_str(), knownBug, [=] { fn(slug); }});
	};
	reg("saves the shared patch keys plus its transport's own", nullptr, &Cases<M, T>::savesSharedKeys);
	reg("controller values are received the same way", nullptr, &Cases<M, T>::receivesValuesTheSameWay);
	reg("after sending a value, the controller's last value is forgotten", nullptr, &Cases<M, T>::forgetsControllerValueAfterSending);
	// T3 (phase 1): learning changed the slot's strings on the engine thread, while autosave read them.
	reg("a controller value is learned on the UI thread", nullptr, &Cases<M, T>::learnsOnTheUiThread);
	reg("a mapped parameter's full scale is 14-bit (16383)", fullScaleBug, &Cases<M, T>::fullScaleIs14Bit);
	reg("Initialize resets scroll-to-module", scrollBug, &Cases<M, T>::initializeResetsScrollToModule);
	reg("a new module's saved state doesn't depend on leftover memory", uninitBug, &Cases<M, T>::newModuleStateIsInitialised);
}

} // namespace parity
