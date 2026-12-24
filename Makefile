# If RACK_DIR is not defined when calling the Makefile, default to two directories above
RACK_DIR ?= ../..

# FLAGS will be passed to both the C and C++ compiler
FLAGS +=
CFLAGS +=
CXXFLAGS +=

# Careful about linking to shared libraries, since you can't assume much about the user's environment and library search path.
# Static libraries are fine, but they should be added to this plugin's build system.
LDFLAGS +=

include $(RACK_DIR)/arch.mk

ifdef ARCH_WIN
	SOURCES += $(wildcard src/osc/oscpack/ip/win32/*.cpp) 
	LDFLAGS += -lws2_32 -lwinmm
else
	SOURCES += $(wildcard src/osc/oscpack/ip/posix/*.cpp) 
endif

SOURCES += $(wildcard src/osc/oscpack/ip/*.cpp) $(wildcard src/osc/oscpack/osc/*.cpp)

# Add .cpp files to the build
SOURCES += $(wildcard src/*.cpp) $(wildcard src/mapping/*.cpp)

# Add files to the ZIP package when running `make dist`
# The compiled plugin and "plugin.json" are automatically added.
DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += $(wildcard presets)

# Include the Rack plugin Makefile framework
include $(RACK_DIR)/plugin.mk

# Build and run the unit tests in tests/ (not part of the plugin build)
.PHONY: test
test:
	$(MAKE) -C tests RACK_DIR=$(abspath $(RACK_DIR))
