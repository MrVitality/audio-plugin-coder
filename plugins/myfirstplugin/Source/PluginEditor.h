#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#ifdef _WIN32
  #include <windows.h>
  #include <shobjidl.h>
#endif
#include "PluginProcessor.h"

//==============================================================================
/**
 * myfirstplugin Editor - WebView2 UI Integration
 *
 * CRITICAL: Member declaration order MUST be:
 * 1. Parameter relays (destroyed last)
 * 2. WebBrowserComponent (destroyed middle)
 * 3. Parameter attachments (destroyed first)
 *
 * This order prevents DAW crashes on plugin unload.
 */
class MyfirstpluginAudioProcessorEditor : public juce::AudioProcessorEditor,
                                            public juce::Timer
{
public:
    MyfirstpluginAudioProcessorEditor (MyfirstpluginAudioProcessor&);
    ~MyfirstpluginAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

    //==============================================================================
    void timerCallback() override;

private:
    //==============================================================================
    // CRITICAL: MEMBER DECLARATION ORDER
    // DO NOT REORDER - Prevents DAW crash on unload
    //==============================================================================

    // 1. PARAMETER RELAYS (Destroyed last)
    juce::WebSliderRelay masterGainRelay    { "master_gain" };
    juce::WebSliderRelay previewGainRelay   { "preview_gain" };
    juce::WebSliderRelay stemDrumsRelay     { "stem_drums" };
    juce::WebSliderRelay stemBassRelay      { "stem_bass" };
    juce::WebSliderRelay stemVocalsRelay    { "stem_vocals" };
    juce::WebSliderRelay stemOtherRelay     { "stem_other" };
    juce::WebSliderRelay warpPitchRelay     { "warp_pitch" };
    juce::WebSliderRelay warpStretchRelay   { "warp_stretch" };
    juce::WebSliderRelay dirtyAmountRelay   { "dirty_amount" };
    juce::WebSliderRelay dirtyBitsRelay     { "dirty_bits" };

    // 2. WEBBROWSERCOMPONENT (Destroyed middle)
    std::unique_ptr<juce::WebBrowserComponent> webView;

    // 3. PARAMETER ATTACHMENTS (Destroyed first)
    std::unique_ptr<juce::WebSliderParameterAttachment> masterGainAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> previewGainAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> stemDrumsAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> stemBassAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> stemVocalsAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> stemOtherAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> warpPitchAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> warpStretchAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> dirtyAmountAttachment;
    std::unique_ptr<juce::WebSliderParameterAttachment> dirtyBitsAttachment;

    //==============================================================================
    // Resource provider for embedded web files
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);

    static const char* getMimeForExtension (const juce::String& extension);
    static juce::String getExtension (juce::String filename);

    //==============================================================================
    // Scanner UI integration
    void pushScanProgressToWebView();
    void pushSampleDatabaseToWebView();
    void pushWaveformToWebView();
    void pushSliceMarkersToWebView();
    void pushStemStatusToWebView();

    bool webViewReady { false };
    bool pendingDatabasePush { false };

    // Native scan button (overlays WebView header area)
    juce::TextButton scanButton { "Scan Folder" };
    std::unique_ptr<juce::FileChooser> fileChooser;

    // Reference to processor
    MyfirstpluginAudioProcessor& audioProcessor;

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MyfirstpluginAudioProcessorEditor)
};
