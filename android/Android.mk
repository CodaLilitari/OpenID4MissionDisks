LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := mission
LOCAL_SRC_FILES := \
    ../src/launcher/disk_catalog.cpp \
    ../src/launcher/recipes.cpp \
    ../src/launcher/library.cpp \
    ../src/extract/projector_loader.cpp \
    ../src/runtime/lingo_value.cpp \
    ../src/runtime/audio_mixer.cpp \
    ../src/runtime/hd_audio.cpp \
    ../src/runtime/hd_textures.cpp \
    ../src/runtime/enhancements.cpp \
    ../src/runtime/stage.cpp \
    ../src/runtime/director_engine.cpp \
    ../src/platform/android_player.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH)/../src $(JNI_HEADERS)
LOCAL_CPPFLAGS := -std=c++20 -Wall -Wextra -fvisibility=hidden
LOCAL_CPP_FEATURES := exceptions rtti
LOCAL_LDFLAGS := -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384
LOCAL_LDLIBS := -laaudio
include $(BUILD_SHARED_LIBRARY)
