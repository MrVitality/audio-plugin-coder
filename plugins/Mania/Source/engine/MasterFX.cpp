#include "MasterFX.h"

namespace mania
{
//==============================================================================
void SendFX::prepare (double sr, int maxBlockSize)
{
    sampleRate = sr;
    reverb.setSampleRate (sr);
    juce::Reverb::Parameters p;
    p.roomSize = 0.78f;
    p.damping = 0.45f;
    p.wetLevel = 0.30f;
    p.dryLevel = 0.0f;
    p.width = 1.0f;
    reverb.setParameters (p);
    reverbTemp.setSize (2, juce::jmax (1, maxBlockSize));
    delayLine.setSize (2, (int) (sr * 3.0) + 1);   // 0.75 beats down to 15 BPM
    lowCoeff = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 4500.0 / sr);
    reset();
}

void SendFX::reset()
{
    reverb.reset();
    delayLine.clear();
    writePos = 0;
    lowL = lowR = 0.0f;
}

void SendFX::process (const juce::AudioBuffer<float>& reverbSend, const juce::AudioBuffer<float>& delaySend,
                      juce::AudioBuffer<float>& out, int outStart, int numSamples, double samplesPerBeat)
{
    // Reverb (stereo in, stereo out)
    if (numSamples <= reverbTemp.getNumSamples())
    {
        reverbTemp.copyFrom (0, 0, reverbSend, 0, 0, numSamples);
        reverbTemp.copyFrom (1, 0, reverbSend, 1, 0, numSamples);
        reverb.processStereo (reverbTemp.getWritePointer (0), reverbTemp.getWritePointer (1), numSamples);
        out.addFrom (0, outStart, reverbTemp, 0, 0, numSamples);
        out.addFrom (1, outStart, reverbTemp, 1, 0, numSamples);
    }

    // Ping-pong delay: mono in on the left, each repeat crosses sides, darkening as it goes.
    const int size = delayLine.getNumSamples();
    const double target = juce::jlimit (1.0, (double) size - 2.0, delayBeats * samplesPerBeat);
    if (delaySamples <= 0.0) delaySamples = target;
    auto* dl = delayLine.getWritePointer (0);
    auto* dr = delayLine.getWritePointer (1);
    const auto* inL = delaySend.getReadPointer (0);
    const auto* inR = delaySend.getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        delaySamples += (target - delaySamples) * 0.0005;   // glide on tempo changes
        double rp = writePos - delaySamples;
        if (rp < 0.0) rp += size;
        const int i0 = (int) rp;
        const float frac = (float) (rp - i0);
        const int i1 = (i0 + 1) % size;
        const float yl = dl[i0] + (dl[i1] - dl[i0]) * frac;
        const float yr = dr[i0] + (dr[i1] - dr[i0]) * frac;

        lowL = yl + (lowL - yl) * lowCoeff;
        lowR = yr + (lowR - yr) * lowCoeff;
        dl[writePos] = 0.5f * (inL[i] + inR[i]) + delayFeedback * lowR;
        dr[writePos] = delayFeedback * lowL;

        out.addSample (0, outStart + i, yl * 0.8f);
        out.addSample (1, outStart + i, yr * 0.8f);
        if (++writePos >= size) writePos = 0;
    }
}

//==============================================================================
void SafetyLimiter::prepare (double sr, float releaseMs)
{
    release = (float) std::exp (-1.0 / (sr * releaseMs * 0.001));
    gain = 1.0f;
}

void SafetyLimiter::process (juce::AudioBuffer<float>& buf, int numSamples) noexcept
{
    auto* l = buf.getWritePointer (0);
    auto* r = buf.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        const float peak = juce::jmax (std::abs (l[i]), std::abs (r[i]));
        gain = 1.0f - (1.0f - gain) * release;                 // recover toward unity
        if (peak * gain > ceiling)
            gain = ceiling / peak;                             // instant: never over the ceiling
        l[i] *= gain;
        r[i] *= gain;
    }
}

//==============================================================================
const char* PerformanceFX::name (int m)
{
    switch (m)
    {
        case stutter:  return "stutter";
        case reverse:  return "reverse";
        case filter:   return "filter";
        case tapeStop: return "tapestop";
        default:       return "";
    }
}

void PerformanceFX::prepare (double sr, int)
{
    sampleRate = sr;
    ringSize = (int) (sr * 6.0);
    ring.setSize (2, ringSize);
    ring.clear();
    writePos = 0;
    mode = -1;
    mix = 0.0f;
    mixStep = 1.0f / (float) juce::jmax (1.0, sr * 0.010);
    lowPass.prepare ({ sr, 512, 2 });
    lowPass.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    lowPass.setResonance (1.4f);
}

void PerformanceFX::setHeld (int m, bool held) noexcept
{
    if (! juce::isPositiveAndBelow (m, (int) numModes))
        return;
    const auto bit = 1u << (juce::uint32) m;
    if (held)
    {
        heldMask.fetch_or (bit);
        lastPressed.store (m);
    }
    else
    {
        heldMask.fetch_and (~bit);
    }
}

int PerformanceFX::requestedMode() const noexcept
{
    const auto mask = heldMask.load();
    if (mask == 0)
        return -1;
    const int last = lastPressed.load();
    if (last >= 0 && (mask & (1u << (juce::uint32) last)) != 0)
        return last;
    for (int m = 0; m < numModes; ++m)
        if ((mask & (1u << (juce::uint32) m)) != 0)
            return m;
    return -1;
}

float PerformanceFX::ringAt (int channel, double pos) const noexcept
{
    pos = std::fmod (pos, (double) ringSize);
    if (pos < 0.0) pos += ringSize;
    const int i0 = (int) pos;
    const int i1 = (i0 + 1) % ringSize;
    const float frac = (float) (pos - i0);
    const float* d = ring.getReadPointer (channel);
    return d[i0] + (d[i1] - d[i0]) * frac;
}

void PerformanceFX::engage (int newMode, double samplesPerBeat)
{
    mode = newMode;
    elapsed = 0;
    engagedAt = writePos;
    beatLen = juce::jmax (1000.0, samplesPerBeat);
    stutterLen = beatLen / 4.0;              // repeat the last 16th
    readPos = (double) engagedAt;
    lowPass.reset();
}

void PerformanceFX::process (juce::AudioBuffer<float>& buf, int numSamples, double samplesPerBeat)
{
    const int wanted = requestedMode();
    if (mode < 0 && wanted < 0 && mix <= 0.0f)
    {
        // Idle: just keep the ring buffer filled.
        for (int i = 0; i < numSamples; ++i)
        {
            ring.setSample (0, writePos, buf.getSample (0, i));
            ring.setSample (1, writePos, buf.getSample (1, i));
            if (++writePos >= ringSize) writePos = 0;
        }
        activeForUi.store (-1);
        return;
    }

    const double edge = sampleRate * 0.002;
    for (int i = 0; i < numSamples; ++i)
    {
        const float liveL = buf.getSample (0, i), liveR = buf.getSample (1, i);
        ring.setSample (0, writePos, liveL);
        ring.setSample (1, writePos, liveR);

        // Mode changes fade the current effect out first, then start the new one.
        if (wanted != mode)
        {
            if (mode >= 0 && mix > 0.0f)
                mix = juce::jmax (0.0f, mix - mixStep);
            if (mix <= 0.0f)
            {
                if (wanted >= 0) engage (wanted, samplesPerBeat);
                else mode = -1;
            }
        }
        else if (mode >= 0)
        {
            mix = juce::jmin (1.0f, mix + mixStep);
        }

        float fxL = liveL, fxR = liveR;
        switch (mode)
        {
            case stutter:
            {
                const double p = std::fmod ((double) elapsed, stutterLen);
                const double src = engagedAt - stutterLen + p;
                const float g = (float) (juce::jmin (1.0, p / edge) * juce::jmin (1.0, (stutterLen - p) / edge));
                fxL = ringAt (0, src) * g;
                fxR = ringAt (1, src) * g;
                break;
            }
            case reverse:
            {
                const double back = (double) elapsed;
                const float g = back < ringSize - sampleRate ? 1.0f : 0.0f;   // ran out of history
                fxL = ringAt (0, engagedAt - 1.0 - back) * g;
                fxR = ringAt (1, engagedAt - 1.0 - back) * g;
                break;
            }
            case filter:
            {
                const double t = juce::jmin (1.0, elapsed / (2.0 * beatLen));   // two beats down
                const float cutoff = (float) (18000.0 * std::pow (220.0 / 18000.0, t));
                lowPass.setCutoffFrequency (cutoff);
                fxL = lowPass.processSample (0, liveL);
                fxR = lowPass.processSample (1, liveR);
                break;
            }
            case tapeStop:
            {
                const double t = juce::jmin (1.0, elapsed / (1.5 * beatLen));   // stops in 1.5 beats
                const double rate = (1.0 - t) * (1.0 - t);
                const float g = (float) juce::jmin (1.0, rate * 6.0);
                fxL = ringAt (0, readPos) * g;
                fxR = ringAt (1, readPos) * g;
                readPos += rate;   // the read head falls behind the live write head as it slows
                break;
            }
            default: break;
        }

        buf.setSample (0, i, liveL + (fxL - liveL) * mix);
        buf.setSample (1, i, liveR + (fxR - liveR) * mix);
        ++elapsed;
        if (++writePos >= ringSize) writePos = 0;
    }
    activeForUi.store (mode);
}
}
