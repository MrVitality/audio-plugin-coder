#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

//==============================================================================
/** WebView2 editor. The UI lives in plugins/Mania/WebUI (embedded via juce_add_binary_data).

    CRITICAL member order (C++ destroys in reverse):
      1. relays  ->  2. webView  ->  3. attachments
    See .claude/troubleshooting/resolutions/webview-member-order-crash.md
*/
class ManiaAudioProcessorEditor : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit ManiaAudioProcessorEditor (ManiaAudioProcessor&);
    ~ManiaAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designWidth  = 1240;
    static constexpr int designHeight = 720;

private:
    void timerCallback() override;
    void showToast (const juce::String& html);
    juce::WebBrowserComponent::Options buildOptions();
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);

    ManiaAudioProcessor& processor;
    std::unique_ptr<juce::FileChooser> chooser;
    int lastVersion = -1;

    // 1. PARAMETER RELAYS FIRST (destroyed last)
    std::vector<std::unique_ptr<juce::WebSliderRelay>>       sliderRelays;
    std::vector<std::unique_ptr<juce::WebToggleButtonRelay>> toggleRelays;
    std::vector<std::unique_ptr<juce::WebComboBoxRelay>>     comboRelays;

    // 2. WEBVIEW SECOND
    std::unique_ptr<juce::WebBrowserComponent> webView;

    // 3. PARAMETER ATTACHMENTS LAST (destroyed first)
    std::vector<std::unique_ptr<juce::WebSliderParameterAttachment>>       sliderAttachments;
    std::vector<std::unique_ptr<juce::WebToggleButtonParameterAttachment>> toggleAttachments;
    std::vector<std::unique_ptr<juce::WebComboBoxParameterAttachment>>     comboAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManiaAudioProcessorEditor)
};
