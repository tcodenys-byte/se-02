cmake_minimum_required(VERSION 3.22)
project(SE02 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    # static runtime so the .vst3 has no VC++ redistributable dependency
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(SE02_BUILD_TOOLS "Build the offline render test tool" ON)
option(SE02_DEV_SNAPSHOT "Developer UI snapshot hook" OFF)
set(JUCE_PATH "" CACHE PATH "Path to a local JUCE checkout (optional)")

if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(SE02
    COMPANY_NAME "byte"
    COMPANY_WEBSITE "https://github.com/tcodenys-byte/se-02"
    PRODUCT_NAME "SE-02"
    BUNDLE_ID "com.byte.se02"
    PLUGIN_MANUFACTURER_CODE Byte
    PLUGIN_CODE Se02
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth Mono
    DESCRIPTION "SE-02 analog monosynth emulation by byte")

juce_generate_juce_header(SE02)

file(GLOB SE02_FACTORY_PRESETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/presets/factory/*.PRM)
juce_add_binary_data(SE02_Presets SOURCES ${SE02_FACTORY_PRESETS})

target_sources(SE02 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/engine/Engine.cpp)

target_include_directories(SE02 PRIVATE Source)

target_compile_definitions(SE02 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    SE02_DEV_SNAPSHOT=$<BOOL:${SE02_DEV_SNAPSHOT}>)

target_link_libraries(SE02
    PRIVATE
        SE02_Presets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(SE02_BUILD_TOOLS)
    add_executable(se02_render tools/render.cpp Source/engine/Engine.cpp)
    target_include_directories(se02_render PRIVATE Source)
endif()
