#pragma once
// A MappingModule with no transport, for the tests of the logic both modules share (src/mapping/).
//
// FakeLink records what the module sends to its controller, one line per call, so a test can check the
// outbound side without MIDI or OSC. FakeModule::receive() gives it a controller value as a decoder does.
#include "../src/plugin.hpp" // by path: Rack also has a plugin.hpp on the include path
#include "../src/mapping/MappingModule.hpp"

#include <string>
#include <vector>

namespace test {

struct FakeLink : RSBATechModules::ControllerLink {
	std::vector<std::string> calls;

	bool sendValue(int nprn, int value, int lastReceived, bool force) override {
		calls.push_back("sendValue " + std::to_string(nprn) + " " + std::to_string(value));
		return true;
	}
	void flushValues(bool moduleChanging) override {
		if (moduleChanging) calls.push_back("flushValues");
	}
	void sendControlUpdate(int nprn, const std::string& name, const std::string& displayValue) override {
		calls.push_back("sendControlUpdate " + std::to_string(nprn) + " " + name);
	}
	void beginModuleChange(const std::string& key, const std::string& displayName, rack::math::Vec pos, int maxNprn,
	                       const std::array<std::string, RSBATechModules::MAX_PAGES>& pageLabels) override {
		calls.push_back("beginModuleChange " + key);
	}
	void sendPageLabel(int page, const std::string& label) override {
		calls.push_back("sendPageLabel " + std::to_string(page) + " " + label);
	}
	void endModuleChange() override {
		calls.push_back("endModuleChange");
	}
	void sendModuleList(const std::vector<RSBATechModules::RackMappedModuleListItem>& modules) override {
		calls.push_back("sendModuleList " + std::to_string(modules.size()));
	}
	void sendVersion(const std::string& version) override {
		calls.push_back("sendVersion " + version);
	}
	void forgetSentValues() override {
		calls.push_back("forgetSentValues");
	}

	/** How many recorded calls start with `prefix` */
	int count(const std::string& prefix) const {
		int n = 0;
		for (auto& c : calls) n += c.compare(0, prefix.size(), prefix) == 0;
		return n;
	}
};

struct FakeModule : RSBATechModules::MappingModule {
	FakeLink fakeLink;

	FakeModule() : MappingModule(fakeLink) {
		config(0, 0, 0, 0);
		onReset();
	}

	/** A value from the controller, as a decoder passes it on */
	bool receive(int nprn, int value) {
		return onControllerValue(nprn, value);
	}

	bool receiveMessages(const ProcessArgs& args) override {
		return false;
	}
	std::string handleTitle() override {
		return "FAKE";
	}
	std::string controlName(int nprn) override {
		return rack::string::f("ctl%03d", nprn);
	}
	const Wording& wording() override {
		static const Wording w{"Fake", "FAKE", "FAKE", "FAKE", "FAKE %03d"};
		return w;
	}
};

} // namespace test
