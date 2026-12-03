#include "PluginEditor.h"
#include "ParameterIDs.hpp"
#include "BinaryData.h"

namespace
{
    namespace ID = ParameterIDs;

    juce::StringArray sliderIds()
    {
        juce::StringArray ids { ID::masterVol, ID::trim, ID::energy };
        for (int i = 0; i < ID::numLanes; ++i)
            ids.addArray ({ ID::lane (i, ID::laneVol), ID::lane (i, ID::lanePan), ID::lane (i, ID::laneFilter),
                            ID::lane (i, ID::laneSwing), ID::lane (i, ID::laneChop), ID::lane (i, ID::laneVerb),
                            ID::lane (i, ID::laneDelay) });
        return ids;
    }

    juce::StringArray toggleIds()
    {
        juce::StringArray ids { ID::keyOn, ID::limiterOn, ID::masterPlay };
        for (int i = 0; i < ID::numLanes; ++i)
            ids.addArray ({ ID::lane (i, ID::laneMute), ID::lane (i, ID::laneSolo), ID::lane (i, ID::laneLock) });
        return ids;
    }

    juce::StringArray comboIds() { return { ID::keyRoot, ID::keyScale, ID::transients, ID::fillEvery, ID::fillStyle, ID::launchQ }; }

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

    /** "Music\Mania\Exports" on Windows, "Music/Mania/Exports" elsewhere. */
    juce::String exportsLabel()
    {
       #if JUCE_WINDOWS
        return "Music\\Mania\\Exports";
       #else
        return "Music/Mania/Exports";
       #endif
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

    // Resizable 992x576 .. 1736x1008 (0.8x .. 1.4x), aspect locked; the web UI scales itself to fit.
    setResizable (true, true);
    setResizeLimits (992, 576, 1736, 1008);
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

    // Lanes arrive 1-based from the UI.
    auto laneArg = [] (Args args, int index = 0) { return args.size() > index ? (int) args[index] - 1 : -1; };
    auto laneList = [] (Args args)
    {
        juce::Array<int> lanes;
        if (args.size() > 0 && args[0].isArray())
            for (auto& v : *args[0].getArray())
                lanes.add ((int) v - 1);
        return lanes;
    };

    options = options
        .withNativeFunction ("undo", [this] (Args, Done done) { done (processor.undoManager.undo()); })
        .withNativeFunction ("redo", [this] (Args, Done done) { done (processor.undoManager.redo()); })
        .withNativeFunction ("getBuildInfo", [] (Args, Done done)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("version", JucePlugin_VersionString);
            o->setProperty ("build", __DATE__);
            done (juce::var (o));
        })
        .withNativeFunction ("requestState", [this] (Args, Done done)
        {
            // The page calls this once its listeners are ready; the next timer tick resends everything.
            lastVersion = -1;
            done (true);
        })
        .withNativeFunction ("spin", [this] (Args args, Done done)
        {
            const auto group = args.size() > 0 ? args[0].toString() : juce::String();
            processor.session->spinGroup (group == "drums" ? mania::SpinGroup::drums
                                        : group == "music" ? mania::SpinGroup::music : mania::SpinGroup::all);
            done (true);
        })
        .withNativeFunction ("setFavourite", [this, laneArg] (Args args, Done done)
        {
            processor.session->setFavourite (laneArg (args), args.size() > 1 && (bool) args[1]);
            done (true);
        })
        .withNativeFunction ("banLoop", [this, laneArg] (Args args, Done done)
        {
            processor.session->banAndRespin (laneArg (args));
            done (true);
        })
        .withNativeFunction ("clearBans", [this] (Args, Done done)
        {
            processor.session->clearBans();
            done (true);
        })
        .withNativeFunction ("respin", [this, laneArg] (Args args, Done done)
        {
            processor.session->respin (laneArg (args));
            done (true);
        })
        .withNativeFunction ("setLaneType", [this, laneArg] (Args args, Done done)
        {
            processor.session->setLaneType (laneArg (args), mania::loopTypeFromString (args[1].toString()));
            done (true);
        })
        .withNativeFunction ("setCrop", [this, laneArg] (Args args, Done done)
        {
            processor.session->setCrop (laneArg (args), (int) args[1], (int) args[2]);
            done (true);
        })
        .withNativeFunction ("setNudge", [this, laneArg] (Args args, Done done)
        {
            processor.session->setNudge (laneArg (args), (int) args[1]);
            done (true);
        })
        .withNativeFunction ("revealInExplorer", [this, laneArg] (Args args, Done done)
        {
            const auto f = processor.session->getLoopFile (laneArg (args));
            if (f.exists())
                f.revealToUser();
            done (f.exists());
        })
        .withNativeFunction ("revealExports", [this] (Args, Done done)
        {
            const auto folder = processor.session->getExportFolder();
            folder.createDirectory();
            folder.revealToUser();
            done (true);
        })
        .withNativeFunction ("addPack", [this] (Args args, Done done)
        {
            const bool zip = args.size() > 0 && args[0].toString() == "zip";
            chooser = std::make_unique<juce::FileChooser> (
                zip ? "Add a zipped sample pack" : "Add a sample pack folder",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory), zip ? "*.zip" : juce::String());
            const int chooserFlags = juce::FileBrowserComponent::openMode
                            | (zip ? juce::FileBrowserComponent::canSelectFiles : juce::FileBrowserComponent::canSelectDirectories);
            chooser->launchAsync (chooserFlags, [this] (const juce::FileChooser& fc)
            {
                for (auto& f : fc.getResults())
                    processor.session->addPack (f);
            });
            done (true);
        })
        .withNativeFunction ("newSession", [this] (Args, Done done)
        {
            processor.session->newSession();
            showToast ("New session. Packs and lanes cleared (Undo brings them back).");
            done (true);
        })
        .withNativeFunction ("saveSession", [this] (Args, Done done)
        {
            chooser = std::make_unique<juce::FileChooser> ("Save Mania session",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Mania"), "*.mania");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f == juce::File())
                    return;
                f = f.withFileExtension ("mania");
                f.getParentDirectory().createDirectory();
                showToast (processor.session->saveSessionFile (f) ? "Saved <b>" + f.getFileName() + "</b>"
                                                                  : "Couldn't save " + f.getFileName());
            });
            done (true);
        })
        .withNativeFunction ("openSession", [this] (Args, Done done)
        {
            chooser = std::make_unique<juce::FileChooser> ("Open Mania session",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Mania"), "*.mania");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f == juce::File())
                    return;
                showToast (processor.session->loadSessionFile (f) ? "Opened <b>" + f.getFileName() + "</b>"
                                                                  : "Not a Mania session: " + f.getFileName());
            });
            done (true);
        })
        .withNativeFunction ("prepareDrag", [this, laneList] (Args args, Done done)
        {
            // Render ahead of time (on hover) so the drag can start the moment the button goes down.
            const auto lanes = laneList (args);
            processor.session->exportLanes (lanes, lanes.size() > 1);
            done (true);
        })
        .withNativeFunction ("startDrag", [this, laneList] (Args args, Done done)
        {
            const auto lanes = laneList (args);
            const auto files = processor.session->exportLanes (lanes, lanes.size() > 1);
            done (files.size());
            if (files.isEmpty())
            {
                showToast ("Nothing to drag yet. Spin first.");
                return;
            }

            juce::StringArray paths;
            for (auto& f : files)
                paths.add (f.getFullPathName());

            showToast (files.size() == 1
                ? "<b>" + files[0].getFileName() + "</b> saved to " + exportsLabel() + ". Drop it on a Live track."
                : "<b>" + juce::String (files.size()) + " loops</b> saved to " + exportsLabel() + ". Drop them on Live tracks.");
            juce::DragAndDropContainer::performExternalDragDropOfFiles (paths, false, this);
        })
        .withNativeFunction ("prepareMix", [this] (Args, Done done)
        {
            processor.session->exportMix();
            done (true);
        })
        .withNativeFunction ("startDragMix", [this] (Args, Done done)
        {
            const auto file = processor.session->exportMix();
            done (file.existsAsFile());
            if (! file.existsAsFile())
            {
                showToast ("Nothing audible to mix yet. Spin first.");
                return;
            }
            showToast ("<b>" + file.getFileName() + "</b> (the whole groove) saved to " + exportsLabel() + ". Drop it on a Live track.");
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
        })
        .withNativeFunction ("setReverse", [this, laneArg] (Args args, Done done)
        {
            processor.session->setReverse (laneArg (args), args.size() > 1 && (bool) args[1]);
            done (true);
        })
        .withNativeFunction ("setOctave", [this, laneArg] (Args args, Done done)
        {
            processor.session->setOctave (laneArg (args), args.size() > 1 ? (int) args[1] : 0);
            done (true);
        })
        .withNativeFunction ("setOwnOut", [this, laneArg] (Args args, Done done)
        {
            processor.session->setOwnOutput (laneArg (args), args.size() > 1 && (bool) args[1]);
            done (true);
        })
        .withNativeFunction ("step", [this, laneArg] (Args args, Done done)
        {
            processor.session->stepLoop (laneArg (args), args.size() > 1 ? (int) args[1] : 1);
            done (true);
        })
        .withNativeFunction ("slot", [this] (Args args, Done done)
        {
            // slot(index 0-3, "store" | "recall" | "clear")
            const int k = args.size() > 0 ? (int) args[0] : -1;
            const auto what = args.size() > 1 ? args[1].toString() : juce::String ("recall");
            auto& s = *processor.session;
            if (what == "store")      s.storeSlot (k);
            else if (what == "clear") s.clearSlot (k);
            else                      s.recallSlot (k);
            done (true);
        })
        .withNativeFunction ("history", [this] (Args args, Done done)
        {
            done (processor.session->historyStep (args.size() > 0 ? (int) args[0] : -1));
        })
        .withNativeFunction ("setPreview", [this] (Args args, Done done)
        {
            processor.setPreview (args.size() > 0 && (bool) args[0]);
            done (processor.isPreviewOn());
        })
        .withNativeFunction ("perfFx", [this] (Args args, Done done)
        {
            // perfFx("stutter" | "reverse" | "filter" | "tapestop", held)
            const auto name = args.size() > 0 ? args[0].toString() : juce::String();
            for (int m = 0; m < mania::PerformanceFX::numModes; ++m)
                if (name == mania::PerformanceFX::name (m))
                    processor.performanceFx.setHeld (m, args.size() > 1 && (bool) args[1]);
            done (true);
        })
        .withNativeFunction ("getBanned", [this] (Args, Done done)
        {
            done (processor.session->getBannedJson());
        })
        .withNativeFunction ("unban", [this] (Args args, Done done)
        {
            if (args.size() > 0)
                processor.session->unban (args[0].toString());
            done (processor.session->getBannedJson());
        })
        .withNativeFunction ("buildAround", [this] (Args, Done done)
        {
            chooser = std::make_unique<juce::FileChooser> ("Build around my loop",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile())
                    processor.session->buildAround (f);
            });
            done (true);
        });

    return options;
}

//==============================================================================
void ManiaAudioProcessorEditor::showToast (const juce::String& html)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("html", html);
    webView->emitEventIfBrowserIsVisible ("toast", juce::var (o));
}

void ManiaAudioProcessorEditor::timerCallback()
{
    auto& h = processor.hostInfo;
    auto* o = new juce::DynamicObject();
    o->setProperty ("bpm", h.bpm.load (std::memory_order_relaxed));
    o->setProperty ("ppq", h.ppq.load (std::memory_order_relaxed));
    o->setProperty ("playing", h.playing.load (std::memory_order_relaxed));
    o->setProperty ("canUndo", processor.undoManager.canUndo());
    o->setProperty ("canRedo", processor.undoManager.canRedo());
    o->setProperty ("preview", processor.isPreviewOn());
    o->setProperty ("previewing", h.previewing.load (std::memory_order_relaxed));
    o->setProperty ("fx", juce::String (mania::PerformanceFX::name (processor.performanceFx.getActiveMode())));
    webView->emitEventIfBrowserIsVisible ("hostInfo", juce::var (o));

    // Meters + playheads + start / stop state ("on": heard now, "wait": a start / stop is queued)
    const auto playingBits = processor.getLaunchPlayingBits(), waitingBits = processor.getLaunchWaitingBits();
    juce::Array<juce::var> lanes;
    for (int i = 0; i < (int) processor.lanePlayers.size(); ++i)
    {
        auto& p = processor.lanePlayers[(size_t) i];
        auto* l = new juce::DynamicObject();
        l->setProperty ("level", p.takeMeterPeak());
        const float ph = p.getPlayhead();
        l->setProperty ("play", ph >= 0.0f ? juce::var (ph) : juce::var());
        l->setProperty ("on", (playingBits >> i & 1u) != 0);
        l->setProperty ("wait", (waitingBits >> i & 1u) != 0);
        lanes.add (juce::var (l));
    }
    const auto [ml, mr] = processor.takeMasterPeaks();
    auto* m = new juce::DynamicObject();
    m->setProperty ("lanes", lanes);
    m->setProperty ("master", juce::Array<juce::var> { ml, mr });
    m->setProperty ("masterOn", (playingBits >> ManiaAudioProcessor::masterChannel & 1u) != 0);
    m->setProperty ("masterWait", (waitingBits >> ManiaAudioProcessor::masterChannel & 1u) != 0);
    webView->emitEventIfBrowserIsVisible ("meters", juce::var (m));

    // Lanes / session only when something changed
    const int v = processor.session->getVersion();
    if (v != lastVersion)
    {
        lastVersion = v;
        webView->emitEventIfBrowserIsVisible ("session", processor.session->getSessionJson());
        webView->emitEventIfBrowserIsVisible ("lanes", processor.session->getLanesJson());
    }

    const auto toast = processor.session->takeToast();
    if (toast.isNotEmpty())
        showToast (toast);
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
