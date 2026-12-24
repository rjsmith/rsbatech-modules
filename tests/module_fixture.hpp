#pragma once
// Helpers for tests that create an OrestesOneModule or PyladesModule outside Rack.
//
// ModuleFixture gives the module what it needs to save and load: a stand-in Plugin (whose
// path is the repository root, so presets/factory-midimap-library.json is found) and Model,
// and a scratch Rack user folder that is deleted afterwards.
//
// runsWithoutCrash() runs code in a forked child process, so a test can check code that
// may crash without ending the test run. POSIX only.
#include <rack.hpp>

#include <cstdlib>
#include <functional>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

#ifndef REPO_ROOT
#error "REPO_ROOT must be defined by tests/Makefile"
#endif

namespace test {

struct ModuleFixture {
	std::string userDir;
	rack::plugin::Plugin* plugin;
	rack::plugin::Model* model;

	explicit ModuleFixture(const std::string& modelSlug) {
		const char* tmp = std::getenv("TMPDIR");
		std::string pattern = std::string(tmp ? tmp : "/tmp") + "/rsbatech-tests-XXXXXX";
		std::vector<char> buf(pattern.begin(), pattern.end());
		buf.push_back('\0');
		userDir = mkdtemp(buf.data());
		rack::asset::userDir = userDir;

		plugin = new rack::plugin::Plugin;
		plugin->slug = "RSBATechModules";
		plugin->name = "RSBATech Modules";
		plugin->path = REPO_ROOT;
		model = new rack::plugin::Model;
		model->slug = modelSlug;
		model->name = modelSlug;
		model->plugin = plugin;
	}

	~ModuleFixture() {
		rack::system::removeRecursively(userDir);
		delete model;
		delete plugin;
	}

	template <typename TModule>
	TModule* create() {
		TModule* m = new TModule;
		m->model = model;
		return m;
	}

	// The user's default library, where loadMappingLibrary() looks: <user>/presets/RSBATechModules/<model>/midimap-library.json
	std::string defaultLibraryPath() {
		return rack::system::join(model->getUserPresetDirectory(), "midimap-library.json");
	}

	void writeFile(const std::string& path, const std::string& text) {
		rack::system::createDirectories(rack::system::getDirectory(path));
		FILE* f = std::fopen(path.c_str(), "w");
		std::fputs(text.c_str(), f);
		std::fclose(f);
	}

	std::string readFile(const std::string& path) {
		FILE* f = std::fopen(path.c_str(), "r");
		if (!f) return "";
		std::string s;
		char chunk[4096];
		size_t n;
		while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) s.append(chunk, n);
		std::fclose(f);
		return s;
	}
};

// Empties Rack's undo history. Rack marks History::State::clear() internal; fine for a test harness.
inline void clearHistory() {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
	APP->history->clear();
#pragma GCC diagnostic pop
}

// Returns "" if fn() returned normally in a child process, otherwise how the child ended.
// With RSBATECH_TESTS_NO_FORK set (make leaks, whose tool stops forked children at exit),
// fn() is not run and the result is "": `make leaks` checks for leaks only, and these crash
// checks run in `make test` and `make asan`.
inline std::string runsWithoutCrash(std::function<void()> fn) {
	if (std::getenv("RSBATECH_TESTS_NO_FORK")) return "";
	std::fflush(nullptr);
	pid_t pid = fork();
	if (pid == 0) {
		fn();
		_exit(0);
	}
	int status = 0;
	waitpid(pid, &status, 0);
	if (WIFSIGNALED(status)) return "crashed with signal " + std::to_string(WTERMSIG(status));
	if (WIFEXITED(status) && WEXITSTATUS(status) != 0) return "exited with status " + std::to_string(WEXITSTATUS(status));
	return "";
}

} // namespace test
