#pragma once
#include "../RSBATechModules.hpp"
#include <map>
#include <string>
#include <utility>

namespace RSBATechModules {

/** A library entry's key: plugin slug, module slug. */
typedef std::pair<std::string, std::string> MappingKey;

/** The "plugin" value of a mapping library file. */
static const std::string LIBRARY_PLUGIN_SLUG = "RSBATechModules";

/**
 * A mapping library: one MemModule per mapped module, and its file format
 * ({"plugin": "RSBATechModules", "data": {"midiMap": [ {"ps", "ms", "am", "pn", "mn", "pm", "pl"}, ... ]}}).
 * Used by both Orestes-One and Pylades.
 */
struct MappingLibrary {
	std::map<MappingKey, MemModule> entries;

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

} // namespace RSBATechModules
