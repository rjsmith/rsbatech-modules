// MappingLibrary (src/mapping/MappingLibrary.{hpp,cpp}): the mapping library shared by both modules.
#include "test.hpp"

#include <rack.hpp>

#include "../src/mapping/MappingLibrary.hpp"

#include <cstdio>
#include <string>

#ifndef REPO_ROOT
#error "REPO_ROOT must be defined by tests/Makefile"
#endif

using RSBATechModules::MappingLibrary;

namespace {

std::string readAll(const std::string& path) {
	FILE* f = std::fopen(path.c_str(), "r");
	if (!f) return "";
	std::string s;
	char chunk[65536];
	size_t n;
	while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) s.append(chunk, n);
	std::fclose(f);
	return s;
}

std::string factoryPath() {
	return rack::system::join(REPO_ROOT, "presets", "factory-midimap-library.json");
}

std::string scratchPath(const char* name) {
	const char* tmp = std::getenv("TMPDIR");
	return rack::system::join(tmp ? tmp : "/tmp", name);
}

} // namespace

// The factory library is written by the module. Reading and writing it again must not change one byte,
// so regenerating it in Rack only shows real mapping changes.
TEST("MappingLibrary: the factory library is written back byte for byte") {
	MappingLibrary library;
	CHECK(library.readFile(factoryPath()));
	std::string out = scratchPath("rsbatech-factory-roundtrip.json");
	CHECK(library.writeFile(out));
	std::string written = readAll(out);
	std::string factory = readAll(factoryPath());
	CHECK(!factory.empty());
	CHECK_EQ(written.size(), factory.size());
	CHECK(written == factory);
	std::remove(out.c_str());
}

// P9 (phase 2): the library is written to <file>.tmp and renamed over the file.
TEST("MappingLibrary: a save replaces the file and leaves no temporary file") {
	MappingLibrary library;
	CHECK(library.readFile(factoryPath()));
	std::string out = scratchPath("rsbatech-save.json");
	std::FILE* f = std::fopen(out.c_str(), "w");
	std::fputs("old contents", f);
	std::fclose(f);
	CHECK(library.writeFile(out));
	CHECK(readAll(out) == readAll(factoryPath()));
	CHECK(!rack::system::exists(out + ".tmp"));
	std::remove(out.c_str());
}

TEST("MappingLibrary: a save that fails leaves the file as it was") {
	MappingLibrary library;
	CHECK(library.readFile(factoryPath()));
	std::string out = scratchPath("rsbatech-save-fails.json");
	std::FILE* f = std::fopen(out.c_str(), "w");
	std::fputs("old contents", f);
	std::fclose(f);
	// A folder where the temporary file would go makes the write fail.
	rack::system::createDirectory(out + ".tmp");
	CHECK(!library.writeFile(out));
	CHECK_EQ(readAll(out), std::string("old contents"));
	rack::system::remove(out + ".tmp");
	std::remove(out.c_str());
}

// P4 (phase 2): the undo step of a library change holds the entries it changed.
TEST("MappingLibrary: undo of an import restores the replaced entry, redo the imported one") {
	using RSBATechModules::LibraryChange;
	using RSBATechModules::MappingKey;
	using RSBATechModules::MemModule;
	auto library = std::make_shared<MappingLibrary>();
	MemModule old;
	old.moduleName = "Old";
	library->entries[MappingKey("P", "M")] = old;
	library->entries[MappingKey("P", "Same")] = MemModule();
	std::map<MappingKey, MemModule> was = library->entries;

	MemModule imported;
	imported.moduleName = "Imported";
	library->entries[MappingKey("P", "M")] = imported;
	library->entries[MappingKey("P", "New")] = MemModule();

	std::unique_ptr<LibraryChange> h(LibraryChange::between("import mappings", library, "", was));
	CHECK(h != nullptr);
	if (!h) return;
	CHECK_EQ(h->before.size(), (size_t)1); // only what changed: M, and New (added)
	CHECK_EQ(h->after.size(), (size_t)2);
	h->undo();
	CHECK_EQ(library->entries.size(), (size_t)2);
	CHECK_EQ(library->entries[MappingKey("P", "M")].moduleName, std::string("Old"));
	h->redo();
	CHECK_EQ(library->entries.size(), (size_t)3);
	CHECK_EQ(library->entries[MappingKey("P", "M")].moduleName, std::string("Imported"));
	CHECK(LibraryChange::between("nothing", library, "", library->entries) == nullptr);
}

namespace {

std::map<RSBATechModules::MappingKey, RSBATechModules::MemModule> entriesOf(
		const std::vector<std::pair<std::string, std::string>>& slugAndName) {
	std::map<RSBATechModules::MappingKey, RSBATechModules::MemModule> entries;
	for (auto& sn : slugAndName) {
		RSBATechModules::MemModule m;
		m.pluginName = sn.second;
		entries[{sn.first, "Module" + std::to_string(entries.size())}] = m;
	}
	return entries;
}

} // namespace

// Regression test. The bug it caught (L7, phase 1): the menu looked plugins up by slug in a list keyed by
// name, so a plugin with several mapped modules made several menu items.
TEST("libraryMenuGroups: one item per plugin slug, named after its first entry") {
	auto entries = entriesOf({{"Fundamental", "VCV"}, {"Fundamental", "VCV Free"}, {"Bogaudio", ""}});
	auto groups = RSBATechModules::libraryMenuGroups(entries);
	CHECK_EQ(groups.size(), (size_t)1);
	CHECK_EQ(groups[0].label, std::string(""));
	CHECK_EQ(groups[0].plugins.size(), (size_t)2);
	CHECK_EQ(groups[0].plugins[0].slug, std::string("Bogaudio")); // no name: the slug is shown
	CHECK_EQ(groups[0].plugins[0].name, std::string("Bogaudio"));
	CHECK_EQ(groups[0].plugins[1].name, std::string("VCV"));
}

TEST("libraryMenuGroups: names are sorted ignoring case, equal names by slug") {
	auto entries = entriesOf({{"b", "beta"}, {"a", "Alpha"}, {"z", "Same"}, {"y", "same"}, {"c", "Gamma"}});
	auto plugins = RSBATechModules::libraryMenuGroups(entries)[0].plugins;
	std::vector<std::string> slugs;
	for (auto& p : plugins) slugs.push_back(p.slug);
	CHECK(slugs == std::vector<std::string>({"a", "b", "c", "y", "z"}));
}

TEST("libraryMenuGroups: up to 20 plugins make a flat list, more are grouped by first letter") {
	std::vector<std::pair<std::string, std::string>> twenty;
	for (int i = 0; i < 20; i++) twenty.push_back({"p" + std::to_string(i), "Name" + std::to_string(i)});
	auto flat = RSBATechModules::libraryMenuGroups(entriesOf(twenty));
	CHECK_EQ(flat.size(), (size_t)1);
	CHECK_EQ(flat[0].label, std::string(""));
	CHECK_EQ(flat[0].plugins.size(), (size_t)20);

	// 21 plugins: N-names in M-O, plus one per group edge; D-F, G-I, J-L and P-R stay empty and are left out
	std::vector<std::pair<std::string, std::string>> many(twenty.begin(), twenty.begin() + 14);
	for (auto sn : std::vector<std::pair<std::string, std::string>>{
			{"d1", "4ms"}, {"d2", "crow"}, {"d3", "Unless"}, {"d4", "Vult"}, {"d5", "zeta"}, {"d6", "_x"}, {"d7", "alpha"}})
		many.push_back(sn);
	auto groups = RSBATechModules::libraryMenuGroups(entriesOf(many));
	std::vector<std::string> labels;
	for (auto& g : groups) labels.push_back(g.label);
	CHECK(labels == std::vector<std::string>({"0-9", "A-C", "M-O", "S-U", "V-Z", "Other"}));
	CHECK_EQ(groups[1].plugins.size(), (size_t)2); // alpha, crow
	CHECK_EQ(groups[2].plugins.size(), (size_t)14);
	CHECK_EQ(groups[4].plugins.size(), (size_t)2); // Vult, zeta
	CHECK_EQ(groups[5].plugins[0].name, std::string("_x"));
}
