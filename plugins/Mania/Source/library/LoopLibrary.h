#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "LoopInfo.h"
#include <map>
#include <mutex>

namespace mania
{
    /** Scans packs (folders or .zip) on a background thread and keeps the pool of usable loops.
        Each pack is scanned once and cached, so ADD PACK only scans the new pack.
        Callbacks arrive on the message thread. */
    class LoopLibrary : private juce::Thread
    {
    public:
        LoopLibrary();
        ~LoopLibrary() override;

        /** The packs that make up the pool, in load order. Scans any not cached yet. */
        void setPacks (const juce::StringArray& packPaths);

        /** Copy of the current pool (only loops from the current packs). */
        std::vector<LoopInfo> getPool() const;
        std::optional<LoopInfo> findLoop (const juce::String& id) const;

        bool isScanning() const;
        juce::String getStatus() const;
        int getNumPacks() const;
        bool isPackScanned (const juce::String& packPath) const;

        /** Called on the message thread whenever the pool or scan status changes. */
        std::function<void()> onChange;

        //==============================================================================
        /** A pack can be a folder, a .zip, or a single audio file ("Build around my loop"). */
        static bool isSingleFilePack (const juce::File&);

        /** Scans one pack synchronously (used by the scan thread and by tests). */
        static std::vector<LoopInfo> scanPack (const juce::String& packPath, juce::AudioFormatManager&,
                                               std::function<void (int done, int total)> progress = {},
                                               std::function<bool()> shouldStop = {});

        /** Opens a reader for a loop id (plain file or zip entry). Zip entries are read into memory. */
        static std::unique_ptr<juce::AudioFormatReader> createReader (const juce::String& loopId, juce::AudioFormatManager&);

        /** "Kick_126.wav" for a file, the entry's file name for a zip entry. */
        static juce::String displayName (const juce::String& loopId);

        static bool isAudioFileName (const juce::String& name);

    private:
        void run() override;
        void rebuildPool();
        void postChange();

        juce::AudioFormatManager formats;
        mutable std::mutex lock;
        juce::StringArray packs;                                   // guarded by lock
        std::map<juce::String, std::vector<LoopInfo>> cache;       // guarded by lock
        std::vector<LoopInfo> pool;                                // guarded by lock
        juce::String status;                                       // guarded by lock
        std::atomic<bool> scanning { false };

        JUCE_DECLARE_WEAK_REFERENCEABLE (LoopLibrary)
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopLibrary)
    };
}
