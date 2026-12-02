#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "library/LoopLibrary.h"
#include "engine/LanePlayer.h"
#include <array>
#include <map>
#include <set>

namespace mania
{
    constexpr int numLanes = 9;

    /** Everything Mania does between the UI and the audio thread (message thread only):
        lane state (undoable ValueTree), packs, SPIN / KEY, background rendering, snapshots for
        the LanePlayers, export, and session / plugin state. */
    class ManiaSession : private juce::ValueTree::Listener,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater,
                         private juce::Timer
    {
    public:
        ManiaSession (juce::AudioProcessorValueTreeState&, juce::UndoManager&, std::array<LanePlayer, numLanes>&);
        ~ManiaSession() override;

        //==============================================================================
        // Actions (message thread). Each is one undo step.
        void spinAll();
        void respin (int lane);
        void setLaneType (int lane, LoopType);
        void setCrop (int lane, int startBar, int lengthBars);
        void setNudge (int lane, int steps);
        void addPack (const juce::File& folderOrZip);
        void newSession();

        //==============================================================================
        // Files
        bool saveSessionFile (const juce::File&) const;
        bool loadSessionFile (const juce::File&);
        std::unique_ptr<juce::XmlElement> createStateXml() const;          // plugin state + .mania files
        void restoreStateXml (const juce::XmlElement&);

        /** Renders lanes to WAV in Music/Mania/Exports/<session>. skipSilent: leave out muted / non-solo lanes. */
        juce::Array<juce::File> exportLanes (const juce::Array<int>& lanes, bool skipSilent);
        juce::File getExportFolder() const;
        juce::File getLoopFile (int lane) const;    // for "Show in Explorer"

        //==============================================================================
        // Host format (called by the processor; any thread)
        void setHostFormat (double bpm, double sampleRate);

        //==============================================================================
        // UI model
        juce::var getLanesJson() const;
        juce::var getSessionJson() const;
        int getVersion() const noexcept { return version.load(); }
        juce::String takeToast();           // one-shot messages for the UI

        LoopLibrary& getLibrary() noexcept { return library; }
        bool isRenderingIdle() const;       // tests: no renders in flight

    private:
        struct LaneView
        {
            std::optional<LoopInfo> info;
            int semitones = 0;
            RenderedLoopPtr rendered;
            bool rendering = false;
        };

        juce::ValueTree lane (int i) const   { return state.getChildWithName ("LANES").getChild (i); }
        LoopType laneType (int i) const;
        KeySettings keySettings() const;
        bool laneLocked (int i) const;
        LaneControls laneControls (int i, bool forExport) const;

        void refreshLane (int i);
        void refreshAllLanes();
        void requestRender (const LoopInfo&, int semitones, const juce::String& key);
        void publish (int i, LaneSnapshotPtr);
        void purgeGraveyard();
        void changed() { ++version; }
        juce::String renderKey (const LoopInfo&, int semitones) const;
        void syncPacksToLibrary();
        static juce::ValueTree createDefaultState();
        juce::String sessionName() const;

        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
        void valueTreeRedirected (juce::ValueTree&) override;
        void parameterChanged (const juce::String&, float) override;
        void handleAsyncUpdate() override;
        void timerCallback() override;

        juce::AudioProcessorValueTreeState& apvts;
        juce::UndoManager& undoManager;
        std::array<LanePlayer, numLanes>& players;

        juce::ValueTree state;
        LoopLibrary library;
        juce::Random rng;

        std::array<LaneView, numLanes> views;
        std::array<LaneSnapshotPtr, numLanes> published;
        std::vector<LaneSnapshotPtr> graveyard;           // keeps snapshots alive until the audio thread lets go

        std::map<juce::String, RenderedLoopPtr> renderCache;
        std::vector<juce::String> renderOrder;            // LRU
        std::set<juce::String> inFlight;
        juce::ThreadPool renderPool { juce::ThreadPoolOptions{}.withThreadName ("Mania render").withNumberOfThreads (2) };

        std::atomic<double> hostBpm { 120.0 }, hostSampleRate { 0.0 };
        double renderBpm = 0.0, renderSampleRate = 0.0, pendingBpm = 0.0;
        juce::uint32 pendingSince = 0;

        std::array<std::atomic<bool>, numLanes> laneDirty {};
        std::atomic<bool> allDirty { false };
        std::atomic<int> version { 0 };
        juce::StringArray toasts;
        int lastPoolSize = 0;

        JUCE_DECLARE_WEAK_REFERENCEABLE (ManiaSession)
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManiaSession)
    };
}
