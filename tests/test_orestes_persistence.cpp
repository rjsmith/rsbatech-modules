// Save/load and controller protocol tests for OrestesOneModule. Includes src/OrestesOne.cpp unchanged.
#include "persistence_cases.hpp"
#include "../src/OrestesOne.cpp"
#include "protocol_orestes.hpp"

static int registered = (persistence::registerPersistenceTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);
