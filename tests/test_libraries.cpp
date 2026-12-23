// Checks on the mapping libraries in presets/: the factory library, the per-plugin exports and the
// empty starter library. They read the real files; no module code is involved.
//
// Code review phase 8: docs/review/phase8-libraries.md.
#include "test.hpp"

#include <rack.hpp>

#include "../src/RSBATechModules.hpp" // MAX_CHANNELS, MAX_NPRN_ID, MAX_PAGES, NPRNMODE

#include <map>
#include <regex>
#include <set>

#ifndef REPO_ROOT
#error "REPO_ROOT must be defined by tests/Makefile"
#endif

namespace {

const char* FACTORY = "factory-midimap-library.json";
const char* EMPTY = "empty-midimap-library.json";

std::string presetsDir() {
	return rack::system::join(REPO_ROOT, "presets");
}

// Every *.json file directly in presets/, by file name.
std::vector<std::string> libraryFiles() {
	std::vector<std::string> names;
	for (const std::string& path : rack::system::getEntries(presetsDir())) {
		std::string name = rack::system::getFilename(path);
		if (rack::system::isFile(path) && rack::system::getExtension(name) == ".json") names.push_back(name);
	}
	std::sort(names.begin(), names.end());
	return names;
}

bool isPerPluginFile(const std::string& name) {
	return name != FACTORY && name != EMPTY;
}

json_t* load(const std::string& name) {
	json_error_t error;
	json_t* j = json_load_file(rack::system::join(presetsDir(), name).c_str(), 0, &error);
	if (!j) std::printf("      (%s: %s line %d)\n", name.c_str(), error.text, error.line);
	return j;
}

json_t* midiMapOf(json_t* j) {
	return json_object_get(json_object_get(j, "data"), "midiMap");
}

std::string str(json_t* j, const char* key) {
	const char* s = json_string_value(json_object_get(j, key));
	return s ? s : "";
}

// The NRPNs both controller layouts have a control for: 0-220, less 36, 73, 110, 147 and 184 (the
// E1 preset's page label groups, and the gaps in the TouchOSC layout's group numbering).
bool controllersShow(int nprn) {
	return nprn >= 0 && nprn <= 220 && (nprn + 2) % 37 != 1;
}

// Version from a per-plugin file name, as numbers: "Venom-v2.14.5.json" -> {2, 14, 5}.
std::vector<int> versionOf(const std::string& name) {
	std::smatch m;
	std::vector<int> v;
	if (!std::regex_search(name, m, std::regex("-v?\\.?([0-9][0-9.]*[0-9])\\.json$"))) return v;
	std::string s = m[1];
	size_t start = 0;
	while (start <= s.size()) {
		size_t dot = s.find('.', start);
		if (dot == std::string::npos) dot = s.size();
		v.push_back(std::atoi(s.substr(start, dot - start).c_str()));
		start = dot + 1;
	}
	return v;
}

// Calls fn(file, entry) for every module entry of every library file.
void forEachEntry(std::function<void(const std::string&, json_t*)> fn) {
	for (const std::string& name : libraryFiles()) {
		json_t* j = load(name);
		if (!j) continue;
		size_t i;
		json_t* e;
		json_array_foreach(midiMapOf(j), i, e) fn(name, e);
		json_decref(j);
	}
}

// An entry's page labels as the loader reads them: six strings, "" where "pl" has none.
std::vector<std::string> pageLabels(json_t* e) {
	std::vector<std::string> labels(RSBATechModules::MAX_PAGES);
	size_t i;
	json_t* label;
	json_array_foreach(json_object_get(e, "pl"), i, label) {
		if (i < labels.size() && json_string_value(label)) labels[i] = json_string_value(label);
	}
	return labels;
}

std::string where(const std::string& file, json_t* e) {
	return file + " " + str(e, "ps") + "/" + str(e, "ms");
}

} // namespace

TEST("libraries: every file in presets/ parses as an RSBATechModules mapping library") {
	std::vector<std::string> names = libraryFiles();
	CHECK(names.size() > 2);
	CHECK(std::find(names.begin(), names.end(), FACTORY) != names.end());
	CHECK(std::find(names.begin(), names.end(), EMPTY) != names.end());
	for (const std::string& name : names) {
		json_t* j = load(name);
		if (!j) {
			test::fail(__FILE__, __LINE__, name + " does not parse");
			continue;
		}
		if (str(j, "plugin") != "RSBATechModules") test::fail(__FILE__, __LINE__, name + ": \"plugin\" is not RSBATechModules");
		if (!json_is_array(midiMapOf(j))) test::fail(__FILE__, __LINE__, name + ": no data.midiMap array");
		json_decref(j);
	}
}

TEST("libraries: every entry has the fields the loader reads, with usable values") {
	forEachEntry([](const std::string& file, json_t* e) {
		std::string at = where(file, e);
		auto bad = [&](const std::string& what) { test::fail(__FILE__, __LINE__, at + ": " + what); };
		for (const char* key : {"ps", "ms", "pn", "mn"})
			if (!json_is_string(json_object_get(e, key))) bad(std::string("\"") + key + "\" is not a string");
		if (!json_is_boolean(json_object_get(e, "am"))) bad("\"am\" is not a boolean");
		json_t* pl = json_object_get(e, "pl");
		if (pl) {
			if (!json_is_array(pl) || json_array_size(pl) > (size_t)RSBATechModules::MAX_PAGES) bad("\"pl\" is not an array of at most 6");
			size_t k;
			json_t* label;
			json_array_foreach(pl, k, label) if (!json_is_string(label)) bad("a page label is not a string");
		}
		json_t* pm = json_object_get(e, "pm");
		if (!json_is_array(pm)) return bad("\"pm\" is not an array");
		if (json_array_size(pm) > (size_t)RSBATechModules::MAX_CHANNELS) bad("more than 300 parameters");
		std::set<json_int_t> params;
		size_t i;
		json_t* p;
		json_array_foreach(pm, i, p) {
			std::string slot = " (pm[" + std::to_string(i) + "])";
			for (const char* key : {"p", "n", "nm", "o"})
				if (!json_is_integer(json_object_get(p, key))) bad(std::string("\"") + key + "\" is not an integer" + slot);
			for (const char* key : {"s", "m", "x"})
				if (!json_is_number(json_object_get(p, key))) bad(std::string("\"") + key + "\" is not a number" + slot);
			if (!json_is_string(json_object_get(p, "l"))) bad("\"l\" is not a string" + slot);
			json_int_t paramId = json_integer_value(json_object_get(p, "p"));
			json_int_t nprn = json_integer_value(json_object_get(p, "n"));
			json_int_t mode = json_integer_value(json_object_get(p, "nm"));
			double s = json_number_value(json_object_get(p, "s"));
			double lo = json_number_value(json_object_get(p, "m"));
			double hi = json_number_value(json_object_get(p, "x"));
			if (paramId < 0) bad("negative parameter id" + slot);
			if (!params.insert(paramId).second) bad("parameter " + std::to_string(paramId) + " is mapped twice" + slot);
			if (nprn < -1 || nprn > RSBATechModules::MAX_NPRN_ID) bad("NRPN " + std::to_string(nprn) + " out of range" + slot);
			if (mode < 0 || mode > (int)RSBATechModules::NPRNMODE::TOGGLE_VALUE) bad("unknown NRPN mode" + slot);
			if (!(0.0 <= lo && lo <= hi && hi <= 1.0)) bad("min/max not within 0 <= min <= max <= 1" + slot);
			if (!(0.0 <= s && s <= 1.0)) bad("slew not within 0-1" + slot);
		}
	});
}

TEST("libraries: no file maps the same module twice, and each per-plugin file holds one plugin") {
	for (const std::string& name : libraryFiles()) {
		json_t* j = load(name);
		if (!j) continue;
		std::set<std::pair<std::string, std::string>> modules;
		std::set<std::string> plugins;
		size_t i;
		json_t* e;
		json_array_foreach(midiMapOf(j), i, e) {
			if (!modules.insert({str(e, "ps"), str(e, "ms")}).second) test::fail(__FILE__, __LINE__, where(name, e) + " appears twice");
			plugins.insert(str(e, "ps"));
		}
		if (isPerPluginFile(name) && plugins.size() != 1)
			test::fail(__FILE__, __LINE__, name + " holds " + std::to_string(plugins.size()) + " plugins");
		json_decref(j);
	}
}

TEST("libraries: every NRPN in the factory library has a control on the E1 preset and the TouchOSC layout") {
	json_t* j = load(FACTORY);
	CHECK(j != nullptr);
	if (!j) return;
	size_t i, k;
	json_t *e, *p;
	json_array_foreach(midiMapOf(j), i, e) {
		json_array_foreach(json_object_get(e, "pm"), k, p) {
			int nprn = (int)json_integer_value(json_object_get(p, "n"));
			if (nprn >= 0 && !controllersShow(nprn))
				test::fail(__FILE__, __LINE__, where(FACTORY, e) + ": NRPN " + std::to_string(nprn) + " has no control");
		}
	}
	json_decref(j);
}

KNOWN_BUG("libraries: no factory library module shares one NRPN between two parameters",
          "L1: 10 modules have two parameters on one NRPN (Tapo, Airwin2Rack, Tides, MixMaster, WhistleWhileYouWork, "
          "SurgeXTFXFlanger, SurgeXTFXRingMod, VlippooBoxPlus, Noxious-Poly, Spank); the maintainer confirms these are "
          "mistakes. One knob moves both parameters, and the second has no control of its own.") {
	// Only the factory library is checked: older per-plugin files are history (MindMeldModular-v2.4.0.json
	// has a shared NRPN on MixMasterJr that v2.5.0 fixed).
	json_t* factory = load(FACTORY);
	CHECK(factory != nullptr);
	if (!factory) return;
	size_t i;
	json_t* e;
	json_array_foreach(midiMapOf(factory), i, e) {
		std::set<json_int_t> nprns;
		size_t k;
		json_t* p;
		json_array_foreach(json_object_get(e, "pm"), k, p) {
			json_int_t nprn = json_integer_value(json_object_get(p, "n"));
			if (nprn >= 0 && !nprns.insert(nprn).second)
				test::fail(__FILE__, __LINE__, where(FACTORY, e) + ": NRPN " + std::to_string(nprn) + " is on two parameters");
		}
	}
	json_decref(factory);
}

TEST("libraries: the factory library matches the newest per-plugin file of each plugin") {
	// Newest per-plugin file for each plugin slug.
	std::map<std::string, std::pair<std::vector<int>, std::string>> newest;
	for (const std::string& name : libraryFiles()) {
		if (!isPerPluginFile(name)) continue;
		json_t* j = load(name);
		if (!j) continue;
		std::string ps = str(json_array_get(midiMapOf(j), 0), "ps");
		std::vector<int> v = versionOf(name);
		if (!newest.count(ps) || newest[ps].first < v) newest[ps] = {v, name};
		json_decref(j);
	}
	json_t* factory = load(FACTORY);
	CHECK(factory != nullptr);
	if (!factory) return;
	std::map<std::pair<std::string, std::string>, json_t*> inFactory;
	size_t i;
	json_t* e;
	json_array_foreach(midiMapOf(factory), i, e) inFactory[{str(e, "ps"), str(e, "ms")}] = e;
	for (auto& it : newest) {
		const std::string& name = it.second.second;
		json_t* j = load(name);
		json_array_foreach(midiMapOf(j), i, e) {
			auto f = inFactory.find({str(e, "ps"), str(e, "ms")});
			if (f == inFactory.end())
				test::fail(__FILE__, __LINE__, where(name, e) + " is not in the factory library");
			else if (!json_equal(json_object_get(f->second, "pm"), json_object_get(e, "pm")) ||
			         pageLabels(f->second) != pageLabels(e))
				test::fail(__FILE__, __LINE__, where(name, e) + " differs from the factory library");
		}
		json_decref(j);
	}
	json_decref(factory);
}

KNOWN_BUG("libraries: every factory library module comes from a per-plugin file",
          "L4: VCV-Pro/Compressor was re-mapped directly in the factory library (ecaf85a) and is in no per-plugin file; VCV-Pro-v2.2.0.json has the other five VCV-Pro modules.") {
	std::set<std::pair<std::string, std::string>> exported;
	forEachEntry([&](const std::string& file, json_t* e) {
		if (isPerPluginFile(file)) exported.insert({str(e, "ps"), str(e, "ms")});
	});
	json_t* factory = load(FACTORY);
	if (!factory) return;
	size_t i;
	json_t* e;
	json_array_foreach(midiMapOf(factory), i, e) {
		if (!exported.count({str(e, "ps"), str(e, "ms")}))
			test::fail(__FILE__, __LINE__, where(FACTORY, e) + " is in no per-plugin file");
	}
	json_decref(factory);
}

KNOWN_BUG("libraries: per-plugin files are named <Plugin>-vX.Y.Z.json",
          "L5: 4msCompany-2.0.11.json has no \"v\", and HetrickCV-v.2.5.0.json has \"v.\".") {
	std::regex convention("^[A-Za-z0-9][A-Za-z0-9-]*-v[0-9]+(\\.[0-9]+)+\\.json$");
	for (const std::string& name : libraryFiles())
		if (isPerPluginFile(name) && !std::regex_match(name, convention))
			test::fail(__FILE__, __LINE__, name + " does not follow <Plugin>-vX.Y.Z.json");
}
