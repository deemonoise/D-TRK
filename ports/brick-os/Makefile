# Native zero-SDL ARM64 build for D-TRK OS (TrimUI Brick dedicated microSD image).
ROOT := ../..
COMMON := ../common
BRICK := ../brick
BUILD ?= $(ROOT)/target/brick-os/app
CORE := $(ROOT)/lib/core/src
SRC := $(ROOT)/src

CXX ?= aarch64-linux-gnu-g++
AR ?= aarch64-linux-gnu-ar

OS_VERSION := $(shell tr -d '\r\n' < VERSION 2>/dev/null || echo v2.5.0)

CPPFLAGS := $(CPPFLAGS) -include $(COMMON)/compat/bsd_string.h -DDTRK_BRICK -DDTRK_BRICK_OS \
            -DDTRK_OS_VERSION=\"$(OS_VERSION)\" \
            -DMT_VOICES=64 -DMT_HEAVY_MAX=64 \
            -I. -Iui_include -Icompat -I$(COMMON)/ui_include -I$(COMMON)/compat -I$(COMMON) -I$(BRICK) -I.. -I$(SRC) -I$(CORE)
CXXFLAGS += -std=c++17 -O2 -pthread -MMD -MP
CORE_CXXFLAGS := -O3 -mcpu=cortex-a53
LDLIBS += -lasound -pthread -lm

# Shared common sources excluding SDL2 display/input/main/pipewire/deck_panel/output_gain/midi.
COMMON_SKIP := ui_display.cpp ui_input.cpp ui_main.cpp deck_panel.cpp output_gain.cpp bank_disk.cpp midi.cpp ble_midi_pipewire.cpp
COMMON_ALL := $(shell cd $(COMMON) && find . -maxdepth 1 -name '*.cpp' ! -name '* *' | sed 's|^./||' | sort)
COMMON_NAMES := $(filter-out $(COMMON_SKIP),$(COMMON_ALL))

OS_NAMES := fb_display.cpp alsa_audio.cpp bank_disk_os.cpp brick_hw.cpp evdev_input.cpp midi_os.cpp ota_update.cpp os_overlay.cpp main.cpp

UI_NAMES := $(shell cd $(SRC)/ui && find . -maxdepth 1 -name '*.cpp' ! -name '* *' | sed 's|^./||' | sort)
STORAGE_NAMES := $(filter-out remote_fs.cpp space_query.cpp crashlog.cpp,$(notdir $(wildcard $(SRC)/storage/*.cpp)))
FW_SOURCES := $(addprefix ui/,$(filter-out wifi_dialog.cpp,$(UI_NAMES))) $(addprefix storage/,$(STORAGE_NAMES)) hw/sdcard.cpp

OS_OBJECTS := $(patsubst %.cpp,$(BUILD)/os/%.o,$(OS_NAMES))
COMMON_OBJECTS := $(patsubst %.cpp,$(BUILD)/common/%.o,$(COMMON_NAMES)) \
                  $(patsubst $(BRICK)/%.cpp,$(BUILD)/brick/%.o,$(wildcard $(BRICK)/*.cpp))
FW_OBJECTS := $(patsubst %.cpp,$(BUILD)/fw/%.o,$(FW_SOURCES))
CORE_OBJECTS := $(patsubst $(CORE)/%.cpp,$(BUILD)/core/%.o,$(wildcard $(CORE)/*.cpp))
OBJECTS := $(OS_OBJECTS) $(COMMON_OBJECTS) $(FW_OBJECTS) $(CORE_OBJECTS)

.PHONY: all clean
all: $(BUILD)/d-trk-os

$(BUILD)/d-trk-os: $(OS_OBJECTS) $(COMMON_OBJECTS) $(FW_OBJECTS) $(BUILD)/libtracker.a
	@mkdir -p "$(@D)"
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/libtracker.a: $(CORE_OBJECTS)
	@mkdir -p "$(@D)"
	$(AR) rcs $@ $^

$(BUILD)/os/%.o: %.cpp Makefile VERSION
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c "$<" -o "$@"

$(BUILD)/common/%.o: $(COMMON)/%.cpp Makefile VERSION
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c "$<" -o "$@"

$(BUILD)/brick/%.o: $(BRICK)/%.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c "$<" -o "$@"

$(BUILD)/fw/%.o: $(SRC)/%.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c "$<" -o "$@"

$(BUILD)/core/%.o: $(CORE)/%.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(CORE_CXXFLAGS) -c "$<" -o "$@"

clean:
	rm -rf "$(BUILD)"

-include $(OBJECTS:.o=.d)
