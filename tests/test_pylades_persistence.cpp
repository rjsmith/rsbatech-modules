// Save/load and controller protocol tests for PyladesModule. Includes src/Pylades.cpp unchanged.
#include "persistence_cases.hpp"
#include "../src/Pylades.cpp"
#include "protocol_pylades.hpp"

static int registered = (persistence::registerPersistenceTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);
