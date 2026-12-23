// Save/load tests for OrestesOneModule. Includes src/OrestesOne.cpp unchanged.
#include "persistence_cases.hpp"
#include "../src/OrestesOne.cpp"

static int registered = (persistence::registerPersistenceTests<RSBATechModules::OrestesOne::OrestesOneModule>("Orestes-One", "OrestesOne"), 0);
