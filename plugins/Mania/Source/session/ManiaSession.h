#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "library/LoopLibrary.h"
#include "library/LoopRatings.h"
#include "engine/LanePlayer.h"
#include <array>
#include <map>
#include <set>

namespace mania
{
    constexpr int numLanes = 9;

    // MIDI note map (C1 = 36, as labelled in Ableton Live)
    constexpr int midiSpinAll = 36;       // C1
    constexpr int midiSpinDrums = 37;     // C#1
    constexpr int midiSpinMusic = 38;     // D1
    constexpr int midiMuteFirst = 48;     // C2 .. G#2: toggle mute (start / stop), lanes 1-9
    constexpr int midiMasterPlay = 57;    // A2: master start / stop
    constexpr int midiRespinFirst = 60;   // C3 .. G#3: re-spin lanes 1-9
    constexpr int numSlots = 4;           // groove slots A-D
    constexpr int maxHistory = 32;        // SPIN history

    enum class SpinGroup { all, drums, music };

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
        void spinGroup (SpinGroup);
        void respin (int lane);
        void setFavourite (int lane, bool);
        void banAndRespin (int lane);
        void clearBans();
        void setLaneType (int lane, LoopType);
        void setCrop (int lane, int startBar, int lengthBars);
        void setNudge (int lane, int steps);
        void addPack (const juce::File& folderOrZip);
        void newSession();
        void setReverse (int lane, bool);
        void setOctave (int lane, int octaves);          // -1, 0, +1
        void setOwnOutput (int lane, bool);              // multi-out
        void stepLoop (int lane, int direction);         // <  > : previous / next loop of the lane's type

        /** Groove slots A-D: store keeps what the lanes play (loops, types, edits); recall brings it back
            (one undo step). Slots are saved with the session. */
        void storeSlot (int slot);
        bool recallSlot (int slot);
        void clearSlot (int slot);
        bool isSlotStored (int slot) const;

        /** SPIN history: step back / forward through earlier spins (one undo step each). */
        bool historyStep (int direction);
        int getHistoryPosition() const noexcept { return historyPos; }
        int getHistoryLength() const noexcept   { return (int) history.size(); }

        /** Build around my loop: plays the user's own file on its lane, LOCKs it, sets KEY from it and
            spins the rest around it. The file is scanned in the background first. */
        void buildAround (const juce::File& audioFile);

        /** Banned loops (for the unban list) and unbanning one. */
        juce::var getBannedJson() const;
        void unban (const juce::String& loopId);

        //==============================================================================
        // Files
        bool saveSessionFile (const juce::File&) const;
        bool loadSessionFile (const juce::File&);
        std::unique_ptr<juce::XmlElement> createStateXml() const;          // plugin state + .mania files
        void restoreStateXml (const juce::XmlElement&);

        /** Renders lanes to WAV in Music/Mania/Exports/<session>. skipSilent: leave out muted / non-solo lanes. */
        juce::Array<juce::File> exportLanes (const juce::Array<int>& lanes, bool skipSilent);

        /** DRAG MIX: every audible lane mixed to one WAV (ENERGY and MASTER applied, no send effects). */
        juce::File exportMix();
        juce::File getExportFolder() const;
        juce::File getLoopFile (int lane) const;    // for "Show in Explorer"

        //==============================================================================
        // Host format (called by the processor; any thread)
        void setHostFormat (double bpm, double sampleRate);

        /** Audio thread: a MIDI note-on. Handled on the message thread a moment later. */
        void queueMidiNote (int note) noexcept;
        void handleMidiNote (int note);   // message thread (also used by tests)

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
            juce::String altName;
        };

        juce::ValueTree lane (int i) const   { return state.getChildWithName ("LANES").getChild (i); }
        LoopType laneType (int i) const;
        KeySettings keySettings() const;
        bool laneLocked (int i) const;
        LaneControls laneControls (int i, bool forExport) const;
        juce::String exportDescriptor (int i, const LaneSnapshot&, const LaneControls&) const;
        float energyThresholdFor (int lane) const;
        void spinLanes (SpinGroup);                       // no undo transaction of its own
        juce::ValueTree captureLanes() const;
        void applyLanes (const juce::ValueTree& lanes);    // into the current undo transaction
        void pushHistory();
        void completeBuildAround (const LoopInfo&);
        void writeWav (const juce::File&, const juce::AudioBuffer<float>&, double sampleRate) const;

        std::optional<LoopInfo> pickLoop (const std::vector<LoopInfo>& pool, LoopType, const std::set<juce::String>& avoid);
        void assignLane (int i, const std::vector<LoopInfo>& pool, std::set<juce::String>& takenThisSpin);
        void drainMidi();
        void refreshLane (int i);
        void refreshAllLanes();
        void requestRender (const LoopInfo&, int semitones, bool reversed, const juce::String& key);
        void publish (int i, LaneSnapshotPtr);
        void purgeGraveyard();
        void changed() { ++version; }
        juce::String renderKey (const LoopInfo&, int semitones, bool reversed) const;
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
        juce::SharedResourcePointer<LoopRatings> ratings;
        juce::Random rng;

        juce::AbstractFifo midiFifo { 256 };
        std::array<int, 256> midiNotes {};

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

        std::vector<juce::ValueTree> history;             // LANES after each spin (memory only)
        int historyPos = -1;
        juce::String pendingBuildAround;                  // file id waiting for its scan

        JUCE_DECLARE_WEAK_REFERENCEABLE (ManiaSession)
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManiaSession)
    };
}
