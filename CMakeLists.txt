cmake_minimum_required(VERSION 3.22)

# The oldest macOS the plugin runs on. Without this, a build only runs on the
# system version it was built on or newer. Has to come before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(CrushJoints VERSION 0.9.0 LANGUAGES C CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Path to a local JUCE checkout. Looked up in the JUCE_ROOT environment variable
# and in a JUCE folder next to or above this repository. Override with:
#   cmake -B build -DJUCE_ROOT=/path/to/JUCE
set(default_juce_root "")

foreach(candidate "$ENV{JUCE_ROOT}" "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" "${CMAKE_CURRENT_SOURCE_DIR}/../../JUCE")
    if(NOT default_juce_root AND EXISTS "${candidate}/CMakeLists.txt")
        get_filename_component(default_juce_root "${candidate}" ABSOLUTE)
    endif()
endforeach()

set(JUCE_ROOT "${default_juce_root}" CACHE PATH "Path to the JUCE source tree")

if(NOT EXISTS "${JUCE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR
        "JUCE was not found at '${JUCE_ROOT}'. "
        "Pass -DJUCE_ROOT=/path/to/JUCE when configuring.")
endif()

add_subdirectory("${JUCE_ROOT}" JUCE-Build)

# Create the plugin
juce_add_plugin(CrushJoints
    COMPANY_NAME "rurouni flojo"
    BUNDLE_ID "com.rurouniflojo.crushjoints"
    PLUGIN_NAME "CrushJoints"
    PLUGIN_CODE "CJTS"
    PLUGIN_MANUFACTURER_CODE "Rflo"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Distortion Dynamics Filter
    FORMATS VST3 AU Standalone
)

# Add JUCE modules
target_compile_definitions(CrushJoints
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STRICT_MODE=1
        JUCE_VST3_CAN_REPLACE_VST2=0
)

# Add JUCE modules for audio processing and GUI
target_link_libraries(CrushJoints
    PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Add source files
target_sources(CrushJoints
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/GUI/CrushJointsLookAndFeel.cpp
        Source/GUI/LockButton.cpp
        Source/GUI/ChainStrip.cpp
        Source/GUI/LevelMeter.cpp
        Source/GUI/ModuleFoot.cpp
        Source/GUI/PresetBrowser.cpp
        Source/DSP/Distortion.cpp
        Source/DSP/LadderFilter.cpp
        Source/DSP/Compressor.cpp
        Source/DSP/Master.cpp
        Source/Common/CamelCrusherCoeffs.cpp
        Source/Common/CutoffCurve.cpp
        Source/Common/Presets.cpp
)

# Set include directories
target_include_directories(CrushJoints
    PRIVATE
        Source
        Source/DSP
        Source/Common
)

#==============================================================================
# Offline DSP tests
option(CRUSHJOINTS_BUILD_TESTS "Build the offline DSP test executable" ON)

if(CRUSHJOINTS_BUILD_TESTS)
    juce_add_console_app(CrushJointsTests PRODUCT_NAME "CrushJointsTests")

    target_compile_definitions(CrushJointsTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_STRICT_MODE=1
    )

    target_sources(CrushJointsTests
        PRIVATE
            Tests/DSPTests.cpp
            Source/DSP/Distortion.cpp
            Source/DSP/LadderFilter.cpp
            Source/DSP/Compressor.cpp
            Source/DSP/Master.cpp
            Source/Common/CamelCrusherCoeffs.cpp
            Source/Common/CutoffCurve.cpp
            Source/Common/Presets.cpp
    )

    target_include_directories(CrushJointsTests
        PRIVATE
            Source
            Source/DSP
            Source/Common
    )

    target_link_libraries(CrushJointsTests
        PRIVATE
            juce::juce_dsp
            juce::juce_audio_basics
            juce::juce_core
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    #--------------------------------------------------------------------------
    # Processor-level tests: A/B state, program changes and plugin state.
    juce_add_console_app(CrushJointsProcessorTests PRODUCT_NAME "CrushJointsProcessorTests")

    target_compile_definitions(CrushJointsProcessorTests
        PRIVATE
            JucePlugin_Name="CrushJoints"
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_STRICT_MODE=1
    )

    target_sources(CrushJointsProcessorTests
        PRIVATE
            Tests/ProcessorTests.cpp
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp
            Source/GUI/CrushJointsLookAndFeel.cpp
            Source/GUI/LockButton.cpp
            Source/GUI/ChainStrip.cpp
            Source/GUI/LevelMeter.cpp
            Source/GUI/ModuleFoot.cpp
            Source/GUI/PresetBrowser.cpp
            Source/DSP/Distortion.cpp
            Source/DSP/LadderFilter.cpp
            Source/DSP/Compressor.cpp
            Source/DSP/Master.cpp
            Source/Common/CamelCrusherCoeffs.cpp
            Source/Common/CutoffCurve.cpp
            Source/Common/Presets.cpp
    )

    target_include_directories(CrushJointsProcessorTests
        PRIVATE
            Source
            Source/DSP
            Source/Common
    )

    target_link_libraries(CrushJointsProcessorTests
        PRIVATE
            juce::juce_audio_processors
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_gui_basics
            juce::juce_gui_extra
            juce::juce_audio_basics
            juce::juce_core
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()

#==============================================================================
# Offline renderer used by tools/analysis to compare the DSP chain with the original
option(CRUSHJOINTS_BUILD_TOOLS "Build the offline renderer used by tools/analysis" OFF)

if(CRUSHJOINTS_BUILD_TOOLS)
    juce_add_console_app(CrushJointsRender PRODUCT_NAME "cjrender")

    target_compile_definitions(CrushJointsRender
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_STRICT_MODE=1
    )

    target_sources(CrushJointsRender
        PRIVATE
            tools/analysis/cjrender.cpp
            Source/DSP/Distortion.cpp
            Source/DSP/LadderFilter.cpp
            Source/DSP/Compressor.cpp
            Source/DSP/Master.cpp
            Source/Common/CamelCrusherCoeffs.cpp
            Source/Common/CutoffCurve.cpp
    )

    target_include_directories(CrushJointsRender
        PRIVATE
            Source
            Source/DSP
            Source/Common
    )

    target_link_libraries(CrushJointsRender
        PRIVATE
            juce::juce_dsp
            juce::juce_audio_basics
            juce::juce_core
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()
