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
};

static int parityRegistered = (parity::registerParityTests<PyladesParityTraits::M, PyladesParityTraits>("Pylades", "Pylades",
	"Q2 (R7): Pylades sets the 14-bit limits to 0-16384 (constructor and set14bit()); Orestes-One uses 0-16383.",
	nullptr,
	"Q3: PyladesModule never initialises receiving and sending (only dataFromJson() sets them), so a new module "
	"saves whatever was in memory, and reopening the patch can start the OSC receiver or sender unasked."), 0);

#include "memory_cases.hpp"

static int memoryRegistered = (memory::registerMemoryTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);

#include "library_cases.hpp"

static int libraryRegistered = (library::registerLibraryTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);
