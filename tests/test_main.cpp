#include "test.hpp"

#include <cstring>

// plugin.hpp declares this; tests never load the plugin, so it stays null.
#include <rack.hpp>
rack::plugin::Plugin* pluginInstance = nullptr;

// Usage: run_tests [substring]   runs only the tests whose name contains substring.
int main(int argc, char** argv) {
	const char* filter = argc > 1 ? argv[1] : nullptr;

	// ParamQuantity reads and writes values through APP->engine, so give the tests a
	// Rack context with an engine. Modules are never added to it.
	rack::contextSet(new rack::Context);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
	APP->engine = new rack::engine::Engine; // Rack marks this internal; fine for a test harness.
#pragma GCC diagnostic pop
	// Undo history, for the tests of the modules' undo steps.
	APP->history = new rack::history::State;

	int passed = 0, failed = 0, knownBugs = 0, fixedBugs = 0;

	for (const test::Case& c : test::registry()) {
		if (filter && !std::strstr(c.name, filter)) continue;
		test::failures().clear();
		c.fn();
		bool ok = test::failures().empty();

		if (!c.knownBug) {
			if (ok) {
				passed++;
			}
			else {
				failed++;
				std::printf("FAIL  %s\n", c.name);
				for (const std::string& f : test::failures()) std::printf("      %s\n", f.c_str());
			}
		}
		else {
			if (ok) {
				fixedBugs++;
				std::printf("FIXED %s\n      This known bug no longer reproduces: change KNOWN_BUG to TEST.\n", c.name);
			}
			else {
				knownBugs++;
				std::printf("BUG   %s\n      %s\n", c.name, c.knownBug);
				for (const std::string& f : test::failures()) std::printf("        %s\n", f.c_str());
			}
		}
	}

	std::printf("\n%d passed, %d failed, %d known bugs, %d known bugs now passing\n", passed, failed, knownBugs, fixedBugs);
	return (failed || fixedBugs) ? 1 : 0;
}
