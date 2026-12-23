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
