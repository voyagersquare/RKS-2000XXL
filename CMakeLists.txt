cmake_minimum_required(VERSION 3.22)

project(RKS2000XXL VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static MSVC runtime: the .exe runs on a clean Windows 11 without installing VC++ redistributables.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ------------------------------------------------------------------ JUCE
# Use a local checkout with -DRKS_JUCE_DIR=/path/to/JUCE, otherwise it is downloaded.
set(RKS_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(RKS_JUCE_DIR)
    add_subdirectory(${RKS_JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.17-security
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ------------------------------------------------------------------ app
juce_add_gui_app(RKS2000XXL
    PRODUCT_NAME "RKS-2000XXL"
    COMPANY_NAME "voyagersquare"
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/icon.png"
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE)

target_sources(RKS2000XXL PRIVATE
    src/Main.cpp
    src/MainComponent.cpp
    src/engine/Sampler.cpp
    src/engine/Voice.cpp
    src/engine/Sequencer.cpp
    src/lcd/LcdScreen.cpp
    src/os/Machine.cpp
    src/os/MainScreen.cpp
    src/os/Screen.cpp
    src/ui/Layout.cpp
    src/ui/PanelComponent.cpp
    src/ui/PhysicalKeys.cpp
    src/ui/SamplePicker.cpp
    src/ui/SoundTools.cpp
    src/os/NameScreen.cpp
    src/os/SampleScreen.cpp
    src/os/SequencerScreens.cpp
    src/os/StepEditScreen.cpp
    src/os/ProgramScreens.cpp
    src/os/TrimScreens.cpp
    src/os/EditSequenceScreen.cpp
    src/os/Project.cpp
    src/engine/Recorder.cpp
    src/engine/LoopbackCapture.cpp
    src/engine/SoundEdit.cpp
    src/engine/Effects.cpp
    src/engine/MpcFiles.cpp
    src/os/MixerScreens.cpp
    src/os/DiskScreens.cpp
    src/os/SongScreens.cpp
    src/os/MidiSyncScreens.cpp
    src/os/MiscScreens.cpp
    src/os/SeqWindows.cpp)

target_include_directories(RKS2000XXL PRIVATE src)

juce_add_binary_data(RKSAssets SOURCES
    assets/ui/panel.png
    assets/ui/slider_cap.png
    design/layout.json)

target_compile_definitions(RKS2000XXL PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:RKS2000XXL,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RKS2000XXL,JUCE_VERSION>"
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# ASIO (Windows): give the folder of the Steinberg ASIO SDK (the one that contains
# common/iasiodrv.h) with -DRKS_ASIO_SDK_DIR=...; the GitHub build downloads it.
set(RKS_ASIO_SDK_DIR "" CACHE PATH "Path to the Steinberg ASIO SDK (optional, Windows)")
if(WIN32 AND RKS_ASIO_SDK_DIR)
    if(EXISTS "${RKS_ASIO_SDK_DIR}/common/iasiodrv.h")
        message(STATUS "ASIO support: ${RKS_ASIO_SDK_DIR}")
        target_include_directories(RKS2000XXL PRIVATE "${RKS_ASIO_SDK_DIR}/common")
        target_compile_definitions(RKS2000XXL PRIVATE JUCE_ASIO=1)
    else()
        message(WARNING "RKS_ASIO_SDK_DIR has no common/iasiodrv.h: building without ASIO")
    endif()
endif()

target_link_libraries(RKS2000XXL
    PRIVATE
        RKSAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_audio_devices
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ------------------------------------------------------------------ tests
juce_add_console_app(RKSTests PRODUCT_NAME "RKSTests")
target_sources(RKSTests PRIVATE tests/SequencerTest.cpp src/engine/Sequencer.cpp)
target_include_directories(RKSTests PRIVATE src)
target_compile_definitions(RKSTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(RKSTests PRIVATE juce::juce_audio_basics PUBLIC juce::juce_recommended_config_flags)

juce_add_console_app(RKSEngineTests PRODUCT_NAME "RKSEngineTests")
target_sources(RKSEngineTests PRIVATE tests/EngineTest.cpp
    src/engine/Sampler.cpp src/engine/Voice.cpp src/engine/Sequencer.cpp
    src/engine/Recorder.cpp src/engine/LoopbackCapture.cpp
    src/engine/SoundEdit.cpp src/engine/Effects.cpp src/engine/MpcFiles.cpp src/os/Project.cpp)
target_include_directories(RKSEngineTests PRIVATE src)
target_compile_definitions(RKSEngineTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(RKSEngineTests PRIVATE juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
