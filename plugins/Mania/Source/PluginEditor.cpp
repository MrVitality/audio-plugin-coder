#include "PluginEditor.h"
#include "ParameterIDs.hpp"
#include "BinaryData.h"

namespace
{
    namespace ID = ParameterIDs;

    juce::StringArray sliderIds()
    {
        juce::StringArray ids { ID::masterVol, ID::trim };
        for (int i = 0; i < ID::numLanes; ++i)
            ids.addArray ({ ID::lane (i, ID::laneVol), ID::lane (i, ID::lanePan), ID::lane (i, ID::laneFilter) });
        return ids;
    }

    juce::StringArray toggleIds()
    {
        juce::StringArray ids { ID::keyOn, ID::limiterOn };
        for (int i = 0; i < ID::numLanes; ++i)
            ids.addArray ({ ID::lane (i, ID::laneMute), ID::lane (i, ID::laneSolo), ID::lane (i, ID::laneLock) });
        return ids;
    }

    juce::StringArray comboIds() { return { ID::keyRoot, ID::keyScale, ID::transients }; }

    const char* mimeFor (const juce::String& file)
    {
        const auto ext = file.fromLastOccurrenceOf (".", false, false).toLowerCase();
        if (ext == "html" || ext == "htm") return "text/html; charset=utf-8";
        if (ext == "js")    return "text/javascript; charset=utf-8";
        if (ext == "css")   return "text/css; charset=utf-8";
        if (ext == "json")  return "application/json; charset=utf-8";
        if (ext == "woff2") return "font/woff2";
        if (ext == "svg")   return "image/svg+xml";
        if (ext == "png")   return "image/png";
        return "text/plain";
    }
}

//==============================================================================
ManiaAudioProcessorEditor::ManiaAudioProcessorEditor (ManiaAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    // 1. Relays (before the WebBrowserComponent)
    for (auto& id : sliderIds())  sliderRelays.push_back (std::make_unique<juce::WebSliderRelay> (id));
    for (auto& id : toggleIds())  toggleRelays.push_back (std::make_unique<juce::WebToggleButtonRelay> (id));
    for (auto& id : comboIds())   comboRelays.push_back (std::make_unique<juce::WebComboBoxRelay> (id));

    // 2. WebView
    webView = std::make_unique<juce::WebBrowserComponent> (buildOptions());
    addAndMakeVisible (*webView);

    // 3. Attachments (after the WebBrowserComponent). Parameter gestures go into the shared UndoManager.
    auto& apvts = processor.apvts;
    auto* um = &processor.undoManager;

    const auto param = [&apvts] (const juce::String& id) -> juce::RangedAudioParameter&
    {
        auto* rp = apvts.getParameter (id);
        jassert (rp != nullptr);   // id missing from createParameterLayout()
        return *rp;
    };

    const auto sIds = sliderIds(), tIds = toggleIds(), cIds = comboIds();
    for (size_t i = 0; i < sliderRelays.size(); ++i)
        sliderAttachments.push_back (std::make_unique<juce::WebSliderParameterAttachment> (
            param (sIds[(int) i]), *sliderRelays[i], um));
    for (size_t i = 0; i < toggleRelays.size(); ++i)
        toggleAttachments.push_back (std::make_unique<juce::WebToggleButtonParameterAttachment> (
            param (tIds[(int) i]), *toggleRelays[i], um));
    for (size_t i = 0; i < comboRelays.size(); ++i)
        comboAttachments.push_back (std::make_unique<juce::WebComboBoxParameterAttachment> (
            param (cIds[(int) i]), *comboRelays[i], um));

    // Resizable 900x600 .. 1600x1040, aspect locked; the web UI scales itself to fit.
    setResizable (true, true);
    setResizeLimits (900, 600, 1600, 1040);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) designWidth / (double) designHeight);
    setSize (designWidth, designHeight);

    webView->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (30);
}

ManiaAudioProcessorEditor::~ManiaAudioProcessorEditor()
{
    stopTimer();
}

juce::WebBrowserComponent::Options ManiaAudioProcessorEditor::buildOptions()
{
    auto options = juce::WebBrowserComponent::Options()
                       .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
                       .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2()
                                                    .withUserDataFolder (juce::File::getSpecialLocation (
                                                        juce::File::SpecialLocationType::tempDirectory))
                                                    .withBackgroundColour (juce::Colour (0xff0a0a0f)))
                       .withNativeIntegrationEnabled()
                       .withResourceProvider ([this] (const auto& url) { return getResource (url); });

    for (auto& r : sliderRelays) options = options.withOptionsFrom (*r);
    for (auto& r : toggleRelays) options = options.withOptionsFrom (*r);
    for (auto& r : comboRelays)  options = options.withOptionsFrom (*r);

    using Args = const juce::Array<juce::var>&;
    using Done = juce::WebBrowserComponent::NativeFunctionCompletion;

    options = options
        .withNativeFunction ("undo", [this] (Args, Done done)
        {
            done (processor.undoManager.undo());
        })
        .withNativeFunction ("redo", [this] (Args, Done done)
        {
            done (processor.undoManager.redo());
        })
        .withNativeFunction ("getBuildInfo", [] (Args, Done done)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("version", JucePlugin_VersionString);
            o->setProperty ("build", __DATE__);
            done (juce::var (o));
        });

    return options;
}

//==============================================================================
void ManiaAudioProcessorEditor::timerCallback()
{
    auto& h = processor.hostInfo;
    auto* o = new juce::DynamicObject();
    o->setProperty ("bpm", h.bpm.load (std::memory_order_relaxed));
    o->setProperty ("ppq", h.ppq.load (std::memory_order_relaxed));
    o->setProperty ("playing", h.playing.load (std::memory_order_relaxed));
    o->setProperty ("canUndo", processor.undoManager.canUndo());
    o->setProperty ("canRedo", processor.undoManager.canRedo());
    webView->emitEventIfBrowserIsVisible ("hostInfo", juce::var (o));
}

void ManiaAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0a0a0f));
}

void ManiaAudioProcessorEditor::resized()
{
    webView->setBounds (getLocalBounds());
}

//==============================================================================
// Serves files from WebUI/ (embedded flat by juce_add_binary_data). File names in WebUI are unique,
// so the last path component identifies the resource.
std::optional<juce::WebBrowserComponent::Resource> ManiaAudioProcessorEditor::getResource (const juce::String& url)
{
    auto path = url.upToFirstOccurrenceOf ("?", false, false);
    auto file = path == "/" || path.isEmpty() ? juce::String ("index.html")
                                              : path.fromLastOccurrenceOf ("/", false, false);

    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        if (file == BinaryData::originalFilenames[i])
        {
            int size = 0;
            if (const auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
            {
                std::vector<std::byte> bytes ((size_t) size);
                std::memcpy (bytes.data(), data, (size_t) size);
                return juce::WebBrowserComponent::Resource { std::move (bytes), juce::String (mimeFor (file)) };
            }
        }
    }

    return std::nullopt;
}
