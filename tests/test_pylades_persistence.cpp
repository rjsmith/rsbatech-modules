// Save/load tests for PyladesModule. Includes src/Pylades.cpp unchanged.
#include "persistence_cases.hpp"
#include "../src/Pylades.cpp"

static int registered = (persistence::registerPersistenceTests<RSBATechModules::Pylades::PyladesModule>("Pylades", "Pylades"), 0);
