cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "macOS architectures to build")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(SampleScout VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SS_BUILD_TESTS "Build the command-line self-test" OFF)
option(SS_STANDALONE "Also build a standalone app (local testing)" OFF)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(SS_FORMATS VST3 AU)
if(SS_STANDALONE)
    list(APPEND SS_FORMATS Standalone)
endif()

juce_add_plugin(SampleScout
    PRODUCT_NAME "Sample Scout"
    COMPANY_NAME "dgussmann"
    BUNDLE_ID com.dgussmann.samplescout
    PLUGIN_MANUFACTURER_CODE Dgsm
    PLUGIN_CODE Ssc1
    FORMATS ${SS_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

target_sources(SampleScout PRIVATE Source/Analysis.cpp Source/Library.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(SampleScout PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(SampleScout
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(SS_BUILD_TESTS)
    add_executable(SampleScoutTests Tests/SelfTest.cpp Source/Analysis.cpp)
    target_include_directories(SampleScoutTests PRIVATE Source)
endif()

if(SS_BUILD_TESTS)
    juce_add_console_app(LibraryBench PRODUCT_NAME "LibraryBench")
    target_sources(LibraryBench PRIVATE Tests/LibraryBench.cpp Source/Analysis.cpp Source/Library.cpp)
    target_include_directories(LibraryBench PRIVATE Source)
    target_compile_definitions(LibraryBench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(LibraryBench PRIVATE juce::juce_audio_formats juce::juce_events PUBLIC juce::juce_recommended_config_flags)
endif()
