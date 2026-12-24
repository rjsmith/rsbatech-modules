// Tests of OrestesOneModule itself. Its shared logic is tested in test_mapping_module.cpp, and its link and
// decoder in test_e1_protocol.cpp.
#include "../src/plugin.hpp" // by path: Rack also has a plugin.hpp on the include path
#include "../src/OrestesOne.hpp"
#include "module_cases.hpp"

static int registered = (module_cases::registerModuleTests<RSBATechModules::OrestesOne::OrestesOneModule>(
	"Orestes-One", "OrestesOne", {"midiInput", "midiOutput", "midiCtrlOutput"}), 0);

#ifdef STRESS_TESTS
#include "stress_module_cases.hpp"

static int stressRegistered = (stress::registerStressTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);
#endif
