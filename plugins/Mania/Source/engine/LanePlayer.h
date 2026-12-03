#pragma once

#include <juce_dsp/juce_dsp.h>
#include "LoopRenderer.h"

namespace mania
{
    /** What a lane plays. Immutable; published from the message thread, read on the audio thread. */
    struct LaneSnapshot
    {
        RenderedLoopPtr loop;       // nullptr = silent lane
        RenderedLoopPtr altLoop;    // FILL "swap" variation (drum lanes), may be nullptr
        int cropStart = 0;          // bars
        int cropLen = 1;            // bars
        int nudge = 0;              // 1/16 steps, -15 .. +15
        bool gateAllowed = false;   // false for KICK / BASS / LEAD / VOCAL lanes
        bool isDrum = false;        // KICK / HATS / CLAP / PERC / TOPS: takes part in fills
        bool isKick = false;        // FILL "drop" mutes this lane
        float energyThreshold = 0.0f; // ENERGY below this (0..100) fades the lane out; 0 = always plays
        juce::uint32 chopSeed = 0;  // CHOP pattern (changes with the loop)
    };

    using LaneSnapshotPtr = std::shared_ptr<const LaneSnapshot>;

    /** Per-block lane controls (from the APVTS). */
    struct LaneControls
    {
        float gainDb = 0.0f;
        float pan = 0.0f;           // -1 .. 1
        float filter = 0.0f;        // -1 (LP) .. 0 (off) .. 1 (HP)
        bool audible = true;        // after mute / solo / master and launch quantise (3 ms ramp)
        int transients = 0;         // 0 OFF, 1 S, 2 M, 3 L
        float trim = 50.0f;         // 0 .. 100 %
        float swing = 0.0f;         // 0 .. 1 (1 = triplet shuffle on 16ths)
        int fillEvery = 0;          // 0 = off, else phrase length in bars (4 or 8)
        int fillStyle = 0;          // 0 swap, 1 drop (kick), 2 roll
        float chop = 0.0f;          // 0 .. 1: share of 16ths replaced by other slices of the loop
        float energy = 100.0f;      // ENERGY macro, 0 .. 100 (100 = every lane plays)
    };

    struct Transport
    {
        bool playing = false;
        double ppq = 0.0;               // beat position at the first sample of the block
        double beatsPerSample = 0.0;
    };

    /** Plays one lane on the audio thread: bar-quantised loop swaps with a 10 ms crossfade,
        crop / nudge, transient gate, DJ filter, volume and pan. Real-time safe: no locks that block,
        no allocation, and never the last owner of a snapshot (the publisher keeps one). */
    class LanePlayer
    {
    public:
        void prepare (double sampleRate, int maxBlockSize);

        /** Message thread. The new snapshot starts at the next bar line (immediately when stopped). */
        void publish (LaneSnapshotPtr);

        /** Audio thread. Adds this lane into out (2 channels). */
        void process (juce::AudioBuffer<float>& out, int startSample, int numSamples, const Transport&, const LaneControls&);

        /** For the UI: peak since the last call, and playhead position (0..1 of the loop, -1 = none). */
        float takeMeterPeak() noexcept       { return meterPeak.exchange (0.0f); }
        float getPlayhead() const noexcept   { return playhead.load(); }

        /** Multi-out: when on (and the host has the lane's output enabled), the lane leaves the main mix. */
        void setOwnOutput (bool on) noexcept  { ownOutput.store (on); }
        bool hasOwnOutput() const noexcept    { return ownOutput.load(); }

        /** Renders 'cropLen' bars exactly as the lane sounds (for DRAG export). */
        static juce::AudioBuffer<float> renderOffline (const LaneSnapshot&, const LaneControls&);

        //==============================================================================
        // Shared maths (also used by tests)
        static double readPosition (const LaneSnapshot&, double ppq);          // sample index in loop->audio
        static float gateGain (const LaneSnapshot&, double position, float holdSeconds);
        static float gateGain (const RenderedLoop&, bool gateAllowed, double position, float holdSeconds);

        /** Swing: maps the host beat to the beat to play. Off-beat 16ths start later by swing/3 of a
            16th; the gap before them is a short fade, so slices keep their pitch. */
        static double applySwing (double ppq, float swing, double secondsPerBeat, float& gain);

        enum class FillStyle { swap = 0, drop = 1, roll = 2 };

        /** What one sample plays: which rendered loop, where in it, and at what gain. */
        struct Mapped
        {
            const RenderedLoop* loop = nullptr;
            double position = 0.0;
            float gain = 1.0f;
            bool gateAllowed = false;
        };
        static Mapped map (const LaneSnapshot&, const LaneControls&, double ppq, double secondsPerBeat, bool allowFill);
        static float holdSecondsFor (int transients, float trim);

        /** ENERGY: lane gain 0..1 for an energy amount and the lane's threshold (6-point fade). */
        static float energyGain (float energy, float threshold);

        /** CHOP: is 16th 'step' replaced, and by which slice (0 .. numSteps-1)? Deterministic. */
        static bool chopStep (juce::uint32 seed, juce::int64 step, float amount, int numSteps, int& sourceStep);
        static void filterSettings (float value, bool& bypass, bool& highPass, float& cutoffHz);

    private:
        static float renderSample (const LaneSnapshot&, const LaneControls&, double ppq, double secondsPerBeat,
                                   int channel, float hold, bool allowFill);

        double sampleRate = 44100.0;
        juce::SpinLock pendingLock;
        LaneSnapshotPtr pending;            // guarded by pendingLock
        bool hasPending = false;            // guarded by pendingLock

        LaneSnapshotPtr current, previous, queued;
        int fadeSamples = 441, fadeRemaining = 0;
        float transportGain = 0.0f;

        juce::dsp::StateVariableTPTFilter<float> filter;
        juce::SmoothedValue<float> gainL, gainR;
        float runGain = 1.0f, runStep = 1.0f / 132.0f;

        std::atomic<float> meterPeak { 0.0f };
        std::atomic<float> playhead { -1.0f };
        std::atomic<bool> ownOutput { false };
    };
}
