cmake_minimum_required(VERSION 3.22)
project(GenesisRedux VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE Configuration
# Download JUCE or point to local installation
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 7.0.9
)
FetchContent_MakeAvailable(JUCE)

# Main Application
juce_add_gui_app(GenesisRedux
    PRODUCT_NAME "Genesis Redux"
    COMPANY_NAME "GenesisAudio"
    BUNDLE_ID "com.genesisaudio.redux"
    ICON_BIG ""
    ICON_SMALL ""
)

# Source files - minimal for testing
target_sources(GenesisRedux PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/MainComponent.h
    Source/JuceIncludes.h
)

# Include Source directory for headers
target_include_directories(GenesisRedux PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)

target_compile_definitions(GenesisRedux PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:GenesisRedux,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:GenesisRedux,JUCE_VERSION>"
)

target_link_libraries(GenesisRedux PRIVATE
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_audio_basics
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
