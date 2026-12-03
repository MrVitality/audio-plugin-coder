#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "LoopNaming.h"

namespace mania
{
    struct DetectedKey
    {
        KeyInfo key;              // invalid when the audio gives no clear answer
        float correlation = 0.0f; // best key-profile correlation (-1 .. 1)
        float margin = 0.0f;      // lead over the best unrelated key
    };

    /** Estimates a loop's key from its audio: a pitch-class profile (chroma, 50 Hz - 2 kHz) matched
        against Krumhansl-Kessler major / minor key profiles. Relative keys (C major / A minor) count
        as one answer, because KEY treats them the same. */
    DetectedKey detectKey (const juce::AudioBuffer<float>&, double sampleRate);

    /** Reads up to maxSeconds from the start of the reader and runs detectKey. */
    DetectedKey detectKey (juce::AudioFormatReader&, double maxSeconds);
}
