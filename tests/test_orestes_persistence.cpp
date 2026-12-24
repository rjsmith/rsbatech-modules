// Save/load and controller protocol tests for OrestesOneModule. Includes src/OrestesOne.cpp unchanged.
#include "persistence_cases.hpp"
#include "../src/OrestesOne.cpp"
#include "protocol_orestes.hpp"

static int registered = (persistence::registerPersistenceTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);

#include "parity_cases.hpp"

struct OrestesParityTraits {
	using M = RSBATechModules::OrestesOne::OrestesOneModule;
	static RSBATechModules::RackParam& param(M* m, int id) { return m->rackParam[id]; }
	static bool receive(M* m, int nprn, int value) {
		return m->midiProcessMessage(orestes_protocol::sysex({0x00, nprn >> 7, nprn & 0x7F, value >> 7, value & 0x7F}));
	}
	static std::vector<std::string> transportKeys() { return {"midiInput", "midiOutput", "midiCtrlOutput"}; }
	static void enableSending(M*) {}
};

static int parityRegistered = (parity::registerParityTests<OrestesParityTraits::M, OrestesParityTraits>("Orestes-One", "OrestesOne",
	nullptr,
	nullptr, // Q1 (phase 4), fixed: scrollToModule is now reset in onReset()
	nullptr), 0);

#include "memory_cases.hpp"

static int memoryRegistered = (memory::registerMemoryTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);

#include "e1_preset_cases.hpp"

#include "library_cases.hpp"

static int libraryRegistered = (library::registerLibraryTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);

#include "label_cases.hpp"

static int labelRegistered = (labels::registerLabelTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);

#ifdef STRESS_TESTS
#include "stress_module_cases.hpp"

static int stressRegistered = (stress::registerStressTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);
#endif
