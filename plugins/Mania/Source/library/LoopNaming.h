#pragma once

#include <juce_core/juce_core.h>
#include <optional>

/** Pure, message-free helpers that turn a loop's file name and length into what Mania needs:
    lane type, BPM, key and bar count. See .ideas/parameter-spec.md section C. Unit-tested in Tests/. */
namespace mania
{
    enum class LoopType { Kick = 0, Bass, Hats, Clap, Perc, Tops, Lead, Vocal, None };

    constexpr int numLoopTypes = 8;

    const char* toString (LoopType);
    LoopType loopTypeFromString (const juce::String&);   // "KICK" ... "VOCAL"; None if unknown

    /** True for types the transient gate must never touch. */
    bool neverGated (LoopType);

    struct KeyInfo
    {
        int pitchClass = -1;    // 0 = C ... 11 = B, -1 = unknown
        bool minor = false;

        bool isValid() const noexcept { return pitchClass >= 0; }
        juce::String toString() const;   // "Am", "F#", "" when unknown
        bool operator== (const KeyInfo& o) const noexcept { return pitchClass == o.pitchClass && minor == o.minor; }
    };

    struct ParsedName
    {
        LoopType type = LoopType::None;
        bool excluded = false;              // one-shot, FX, pad, fill, full drum loop ...
        std::optional<double> bpm;          // from the name
        KeyInfo key;                        // from the name
    };

    /** Parses a file name (with or without extension). */
    ParsedName parseFileName (const juce::String& fileName);

    struct Tempo
    {
        double bpm = 0.0;     // tempo of the source file
        int bars = 0;         // bars Mania plays (capped at 8)
    };

    /** BPM from the name when present, else from the length (whole 4/4 bars, 70-180 BPM).
        Returns nullopt for anything shorter than one bar (one-shots) or with no plausible tempo. */
    std::optional<Tempo> resolveTempo (double lengthSeconds, std::optional<double> bpmFromName);

    /** Signed semitone distance (-6..+5) from a loop's key to the target, after mapping relative
        major/minor onto the target's mode (C major == A minor). */
    int keyDistance (KeyInfo loopKey, int targetRoot, bool targetMinor);
}
