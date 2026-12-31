// Checks on the files that ship with the plugin and its release metadata: plugin.json, the panel
// and font files the code loads, and the version in the README and CHANGELOG.
//
// Code review phase 6: docs/review/phase6-ui-build.md.
#include "test.hpp"

#include <rack.hpp>
#include <tag.hpp> // not included by rack.hpp

#include <fstream>
#include <regex>
#include <sstream>

#ifndef REPO_ROOT
#error "REPO_ROOT must be defined by tests/Makefile"
#endif

namespace {

std::string repoPath(const std::string& relative) {
	return rack::system::join(REPO_ROOT, relative);
}

std::string readText(const std::string& relative) {
	std::ifstream f(repoPath(relative));
	std::stringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

json_t* loadManifest() {
	json_error_t error;
	json_t* j = json_load_file(repoPath("plugin.json").c_str(), 0, &error);
	if (!j) std::printf("      (plugin.json: %s line %d)\n", error.text, error.line);
	return j;
}

std::string manifestVersion() {
	json_t* j = loadManifest();
	std::string v = j ? json_string_value(json_object_get(j, "version")) : "";
	json_decref(j);
	return v;
}

} // namespace

TEST("plugin.json: parses, and lists the two models with tags Rack knows") {
	json_t* j = loadManifest();
	CHECK(j != nullptr);
	if (!j) return;
	CHECK_EQ(std::string(json_string_value(json_object_get(j, "slug"))), std::string("RSBATechModules"));
	json_t* modules = json_object_get(j, "modules");
	CHECK_EQ(json_array_size(modules), (size_t)2);
	std::vector<std::string> slugs;
	size_t i;
	json_t* m;
	json_array_foreach(modules, i, m) {
		slugs.push_back(json_string_value(json_object_get(m, "slug")));
		size_t k;
		json_t* tagJ;
		json_array_foreach(json_object_get(m, "tags"), k, tagJ) {
			std::string t = json_string_value(tagJ);
			if (rack::tag::findId(t) < 0) test::fail(__FILE__, __LINE__, "unknown tag \"" + t + "\" on " + slugs.back());
		}
	}
	// The model slugs registered by createModel<>() in OrestesOneWidget.cpp and PyladesWidget.cpp
	CHECK(slugs == std::vector<std::string>({"OrestesOne", "Pylades"}));
	json_decref(j);
}

TEST("plugin.json version matches the README badge and the newest CHANGELOG heading") {
	std::string v = manifestVersion();
	CHECK(!v.empty());
	std::smatch match;
	std::string readme = readText("README.md");
	CHECK(std::regex_search(readme, match, std::regex("badge/version-([0-9][0-9.]*)-")));
	if (!match.empty()) CHECK_EQ(match[1].str(), v);
	std::string changelog = readText("CHANGELOG.md");
	CHECK(std::regex_search(changelog, match, std::regex("## ([0-9]+\\.[0-9]+\\.[0-9]+)")));
	if (!match.empty()) CHECK_EQ(match[1].str(), v);
}

TEST("assets: every panel the theme menu and module browser load exists") {
	// ThemedModuleWidget::panel(): theme 0 "res/<name>.svg", theme 1 "res/dark/<name>.svg";
	// the module browser loads both.
	for (const char* name : {"OrestesOne", "Pylades"}) {
		for (const char* dir : {"res/", "res/dark/"}) {
			std::string path = std::string(dir) + name + ".svg";
			if (!rack::system::isFile(repoPath(path))) test::fail(__FILE__, __LINE__, "missing " + path);
		}
	}
}

TEST("assets: the screw and font files the widgets load exist") {
	for (const char* path : {"res/components/Screw.svg", "res/fonts/RobotoMono-Medium.ttf"}) {
		if (!rack::system::isFile(repoPath(path))) test::fail(__FILE__, __LINE__, std::string("missing ") + path);
	}
}
