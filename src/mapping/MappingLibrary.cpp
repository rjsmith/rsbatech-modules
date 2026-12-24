#include "MappingLibrary.hpp"
#include <osdialog.h>
#include <algorithm>
#include <cctype>

namespace RSBATechModules {

// The library of each file in use, by path. A library is freed with the last module that holds it.
static std::map<std::string, std::weak_ptr<MappingLibrary>>& openLibraries() {
	static std::map<std::string, std::weak_ptr<MappingLibrary>> libraries;
	return libraries;
}

std::shared_ptr<MappingLibrary> MappingLibrary::open(const std::string& path) {
	std::shared_ptr<MappingLibrary> library = openLibraries()[path].lock();
	if (library) return library;
	library = std::make_shared<MappingLibrary>();
	if (!library->readFile(path)) {
		openLibraries().erase(path);
		return nullptr;
	}
	openLibraries()[path] = library;
	return library;
}

void MappingLibrary::share(const std::string& path, const std::shared_ptr<MappingLibrary>& library) {
	openLibraries()[path] = library;
}

const MemModule* MappingLibrary::find(const std::string& pluginSlug, const std::string& moduleSlug) const {
	auto it = entries.find(MappingKey(pluginSlug, moduleSlug));
	return it == entries.end() ? nullptr : &it->second;
}

void MappingLibrary::erasePlugin(const std::string& pluginSlug) {
	for (auto it = entries.begin(); it != entries.end();) {
		if (it->first.first == pluginSlug) it = entries.erase(it);
		else ++it;
	}
}

bool MappingLibrary::addFromJson(json_t* midiMapJJ) {
	std::string pluginSlug = jsonString(json_object_get(midiMapJJ, "ps")); // pluginSlug
	std::string moduleSlug = jsonString(json_object_get(midiMapJJ, "ms")); // moduleSlug
	if (pluginSlug.empty() || moduleSlug.empty()) return false;

	MemModule a;
	a.pluginName = jsonString(json_object_get(midiMapJJ, "pn")); // pluginName
	a.moduleName = jsonString(json_object_get(midiMapJJ, "mn")); // moduleName
	json_t* autoMappedJ = json_object_get(midiMapJJ, "am"); // autoMapped
	a.autoMapped = autoMappedJ ? json_boolean_value(autoMappedJ) : false;
	json_t* paramMapJ = json_object_get(midiMapJJ, "pm"); // paramMap
	size_t j;
	json_t* paramMapJJ;
	json_array_foreach(paramMapJ, j, paramMapJJ) {
		MemParam p;
		p.paramId = json_integer_value(json_object_get(paramMapJJ, "p")); // paramId
		p.nprn = json_integer_value(json_object_get(paramMapJJ, "n")); // nprnId
		p.nprnMode = (NPRNMODE)json_integer_value(json_object_get(paramMapJJ, "nm")); // nprnMode
		p.label = jsonString(json_object_get(paramMapJJ, "l")); // label
		p.midiOptions = json_integer_value(json_object_get(paramMapJJ, "o")); // midiOptions
		json_t* slewJ = json_object_get(paramMapJJ, "s"); // slew
		if (slewJ) p.slew = json_real_value(slewJ);
		json_t* minJ = json_object_get(paramMapJJ, "m"); // min
		if (minJ) p.min = json_real_value(minJ);
		json_t* maxJ = json_object_get(paramMapJJ, "x"); // max
		if (maxJ) p.max = json_real_value(maxJ);
		a.paramMap.push_back(p);
	}
	json_t* pageLabelsJ = json_object_get(midiMapJJ, "pl");
	json_t* pageLabelJ;
	size_t pageLabelsIndex;
	json_array_foreach(pageLabelsJ, pageLabelsIndex, pageLabelJ) {
		if (pageLabelsIndex >= MAX_PAGES) continue;
		a.pageLabels[pageLabelsIndex] = jsonString(pageLabelJ);
	}
	entries[MappingKey(pluginSlug, moduleSlug)] = a;
	return true;
}

json_t* MappingLibrary::entriesToJson(const std::string& pluginSlug) const {
	json_t* midiMapJ = json_array();
	for (const auto& it : entries) {
		if (!pluginSlug.empty() && it.first.first != pluginSlug) continue;
		const MemModule& a = it.second;
		json_t* midiMapJJ = json_object();
		json_object_set_new(midiMapJJ, "ps", json_string(it.first.first.c_str())); // pluginSlug
		json_object_set_new(midiMapJJ, "ms", json_string(it.first.second.c_str())); // moduleSlug
		json_object_set_new(midiMapJJ, "am", json_boolean(a.autoMapped)); // autoMapped
		json_object_set_new(midiMapJJ, "pn", json_string(a.pluginName.c_str())); // pluginName
		json_object_set_new(midiMapJJ, "mn", json_string(a.moduleName.c_str())); // moduleName
		json_t* paramMapJ = json_array();
		for (const MemParam& p : a.paramMap) {
			json_t* paramMapJJ = json_object();
			json_object_set_new(paramMapJJ, "p", json_integer(p.paramId));
			json_object_set_new(paramMapJJ, "n", json_integer(p.nprn));
			json_object_set_new(paramMapJJ, "nm", json_integer((int)p.nprnMode));
			json_object_set_new(paramMapJJ, "l", json_string(p.label.c_str()));
			json_object_set_new(paramMapJJ, "o", json_integer(p.midiOptions));
			json_object_set_new(paramMapJJ, "s", json_real(p.slew));
			json_object_set_new(paramMapJJ, "m", json_real(p.min));
			json_object_set_new(paramMapJJ, "x", json_real(p.max));
			json_array_append_new(paramMapJ, paramMapJJ);
		}
		json_object_set_new(midiMapJJ, "pm", paramMapJ); // paramMap
		json_t* pageLabelsJ = json_array();
		for (int page = 0; page < MAX_PAGES; page++) {
			json_array_append_new(pageLabelsJ, json_string(a.pageLabels[page].c_str()));
		}
		json_object_set_new(midiMapJJ, "pl", pageLabelsJ);
		json_array_append_new(midiMapJ, midiMapJJ);
	}
	return midiMapJ;
}

bool MappingLibrary::fromJson(json_t* libraryJ) {
	// Only handle mapping library JSON files created by RSBATechModules
	if (jsonString(json_object_get(libraryJ, "plugin")) != LIBRARY_PLUGIN_SLUG) return false;

	// A file without a midiMap (such as a module preset) is not a library: keep the current one (P2)
	json_t* midiMapJ = json_object_get(json_object_get(libraryJ, "data"), "midiMap");
	if (!json_is_array(midiMapJ)) return false;
	entries.clear();
	size_t i;
	json_t* midiMapJJ;
	json_array_foreach(midiMapJ, i, midiMapJJ) {
		addFromJson(midiMapJJ);
	}
	return true;
}

int MappingLibrary::merge(json_t* libraryJ, bool skipExisting) {
	// Only handle presets or mapping JSON files from RSBATechModules
	if (jsonString(json_object_get(libraryJ, "plugin")) != LIBRARY_PLUGIN_SLUG) return 0;

	json_t* midiMapJ = json_object_get(json_object_get(libraryJ, "data"), "midiMap");
	size_t i;
	json_t* midiMapJJ;
	int added = 0;
	json_array_foreach(midiMapJ, i, midiMapJJ) {
		MappingKey key(jsonString(json_object_get(midiMapJJ, "ps")), jsonString(json_object_get(midiMapJJ, "ms")));
		if (skipExisting && entries.count(key)) continue;
		if (addFromJson(midiMapJJ)) added++;
	}
	return added;
}

bool MappingLibrary::readFile(const std::string& path) {
	FILE* file = fopen(path.c_str(), "r");
	if (!file) {
		WARN("Could not load mapping library file %s", path.c_str());
		return false;
	}
	DEFER({
		fclose(file);
	});

	json_error_t error;
	json_t* libraryJ = json_loadf(file, 0, &error);
	if (!libraryJ) {
		WARN("File is not a valid JSON file. Parsing error at %s %d:%d %s", error.source, error.line, error.column, error.text);
		return false;
	}
	DEFER({
		json_decref(libraryJ);
	});
	return fromJson(libraryJ);
}

bool MappingLibrary::writeFile(const std::string& path, const std::string& pluginSlug, size_t jsonFlags) const {
	INFO("Saving mapping library to %s", path.c_str());
	json_t* rootJ = json_object();
	DEFER({
		json_decref(rootJ);
	});
	json_object_set_new(rootJ, "plugin", json_string(LIBRARY_PLUGIN_SLUG.c_str()));
	json_t* dataJ = json_object();
	json_object_set_new(dataJ, "midiMap", entriesToJson(pluginSlug));
	json_object_set_new(rootJ, "data", dataJ);

	// Write a temporary file and rename it over the real one, so a crash or full disk while saving
	// can't leave the library empty or cut off (P9).
	std::string tmpPath = path + ".tmp";
	FILE* file = fopen(tmpPath.c_str(), "w");
	if (!file) {
		WARN("Could not open mapping library file for writing %s", tmpPath.c_str());
		return false;
	}
	// The library itself is saved in a compact form; exports are indented (jsonFlags).
	int written = json_dumpf(rootJ, file, jsonFlags);
	// Buffered data is written at fclose(), so its result counts too
	int closed = fclose(file);
	if (written < 0 || closed != 0 || !system::rename(tmpPath, path)) {
		system::remove(tmpPath);
		std::string message = string::f("File could not be written to %s", path.c_str());
		WARN("%s", message.c_str());
		osdialog_message(OSDIALOG_ERROR, OSDIALOG_OK, message.c_str());
		return false;
	}
	return true;
}

void LibraryChange::undo() {
	apply(after, before);
}

void LibraryChange::redo() {
	apply(before, after);
}

void LibraryChange::apply(const std::map<MappingKey, MemModule>& from, const std::map<MappingKey, MemModule>& to) {
	for (const auto& it : from) library->entries.erase(it.first);
	for (const auto& it : to) library->entries[it.first] = it.second;
	if (!path.empty()) library->writeFile(path);
}

LibraryChange* LibraryChange::between(const std::string& name, const std::shared_ptr<MappingLibrary>& library,
                                      const std::string& path, const std::map<MappingKey, MemModule>& was) {
	LibraryChange* h = new LibraryChange;
	for (const auto& it : was) {
		auto now = library->entries.find(it.first);
		if (now == library->entries.end()) {
			h->before[it.first] = it.second;
		}
		else if (!(now->second == it.second)) {
			h->before[it.first] = it.second;
			h->after[it.first] = now->second;
		}
	}
	for (const auto& it : library->entries) {
		if (!was.count(it.first)) h->after[it.first] = it.second;
	}
	if (h->before.empty() && h->after.empty()) {
		delete h;
		return nullptr;
	}
	h->name = name;
	h->library = library;
	h->path = path;
	return h;
}

static std::string lowerAscii(std::string s) {
	for (char& c : s) c = (char) std::tolower((unsigned char) c);
	return s;
}

std::vector<LibraryPluginGroup> libraryMenuGroups(const std::map<MappingKey, MemModule>& entries, size_t flatMax) {
	// The entries are sorted by plugin slug, so each plugin's entries are next to each other.
	std::vector<LibraryPlugin> plugins;
	for (auto& it : entries) {
		if (!plugins.empty() && plugins.back().slug == it.first.first) continue;
		const std::string& name = it.second.pluginName;
		plugins.push_back(LibraryPlugin{it.first.first, name.empty() ? it.first.first : name});
	}
	std::sort(plugins.begin(), plugins.end(), [](const LibraryPlugin& a, const LibraryPlugin& b) {
		std::string la = lowerAscii(a.name), lb = lowerAscii(b.name);
		return la != lb ? la < lb : a.slug < b.slug;
	});
	if (plugins.size() <= flatMax) return {LibraryPluginGroup{"", plugins}};

	static const char* const LABELS[] = {"0-9", "A-C", "D-F", "G-I", "J-L", "M-O", "P-R", "S-U", "V-Z", "Other"};
	std::vector<LibraryPluginGroup> groups;
	for (const char* label : LABELS) groups.push_back(LibraryPluginGroup{label, {}});
	for (const LibraryPlugin& p : plugins) {
		unsigned char c = (unsigned char) std::tolower((unsigned char) p.name[0]);
		size_t i = 9;
		if (c >= '0' && c <= '9') i = 0;
		else if (c >= 'a' && c <= 'z') i = 1 + std::min((c - 'a') / 3, 7); // V-Z takes the last five letters
		groups[i].plugins.push_back(p);
	}
	groups.erase(std::remove_if(groups.begin(), groups.end(),
		[](const LibraryPluginGroup& g) { return g.plugins.empty(); }), groups.end());
	return groups;
}

} // namespace RSBATechModules
