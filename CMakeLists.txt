cmake_minimum_required(VERSION 3.22)

# Link the MSVC runtime statically so the Windows VST3 loads on a machine that
# has never installed the Visual C++ Redistributable. Must precede project().
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Athanor VERSION 0.1.1)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ATHANOR_COPY_AFTER_BUILD "Copy plugin into the system plugin folders after building" OFF)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(AthanorAssets
    SOURCES
        Assets/plate.svg
        Assets/dial.svg
        Assets/knob_base.svg
        Assets/knob_cap_solve.svg
        Assets/knob_cap_coagula.svg
        Assets/lamp.svg
        Assets/screw.svg
        Assets/button_up.svg
        Assets/button_down.svg
)

# The DSP stages, shared by the plugin and the tests.
set(ATHANOR_DSP_SOURCES
    Source/AthanorDSP.cpp
    Source/AutoGate.cpp
    Source/ResonanceSuppressor.cpp
    Source/AutoLeveler.cpp
    Source/Ferment.cpp
    Source/DynamicAir.cpp
    Source/VocalLimiter.cpp
)

# Pushes real synthetic audio through each stage and the whole chain and checks the
# output against expected behaviour, so a stage that compiles but does nothing is caught.
option(ATHANOR_BUILD_TESTS "Build the Athanor_Tests DSP test executable" ON)

if (ATHANOR_BUILD_TESTS)
    juce_add_console_app(Athanor_Tests PRODUCT_NAME "Athanor Tests")
    target_sources(Athanor_Tests PRIVATE Tests/AthanorTests.cpp ${ATHANOR_DSP_SOURCES})
    target_include_directories(Athanor_Tests PRIVATE Source)
    target_compile_definitions(Athanor_Tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(Athanor_Tests
        PRIVATE juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    enable_testing()
    add_test(NAME AthanorTests COMMAND Athanor_Tests)
endif()

juce_add_plugin(Athanor
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Latticeworks"
    BUNDLE_ID "com.latticeworks.athanor"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${ATHANOR_COPY_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE Ltcw
    PLUGIN_CODE Athn
    FORMATS VST3 AU
    PRODUCT_NAME "Athanor"
)

target_sources(Athanor
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/BrassLookAndFeel.cpp
        Source/DialView.cpp
        ${ATHANOR_DSP_SOURCES}
)

target_compile_definitions(Athanor
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(Athanor
    PRIVATE
        AthanorAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
