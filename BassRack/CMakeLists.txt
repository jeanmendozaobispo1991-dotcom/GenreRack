cmake_minimum_required(VERSION 3.22)
project(BassRack VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

option(BASSRACK_COPY "Copiar el plugin a la carpeta VST3 del sistema tras compilar" OFF)

juce_add_plugin(BassRack
    COMPANY_NAME "GenreRack"
    PLUGIN_MANUFACTURER_CODE Gnrk
    PLUGIN_CODE Bsrk
    FORMATS VST3 Standalone
    PRODUCT_NAME "BassRack"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD ${BASSRACK_COPY}
    VST3_CATEGORIES Fx Distortion Dynamics)

juce_add_binary_data(BassRackData SOURCES
    Resources/ChakraPetch-Regular.ttf
    Resources/ChakraPetch-SemiBold.ttf
    Resources/ChakraPetch-Bold.ttf)

target_sources(BassRack PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(BassRack PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_options(BassRack PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(BassRack
    PRIVATE BassRackData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

option(BASSRACK_TESTS "Compilar la prueba offline de audio" OFF)
if(BASSRACK_TESTS)
    juce_add_console_app(BassRackTest PRODUCT_NAME "BassRackTest")
    target_sources(BassRackTest PRIVATE Tests/OfflineTest.cpp)
    target_compile_definitions(BassRackTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(BassRackTest PRIVATE BassRack BassRackData juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
