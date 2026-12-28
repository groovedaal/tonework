cmake_minimum_required(VERSION 3.22)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING "Minimum iPadOS version")
else()
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
endif()
project(Tonework VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS YES)

# JUCE: use -DJUCE_DIR_LOCAL=/path/to/JUCE to skip the download.
if(JUCE_DIR_LOCAL)
    add_subdirectory(${JUCE_DIR_LOCAL} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(TW_FORMATS AUv3 Standalone)
elseif(APPLE)
    set(TW_FORMATS VST3 AU Standalone)
else()
    set(TW_FORMATS VST3 Standalone)
endif()

set(TW_BUNDLE_ID "com.groovedaal.tonework" CACHE STRING "Bundle identifier (unique to your Apple account)")
option(TW_INSTALL "Install the plugins into the user folders when building" OFF)
option(TW_TESTS "Build the tests" OFF)

juce_add_plugin(Tonework
    PRODUCT_NAME "Tonework"
    COMPANY_NAME "Groovedaal"
    BUNDLE_ID "${TW_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE Grvd
    PLUGIN_CODE Tnwk
    FORMATS ${TW_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Instrument Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${TW_INSTALL}
    TARGETED_DEVICE_FAMILY "1,2"
    IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown
    IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
    BACKGROUND_AUDIO_ENABLED TRUE
    FILE_SHARING_ENABLED TRUE
    DOCUMENT_BROWSER_ENABLED TRUE)

file(GLOB TW_SOUNDS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/Sounds/*.twpk)
juce_add_binary_data(ToneworkData SOURCES
    Resources/FifteenTwenty.otf
    Resources/FifteenTwenty-Demi.otf
    Resources/FifteenTwenty-Bold.otf
    ${TW_SOUNDS})
set_target_properties(ToneworkData PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Tonework PRIVATE
    Source/Samples.cpp
    Source/FactoryData.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Finish.cpp)

target_compile_definitions(Tonework PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=0
    TW_VERSION="${PROJECT_VERSION}")

target_link_libraries(Tonework
    PRIVATE ToneworkData juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(TW_TESTS)
    juce_add_console_app(ToneworkTests PRODUCT_NAME "ToneworkTests")
    target_sources(ToneworkTests PRIVATE Tests/main.cpp Source/Samples.cpp Source/FactoryData.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Finish.cpp)
    target_include_directories(ToneworkTests PRIVATE Source)
    target_compile_definitions(ToneworkTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="Tonework" TW_VERSION="${PROJECT_VERSION}")
    target_link_libraries(ToneworkTests PRIVATE ToneworkData juce::juce_audio_utils
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
