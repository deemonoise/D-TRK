# Nintendo Switch (.nro) build via devkitA64 + libnx + switch-sdl2.
DEVKITPRO ?= /opt/devkitpro
ROOT := ../..
COMMON := ../common
BRICK := ../brick
BUILD ?= $(ROOT)/target/switch
CORE := $(ROOT)/lib/core/src
SRC := $(ROOT)/src

APP_TITLE ?= D-TRK
APP_AUTHOR ?= deemonoise
APP_VERSION ?= 2.4.0
APP_ICON ?= icon.jpg

CXX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
AR := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc-ar
SDL_CONFIG := $(DEVKITPRO)/portlibs/switch/bin/sdl2-config
NACPTOOL := $(DEVKITPRO)/tools/bin/nacptool
ELF2NRO := $(DEVKITPRO)/tools/bin/elf2nro

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
SDL_CFLAGS := $(shell $(SDL_CONFIG) --cflags)
SDL_LIBS := $(shell $(SDL_CONFIG) --libs)

CPPFLAGS := $(CPPFLAGS) -D__SWITCH__ -DDTRK_BRICK -DMT_VOICES=64 -DMT_HEAVY_MAX=64 \
            -I$(COMMON)/ui_include -I$(COMMON)/compat -I$(COMMON) -I$(BRICK) -I.. -I$(SRC) -I$(CORE) \
            $(SDL_CFLAGS)
CXXFLAGS := -std=gnu++17 -O2 -ffunction-sections -fdata-sections $(ARCH) -MMD -MP
CORE_CXXFLAGS := -O3
LDFLAGS := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(BUILD)/d-trk.map
LDLIBS := $(SDL_LIBS) -lm

# Ignore editor-created copies such as "theme 2.cpp".
UI_NAMES := $(shell cd $(SRC)/ui && find . -maxdepth 1 -name '*.cpp' ! -name '* *' | sed 's|^./||' | sort)
COMMON_NAMES := $(shell cd $(COMMON) && find . -maxdepth 1 -name '*.cpp' ! -name '* *' | sed 's|^./||' | sort)
STORAGE_NAMES := $(filter-out remote_fs.cpp space_query.cpp crashlog.cpp,$(notdir $(wildcard $(SRC)/storage/*.cpp)))
FW_SOURCES := $(addprefix ui/,$(filter-out wifi_dialog.cpp,$(UI_NAMES))) $(addprefix storage/,$(STORAGE_NAMES)) hw/sdcard.cpp

PORT_OBJECTS := $(patsubst %.cpp,$(BUILD)/obj/common/%.o,$(COMMON_NAMES)) \
                $(patsubst $(BRICK)/%.cpp,$(BUILD)/obj/brick/%.o,$(wildcard $(BRICK)/*.cpp))
FW_OBJECTS := $(patsubst %.cpp,$(BUILD)/obj/fw/%.o,$(FW_SOURCES))
CORE_OBJECTS := $(patsubst $(CORE)/%.cpp,$(BUILD)/obj/core/%.o,$(wildcard $(CORE)/*.cpp))
OBJECTS := $(PORT_OBJECTS) $(FW_OBJECTS) $(CORE_OBJECTS)

.PHONY: all clean
all: $(BUILD)/d-trk.nro

$(BUILD)/d-trk.nro: $(BUILD)/d-trk.elf $(BUILD)/d-trk.nacp $(APP_ICON)
	$(ELF2NRO) $(BUILD)/d-trk.elf $@ --icon=$(APP_ICON) --nacp=$(BUILD)/d-trk.nacp

$(BUILD)/d-trk.nacp: Makefile
	@mkdir -p "$(@D)"
	$(NACPTOOL) --create "$(APP_TITLE)" "$(APP_AUTHOR)" "$(APP_VERSION)" $@

$(BUILD)/d-trk.elf: $(PORT_OBJECTS) $(FW_OBJECTS) $(BUILD)/obj/libtracker.a
	@mkdir -p "$(@D)"
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/obj/libtracker.a: $(CORE_OBJECTS)
	@mkdir -p "$(@D)"
	$(AR) rcs $@ $^

$(BUILD)/obj/common/%.o: $(COMMON)/%.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c "$<" -o "$@"

$(BUILD)/obj/brick/%.o: $(BRICK)/%.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c "$<" -o "$@"

$(BUILD)/obj/fw/%.o: $(SRC)/%.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c "$<" -o "$@"

$(BUILD)/obj/core/%.o: $(CORE)/%.cpp Makefile
	@mkdir -p "$(@D)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(CORE_CXXFLAGS) -c "$<" -o "$@"

clean:
	rm -rf "$(BUILD)"

-include $(OBJECTS:.o=.d)
