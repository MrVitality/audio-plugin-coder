# Mania - nine-lane loop groove instrument (Manix Entertainment)
# WebView UI. Windows: VST3 (+ Standalone for testing). Linux: VST3 + Standalone (CI / dev only).

if(WIN32)
    set(MANIA_FORMATS VST3 Standalone)
    set(NEEDS_WEBVIEW2 TRUE)
    set(NEEDS_WEB_BROWSER FALSE)
elseif(APPLE)
    set(MANIA_FORMATS VST3 AU Standalone)
    set(NEEDS_WEBVIEW2 FALSE)
    set(NEEDS_WEB_BROWSER FALSE)
elseif(UNIX)
    set(MANIA_FORMATS VST3 Standalone)
    set(MANIA_LINUX TRUE)
    set(NEEDS_WEBVIEW2 FALSE)
    set(NEEDS_WEB_BROWSER TRUE)      # REQUIRED on Linux: links webkit2gtk + GTK
endif()

# ----------------------------------------------------------------------------
# Web UI (plugins/Mania/WebUI). File names must be unique: the editor serves by file name.
# ----------------------------------------------------------------------------
juce_add_binary_data(Mania_WebUI
    SOURCES
        WebUI/index.html
        WebUI/js/mania.js
        WebUI/js/juce/index.js
        WebUI/js/juce/check_native_interop.js
        WebUI/fonts/inter-latin-var.woff2
        WebUI/fonts/space-grotesk-latin-var.woff2
)

juce_add_plugin(Mania
    COMPANY_NAME "Manix Entertainment"
    PLUGIN_MANUFACTURER_CODE Mnix
    PLUGIN_CODE Mnia
    FORMATS ${MANIA_FORMATS}
    PRODUCT_NAME "Mania"
    BUNDLE_ID com.manixentertainment.mania
    VERSION 0.3.0
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    NEEDS_WEBVIEW2 ${NEEDS_WEBVIEW2}
    NEEDS_WEB_BROWSER ${NEEDS_WEB_BROWSER}
)

target_sources(Mania
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Parameters.cpp
        Source/session/ManiaSession.cpp
)

target_include_directories(Mania PRIVATE Source)

target_link_libraries(Mania
    PRIVATE
        Mania_WebUI
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_plugin_client
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_dsp
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

target_compile_definitions(Mania
    PUBLIC
        JUCE_WEB_BROWSER=1
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_FLAC=1
        JUCE_USE_OGGVORBIS=1
        JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0   # notes only: no 2,000+ hidden CC parameters in the DAW
)

if(WIN32)
    target_compile_definitions(Mania PUBLIC JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1)
endif()
if(MANIA_LINUX)
    target_compile_definitions(Mania PUBLIC JUCE_JACK=1)   # Linux standalone/dev builds
endif()

# ----------------------------------------------------------------------------
# Shared engine sources (plugin + tests)
# ----------------------------------------------------------------------------
set(MANIA_CORE_SOURCES
    Source/library/LoopNaming.cpp
    Source/library/LoopInfo.cpp
    Source/library/LoopLibrary.cpp
    Source/library/LoopRatings.cpp
    Source/library/KeyDetect.cpp
    Source/engine/LoopRenderer.cpp
    Source/engine/LanePlayer.cpp
    Source/engine/MasterFX.cpp
)
target_sources(Mania PRIVATE ${MANIA_CORE_SOURCES})
target_include_directories(Mania PRIVATE Source/third_party/signalsmith)

# ----------------------------------------------------------------------------
# Unit tests: ManiaTests console app (not built by build-and-install.ps1)
#   cmake --build build --target ManiaTests && ./ManiaTests
# ----------------------------------------------------------------------------
juce_add_console_app(ManiaTests PRODUCT_NAME "ManiaTests")
target_sources(ManiaTests PRIVATE
    Tests/TestMain.cpp
    Tests/NamingTests.cpp
    Tests/EngineTests.cpp
    Tests/SessionTests.cpp
    Tests/FeatureTests.cpp
    Tests/LaunchTests.cpp
    Source/Parameters.cpp
    Source/session/ManiaSession.cpp
    ${MANIA_CORE_SOURCES}
)
target_include_directories(ManiaTests PRIVATE Source Source/third_party/signalsmith)
target_compile_definitions(ManiaTests PRIVATE
    JUCE_UNIT_TESTS=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_MODAL_LOOPS_PERMITTED=1
)
target_link_libraries(ManiaTests PRIVATE
    juce::juce_audio_processors
    juce::juce_gui_basics
    juce::juce_core
    juce::juce_events
    juce::juce_audio_basics
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_data_structures
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# ----------------------------------------------------------------------------
# Host test: loads the built Mania.vst3 like a DAW (no editor), plays a pack.
#   ManiaHostTest <path/to/Mania.vst3> <pack folder or zip>
# ----------------------------------------------------------------------------
juce_add_console_app(ManiaHostTest PRODUCT_NAME "ManiaHostTest")
target_sources(ManiaHostTest PRIVATE Tests/HostTest.cpp)
target_compile_definitions(ManiaHostTest PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_MODAL_LOOPS_PERMITTED=1
)
target_link_libraries(ManiaHostTest PRIVATE
    juce::juce_audio_processors
    juce::juce_gui_basics
    PUBLIC
    juce::juce_recommended_config_flags
)
add_dependencies(ManiaHostTest Mania_VST3)
