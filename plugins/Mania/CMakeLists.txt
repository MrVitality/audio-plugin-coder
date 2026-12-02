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
    VERSION 0.1.0
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT FALSE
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
)

if(WIN32)
    target_compile_definitions(Mania PUBLIC JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1)
endif()
