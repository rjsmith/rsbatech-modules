#pragma once
// Save/load tests shared by OrestesOneModule and PyladesModule, whose persistence code is the
// same apart from whitespace. Each module's test file includes its module's .cpp (unchanged)
// and calls registerPersistenceTests<ModuleType>("Name", "ModelSlug").
//
// Code review phase 2: docs/review/phase2-persistence.md (findings P1-P9).
#include "test.hpp"
#include "module_fixture.hpp"

#include <chrono>
#include <memory>

namespace persistence {

using rack::system::join;

// A mapping library with two module entries, in the format the modules write.
inline std::string libraryText(const std::string& extraEntry = "") {
	return R"({"plugin": "RSBATechModules", "data": {"midiMap": [
		{"ps": "Fundamental", "ms": "VCO", "am": false, "pn": "VCV", "mn": "VCO",
		 "pm": [{"p": 0, "n": 1, "nm": 0, "l": "Freq", "o": 0, "s": 0.0, "m": 0.0, "x": 1.0},
		        {"p": 2, "n": 2, "nm": 1, "l": "PW", "o": 1, "s": 0.5, "m": 0.25, "x": 0.75}],
		 "pl": ["Osc", "", "", "", "", ""]},
		{"ps": "Befaco", "ms": "Rampage", "am": true, "pn": "Befaco", "mn": "Rampage",
		 "pm": [{"p": 4, "n": 10, "nm": 0, "l": "Rise", "o": 0, "s": 0.0, "m": 0.0, "x": 1.0}],
		 "pl": ["", "", "", "", "", ""]})" + extraEntry + R"(]}})";
}

// A library entry with every field, for adding to a library.
inline std::string entryText(const std::string& moduleSlug, const std::string& omit = "") {
	std::string pm = std::string(R"({"p": 1, "n": 3, "nm": 0, )") + (omit == "l" ? "" : R"("l": "X", )") + R"("o": 0, "s": 0.0, "m": 0.0, "x": 1.0})";
	std::string e = R"({"ps": "Test", "ms": ")" + moduleSlug + R"(", "am": false, )";
	if (omit != "pn") e += R"("pn": "Test", )";
	if (omit != "mn") e += R"("mn": "M", )";
	return e + R"("pm": [)" + pm + "]}";
}

inline json_t* parse(const std::string& text) {
	json_error_t error;
	json_t* j = json_loads(text.c_str(), 0, &error);
	if (!j) std::printf("      (test fixture JSON error: %s line %d)\n", error.text, error.line);
	return j;
}

// A patch's module "data", as dataToJson() writes it. The OSC fields are Pylades' (sockets off);
// Orestes-One ignores them.
const char* const OSC_FIELDS = R"("receiving": false, "sending": false, "ip": "localhost", "txPort": "8880", "rxPort": "8881")";

inline std::string patchText(const std::string& libraryPath, const std::string& rackMappingParams, const std::string& extra = "") {
	return std::string("{") + OSC_FIELDS + R"(,
	           "maps": [{"nprn": 5, "nprnMode": 2, "moduleId": 4242, "paramId": 3, "label": "Cutoff",
	                     "midiOptions": 1, "slew": 0.5, "min": 0.1, "max": 0.9, "clockMode": 0, "clockSource": 0}],
	           "pageLabels": ["Filter", "Env", "", "", "", "Out"],
	           "rackMapping": {"paramMap": [)" + rackMappingParams + R"(], "pageLabels": ["Rack", "", "", "", "", ""]},
	           "midiMapLibraryFilename": ")" + libraryPath + R"(", "autosaveMidiMapLibrary": true)" + extra + "}";
}

inline std::string rackParamText(int nprn, const std::string& label = R"("label": "Vol", )") {
	return R"({"paramId": 1, "nprn": )" + std::to_string(nprn) + R"(, "nprnMode": 0, )" + label +
	       R"("midiOptions": 0, "slew": 0.0, "min": 0.0, "max": 1.0, "moduleId": 777})";
}

template <typename M>
json_t* libraryJson(M* m) {
	return m->library->entriesToJson();
}

template <typename M>
bool hasModule(M* m, const std::string& plugin, const std::string& module) {
	return m->library->find(plugin, module) != nullptr;
}

template <typename M>
struct Cases {
	static void roundTripPatch(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		fx.writeFile(lib, libraryText());
		json_t* patchJ = parse(patchText(lib, rackParamText(7)));

		std::unique_ptr<M> a(fx.create<M>());
		a->dataFromJson(patchJ);
		a->loadLibraryIfNeeded(); // what the widget's step() does next
		CHECK_EQ(a->nprns[0].getNprn(), 5);
		CHECK_EQ(a->textLabel[0], std::string("Cutoff"));
		CHECK_EQ(a->pageLabels[0], std::string("Filter"));
		CHECK_EQ(a->pageLabels[5], std::string("Out"));
		CHECK_EQ(a->rackMapping.paramMap.size(), (size_t)1);
		CHECK_EQ(a->rackMapping.pageLabels[0], std::string("Rack"));
		CHECK_EQ(a->midiMapLibraryFilename, lib);
		CHECK_EQ(a->library->entries.size(), (size_t)2);

		// Saving and loading again gives the same JSON. Delete the first module before loading:
		// Rack allows one ParamHandle per param, so a live module would keep the mapping.
		json_t* savedJ = a->dataToJson();
		a.reset();
		std::unique_ptr<M> b(fx.create<M>());
		b->dataFromJson(savedJ);
		json_t* resavedJ = b->dataToJson();
		CHECK(json_equal(savedJ, resavedJ));
		json_decref(resavedJ);
		json_decref(savedJ);
		json_decref(patchJ);
	}

	static void rackMappingNprn299(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		fx.writeFile(lib, libraryText());
		json_t* patchJ = parse(patchText(lib, rackParamText(299)));

		std::unique_ptr<M> a(fx.create<M>());
		a->dataFromJson(patchJ);
		CHECK_EQ(a->rackMapping.paramMap.size(), (size_t)1); // accepted on load
		json_t* savedJ = a->dataToJson();
		json_t* paramMapJ = json_object_get(json_object_get(savedJ, "rackMapping"), "paramMap");
		CHECK_EQ(json_array_size(paramMapJ), (size_t)1); // and should be saved again
		json_decref(savedJ);
		json_decref(patchJ);
	}

	static void roundTripLibrary(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		std::string copy = join(fx.userDir, "copy.json");
		fx.writeFile(lib, libraryText());

		std::unique_ptr<M> a(fx.create<M>());
		CHECK(a->readMappingLibraryFile(lib));
		CHECK(a->saveMappingLibraryFile(copy));
		std::unique_ptr<M> b(fx.create<M>());
		CHECK(b->readMappingLibraryFile(copy));

		json_t* aJ = libraryJson(a.get());
		json_t* bJ = libraryJson(b.get());
		CHECK_EQ(json_array_size(aJ), (size_t)2);
		CHECK(json_equal(aJ, bJ));
		json_decref(aJ);
		json_decref(bJ);
	}

	static void factoryLibrary(const char* slug) {
		test::ModuleFixture fx(slug);
		json_t* factoryJ = parse(fx.readFile(join(REPO_ROOT, "presets", "factory-midimap-library.json")));
		size_t expected = json_array_size(json_object_get(json_object_get(factoryJ, "data"), "midiMap"));
		json_decref(factoryJ);

		std::unique_ptr<M> a(fx.create<M>());
		a->loadLibraryIfNeeded(); // a new module, with no library of its own and no default library yet
		CHECK(expected > 0);
		CHECK_EQ(a->library->entries.size(), expected);
		CHECK_EQ(a->midiMapLibraryFilename, fx.defaultLibraryPath());
		CHECK(rack::system::exists(fx.defaultLibraryPath()));
	}

	static void saveToMissingFolder(const char* slug) {
		test::ModuleFixture fx(slug);
		std::unique_ptr<M> a(fx.create<M>());
		CHECK(!a->saveMappingLibraryFile(join(fx.userDir, "no-such-folder", "lib.json")));
	}

	static void rejectsFileWithoutMidiMap(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		std::string preset = join(fx.userDir, "module-preset.vcvm");
		fx.writeFile(lib, libraryText());
		// A module preset saved from Rack's preset menu: right plugin, but no "midiMap".
		fx.writeFile(preset, R"({"plugin": "RSBATechModules", "model": "OrestesOne", "version": "2.1.10", "data": {"maps": []}})");

		std::unique_ptr<M> a(fx.create<M>());
		CHECK(a->readMappingLibraryFile(lib));
		CHECK(!a->readMappingLibraryFile(preset));
		CHECK_EQ(a->library->entries.size(), (size_t)2);
	}

	static void missingFieldsInLibraryEntry(const char* slug) {
		const char* fields[] = {"l", "pn", "mn"};
		for (const char* field : fields) {
			test::ModuleFixture fx(slug);
			std::string lib = join(fx.userDir, "lib.json");
			fx.writeFile(lib, libraryText("," + entryText("Broken", field)));
			std::string how = test::runsWithoutCrash([&] {
				std::unique_ptr<M> a(fx.create<M>());
				a->readMappingLibraryFile(lib);
			});
			if (!how.empty()) test::fail(__FILE__, __LINE__, std::string("entry without \"") + field + "\": " + how);
		}
	}

	static void missingOrWrongFieldsInPatch(const char* slug) {
		struct Case {
			const char* what;
			std::string json;
		};
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		fx.writeFile(lib, libraryText());
		Case cases[] = {
			{"rack mapping entry without \"label\"", patchText(lib, rackParamText(7, ""))},
			{"page label that is not a string", patchText(lib, "").replace(patchText(lib, "").find("\"Env\""), 5, "null")},
			{"midiMapLibraryFilename that is not a string",
			 std::string("{") + OSC_FIELDS + R"(, "midiMapLibraryFilename": 5})"},
			{"no \"ip\", \"txPort\" or \"rxPort\" (Pylades)", R"({"receiving": false, "sending": false})"},
		};
		for (const Case& c : cases) {
			std::string how = test::runsWithoutCrash([&] {
				json_t* j = parse(c.json);
				std::unique_ptr<M> a(fx.create<M>());
				a->dataFromJson(j);
			});
			if (!how.empty()) test::fail(__FILE__, __LINE__, std::string(c.what) + ": " + how);
		}
	}

	static void outOfRangeNprnInPatch(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		fx.writeFile(lib, libraryText());
		std::string patch = patchText(lib, "");
		patch.replace(patch.find(R"("nprn": 5)"), 9, R"("nprn": 100000000)"); // valid range is 0..299
		std::string how = test::runsWithoutCrash([&] {
			json_t* j = parse(patch);
			std::unique_ptr<M> a(fx.create<M>());
			a->dataFromJson(j);
			a->nprns[0].process(); // what processMappings() does for each mapped slot
		});
		if (!how.empty()) test::fail(__FILE__, __LINE__, "patch mapping with NRPN 100000000: " + how);
	}

	static void missingLibraryKeepsDefaultLibrary(const char* slug) {
		test::ModuleFixture fx(slug);
		// The user's own default library, with one mapping of their own.
		std::string userLibrary = R"({"plugin": "RSBATechModules", "data": {"midiMap": [)" + entryText("Mine") + "]}}";
		fx.writeFile(fx.defaultLibraryPath(), userLibrary);
		// A patch made on another computer: its library path does not exist here.
		json_t* patchJ = parse(patchText("/Users/someone-else/lib.json", ""));

		std::unique_ptr<M> a(fx.create<M>());
		a->dataFromJson(patchJ);
		a->loadLibraryIfNeeded();
		CHECK(fx.readFile(fx.defaultLibraryPath()) == userLibrary); // CHECK, not CHECK_EQ: the file is large
		CHECK(hasModule(a.get(), "Test", "Mine")); // the default library is the one in use
		a->expMemSaveLibrary(); // what the next mapping save, delete or import does
		json_t* savedJ = parse(fx.readFile(fx.defaultLibraryPath()));
		CHECK_EQ(json_array_size(json_object_get(json_object_get(savedJ, "data"), "midiMap")), (size_t)1); // still only "Mine"
		json_decref(savedJ);
		json_decref(patchJ);
	}

	static void brokenLibraryNotOverwritten(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		std::string broken = libraryText() + "  oops"; // a hand edit with a syntax error
		fx.writeFile(lib, broken);
		json_t* patchJ = parse(patchText(lib, ""));

		std::unique_ptr<M> a(fx.create<M>());
		a->dataFromJson(patchJ);
		a->loadLibraryIfNeeded();
		a->expMemSaveLibrary(); // what the next mapping save, delete or import does
		CHECK(fx.readFile(lib) == broken); // CHECK, not CHECK_EQ: the file is large
		json_decref(patchJ);
	}

	static void undoRestoresLibraryChange(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		fx.writeFile(lib, libraryText());
		json_t* patchJ = parse(patchText(lib, ""));
		std::unique_ptr<M> a(fx.create<M>());
		a->dataFromJson(patchJ);
		a->loadLibraryIfNeeded();

		// What "Delete" in the library menu does: delete the entry, then save the library.
		a->expMemDelete("Befaco", "Rampage");
		a->expMemSaveLibrary();
		CHECK(!hasModule(a.get(), "Befaco", "Rampage"));

		APP->history->undo();
		CHECK(hasModule(a.get(), "Befaco", "Rampage"));
		CHECK(fx.readFile(lib).find("\"Rampage\"") != std::string::npos); // and saved again
		APP->history->redo();
		CHECK(!hasModule(a.get(), "Befaco", "Rampage"));
		CHECK(fx.readFile(lib).find("\"Rampage\"") == std::string::npos);
		json_decref(patchJ);
	}

	static void twoInstancesShareLibrary(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		fx.writeFile(lib, libraryText());
		json_t* patchJ = parse(patchText(lib, ""));
		std::unique_ptr<M> a(fx.create<M>());
		std::unique_ptr<M> b(fx.create<M>());
		a->dataFromJson(patchJ);
		b->dataFromJson(patchJ);
		a->loadLibraryIfNeeded();
		b->loadLibraryIfNeeded();

		json_t* fromA = parse(entryText("FromA"));
		json_t* fromB = parse(entryText("FromB"));
		a->midiMapJSONToMidiMap(fromA);
		a->expMemSaveLibrary();
		b->midiMapJSONToMidiMap(fromB);
		b->expMemSaveLibrary();

		// The file has both. (A third module would get the same shared library, so read the file itself.)
		std::string saved = fx.readFile(lib);
		CHECK(saved.find("\"FromA\"") != std::string::npos);
		CHECK(saved.find("\"FromB\"") != std::string::npos);
		json_decref(fromA);
		json_decref(fromB);
		json_decref(patchJ);
	}

	// P5: with a shared library, Initialize and removing a module must not clear it for the other modules.
	static void initializeAndRemoveKeepSharedLibrary(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string lib = join(fx.userDir, "lib.json");
		fx.writeFile(lib, libraryText());
		json_t* patchJ = parse(patchText(lib, ""));
		std::unique_ptr<M> a(fx.create<M>());
		std::unique_ptr<M> b(fx.create<M>());
		std::unique_ptr<M> c(fx.create<M>());
		a->dataFromJson(patchJ);
		b->dataFromJson(patchJ);
		c->dataFromJson(patchJ);
		a->loadLibraryIfNeeded();
		b->loadLibraryIfNeeded();
		c->loadLibraryIfNeeded();
		a->onReset(); // Initialize
		b.reset(); // removed from the rack
		CHECK_EQ(c->library->entries.size(), (size_t)2);
		json_decref(patchJ);
	}

	// P8 (phase 2): dataFromJson() can run while Rack holds the engine lock, so it must not read the library.
	static void patchLoadLeavesLibraryForUiThread(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string factory = join(REPO_ROOT, "presets", "factory-midimap-library.json");
		json_t* patchJ = parse(patchText(factory, ""));
		std::unique_ptr<M> a(fx.create<M>());
		auto start = std::chrono::steady_clock::now();
		a->dataFromJson(patchJ);
		double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		CHECK_EQ(a->library->entries.size(), (size_t)0); // not read yet
		// Reading the factory library here took about 30 ms (phase 8); without it this is well under 1 ms.
		if (ms > 5.0) test::fail(__FILE__, __LINE__, "dataFromJson() took " + std::to_string(ms) + " ms");
		a->loadLibraryIfNeeded();
		CHECK(a->library->entries.size() > 0); // read on the UI thread
		CHECK_EQ(a->midiMapLibraryFilename, factory);
		json_decref(patchJ);
	}

	// P3 (phase 2): the user's default library is never saved over when it can't be read.
	static void brokenDefaultLibraryNotOverwritten(const char* slug) {
		test::ModuleFixture fx(slug);
		std::string broken = libraryText() + "  oops";
		fx.writeFile(fx.defaultLibraryPath(), broken);
		json_t* patchJ = parse(patchText("", ""));
		std::unique_ptr<M> a(fx.create<M>());
		a->dataFromJson(patchJ);
		a->loadLibraryIfNeeded();
		CHECK(a->library->entries.size() > 2); // the factory library, in memory
		CHECK_EQ(a->midiMapLibraryFilename, std::string("")); // with no file to save to
		a->expMemSaveLibrary(true);
		CHECK(fx.readFile(fx.defaultLibraryPath()) == broken);
		json_decref(patchJ);
	}
};

// Test names must outlive registration; they are built once per module and never freed.
inline const char* name(const std::string& moduleName, const std::string& what) {
	return (new std::string(moduleName + ": " + what))->c_str();
}

template <typename M>
void registerPersistenceTests(const std::string& n, const char* slug) {
	auto reg = [&](const std::string& what, const char* knownBug, void (*fn)(const char*)) {
		test::registry().push_back(test::Case{name(n, what), knownBug, [=] { fn(slug); }});
	};
	reg("patch state survives save and load", nullptr, &Cases<M>::roundTripPatch);
	reg("library file survives save and load", nullptr, &Cases<M>::roundTripLibrary);
	reg("factory library loads and is copied to the user's default library", nullptr, &Cases<M>::factoryLibrary);
	reg("saving a library into a missing folder fails cleanly", nullptr, &Cases<M>::saveToMissingFolder);
	reg("Initialize or removing a module leaves a shared library to the others", nullptr,
	    &Cases<M>::initializeAndRemoveKeepSharedLibrary);
	reg("loading a patch leaves reading the library to the UI thread", nullptr, &Cases<M>::patchLoadLeavesLibraryForUiThread);
	reg("a default library with a syntax error is not overwritten", nullptr, &Cases<M>::brokenDefaultLibraryNotOverwritten);

	// Regression test. The bug it caught (P6): dataToJson() keeps rack mappings with nprn < MAX_NPRN_ID (299), but
	// dataFromJson() accepts nprn <= 299, so a mapping on NRPN 299 is dropped at the next save.
	reg("a rack mapping on NRPN 299 is saved", nullptr,
	    &Cases<M>::rackMappingNprn299);
	// Regression test. The bug it caught (P2): loadMidiMapFromLibrary() only checked the "plugin" field, so
	// choosing a module preset (.vcvm) as a library emptied the library and returned success.
	reg("a file without a midiMap is rejected and the library kept", nullptr, &Cases<M>::rejectsFileWithoutMidiMap);
	// Regression test. The bug it caught (P1): midiMapJSONToMidiMap() assigns json_string_value() to std::string
	// without a check; a missing "l", "pn" or "mn" passes NULL and crashes.
	reg("a library entry with a missing field does not crash", nullptr,
	    &Cases<M>::missingFieldsInLibraryEntry);
	// Regression test. The bug it caught (P1): dataFromJson() assigns json_string_value() to std::string without a
	// check: rack mapping "label", page labels, midiMapLibraryFilename, and in Pylades "ip", "txPort" and
	// "rxPort".
	reg("a patch with a missing or wrong-typed field does not crash", nullptr,
	    &Cases<M>::missingOrWrongFieldsInPatch);
	// Regression test. The bug it caught (P7): dataFromJson() and expMemApply() pass the stored NRPN to setNprn()
	// unchecked; the NRPN adapter then indexes valuesNprn[300] and lastNPRNValues[300] with it.
	reg("an out-of-range NRPN in a patch is rejected", nullptr,
	    &Cases<M>::outOfRangeNprnInPatch);
	// Regression test. The bug it caught (P3): when the patch's library file couldn't be read,
	// createMappingLibraryFromFactory() saved the factory library over the user's default midimap-library.json,
	// without trying to load it first.
	reg("a patch whose library is missing leaves the user's default library alone", nullptr,
	    &Cases<M>::missingLibraryKeepsDefaultLibrary);
	// Regression test. The bug it caught (P3): the factory library was loaded in its place but the file name was
	// kept, so the next mapping save wrote the factory library over the user's file.
	reg("a library file with a syntax error is not overwritten", nullptr, &Cases<M>::brokenLibraryNotOverwritten);
	// Regression test. The bug it caught (P4): undo entries held only the library's file name, and the change had
	// already been saved to that file, so undo re-read the changed library.
	reg("undo restores a deleted module mapping", nullptr,
	    &Cases<M>::undoRestoresLibraryChange);
	// Regression test. The bug it caught (P5): each module kept its own copy of the library and rewrote the whole
	// file on save, so the last module to save won.
	reg("two modules sharing a library keep each other's changes", nullptr,
	    &Cases<M>::twoInstancesShareLibrary);
}

} // namespace persistence
