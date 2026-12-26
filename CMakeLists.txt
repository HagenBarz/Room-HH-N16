cmake_minimum_required(VERSION 3.22)

# ===========================================================================
# Plugin-specific configuration (ONLY edit this block for a new plugin)
# ===========================================================================
set(PLUGIN_TARGET               "RoomHHN16")
set(PLUGIN_PRODUCT_NAME         "Room HH-N16")
set(PLUGIN_PLUGIN_NAME          "${PLUGIN_PRODUCT_NAME}")
set(PLUGIN_DESCRIPTION          "True-Stereo N=16 Permuted Householder FDN Room & Space Reverb")
set(PLUGIN_BUNDLE_ID            "com.HabatheJut.RoomHHN16")
set(PLUGIN_MANUFACTURER_CODE    "HbTJ")
set(PLUGIN_CODE                 "Ax55")
set(PLUGIN_VERSION              "1.0.0" CACHE STRING "Plugin version (major.minor.patch)")

set(PLUGIN_IS_SYNTH             FALSE)
set(PLUGIN_NEEDS_MIDI_INPUT     FALSE)
set(PLUGIN_NEEDS_MIDI_OUTPUT    FALSE)
set(PLUGIN_IS_MIDI_EFFECT       FALSE)
set(PLUGIN_VST3_CATEGORIES      Fx Reverb)
set(PLUGIN_AU_MAIN_TYPE         kAudioUnitType_Effect)
set(PLUGIN_AU_EXPORT_PREFIX     "${PLUGIN_TARGET}AU")
set(PLUGIN_LV2_URI              "https://hagenbarz.de/plugins/${PLUGIN_TARGET}")
set(PLUGIN_LV2_CLASS            ReverbPlugin)
set(PLUGIN_GENERATE_JUCE_HEADER TRUE)

set(PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/DSP/DelayLine.h
    Source/DSP/AbsorptionFilter.h
    Source/DSP/AllpassDiffusor.h
    Source/DSP/EarlyReflections.h
    Source/DSP/HouseholderFDN.h
    Source/DSP/RoomHHN16Engine.h
    Source/Presets/PresetManager.h
    Source/UI/ReverbVisualizer.h
    Source/UI/RoomHHN16LookAndFeel.h
)

set(PLUGIN_JUCE_LIBS
    juce::juce_audio_utils
)
# ===========================================================================
# Standard portable build setup (identical across all plugins)
# ===========================================================================

# macOS defaults (Universal Binary arm64 + x86_64, macOS 11.0+)
if(APPLE)
    if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET STREQUAL "")
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
    endif()
    if(NOT DEFINED CMAKE_OSX_ARCHITECTURES OR CMAKE_OSX_ARCHITECTURES STREQUAL "")
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS build architectures")
    endif()
endif()

project(${PLUGIN_TARGET} VERSION ${PLUGIN_VERSION} LANGUAGES C CXX)

if(UNIX AND CMAKE_BINARY_DIR MATCHES "'")
    message(FATAL_ERROR
        "CMAKE_BINARY_DIR contains a single quote ('): ${CMAKE_BINARY_DIR}\n"
        "JUCE's vst3_helper post-build command uses shell redirection that breaks on single quotes in the build path.\n"
        "Please pass an out-of-tree build directory without quotes (e.g. -B /tmp/plugin-build).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

# ---------------------------------------------------------------------------
# Optimisations (GCC/Clang; MSVC uses its defaults + JUCE recommended flags)
# ---------------------------------------------------------------------------
option(PLUGIN_AGGRESSIVE_OPT "Use -O3 + LTO + sse4.1" ON)

if(PLUGIN_AGGRESSIVE_OPT AND NOT MSVC)
    set(CMAKE_C_FLAGS_RELEASE          "-O3 -DNDEBUG" CACHE STRING "" FORCE)
    set(CMAKE_CXX_FLAGS_RELEASE        "-O3 -DNDEBUG" CACHE STRING "" FORCE)
    set(CMAKE_C_FLAGS_RELWITHDEBINFO   "-O3 -g -DNDEBUG" CACHE STRING "" FORCE)
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O3 -g -DNDEBUG" CACHE STRING "" FORCE)
endif()

# Static MSVC runtime so Windows binaries need no external VC++ redistributable
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ---------------------------------------------------------------------------
# JUCE (uses local JUCE_DIR / ENV{JUCE_DIR} if available, else FetchContent)
# ---------------------------------------------------------------------------
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout")
set(JUCE_GIT_TAG "9.0.7" CACHE STRING "JUCE git tag")
option(PLUGIN_COPY_AFTER_BUILD "Copy plugins after build" OFF)

if(NOT JUCE_DIR AND DEFINED ENV{JUCE_DIR} AND EXISTS "$ENV{JUCE_DIR}/CMakeLists.txt")
    set(JUCE_DIR "$ENV{JUCE_DIR}")
endif()

if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE at ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    message(STATUS "Fetching JUCE ${JUCE_GIT_TAG}")
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${JUCE_GIT_TAG}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# Plugin formats & target
# ---------------------------------------------------------------------------
if(APPLE)
    set(PLUGIN_DEFAULT_FORMATS AU VST3 LV2 Standalone)
else()
    set(PLUGIN_DEFAULT_FORMATS VST3 LV2 Standalone)
endif()

set(PLUGIN_FORMATS "${PLUGIN_DEFAULT_FORMATS}" CACHE STRING "Plugin formats")

set(_extra_plugin_args "")
if(NOT DEFINED ENV{CI})
    if(APPLE AND DEFINED ENV{HOME})
        list(APPEND _extra_plugin_args VST3_COPY_DIR "$ENV{HOME}/Library/Audio/Plug-Ins/VST3/Haba the Jut")
    elseif(UNIX AND DEFINED ENV{HOME})
        list(APPEND _extra_plugin_args VST3_COPY_DIR "$ENV{HOME}/.vst3/Haba the Jut")
    elseif(WIN32 AND DEFINED ENV{CommonProgramFiles})
        file(TO_CMAKE_PATH "$ENV{CommonProgramFiles}" _win_common_files)
        list(APPEND _extra_plugin_args VST3_COPY_DIR "${_win_common_files}/VST3/Haba the Jut")
    endif()
endif()

juce_add_plugin(${PLUGIN_TARGET}
    VERSION                     "${PROJECT_VERSION}"
    COMPANY_NAME                "Haba the Jut"
    COMPANY_WEBSITE             "https://hagenbarz.de"
    COMPANY_EMAIL               "mail@hagenbarz.de"
    COMPANY_COPYRIGHT           "Copyright (C) Haba the Jut"
    BUNDLE_ID                   "${PLUGIN_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE    ${PLUGIN_MANUFACTURER_CODE}
    PLUGIN_CODE                 ${PLUGIN_CODE}
    PRODUCT_NAME                "${PLUGIN_PRODUCT_NAME}"
    PLUGIN_NAME                 "${PLUGIN_PLUGIN_NAME}"
    DESCRIPTION                 "${PLUGIN_DESCRIPTION}"
    IS_SYNTH                    ${PLUGIN_IS_SYNTH}
    NEEDS_MIDI_INPUT            ${PLUGIN_NEEDS_MIDI_INPUT}
    NEEDS_MIDI_OUTPUT           ${PLUGIN_NEEDS_MIDI_OUTPUT}
    IS_MIDI_EFFECT              ${PLUGIN_IS_MIDI_EFFECT}
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${PLUGIN_COPY_AFTER_BUILD}
    FORMATS                     ${PLUGIN_FORMATS}
    VST3_CATEGORIES             ${PLUGIN_VST3_CATEGORIES}
    AU_MAIN_TYPE                ${PLUGIN_AU_MAIN_TYPE}
    AU_EXPORT_PREFIX            ${PLUGIN_AU_EXPORT_PREFIX}
    LV2URI                      "${PLUGIN_LV2_URI}"
    LV2_PLUGIN_CLASS            ${PLUGIN_LV2_CLASS}
    NEEDS_WEB_BROWSER           FALSE
    NEEDS_CURL                  FALSE
    ${_extra_plugin_args}
)

if(PLUGIN_GENERATE_JUCE_HEADER)
    juce_generate_juce_header(${PLUGIN_TARGET})
endif()

target_sources(${PLUGIN_TARGET}
    PRIVATE
        ${PLUGIN_SOURCES}
)

if(MSVC)
    target_compile_options(${PLUGIN_TARGET} PRIVATE /utf-8)
elseif(PLUGIN_AGGRESSIVE_OPT)
    target_compile_options(${PLUGIN_TARGET}
        PRIVATE
            -fno-math-errno
            -fno-trapping-math
    )
    # SSE4.1 only on x86 (not for the macOS Universal Binary)
    if(NOT APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(${PLUGIN_TARGET} PRIVATE -msse4.1)
    endif()
endif()

target_compile_definitions(${PLUGIN_TARGET}
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        $<$<BOOL:${WIN32}>:NOMINMAX>
        $<$<BOOL:${WIN32}>:_USE_MATH_DEFINES>
)

target_link_libraries(${PLUGIN_TARGET}
    PRIVATE
        ${PLUGIN_JUCE_LIBS}
    PUBLIC
        juce::juce_recommended_config_flags
        $<$<BOOL:${PLUGIN_AGGRESSIVE_OPT}>:juce::juce_recommended_lto_flags>
        juce::juce_recommended_warning_flags
)

if(PLUGIN_AGGRESSIVE_OPT)
    target_link_options(${PLUGIN_TARGET}
        PUBLIC
            $<$<AND:$<CXX_COMPILER_ID:GNU>,$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>>:-flto=auto>
    )
endif()
# ---------------------------------------------------------------------------
# Standalone DSP verification test suite (CTest)
# ---------------------------------------------------------------------------
option(ROOMHHN16_BUILD_TESTS "Build standalone DSP verification test suite" ON)
if(ROOMHHN16_BUILD_TESTS)
    enable_testing()
    add_executable(dsp_verify Tests/dsp_verify.cpp)
    target_include_directories(dsp_verify PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
    if(MSVC)
        target_compile_options(dsp_verify PRIVATE /utf-8 /W3 $<$<CONFIG:Release>:/O2>)
        target_compile_definitions(dsp_verify PRIVATE NOMINMAX)
    else()
        target_compile_options(dsp_verify PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3;-fno-math-errno;-fno-trapping-math>)
    endif()
    add_test(NAME dsp_verify COMMAND dsp_verify)
endif()
