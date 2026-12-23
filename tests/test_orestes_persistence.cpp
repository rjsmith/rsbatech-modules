// Save/load and controller protocol tests for OrestesOneModule. Includes src/OrestesOne.cpp unchanged.
#include "persistence_cases.hpp"
#include "../src/OrestesOne.cpp"
#include "protocol_orestes.hpp"

static int registered = (persistence::registerPersistenceTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);

#include "parity_cases.hpp"

struct OrestesParityTraits {
	using M = RSBATechModules::OrestesOne::OrestesOneModule;
	static RSBATechModules::RackParam& param(M* m, int id) { return m->midiParam[id]; }
	static bool receive(M* m, int nprn, int value) {
		return m->midiProcessMessage(orestes_protocol::sysex({0x00, nprn >> 7, nprn & 0x7F, value >> 7, value & 0x7F}));
	}
	static std::vector<std::string> transportKeys() { return {"midiInput", "midiOutput", "midiCtrlOutput"}; }
};

static int parityRegistered = (parity::registerParityTests<OrestesParityTraits::M, OrestesParityTraits>("Orestes-One", "OrestesOne",
	nullptr,
	"Q1: OrestesOneModule never sets scrollToModule: not in the constructor, not in onReset(). Pylades sets it in onReset().",
	"Q1: scrollToModule is left uninitialised in a new Orestes-One module, so it saves whatever was in memory."), 0);

#include "memory_cases.hpp"

static int memoryRegistered = (memory::registerMemoryTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);

#include "e1_preset_cases.hpp"

#include "library_cases.hpp"

static int libraryRegistered = (library::registerLibraryTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);
