cmake_minimum_required(VERSION 3.22)
project(PsyFM VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(PSYFM_FORMATS VST3 AU)
else()
    set(PSYFM_FORMATS VST3)
endif()

juce_add_plugin(PsyFM
    COMPANY_NAME "Erreti"
    BUNDLE_ID "com.erreti.psyfm"
    PLUGIN_MANUFACTURER_CODE Erti
    PLUGIN_CODE PsFm
    FORMATS ${PSYFM_FORMATS}
    PRODUCT_NAME "PsyFM"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

target_sources(PsyFM PRIVATE
    PsyFMProcessor.cpp
    PsyFMEditor.cpp
    PsyComponents.cpp
    SmartPresets.cpp)

target_compile_definitions(PsyFM PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(PsyFM
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
