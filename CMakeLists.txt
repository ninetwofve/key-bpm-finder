cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS supported")
project(KeyBpmFinder VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(KeyBpmFinder
    COMPANY_NAME "Personal"
    PLUGIN_MANUFACTURER_CODE Prsn
    PLUGIN_CODE Kb01
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Analyzer
    COPY_PLUGIN_AFTER_BUILD ${APPLE}
    PRODUCT_NAME "Key BPM Finder")

target_sources(KeyBpmFinder PRIVATE
    Source/Analyzer.h
    Source/KeyBpmProcessor.cpp Source/KeyBpmProcessor.h
    Source/KeyBpmEditor.cpp Source/KeyBpmEditor.h)

target_compile_definitions(KeyBpmFinder PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(KeyBpmFinder
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# ---- test tools (not part of the normal build) ----
juce_add_console_app(KeyBpmProcessorTest PRODUCT_NAME "KeyBpmProcessorTest")
target_sources(KeyBpmProcessorTest PRIVATE tests/KeyBpmProcessorTest.cpp Source/KeyBpmProcessor.cpp Source/KeyBpmEditor.cpp)
target_compile_definitions(KeyBpmProcessorTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(KeyBpmProcessorTest PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)

juce_add_console_app(UiSnapshot PRODUCT_NAME "UiSnapshot")
target_sources(UiSnapshot PRIVATE tests/UiSnapshot.cpp Source/KeyBpmProcessor.cpp Source/KeyBpmEditor.cpp)
target_compile_definitions(UiSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(UiSnapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)

set_target_properties(KeyBpmProcessorTest UiSnapshot PROPERTIES EXCLUDE_FROM_ALL TRUE)
