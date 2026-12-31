# Unit tests for RSBATechModules. Run from the repository root with:
#   RACK_DIR=~/Projects/Rack-SDK-arm64 make test
# or from this folder with:
#   RACK_DIR=~/Projects/Rack-SDK-arm64 make
# Pass a test name substring to run a subset: make run FILTER=Osc
#
# make tsan builds everything, plus the stress_*.cpp threading tests, with ThreadSanitizer
# into build/tsan and runs it (stress_module_cases.hpp too, included by the module test files).
# The stress tests reproduce threading bugs that have been fixed (docs/review/phase1-threading.md),
# so ThreadSanitizer should report nothing.
#
# make asan builds the tests with AddressSanitizer into build/asan and runs them: it reports
# use-after-free, double free and out-of-bounds access where they happen.
# make leaks (macOS) runs the normal test binary under the system `leaks` tool and lists memory
# still allocated but unreachable when it exits. The crash tests don't run there (leaks stops
# forked children). Known bugs leak, so expect a report:
# docs/review/phase5-memory.md.

RACK_DIR ?= ../..
include $(RACK_DIR)/arch.mk

ifdef TSAN
	BUILD := build/tsan
	TEST_SOURCES := $(wildcard *.cpp)
else ifdef ASAN
	BUILD := build/asan
	TEST_SOURCES := $(filter-out stress_%.cpp,$(wildcard *.cpp))
else
	BUILD := build
	TEST_SOURCES := $(filter-out stress_%.cpp,$(wildcard *.cpp))
endif
TARGET := $(BUILD)/run_tests

CXXFLAGS += -std=c++11 -g -O0 -Wall -Wextra -Wno-unused-parameter -Wno-vla-extension
# Track header dependencies, so editing a header rebuilds the tests that include it.
CXXFLAGS += -MMD -MP
CXXFLAGS += -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include -I../src
# Lets the module tests find presets/factory-midimap-library.json.
CXXFLAGS += -DREPO_ROOT='"$(abspath ..)"'
LDFLAGS += -L$(RACK_DIR) -lRack
ifdef TSAN
	# Also the module stress tests in stress_module_cases.hpp
	CXXFLAGS += -DSTRESS_TESTS
	CXXFLAGS += -fsanitize=thread
	LDFLAGS += -fsanitize=thread
endif
ifdef ASAN
	CXXFLAGS += -fsanitize=address -fno-omit-frame-pointer
	LDFLAGS += -fsanitize=address
endif

ifdef ARCH_MAC
	CXXFLAGS += -stdlib=libc++
	# libRack.dylib's install name is bare, so point the binary at the SDK's copy after linking.
	FIX_RACK_PATH = install_name_tool -change libRack.dylib $(abspath $(RACK_DIR))/libRack.dylib $@
endif
ifdef ARCH_LIN
	LDFLAGS += -Wl,-rpath,$(abspath $(RACK_DIR)) -pthread
endif

# The plugin sources under test, compiled unchanged. oscpack is only needed by the OSC tests.
# The modules (src/OrestesOne.hpp, src/Pylades.hpp) are header-only and included by their test files.
SRC_UNDER_TEST := ../src/pluginsettings.cpp ../src/mapping/MappingLibrary.cpp ../src/mapping/MappingModule.cpp
ifdef ARCH_WIN
	SRC_UNDER_TEST += $(wildcard ../src/osc/oscpack/ip/win32/*.cpp)
	LDFLAGS += -lws2_32 -lwinmm
else
	SRC_UNDER_TEST += $(wildcard ../src/osc/oscpack/ip/posix/*.cpp)
endif
SRC_UNDER_TEST += $(wildcard ../src/osc/oscpack/ip/*.cpp) $(wildcard ../src/osc/oscpack/osc/*.cpp)

SOURCES := $(TEST_SOURCES) $(SRC_UNDER_TEST)
OBJECTS := $(patsubst %.cpp,$(BUILD)/%.o,$(subst ../,up/,$(SOURCES)))

.PHONY: all run tsan asan leaks clean
all: run

tsan:
	$(MAKE) TSAN=1 run

asan:
	$(MAKE) ASAN=1 run

leaks: $(TARGET)
	RSBATECH_TESTS_NO_FORK=1 MallocStackLogging=1 leaks --atExit -- ./$(TARGET) $(FILTER)

run: $(TARGET)
	./$(TARGET) $(FILTER)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)
	$(FIX_RACK_PATH)

$(BUILD)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(BUILD)/up/%.o: ../%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
