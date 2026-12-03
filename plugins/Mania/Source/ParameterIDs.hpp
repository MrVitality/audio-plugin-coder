#pragma once

#include <juce_core/juce_core.h>
#include <array>

// Parameter IDs - must match .ideas/parameter-spec.md and the element ids in WebUI.
namespace ParameterIDs
{
    inline constexpr int numLanes = 9;

    inline constexpr const char* masterVol  = "master_vol";
    inline constexpr const char* keyOn      = "key_on";
    inline constexpr const char* keyRoot    = "key_root";
    inline constexpr const char* keyScale   = "key_scale";
    inline constexpr const char* transients = "transients";
    inline constexpr const char* trim       = "trim";
    inline constexpr const char* limiterOn  = "limiter_on";
    inline constexpr const char* fillEvery  = "fill_every";   // Off, 4 bars, 8 bars
    inline constexpr const char* fillStyle  = "fill_style";   // Swap, Drop, Roll
    inline constexpr const char* energy     = "energy";       // 0..100 macro: lanes drop out as it goes down
    inline constexpr const char* launchQ    = "launch_q";     // lane start / stop quantise: Off, 1 beat, 1/2/4 bars
    inline constexpr const char* masterPlay = "master_play";  // master start / stop for all lanes (quantised)

    // Per-lane suffixes: lane{N}_{suffix}, N = 1..9
    inline constexpr const char* laneVol    = "vol";
    inline constexpr const char* lanePan    = "pan";
    inline constexpr const char* laneFilter = "filter";
    inline constexpr const char* laneMute   = "mute";
    inline constexpr const char* laneSolo   = "solo";
    inline constexpr const char* laneLock   = "lock";
    inline constexpr const char* laneSwing  = "swing";
    inline constexpr const char* laneChop   = "chop";
    inline constexpr const char* laneVerb   = "verb";
    inline constexpr const char* laneDelay  = "delay";

    /** laneIndex is 0-based; the id uses the 1-based lane number. */
    inline juce::String lane (int laneIndex, const char* suffix)
    {
        return "lane" + juce::String (laneIndex + 1) + "_" + suffix;
    }

    inline const juce::StringArray& noteNames()
    {
        static const juce::StringArray names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names;
    }
}
