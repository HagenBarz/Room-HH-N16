cmake_minimum_required(VERSION 3.22)

if(APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
endif()

project(RoomHHN16 VERSION 1.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    # Link MSVC runtime statically so Windows plugin binaries do not require VC++ Redistributable
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional; fetches JUCE via Git if empty)")
set(JUCE_GIT_TAG "9.0.7" CACHE STRING "JUCE git tag to fetch when JUCE_DIR is not provided")
option(ROOMHHN16_COPY_PLUGIN_AFTER_BUILD "Copy built plugins to standard user plugin folders after build" OFF)
option(ROOMHHN16_BUILD_TESTS "Build standalone DSP verification test suite" ON)

if(NOT JUCE_DIR AND DEFINED ENV{JUCE_DIR} AND EXISTS "$ENV{JUCE_DIR}/CMakeLists.txt")
    set(JUCE_DIR "$ENV{JUCE_DIR}")
endif()

if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Room HH-N16: using local JUCE at ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    message(STATUS "Room HH-N16: fetching JUCE ${JUCE_GIT_TAG} via FetchContent")
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${JUCE_GIT_TAG}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(ROOMHHN16_DEFAULT_FORMATS AU VST3 LV2 Standalone)
else()
    set(ROOMHHN16_DEFAULT_FORMATS VST3 LV2 Standalone)
endif()
set(ROOMHHN16_FORMATS "${ROOMHHN16_DEFAULT_FORMATS}" CACHE STRING "Plugin formats to build")

set(_extra_plugin_args "")
if(UNIX AND NOT APPLE AND DEFINED ENV{HOME})
    list(APPEND _extra_plugin_args VST3_COPY_DIR "$ENV{HOME}/.vst3/Haba the Jut")
endif()

juce_add_plugin(RoomHHN16
    VERSION                     "${PROJECT_VERSION}"
    COMPANY_NAME                "Haba the Jut"
    COMPANY_WEBSITE             "https://hagenbarz.de"
    COMPANY_EMAIL               "mail@hagenbarz.de"
    COMPANY_COPYRIGHT           "Copyright (C) Haba the Jut"
    BUNDLE_ID                   "com.HabatheJut.RoomHHN16"
    PLUGIN_MANUFACTURER_CODE    HbTJ
    PLUGIN_CODE                 Ax55
    PRODUCT_NAME                "Room HH-N16"
    PLUGIN_NAME                 "Room HH-N16"
    DESCRIPTION                 "True-Stereo N=16 Permuted Householder FDN Room & Space Reverb"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${ROOMHHN16_COPY_PLUGIN_AFTER_BUILD}
    FORMATS                     ${ROOMHHN16_FORMATS}
    VST3_CATEGORIES             Fx Reverb
    AU_MAIN_TYPE                kAudioUnitType_Effect
    AU_EXPORT_PREFIX            RoomHHN16AU
    LV2URI                      "https://hagenbarz.de/plugins/RoomHHN16"
    LV2_PLUGIN_CLASS            ReverbPlugin
    NEEDS_WEB_BROWSER           FALSE
    NEEDS_CURL                  FALSE
    ${_extra_plugin_args}
)

juce_generate_juce_header(RoomHHN16)

target_sources(RoomHHN16
    PRIVATE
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

target_compile_definitions(RoomHHN16
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        $<$<BOOL:${WIN32}>:NOMINMAX>
)

# Portable Release math optimizations (explicitly no -march=native / -mavx for broad x86-64 compatibility)
if(MSVC)
    target_compile_options(RoomHHN16 PRIVATE /utf-8 $<$<CONFIG:Release>:/Oi;/Ot>)
else()
    target_compile_options(RoomHHN16 PRIVATE $<$<CONFIG:Release>:-fno-math-errno;-fno-trapping-math>)
endif()

target_link_libraries(RoomHHN16
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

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
