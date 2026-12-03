#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>

namespace mania
{
    /** Reverb + tempo-synced ping-pong delay, fed by per-lane sends. Audio thread only. */
    class SendFX
    {
    public:
        void prepare (double sampleRate, int maxBlockSize);
        void reset();

        /** Adds the reverb and delay returns of the two send buses into out (2 channels). */
        void process (const juce::AudioBuffer<float>& reverbSend, const juce::AudioBuffer<float>& delaySend,
                      juce::AudioBuffer<float>& out, int outStart, int numSamples, double samplesPerBeat);

        static constexpr double delayBeats = 0.75;   // dotted 8th
        static constexpr float delayFeedback = 0.45f;

    private:
        double sampleRate = 44100.0;
        juce::Reverb reverb;
        juce::AudioBuffer<float> reverbTemp, delayLine;
        int writePos = 0;
        float lowL = 0.0f, lowR = 0.0f, lowCoeff = 0.5f;
        double delaySamples = 0.0;
    };

    /** LIMIT: a plain peak limiter. Gain drops instantly to keep every sample at or under the ceiling
        (-0.3 dBFS), then recovers over 'release'. No make-up gain, so it never makes anything louder.
        (juce::dsp::Limiter adds ~6 dB of make-up and clips at 0 dBFS, which is not what LIMIT promises.) */
    class SafetyLimiter
    {
    public:
        void prepare (double sampleRate, float releaseMs = 80.0f);
        void reset() noexcept { gain = 1.0f; }
        void process (juce::AudioBuffer<float>&, int numSamples) noexcept;

        static constexpr float ceiling = 0.9660509f;   // -0.3 dBFS
        float getGainReduction() const noexcept { return gain; }

    private:
        float gain = 1.0f, release = 0.999f;
    };

    /** Momentary performance effects on the main mix, held from the UI, the keyboard or MIDI:
        STUTTER (repeats the last 16th), REVERSE (plays the last moments backwards), FILTER (low-pass
        sweep down over two beats) and TAPE STOP (slows to a halt). All read a ring buffer of the
        mix, so they start instantly with no latency, and fade in / out over 10 ms. */
    class PerformanceFX
    {
    public:
        enum Mode { stutter = 0, reverse, filter, tapeStop, numModes };

        void prepare (double sampleRate, int maxBlockSize);

        /** Any thread. The most recently pressed held mode plays. */
        void setHeld (int mode, bool held) noexcept;
        int getActiveMode() const noexcept { return activeForUi.load(); }

        void process (juce::AudioBuffer<float>& mix, int numSamples, double samplesPerBeat);

        static const char* name (int mode);

    private:
        int requestedMode() const noexcept;
        void engage (int newMode, double samplesPerBeat);
        float ringAt (int channel, double pos) const noexcept;

        std::atomic<juce::uint32> heldMask { 0 };
        std::atomic<int> lastPressed { -1 }, activeForUi { -1 };

        double sampleRate = 44100.0;
        juce::AudioBuffer<float> ring;
        int ringSize = 1, writePos = 0;

        int mode = -1;
        juce::int64 elapsed = 0;
        int engagedAt = 0;
        double readPos = 0.0, stutterLen = 1.0, beatLen = 22050.0;
        float mix = 0.0f, mixStep = 0.001f;
        juce::dsp::StateVariableTPTFilter<float> lowPass;
    };
}
