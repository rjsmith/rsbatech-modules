// Tests of PyladesModule itself. Its shared logic is tested in test_mapping_module.cpp, and its link and
// decoder in test_osc_protocol.cpp.
#include "../src/plugin.hpp" // by path: Rack also has a plugin.hpp on the include path
#include "../src/Pylades.hpp"
#include "module_cases.hpp"

#include <chrono>
#include <thread>
#include <unistd.h>

using RSBATechModules::Pylades::PyladesModule;

static int registered = (module_cases::registerModuleTests<PyladesModule>(
	"Pylades", "Pylades", {"receiving", "sending", "ip", "txPort", "rxPort"}), 0);

// Decision Q5 (phase 4): Initialize turns the network off and keeps its settings. Until stage 6 the
// sockets stayed open after Initialize.
TEST("Pylades: Initialize turns receiving and sending off and keeps the IP address and ports") {
	test::ModuleFixture f("Pylades");
	std::unique_ptr<PyladesModule> m(f.create<PyladesModule>());
	int port = 46000 + (int)(getpid() % 1000);
	m->ip = "127.0.0.1";
	m->txPort = std::to_string(port);
	m->sending = true;
	m->senderPower();
	m->onReset();
	CHECK(!m->sending);
	CHECK(!m->receiving);
	CHECK_EQ(m->ip, std::string("127.0.0.1"));
	CHECK_EQ(m->txPort, std::to_string(port));
	for (int i = 0; i < 400 && m->oscSender.isOpen(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
	CHECK(!m->oscSender.isOpen());
}

// Regression test. The bug it caught (P1, phase 2): dataFromJson() assigned json_string_value() to std::string
// without a check, so a patch without "ip", "txPort" or "rxPort" crashed Rack.
TEST("Pylades: a patch without \"ip\", \"txPort\" or \"rxPort\" does not crash") {
	test::ModuleFixture f("Pylades");
	std::string how = test::runsWithoutCrash([&] {
		json_t* j = json_loads(R"({"receiving": false, "sending": false})", 0, nullptr);
		std::unique_ptr<PyladesModule> m(f.create<PyladesModule>());
		m->dataFromJson(j);
		json_decref(j);
	});
	CHECK_EQ(how, std::string(""));
}

#ifdef STRESS_TESTS
#include "stress_module_cases.hpp"

static int stressRegistered = (stress::registerStressTests<PyladesModule>("Pylades", "Pylades"), 0);
#endif
