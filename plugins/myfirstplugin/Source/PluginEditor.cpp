#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

//==============================================================================
MyfirstpluginAudioProcessorEditor::MyfirstpluginAudioProcessorEditor (MyfirstpluginAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    // Create parameter attachments BEFORE WebView (CloudWash pattern)
    masterGainAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("master_gain"), masterGainRelay);
    previewGainAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("preview_gain"), previewGainRelay);
    stemDrumsAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("stem_drums"), stemDrumsRelay);
    stemBassAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("stem_bass"), stemBassRelay);
    stemVocalsAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("stem_vocals"), stemVocalsRelay);
    stemOtherAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("stem_other"), stemOtherRelay);
    warpPitchAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("warp_pitch"), warpPitchRelay);
    warpStretchAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("warp_stretch"), warpStretchRelay);
    dirtyAmountAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("dirty_amount"), dirtyAmountRelay);
    dirtyBitsAttachment = std::make_unique<juce::WebSliderParameterAttachment>(
        *audioProcessor.apvts.getParameter("dirty_bits"), dirtyBitsRelay);

    // Create WebBrowserComponent with proper JUCE 8 / WebView2 config
    webView = std::make_unique<juce::WebBrowserComponent>(
        juce::WebBrowserComponent::Options{}
            .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
            .withWinWebView2Options(
                juce::WebBrowserComponent::Options::WinWebView2{}
                    .withUserDataFolder(juce::File::getSpecialLocation(
                        juce::File::SpecialLocationType::tempDirectory)))
            .withNativeIntegrationEnabled()
            .withResourceProvider([this](const auto& url) { return getResource(url); })
            .withOptionsFrom(masterGainRelay)
            .withOptionsFrom(previewGainRelay)
            .withOptionsFrom(stemDrumsRelay)
            .withOptionsFrom(stemBassRelay)
            .withOptionsFrom(stemVocalsRelay)
            .withOptionsFrom(stemOtherRelay)
            .withOptionsFrom(warpPitchRelay)
            .withOptionsFrom(warpStretchRelay)
            .withOptionsFrom(dirtyAmountRelay)
            .withOptionsFrom(dirtyBitsRelay)
            // Transport events from WebView
            .withEventListener("transport", [this](const juce::var& event) {
                auto action = event.getProperty(juce::Identifier("action"), juce::var()).toString();
                if (action == "play")    audioProcessor.startPlayback();
                else if (action == "stop")    audioProcessor.stopPlayback();
                else if (action == "loop")    audioProcessor.setLooping(
                    (bool) event.getProperty(juce::Identifier("enabled"), juce::var(false)));
                else if (action == "reverse") audioProcessor.setReverse(
                    (bool) event.getProperty(juce::Identifier("enabled"), juce::var(false)));
            })
            // Sample load event from WebView
            .withEventListener("loadSample", [this](const juce::var& event) {
                auto path = event.getProperty(juce::Identifier("path"), juce::var()).toString();
                if (path.isNotEmpty())
                {
                    audioProcessor.loadSampleFile(juce::File(path));

                    // Push waveform peaks to WebView after loading
                    juce::Timer::callAfterDelay(100, [this]() {
                        pushWaveformToWebView();
                    });
                }
            })
            // Scan directory event from WebView
            .withEventListener("startScan", [this](const juce::var& event) {
                auto path = event.getProperty(juce::Identifier("path"), juce::var()).toString();
                if (path.isNotEmpty())
                    audioProcessor.startScan(path);
            })
            // Stop scan event
            .withEventListener("stopScan", [this](const juce::var& /*event*/) {
                audioProcessor.stopScan();
            })
            // Warp mode change from WebView
            .withEventListener("setWarpMode", [this](const juce::var& event) {
                int mode = (int) event.getProperty(juce::Identifier("mode"), juce::var(0));
                audioProcessor.setWarpMode(mode);
            })
            // Warp enable/disable toggle
            .withEventListener("setWarpEnabled", [this](const juce::var& event) {
                bool enabled = (bool) event.getProperty(juce::Identifier("enabled"), juce::var(false));
                audioProcessor.warpEnabled.store(enabled);
            })
            // Generate slices from WebView
            .withEventListener("generateSlices", [this](const juce::var& event) {
                auto sliceType = event.getProperty(juce::Identifier("type"), juce::var()).toString();
                if (sliceType == "transient")
                {
                    float sensitivity = (float) event.getProperty(juce::Identifier("sensitivity"), juce::var(0.5));
                    audioProcessor.generateTransientSlices(sensitivity);
                }
                else if (sliceType == "grid")
                {
                    double bpm = (double) event.getProperty(juce::Identifier("bpm"), juce::var(120.0));
                    int division = (int) event.getProperty(juce::Identifier("division"), juce::var(4));
                    audioProcessor.generateGridSlices(bpm, division);
                }
                // Push updated slice markers to WebView
                pushSliceMarkersToWebView();
            })
            // Clear slices from WebView
            .withEventListener("clearSlices", [this](const juce::var& /*event*/) {
                audioProcessor.clearSlices();
                pushSliceMarkersToWebView();
            })
            // Stem separation trigger
            .withEventListener("startStemSeparation", [this](const juce::var& /*event*/) {
                audioProcessor.startStemSeparation();
            })
            // Stem solo mode
            .withEventListener("setStemSolo", [this](const juce::var& event) {
                int solo = (int) event.getProperty(juce::Identifier("stem"), juce::var(0));
                audioProcessor.stemSolo.store(solo);
            })
            // WebView ready signal
            .withEventListener("webViewReady", [this](const juce::var& /*event*/) {
                webViewReady = true;

                // If we have cached samples, push them now
                if (audioProcessor.getSampleDatabase().getNumSamples() > 0)
                    pushSampleDatabaseToWebView();
            })
    );

    addAndMakeVisible(*webView);

    // Register scan/stem update callback
    audioProcessor.onScanUpdate = [this]()
    {
        // This is called on the message thread via AsyncUpdater
        if (audioProcessor.scanProgressDirty.exchange(false))
            pushScanProgressToWebView();

        if (audioProcessor.sampleReadyDirty.exchange(false) ||
            audioProcessor.scanCompleteDirty.exchange(false))
        {
            pushSampleDatabaseToWebView();
        }

        // Push stem separation status
        pushStemStatusToWebView();
    };

    // Load web content via resource provider
    webView->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());

    // Native scan button - sits above WebView (not covered by HWND)
    scanButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1E1E28));
    scanButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFF00BBFF));
    scanButton.onClick = [this]()
    {
#ifdef _WIN32
        // Use Win32 IFileOpenDialog directly - most reliable on Windows
        IFileOpenDialog* pDialog = nullptr;
        HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                       IID_IFileOpenDialog, reinterpret_cast<void**>(&pDialog));
        if (SUCCEEDED(hr))
        {
            DWORD options = 0;
            pDialog->GetOptions(&options);
            pDialog->SetOptions(options | FOS_PICKFOLDERS);
            pDialog->SetTitle(L"Select folder to scan for samples");

            hr = pDialog->Show(nullptr);
            if (SUCCEEDED(hr))
            {
                IShellItem* pItem = nullptr;
                hr = pDialog->GetResult(&pItem);
                if (SUCCEEDED(hr))
                {
                    PWSTR widePath = nullptr;
                    hr = pItem->GetDisplayName(SIGDN_FILESYSPATH, &widePath);
                    if (SUCCEEDED(hr))
                    {
                        juce::String path(widePath);
                        CoTaskMemFree(widePath);

                        audioProcessor.startScan(path);
                        if (webView != nullptr)
                        {
                            auto escaped = path.replace("\\", "\\\\");
                            webView->evaluateJavascript(
                                "if (window.setScanPath) window.setScanPath(\"" + escaped + "\");");
                        }
                    }
                    pItem->Release();
                }
            }
            pDialog->Release();
        }
#endif
    };
    addAndMakeVisible(scanButton);

    // Set window size (1200x832 = 800 WebView + 32 native toolbar)
    setSize(1200, 832);

    // Start timer for playhead updates (30 Hz)
    startTimerHz(30);
}

MyfirstpluginAudioProcessorEditor::~MyfirstpluginAudioProcessorEditor()
{
    stopTimer();
    audioProcessor.onScanUpdate = nullptr;
}

//==============================================================================
void MyfirstpluginAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xFF0D0D12));
}

void MyfirstpluginAudioProcessorEditor::resized()
{
    const int toolbarHeight = 32;

    // Native toolbar at top (above WebView so it's clickable)
    scanButton.setBounds(4, 4, 120, toolbarHeight - 8);

    // WebView fills below the native toolbar
    if (webView)
        webView->setBounds(0, toolbarHeight, getWidth(), getHeight() - toolbarHeight);
}

//==============================================================================
void MyfirstpluginAudioProcessorEditor::timerCallback()
{
    if (!webView || !webView->isVisible())
        return;

    try
    {
        // Update playhead position
        float playhead = audioProcessor.playheadNormalized.load();
        bool playing = audioProcessor.isCurrentlyPlaying.load();

        if (playing)
        {
            juce::String js = "if (window.updatePlayhead) { window.updatePlayhead(" +
                              juce::String(playhead, 6) + "); }";
            webView->evaluateJavascript(js);
        }

        // Update peak meter
        float peak = audioProcessor.outputPeakLevel.load();
        juce::String meterJS = "if (window.updateMeters) { window.updateMeters(" +
                               juce::String(peak, 3) + ", " +
                               juce::String(peak, 3) + "); }";
        webView->evaluateJavascript(meterJS);
    }
    catch (...)
    {
    }
}

//==============================================================================
// SCANNER UI INTEGRATION
//==============================================================================

void MyfirstpluginAudioProcessorEditor::pushScanProgressToWebView()
{
    if (!webView || !webViewReady)
        return;

    int analyzed = audioProcessor.scanFilesAnalyzed.load();
    int total = audioProcessor.scanTotalFiles.load();

    juce::String js = "if (window.updateScanProgress) { window.updateScanProgress(" +
                      juce::String(analyzed) + ", " +
                      juce::String(total) + "); }";

    try { webView->evaluateJavascript(js); }
    catch (...) {}
}

void MyfirstpluginAudioProcessorEditor::pushSampleDatabaseToWebView()
{
    if (!webView)
        return;

    if (!webViewReady)
    {
        pendingDatabasePush = true;
        return;
    }

    auto jsonArray = audioProcessor.getSampleDatabase().toJSArrayString();

    juce::String js = "if (window.setSamples) { window.setSamples(" + jsonArray + "); }";

    try { webView->evaluateJavascript(js); }
    catch (...) {}
}

void MyfirstpluginAudioProcessorEditor::pushWaveformToWebView()
{
    if (!webView || !webViewReady)
        return;

    auto peaks = audioProcessor.getWaveformPeaks(1000);

    juce::String peaksStr = "[";
    for (int i = 0; i < (int) peaks.size(); ++i)
    {
        if (i > 0) peaksStr += ",";
        peaksStr += juce::String(peaks[(size_t) i], 4);
    }
    peaksStr += "]";

    juce::String js = "if (window.setWaveformData) { window.setWaveformData(" + peaksStr + "); }";

    try { webView->evaluateJavascript(js); }
    catch (...) {}
}

void MyfirstpluginAudioProcessorEditor::pushStemStatusToWebView()
{
    if (!webView || !webViewReady)
        return;

    bool running = audioProcessor.stemSeparationRunning.load();
    float progress = audioProcessor.stemSeparationProgress.load();
    bool ready = audioProcessor.stemsReady.load();

    juce::String js = "if (window.updateStemStatus) { window.updateStemStatus(" +
                      juce::String(running ? "true" : "false") + ", " +
                      juce::String(progress, 2) + ", " +
                      juce::String(ready ? "true" : "false") + "); }";

    try { webView->evaluateJavascript(js); }
    catch (...) {}
}

void MyfirstpluginAudioProcessorEditor::pushSliceMarkersToWebView()
{
    if (!webView || !webViewReady)
        return;

    auto markers = audioProcessor.getSliceMarkers();
    int totalSamples = (int) audioProcessor.loadedSampleDuration.load()
                       * audioProcessor.loadedSampleRate.load();

    if (totalSamples <= 0)
        return;

    // Convert slice markers to normalized positions (0-1)
    juce::String markersStr = "[";
    for (int i = 0; i < (int) markers.size(); ++i)
    {
        if (i > 0) markersStr += ",";
        markersStr += juce::String ((double) markers[(size_t) i] / (double) totalSamples, 6);
    }
    markersStr += "]";

    juce::String js = "if (window.setSliceMarkers) { window.setSliceMarkers(" + markersStr + "); }";

    try { webView->evaluateJavascript(js); }
    catch (...) {}
}

//==============================================================================
// RESOURCE PROVIDER IMPLEMENTATION
//==============================================================================

const char* MyfirstpluginAudioProcessorEditor::getMimeForExtension(const juce::String& extension)
{
    static const std::unordered_map<juce::String, const char*> mimeMap =
    {
        { "html", "text/html" },
        { "css",  "text/css" },
        { "js",   "text/javascript" },
        { "mjs",  "text/javascript" },
        { "json", "application/json" },
        { "png",  "image/png" },
        { "jpg",  "image/jpeg" },
        { "svg",  "image/svg+xml" }
    };

    auto it = mimeMap.find(extension.toLowerCase());
    if (it != mimeMap.end())
        return it->second;

    return "text/plain";
}

juce::String MyfirstpluginAudioProcessorEditor::getExtension(juce::String filename)
{
    return filename.fromLastOccurrenceOf(".", false, false);
}

std::optional<juce::WebBrowserComponent::Resource> MyfirstpluginAudioProcessorEditor::getResource(const juce::String& url)
{
    auto resourcePath = url.fromFirstOccurrenceOf(
        juce::WebBrowserComponent::getResourceProviderRoot(), false, false);

    if (resourcePath.isEmpty() || resourcePath == "/")
        resourcePath = "/index.html";

    const char* resourceData = nullptr;
    int resourceSize = 0;
    juce::String mimeType;

    auto path = resourcePath.substring(1); // Remove leading slash

    // Map URL paths to BinaryData resources
    if (path == "index.html")
    {
        resourceData = BinaryData::index_html;
        resourceSize = BinaryData::index_htmlSize;
        mimeType = "text/html";
    }
    else if (path == "js/index.js")
    {
        resourceData = BinaryData::index_js;
        resourceSize = BinaryData::index_jsSize;
        mimeType = "text/javascript";
    }
    else if (path == "js/juce/index.js")
    {
        resourceData = BinaryData::index_js2; // CMake mangles same-named files
        resourceSize = BinaryData::index_js2Size;
        mimeType = "text/javascript";
    }
    else if (path == "js/juce/check_native_interop.js")
    {
        resourceData = BinaryData::check_native_interop_js;
        resourceSize = BinaryData::check_native_interop_jsSize;
        mimeType = "text/javascript";
    }

    if (resourceData != nullptr && resourceSize > 0)
    {
        std::vector<std::byte> data(resourceSize);
        std::memcpy(data.data(), resourceData, resourceSize);

        return juce::WebBrowserComponent::Resource {
            std::move(data),
            mimeType
        };
    }

    // Resource not found - return error page
    juce::String fallbackHtml = R"(<!DOCTYPE html>
<html><head><title>Error</title>
<style>body{background:#0D0D12;color:#E8E8EE;font-family:monospace;padding:40px;}
h1{color:#FF4466;}code{background:#1E1E28;padding:2px 6px;border-radius:3px;}</style></head>
<body><h1>Resource Not Found</h1><p>Could not load: <code>)" + path + R"(</code></p></body></html>)";

    std::vector<std::byte> fallbackData((size_t)fallbackHtml.length());
    std::memcpy(fallbackData.data(), fallbackHtml.toRawUTF8(), (size_t)fallbackHtml.length());

    return juce::WebBrowserComponent::Resource {
        std::move(fallbackData),
        "text/html"
    };
}
