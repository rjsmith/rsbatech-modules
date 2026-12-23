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
