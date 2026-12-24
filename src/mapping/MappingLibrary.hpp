#pragma once
#include "../RSBATechModules.hpp"
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace RSBATechModules {

/** A library entry's key: plugin slug, module slug. */
typedef std::pair<std::string, std::string> MappingKey;

/** The "plugin" value of a mapping library file. */
static const std::string LIBRARY_PLUGIN_SLUG = "RSBATechModules";

/**
 * A mapping library: one MemModule per mapped module, and its file format
 * ({"plugin": "RSBATechModules", "data": {"midiMap": [ {"ps", "ms", "am", "pn", "mn", "pm", "pl"}, ... ]}}).
 * Used by both Orestes-One and Pylades.
 *
 * Modules that use the same file share one MappingLibrary (P5), so a change saved by one module is not lost
 * when another saves. The libraries are only used on the UI thread.
 */
struct MappingLibrary {
	std::map<MappingKey, MemModule> entries;

	/** The library for the file at path, shared by every module that uses that file. Read from the file when no
	 *  module has it yet; nullptr if it can't be read. */
	static std::shared_ptr<MappingLibrary> open(const std::string& path);
	/** Makes library the one that open(path) returns from now on, for a library saved to a new file. */
	static void share(const std::string& path, const std::shared_ptr<MappingLibrary>& library);

	/** The entry for this module, or nullptr. */
	const MemModule* find(const std::string& pluginSlug, const std::string& moduleSlug) const;
	/** Removes every entry of this plugin. */
	void erasePlugin(const std::string& pluginSlug);

	/** Adds or replaces one entry from its JSON. False, and nothing changed, if it has no plugin or module slug. */
	bool addFromJson(json_t* entryJ);
	/** The "midiMap" array; only this plugin's entries if pluginSlug is not empty. */
	json_t* entriesToJson(const std::string& pluginSlug = "") const;
	/** Replaces all entries with those of a library file's JSON. False, and nothing changed, if it is not a
	 *  library of this plugin or has no midiMap array. */
	bool fromJson(json_t* libraryJ);
	/** Adds the entries of a library file's JSON, replacing existing ones unless skipExisting.
	 *  Returns how many were added. */
	int merge(json_t* libraryJ, bool skipExisting);

	/** Replaces all entries with the library file at path. False if it can't be read. */
	bool readFile(const std::string& path);
	/** Writes the library (only this plugin's entries if pluginSlug is not empty) to path, through a
	 *  temporary file renamed over it. False, and the file at path unchanged, if it can't be written. */
	bool writeFile(const std::string& path, const std::string& pluginSlug = "", size_t jsonFlags = 0) const;
};

/** A plugin in the library menu: its slug, and the name to show. */
struct LibraryPlugin {
	std::string slug;
	std::string name;
};

/** A submenu of the library menu. The label is empty when the menu is one flat list. */
struct LibraryPluginGroup {
	std::string label;
	std::vector<LibraryPlugin> plugins;
};

/**
 * The plugins of a library's "Manage library mappings" menu (L7): one per plugin slug, named after its first
 * entry, sorted by name ignoring case. Up to flatMax plugins make one flat list. More are grouped by the first
 * letter of their names: 0-9, A-C, D-F, G-I, J-L, M-O, P-R, S-U, V-Z, and Other for names that start with
 * neither; empty groups are left out.
 */
std::vector<LibraryPluginGroup> libraryMenuGroups(const std::map<MappingKey, MemModule>& entries, size_t flatMax = 20);

/**
 * The undo step of a library change: the entries it changed, as they were and as they are (P4). Undo and redo
 * also save the library to path, if the change was saved.
 */
struct LibraryChange : history::Action {
	std::shared_ptr<MappingLibrary> library;
	std::string path;
	/** The changed entries as they were. A key that is only in `after` was added. */
	std::map<MappingKey, MemModule> before;
	/** The changed entries as they are. A key that is only in `before` was removed. */
	std::map<MappingKey, MemModule> after;

	void undo() override;
	void redo() override;
	/** The undo step from `was` to the library's entries now; nullptr if nothing changed. */
	static LibraryChange* between(const std::string& name, const std::shared_ptr<MappingLibrary>& library,
	                              const std::string& path, const std::map<MappingKey, MemModule>& was);

private:
	void apply(const std::map<MappingKey, MemModule>& from, const std::map<MappingKey, MemModule>& to);
};

} // namespace RSBATechModules
