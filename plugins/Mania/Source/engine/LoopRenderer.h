#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "library/LoopInfo.h"

namespace mania
{
    /** A loop rendered at the host's tempo, sample rate and key. Immutable once built. */
    struct RenderedLoop
    {
        juce::AudioBuffer<float> audio;     // stereo, exactly bars * 4 beats long
        double sampleRate = 44100.0;
        double bpm = 120.0;                 // host tempo it was rendered for
        int bars = 1;
        int semitones = 0;
        bool reversed = false;
        std::vector<int> onsets;            // sample positions of drum hits (sorted)
        std::vector<float> peaks;           // 512 mono peaks for the UI
        juce::String loopId;

        double samplesPerBeat() const noexcept { return sampleRate * 60.0 / bpm; }
        int length() const noexcept         { return audio.getNumSamples(); }
    };

    using RenderedLoopPtr = std::shared_ptr<const RenderedLoop>;

    /** Decodes, resamples, time-stretches and pitch-shifts a loop. Slow: call off the audio thread.
        Returns nullptr if the file can't be read. */
    RenderedLoopPtr renderLoop (const LoopInfo&, double hostBpm, double hostSampleRate, int semitones,
                                juce::AudioFormatManager&, bool reversed = false);

    /** Builds a RenderedLoop from audio that is already at the target rate and tempo (used by tests). */
    RenderedLoopPtr makeRenderedLoop (juce::AudioBuffer<float>&& audio, double sampleRate, double bpm, int bars,
                                      int semitones, const juce::String& loopId);

    /** Simple energy-rise onset detector (hop ~5 ms, min gap 40 ms). */
    std::vector<int> detectOnsets (const juce::AudioBuffer<float>&, double sampleRate);
}
