# OpenID4MissionDisks — Clean-Room Director 4.04 Static Recompiler & Native Build System
# Zero copyrighted game data or generated Lingo C++ lives in this repository.

CXX          ?= g++
WIN_CXX      ?= x86_64-w64-mingw32-g++
CXXFLAGS     ?= -std=c++20 -O2 -Wall -Wextra -Isrc
WIN_CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Isrc
WIN_LDFLAGS  ?= -static -static-libgcc -static-libstdc++ -mwindows -lgdi32 -luser32 -lwinmm -lcomdlg32 -lole32 -lshell32 -luuid
SDL2_CFLAGS  := $(shell pkg-config --cflags sdl2 gtk+-3.0 2>/dev/null)
SDL2_LIBS    := $(shell pkg-config --libs sdl2 gtk+-3.0 2>/dev/null)

BUILD_DIR    := build
OBJ_LINUX    := $(BUILD_DIR)/obj-linux
OBJ_WIN64    := $(BUILD_DIR)/obj-win64
ID4_HEADLESS ?= $(abspath $(BUILD_DIR)/id4_headless)
DEPFLAGS     := -MMD -MP

RECOMP_SRCS := \
	src/launcher/disk_catalog.cpp \
	src/extract/projector_loader.cpp \
	src/runtime/lingo_value.cpp \
	src/recomp/lingo_recomp.cpp \
	src/recomp_main.cpp

RECOMP_OBJS_LINUX := $(patsubst src/%.cpp,$(OBJ_LINUX)/%.o,$(RECOMP_SRCS))
RECOMP_OBJS_WIN64 := $(patsubst src/%.cpp,$(OBJ_WIN64)/%.o,$(RECOMP_SRCS))

CORE_SRCS := \
	src/launcher/disk_catalog.cpp \
	src/launcher/recipes.cpp \
	src/launcher/library.cpp \
	src/extract/projector_loader.cpp \
	src/runtime/lingo_value.cpp \
	src/runtime/audio_mixer.cpp \
	src/runtime/hd_audio.cpp \
	src/runtime/hd_textures.cpp \
	src/runtime/enhancements.cpp \
	src/runtime/stage.cpp \
	src/runtime/director_engine.cpp

CORE_OBJS_LINUX := $(patsubst src/%.cpp,$(OBJ_LINUX)/%.o,$(CORE_SRCS))
CORE_OBJS_WIN64 := $(patsubst src/%.cpp,$(OBJ_WIN64)/%.o,$(CORE_SRCS))

.PHONY: all linux win64 headless win64-headless linux-static win64-static headless-static test clean FORCE
.PHONY: win64-headless-static win64-stage-tests test-reference-static android test-android

all: $(BUILD_DIR)/id4_recomp $(BUILD_DIR)/id4_headless linux win64

-include $(foreach dir,$(OBJ_LINUX) $(OBJ_WIN64),$(wildcard $(dir)/*.d $(dir)/*/*.d))

$(OBJ_LINUX)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(OBJ_WIN64)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

# Ahead-Of-Time Director 4.04 Lingo-to-C++20 Static Recompiler (Linux)
$(BUILD_DIR)/id4_recomp: $(RECOMP_OBJS_LINUX)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Ahead-Of-Time Director 4.04 Lingo-to-C++20 Static Recompiler (Windows x64)
$(BUILD_DIR)/id4_recomp.exe: $(RECOMP_OBJS_WIN64)
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -o $@

# Headless verification runner (Linux)
$(BUILD_DIR)/id4_headless: $(CORE_OBJS_LINUX) $(OBJ_LINUX)/platform/headless_main.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

headless: $(BUILD_DIR)/id4_headless

# Keep the Windows verifier a console program so stdio works in scripts.
$(BUILD_DIR)/id4_headless.exe: $(CORE_OBJS_WIN64) $(OBJ_WIN64)/platform/headless_main.o
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -o $@

win64-headless: $(BUILD_DIR)/id4_headless.exe

# The Android player always loads the user's own files at runtime.
android:
	python3 -B tools/id4_android.py --out "$(abspath $(BUILD_DIR))/android"

# Exercise the Java input queue and JNI bridge on Linux without an emulator.
test-android:
	python3 -B tests/android/run.py --out "$(abspath $(BUILD_DIR))/android-tests" $(CORE_SRCS)

SETUP_CPP := src/platform/desktop_setup.cpp src/platform/setup_art.cpp
SETUP_WIN := $(patsubst src/%.cpp,$(OBJ_WIN64)/%.o,$(SETUP_CPP) src/platform/win32_setup.cpp)
SETUP_LINUX := $(patsubst src/%.cpp,$(OBJ_LINUX)/%.o,$(SETUP_CPP) src/platform/gtk_setup.cpp)
$(OBJ_LINUX)/platform/gtk_setup.o: CXXFLAGS += $(SDL2_CFLAGS)

# Native Linux SDL2 player (BYOA dynamic drop-in)
linux: $(SETUP_LINUX) $(CORE_OBJS_LINUX)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(SDL2_CFLAGS) $(CORE_OBJS_LINUX) src/platform/linux_sdl2_main.cpp $(SETUP_LINUX) $(SDL2_LIBS) -o $(BUILD_DIR)/OpenID4MissionDisks

# Standalone Native Windows x64 player (zero external DLLs, BYOA drop-in)
win64: $(CORE_OBJS_WIN64) $(OBJ_WIN64)/platform/win32_main.o $(SETUP_WIN) $(BUILD_DIR)/id4_recomp.exe win64-headless
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(CORE_OBJS_WIN64) $(OBJ_WIN64)/platform/win32_main.o $(SETUP_WIN) $(WIN_LDFLAGS) -o $(BUILD_DIR)/OpenID4MissionDisks.exe

# The input directory, its contents and even the selected disk set can change
# without a timestamp change. Always recheck, only recompile changed output.
$(BUILD_DIR)/generated/recomp_scripts.cpp: $(BUILD_DIR)/id4_recomp FORCE
	@test -n "$(DISKS_DIR)" || (echo "Set DISKS_DIR=/path/to/POWERDS (or a single .exe)" && exit 1)
	@mkdir -p $(BUILD_DIR)/generated
	@set -e; tmp=$$(mktemp "$@.XXXXXX"); trap 'rm -f "$$tmp"' EXIT; \
		"$<" --all "$(DISKS_DIR)" "$$tmp"; \
		if ! cmp -s "$$tmp" "$@"; then mv -f "$$tmp" "$@"; fi

$(OBJ_LINUX)/runtime/director_engine_static.o: src/runtime/director_engine.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(DEPFLAGS) -DID4_STATIC_RECOMP -c $< -o $@

$(OBJ_LINUX)/recomp_scripts.o: $(BUILD_DIR)/generated/recomp_scripts.cpp
	@mkdir -p $(dir $@)
	$(CXX) -std=c++20 -O1 -fno-exceptions -Isrc $(DEPFLAGS) -DID4_STATIC_RECOMP -c $< -o $@

$(OBJ_WIN64)/runtime/director_engine_static.o: src/runtime/director_engine.cpp
	@mkdir -p $(dir $@)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(DEPFLAGS) -DID4_STATIC_RECOMP -c $< -o $@

$(OBJ_WIN64)/recomp_scripts.o: $(BUILD_DIR)/generated/recomp_scripts.cpp
	@mkdir -p $(dir $@)
	$(WIN_CXX) -std=c++20 -O1 -fno-exceptions -Isrc $(DEPFLAGS) -DID4_STATIC_RECOMP -c $< -o $@

# True Ahead-Of-Time Statically-Recompiled Linux SDL2 binary (all 11 disks or 1 disk)
# Usage: make linux-static DISKS_DIR=/path/to/POWERDS
linux-static: $(SETUP_LINUX) $(CORE_OBJS_LINUX) $(OBJ_LINUX)/runtime/director_engine_static.o $(OBJ_LINUX)/recomp_scripts.o
	$(CXX) $(CXXFLAGS) $(SDL2_CFLAGS) -DID4_STATIC_RECOMP \
		$(filter-out $(OBJ_LINUX)/runtime/director_engine.o,$(CORE_OBJS_LINUX)) \
		$(OBJ_LINUX)/runtime/director_engine_static.o \
		$(OBJ_LINUX)/recomp_scripts.o \
		src/platform/linux_sdl2_main.cpp $(SETUP_LINUX) $(SDL2_LIBS) -o $(BUILD_DIR)/OpenID4MissionDisks-static

# True Ahead-Of-Time Statically-Recompiled headless verifier (Linux)
headless-static: $(CORE_OBJS_LINUX) $(OBJ_LINUX)/runtime/director_engine_static.o $(OBJ_LINUX)/recomp_scripts.o $(OBJ_LINUX)/platform/headless_main.o
	$(CXX) $(CXXFLAGS) -DID4_STATIC_RECOMP \
		$(filter-out $(OBJ_LINUX)/runtime/director_engine.o,$(CORE_OBJS_LINUX)) \
		$(OBJ_LINUX)/runtime/director_engine_static.o \
		$(OBJ_LINUX)/recomp_scripts.o \
		$(OBJ_LINUX)/platform/headless_main.o -o $(BUILD_DIR)/id4_headless_static

# True Ahead-Of-Time Statically-Recompiled standalone Windows x64 binary
win64-headless-static: $(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) $(OBJ_WIN64)/runtime/director_engine_static.o $(OBJ_WIN64)/recomp_scripts.o $(OBJ_WIN64)/platform/headless_main.o
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -o $(BUILD_DIR)/id4_headless_static.exe

win64-static: $(CORE_OBJS_WIN64) $(OBJ_WIN64)/runtime/director_engine_static.o $(OBJ_WIN64)/recomp_scripts.o $(OBJ_WIN64)/platform/win32_main.o $(SETUP_WIN)
	$(WIN_CXX) $(WIN_CXXFLAGS) -DID4_STATIC_RECOMP \
		$(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) \
		$(OBJ_WIN64)/runtime/director_engine_static.o \
		$(OBJ_WIN64)/recomp_scripts.o \
		$(OBJ_WIN64)/platform/win32_main.o $(SETUP_WIN) $(WIN_LDFLAGS) -o $(BUILD_DIR)/OpenID4MissionDisks-static.exe

$(BUILD_DIR)/hd_test: tests/hd_test.cpp $(CORE_OBJS_LINUX)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/hd_test.exe: tests/hd_test.cpp $(CORE_OBJS_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -o $@

$(BUILD_DIR)/stage_test: tests/stage_test.cpp $(CORE_OBJS_LINUX)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/stage_test_static: tests/stage_test.cpp $(filter-out $(OBJ_LINUX)/runtime/director_engine.o,$(CORE_OBJS_LINUX)) $(OBJ_LINUX)/runtime/director_engine_static.o $(OBJ_LINUX)/recomp_scripts.o
	$(CXX) $(CXXFLAGS) -DID4_STATIC_RECOMP $^ -o $@

# Build the synchronous presentation checks for a Windows test host.
win64-stage-tests: $(BUILD_DIR)/hd_test.exe $(BUILD_DIR)/stage_test.exe $(BUILD_DIR)/stage_test_static.exe

$(BUILD_DIR)/stage_test.exe: tests/stage_test.cpp $(CORE_OBJS_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -o $@

$(BUILD_DIR)/stage_test_static.exe: tests/stage_test.cpp $(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) $(OBJ_WIN64)/runtime/director_engine_static.o $(OBJ_WIN64)/recomp_scripts.o
	$(WIN_CXX) $(WIN_CXXFLAGS) -DID4_STATIC_RECOMP $^ -static -static-libgcc -static-libstdc++ -o $@

test-reference-static: headless-static $(BUILD_DIR)/stage_test_static
	ID4_HEADLESS="$(abspath $(BUILD_DIR)/id4_headless_static)" ID4_POWERDS_DIR="$(DISKS_DIR)" \
		ID4_STAGE_TEST="$(abspath $(BUILD_DIR)/stage_test_static)" \
		python3 -B -m unittest discover -s tests -p 'test_*reference.py' -v

test: headless $(BUILD_DIR)/stage_test $(BUILD_DIR)/hd_test
	$(BUILD_DIR)/stage_test
	$(BUILD_DIR)/hd_test
	ID4_HEADLESS="$(ID4_HEADLESS)" ID4_STAGE_TEST="$(abspath $(BUILD_DIR)/stage_test)" \
		python3 -B -m unittest discover -s tests -v

clean:
	rm -rf $(BUILD_DIR)
