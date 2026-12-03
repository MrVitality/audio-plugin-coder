#include "LanePlayer.h"
#include <algorithm>
#include <cmath>

namespace mania
{
namespace
{
    inline double wrap (double x, double len) noexcept
    {
        x = std::fmod (x, len);
        return x < 0.0 ? x + len : x;
    }

    inline float sampleAt (const juce::AudioBuffer<float>& a, int channel, double pos) noexcept
    {
        const int n = a.getNumSamples();
        const int i0 = (int) pos;
        const float frac = (float) (pos - i0);
        const float* d = a.getReadPointer (channel);
        const float s0 = d[i0 % n], s1 = d[(i0 + 1) % n];
        return s0 + (s1 - s0) * frac;
    }

    void panGains (const LaneControls& c, float& l, float& r, float extraGain = 1.0f)
    {
        const float gain = juce::Decibels::decibelsToGain (c.gainDb, -59.9f) * extraGain;   // start / stop: runGain
        const float angle = (juce::jlimit (-1.0f, 1.0f, c.pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        l = gain * std::cos (angle) * juce::MathConstants<float>::sqrt2;   // centre = unity
        r = gain * std::sin (angle) * juce::MathConstants<float>::sqrt2;
    }
}

//==============================================================================
double LanePlayer::readPosition (const LaneSnapshot& s, double ppq)
{
    const auto& loop = *s.loop;
    const double loopBeats = loop.bars * 4.0;
    const double cropBeats = juce::jlimit (1, loop.bars, s.cropLen) * 4.0;
    const double beat = s.cropStart * 4.0 + wrap (ppq, cropBeats) - s.nudge * 0.25;
    return wrap (beat, loopBeats) * loop.samplesPerBeat();
}

float LanePlayer::holdSecondsFor (int transients, float trim)
{
    static const float holds[] = { 0.0f, 0.06f, 0.12f, 0.22f };
    return holds[juce::jlimit (0, 3, transients)] * (0.5f + juce::jlimit (0.0f, 100.0f, trim) / 100.0f);
}

float LanePlayer::gateGain (const LaneSnapshot& s, double position, float holdSeconds)
{
    return gateGain (*s.loop, s.gateAllowed, position, holdSeconds);
}

float LanePlayer::gateGain (const RenderedLoop& loop, bool gateAllowed, double position, float holdSeconds)
{
    const auto& onsets = loop.onsets;
    if (holdSeconds <= 0.0f || ! gateAllowed || onsets.empty())
        return 1.0f;

    const int pos = (int) position;
    auto it = std::upper_bound (onsets.begin(), onsets.end(), pos);
    double since;
    if (it == onsets.begin())
        since = pos + (loop.length() - onsets.back());   // last hit of the previous cycle
    else
        since = pos - *(it - 1);

    const double t = since / loop.sampleRate;
    constexpr double release = 0.005;
    if (t < holdSeconds) return 1.0f;
    if (t < holdSeconds + release) return (float) (1.0 - (t - holdSeconds) / release);
    return 0.0f;
}

double LanePlayer::applySwing (double ppq, float swing, double secondsPerBeat, float& gain)
{
    gain = 1.0f;
    if (swing <= 0.0f)
        return ppq;

    // Work in 16ths inside each 8th note: t in [0, 2). The off-beat 16th starts at 1 + d.
    const double d = juce::jlimit (0.0f, 1.0f, swing) / 3.0;
    const double x = ppq * 4.0;
    const double eighth = std::floor (x / 2.0) * 2.0;
    const double t = x - eighth;
    const double fade = juce::jmax (1e-4, 0.003 / (secondsPerBeat / 4.0));   // 3 ms, in 16ths

    if (t < 1.0)
    {
        gain = (float) juce::jmin (1.0, (1.0 - t) / fade);   // fade the on-beat slice out at its end
        return ppq;
    }
    if (t < 1.0 + d)
    {
        gain = 0.0f;                                               // the swing gap
        return (eighth + 1.0) / 4.0;
    }
    const double u = 1.0 + (t - (1.0 + d));                        // off-beat slice, played later
    gain = (float) juce::jmin (1.0, (2.0 - t) / fade);             // and faded before the next 8th
    return (eighth + u) / 4.0;
}

float LanePlayer::energyGain (float energy, float threshold)
{
    if (threshold <= 0.0f)
        return 1.0f;
    return juce::jlimit (0.0f, 1.0f, (energy - threshold) / 6.0f);
}

bool LanePlayer::chopStep (juce::uint32 seed, juce::int64 step, float amount, int numSteps, int& sourceStep)
{
    // The pattern repeats every 2 bars (32 sixteenths) so it grooves instead of sounding random.
    auto h = seed ^ (juce::uint32) (((step % 32) + 32) % 32) * 0x9e3779b9u;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    const float u = (float) (h & 0xffffu) / 65536.0f;
    sourceStep = numSteps > 0 ? (int) ((h >> 16) % (juce::uint32) numSteps) : 0;
    return u < amount;
}

LanePlayer::Mapped LanePlayer::map (const LaneSnapshot& s, const LaneControls& c, double ppq, double secondsPerBeat,
                                    bool allowFill)
{
    Mapped m;
    if (s.loop == nullptr || s.loop->length() == 0)
        return m;

    float swingGain = 1.0f;
    double beat = applySwing (ppq, c.swing, secondsPerBeat, swingGain);
    m.gain = swingGain;
    m.loop = s.loop.get();
    m.gateAllowed = s.gateAllowed;

    // CHOP: some 16ths play a different 16th of the (cropped) loop, with 2 ms edges where it jumps.
    if (c.chop > 0.0f)
    {
        const int numSteps = juce::jlimit (1, s.loop->bars, s.cropLen) * 16;
        const double x = beat * 4.0;
        const auto step = (juce::int64) std::floor (x);
        const double into = x - (double) step;                                    // 0..1 of the 16th
        const double edge = juce::jmax (1e-4, 0.002 / (secondsPerBeat / 4.0));   // 2 ms, in 16ths
        int src = 0, unused = 0;
        const bool chopped = chopStep (s.chopSeed, step, c.chop, numSteps, src);
        if (chopped || chopStep (s.chopSeed, step - 1, c.chop, numSteps, unused))
            m.gain *= (float) juce::jmin (1.0, into / edge);                       // jump in
        if (chopped || chopStep (s.chopSeed, step + 1, c.chop, numSteps, unused))
            m.gain *= (float) juce::jmin (1.0, (1.0 - into) / edge);               // jump out
        if (chopped)
            beat = (src + into) / 4.0;                                             // readPosition adds the crop
    }

    if (allowFill && c.fillEvery > 0 && s.isDrum)
    {
        const double barStart = std::floor (beat / 4.0) * 4.0;
        const auto bar = (juce::int64) (barStart / 4.0);
        const bool inFill = ((bar % c.fillEvery) + c.fillEvery) % c.fillEvery == c.fillEvery - 1;

        if (inFill)
        {
            const double inBar = beat - barStart;
            switch ((FillStyle) c.fillStyle)
            {
                case FillStyle::swap:
                    if (s.altLoop != nullptr && s.altLoop->length() > 0)
                    {
                        const auto& alt = *s.altLoop;
                        m.loop = s.altLoop.get();
                        m.position = wrap (beat, alt.bars * 4.0) * alt.samplesPerBeat();
                        return m;
                    }
                    break;

                case FillStyle::drop:
                    if (s.isKick)
                        m.gain *= (float) juce::jmax (0.0, 1.0 - inBar * secondsPerBeat / 0.005);   // 5 ms fade out
                    break;

                case FillStyle::roll:
                    if (inBar >= 2.0)
                    {
                        // Beat 3 repeats its first 8th, beat 4 its first 16th: a build-up roll.
                        const double base = inBar < 3.0 ? 2.0 : 3.0;
                        const double len = inBar < 3.0 ? 0.5 : 0.25;
                        const double into = std::fmod (inBar - base, len);
                        const double edge = 0.002 / secondsPerBeat;   // 2 ms, in beats
                        m.gain *= (float) (juce::jmin (1.0, into / edge) * juce::jmin (1.0, (len - into) / edge));
                        beat = barStart + base + into;
                    }
                    break;
            }
        }
    }

    m.position = readPosition (s, beat);
    return m;
}

void LanePlayer::filterSettings (float v, bool& bypass, bool& highPass, float& cutoffHz)
{
    bypass = std::abs (v) < 0.03f;
    highPass = v > 0.0f;
    cutoffHz = highPass ? 20.0f * std::pow (200.0f, v) : 200.0f * std::pow (100.0f, 1.0f + v);
}

//==============================================================================
void LanePlayer::prepare (double sr, int maxBlockSize)
{
    sampleRate = sr;
    fadeSamples = juce::jmax (1, (int) (sr * 0.010));
    filter.prepare ({ sr, (juce::uint32) juce::jmax (1, maxBlockSize), 2 });
    filter.setResonance (0.7071f);
    gainL.reset (sr, 0.02);
    gainR.reset (sr, 0.02);
    runStep = 1.0f / juce::jmax (1.0f, (float) (sr * 0.003));   // 3 ms start / stop ramp
}

void LanePlayer::publish (LaneSnapshotPtr s)
{
    const juce::SpinLock::ScopedLockType sl (pendingLock);
    pending = std::move (s);
    hasPending = true;
}

float LanePlayer::renderSample (const LaneSnapshot& s, const LaneControls& c, double ppq, double secondsPerBeat,
                                int channel, float hold, bool allowFill)
{
    const auto m = map (s, c, ppq, secondsPerBeat, allowFill);
    if (m.loop == nullptr || m.gain <= 0.0f)
        return 0.0f;
    return sampleAt (m.loop->audio, channel, m.position) * m.gain * gateGain (*m.loop, m.gateAllowed, m.position, hold);
}

void LanePlayer::process (juce::AudioBuffer<float>& out, int start, int numSamples, const Transport& t, const LaneControls& c)
{
    // Pick up a newly published snapshot without ever blocking.
    {
        const juce::SpinLock::ScopedTryLockType sl (pendingLock);
        if (sl.isLocked() && hasPending)
        {
            queued = pending;   // pending keeps its reference: the audio thread never frees it
            hasPending = false;
        }
    }

    auto startSwap = [this]
    {
        previous = current;
        current = queued;
        queued.reset();
        fadeRemaining = previous != nullptr && previous->loop != nullptr ? fadeSamples : 0;
        if (previous == nullptr || previous->loop == nullptr)
            fadeRemaining = 0;
    };

    if (queued != nullptr && (! t.playing || current == nullptr || current->loop == nullptr))
        startSwap();   // nothing playing: switch straight away

    // Filter settings for this block
    bool bypass, highPass;
    float cutoff;
    filterSettings (c.filter, bypass, highPass, cutoff);
    if (! bypass)
    {
        filter.setType (highPass ? juce::dsp::StateVariableTPTFilterType::highpass
                                 : juce::dsp::StateVariableTPTFilterType::lowpass);
        filter.setCutoffFrequency (juce::jlimit (20.0f, 20000.0f, cutoff));
    }
    else
    {
        filter.reset();
    }

    float targetL, targetR;
    const float energy = current != nullptr ? energyGain (c.energy, current->energyThreshold) : 1.0f;
    panGains (c, targetL, targetR, energy);
    gainL.setTargetValue (targetL);
    gainR.setTargetValue (targetR);

    const float hold = holdSecondsFor (c.transients, c.trim);
    const double secondsPerBeat = t.beatsPerSample > 0.0 ? 1.0 / (t.beatsPerSample * sampleRate) : 0.5;
    const float transportStep = 1.0f / (float) fadeSamples;
    const float runTarget = c.audible ? 1.0f : 0.0f;
    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const double ppq = t.ppq + i * t.beatsPerSample;

        // Bar-quantised swap: start the crossfade on the first sample of the next bar.
        if (queued != nullptr && t.playing && i > 0)
        {
            const double prevPpq = ppq - t.beatsPerSample;
            if ((juce::int64) std::floor (prevPpq / 4.0) != (juce::int64) std::floor (ppq / 4.0))
                startSwap();
        }

        transportGain = t.playing ? juce::jmin (1.0f, transportGain + transportStep)
                                  : juce::jmax (0.0f, transportGain - transportStep);

        float l = 0.0f, r = 0.0f;
        if (transportGain > 0.0f)
        {
            if (current != nullptr)
            {
                l = renderSample (*current, c, ppq, secondsPerBeat, 0, hold, true);
                r = renderSample (*current, c, ppq, secondsPerBeat, 1, hold, true);
            }
            if (fadeRemaining > 0 && previous != nullptr)
            {
                const float w = (float) fadeRemaining / (float) fadeSamples;   // old voice's weight
                l = l * (1.0f - w) + renderSample (*previous, c, ppq, secondsPerBeat, 0, hold, true) * w;
                r = r * (1.0f - w) + renderSample (*previous, c, ppq, secondsPerBeat, 1, hold, true) * w;
                if (--fadeRemaining == 0)
                    previous.reset();
            }
            l *= transportGain;
            r *= transportGain;
        }

        if (! bypass)
        {
            l = filter.processSample (0, l);
            r = filter.processSample (1, r);
        }

        // Start / stop (mute, solo, master): a short ramp from the first sample of the switch, so a
        // quantised start lands on the bar line without a click and keeps the downbeat.
        if (runGain != runTarget)
            runGain = runTarget > runGain ? juce::jmin (runTarget, runGain + runStep)
                                          : juce::jmax (runTarget, runGain - runStep);

        l *= gainL.getNextValue() * runGain;
        r *= gainR.getNextValue() * runGain;

        out.addSample (0, start + i, l);
        out.addSample (1, start + i, r);
        peak = juce::jmax (peak, std::abs (l), std::abs (r));
    }

    if (peak > meterPeak.load())
        meterPeak.store (peak);

    if (current != nullptr && current->loop != nullptr && current->loop->length() > 0)
        playhead.store ((float) (readPosition (*current, t.ppq + numSamples * t.beatsPerSample) / current->loop->length()));
    else
        playhead.store (-1.0f);
}

//==============================================================================
juce::AudioBuffer<float> LanePlayer::renderOffline (const LaneSnapshot& s, const LaneControls& c)
{
    if (s.loop == nullptr || s.loop->length() == 0)
        return {};

    const auto& loop = *s.loop;
    const int cropLen = juce::jlimit (1, loop.bars, s.cropLen);
    const int n = (int) std::lround (cropLen * 4.0 * loop.samplesPerBeat());
    juce::AudioBuffer<float> out (2, n);

    juce::dsp::StateVariableTPTFilter<float> f;
    f.prepare ({ loop.sampleRate, (juce::uint32) 512, 2 });
    f.setResonance (0.7071f);
    bool bypass, highPass;
    float cutoff;
    filterSettings (c.filter, bypass, highPass, cutoff);
    f.setType (highPass ? juce::dsp::StateVariableTPTFilterType::highpass : juce::dsp::StateVariableTPTFilterType::lowpass);
    f.setCutoffFrequency (juce::jlimit (20.0f, 20000.0f, cutoff));

    float gl, gr;
    LaneControls exportControls = c;
    exportControls.audible = true;   // export what the lane plays, even if muted
    panGains (exportControls, gl, gr);

    const float hold = holdSecondsFor (c.transients, c.trim);
    const double beatsPerSample = 1.0 / loop.samplesPerBeat();
    const double secondsPerBeat = 60.0 / loop.bpm;

    // Exports are the loop itself: swing included, fills (a phrase-level effect) left out.
    auto sampleOf = [&] (int i, int ch)
    {
        const auto m = map (s, c, i * beatsPerSample, secondsPerBeat, false);
        if (m.loop == nullptr || m.gain <= 0.0f)
            return 0.0f;
        return sampleAt (m.loop->audio, ch, m.position) * m.gain * gateGain (*m.loop, m.gateAllowed, m.position, hold);
    };

    // Run the filter over one cycle first so the export starts in its steady state and loops cleanly.
    if (! bypass)
        for (int i = 0; i < n; ++i)
        {
            f.processSample (0, sampleOf (i, 0));
            f.processSample (1, sampleOf (i, 1));
        }

    for (int i = 0; i < n; ++i)
    {
        float l = sampleOf (i, 0);
        float r = sampleOf (i, 1);
        if (! bypass)
        {
            l = f.processSample (0, l);
            r = f.processSample (1, r);
        }
        out.setSample (0, i, l * gl);
        out.setSample (1, i, r * gr);
    }
    return out;
}
}
