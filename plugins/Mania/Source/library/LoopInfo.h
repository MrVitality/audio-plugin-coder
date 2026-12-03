#pragma once

#include "LoopNaming.h"

namespace mania
{
    /** One usable loop in the pool. Plain data; safe to copy between threads. */
    struct LoopInfo
    {
        juce::String id;            // absolute file path, or "<zip path>::<entry name>" for zipped packs
        juce::String fileName;      // name shown in the UI
        juce::String packPath;      // folder or zip it came from
        LoopType type = LoopType::None;
        KeyInfo key;
        double bpm = 0.0;           // source tempo
        int bars = 0;               // bars Mania plays (<= 8)
        bool bpmFromName = false;
        bool keyDetected = false;   // key came from the audio (the name has none)
        bool userLoop = false;      // "Build around my loop": a single file the user picked

        bool isTunedPerc() const noexcept { return type == LoopType::Perc && key.isValid(); }
        bool isZipEntry() const noexcept  { return id.contains ("::"); }
    };

    struct KeySettings
    {
        bool enabled = true;
        int root = 9;          // A
        bool minor = true;
    };

    /** Semitones KEY applies to a loop on a lane of the given type (0 = untouched).
        BASS/LEAD: up to +-1 into the key. Tuned PERC: up to +-2 toward root or fifth. Others never. */
    int keyShiftFor (const LoopInfo&, LoopType laneType, KeySettings);

    /** Indices of pool loops SPIN may pick for a lane. With KEY on, BASS/LEAD prefer loops that can
        reach the key within one semitone; if none can, any loop of the type is allowed. */
    std::vector<int> spinCandidates (const std::vector<LoopInfo>& pool, LoopType laneType, KeySettings);
}
