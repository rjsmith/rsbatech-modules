// Save/load and controller protocol tests for PyladesModule. Includes src/Pylades.cpp unchanged.
#include "persistence_cases.hpp"
#include "../src/Pylades.cpp"
#include "protocol_pylades.hpp"

static int registered = (persistence::registerPersistenceTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);

#include "parity_cases.hpp"

struct PyladesParityTraits {
	using M = RSBATechModules::Pylades::PyladesModule;
	static RSBATechModules::RackParam& param(M* m, int id) { return m->rackParam[id]; }
	static bool receive(M* m, int nprn, int value) { return m->processOscMessage(pylades_protocol::fader(nprn, value)); }
	static std::vector<std::string> transportKeys() { return {"receiving", "sending", "ip", "txPort", "rxPort"}; }
	static void enableSending(M* m) { m->sending = true; }
};

static int parityRegistered = (parity::registerParityTests<PyladesParityTraits::M, PyladesParityTraits>("Pylades", "Pylades",
	nullptr, // Q2 (phase 4), fixed: both modules use CONTROLLER_VALUE_MAX (16383)
	nullptr,
	nullptr), 0); // Q3 (phase 4), fixed: receiving and sending are now initialised

#include "memory_cases.hpp"

static int memoryRegistered = (memory::registerMemoryTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);

#include "library_cases.hpp"

static int libraryRegistered = (library::registerLibraryTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);

#include "label_cases.hpp"

static int labelRegistered = (labels::registerLabelTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);

#ifdef STRESS_TESTS
#include "stress_module_cases.hpp"

static int stressRegistered = (stress::registerStressTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);
#endif
