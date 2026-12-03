#include "KeyDetect.h"
#include <juce_dsp/juce_dsp.h>
#include <array>

namespace mania
{
namespace
{
    // Krumhansl-Kessler probe-tone profiles, tonic first.
    constexpr std::array<float, 12> majorProfile { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    constexpr std::array<float, 12> minorProfile { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };

    float correlate (const std::array<float, 12>& chroma, const std::array<float, 12>& profile, int tonic)
    {
        float mc = 0.0f, mp = 0.0f;
        for (int i = 0; i < 12; ++i) { mc += chroma[(size_t) i]; mp += profile[(size_t) i]; }
        mc /= 12.0f; mp /= 12.0f;
        float num = 0.0f, dc = 0.0f, dp = 0.0f;
        for (int i = 0; i < 12; ++i)
        {
            const float c = chroma[(size_t) ((i + tonic) % 12)] - mc;
            const float p = profile[(size_t) i] - mp;
            num += c * p; dc += c * c; dp += p * p;
        }
        return dc > 0.0f && dp > 0.0f ? num / std::sqrt (dc * dp) : 0.0f;
    }

    /** Relative major/minor share a family: A minor and C major are both family C (= major root). */
    int family (int pitchClass, bool minor) { return minor ? (pitchClass + 3) % 12 : pitchClass; }
}

DetectedKey detectKey (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    DetectedKey result;
    const int n = audio.getNumSamples();
    if (n <= 0 || sampleRate <= 0.0)
        return result;

    // FFT long enough for ~6 Hz bins (low bass notes are 3 Hz apart near 55 Hz; the profile copes).
    const int order = sampleRate > 60000.0 ? 14 : 13;
    const int size = 1 << order, hop = size / 2;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<float> frame ((size_t) size * 2);

    // Bin -> pitch class, 50 Hz .. 2 kHz.
    std::vector<int> binClass ((size_t) size / 2, -1);
    for (int k = 1; k < size / 2; ++k)
    {
        const double f = k * sampleRate / size;
        if (f < 50.0 || f > 2000.0)
            continue;
        const int midi = (int) std::lround (69.0 + 12.0 * std::log2 (f / 440.0));
        binClass[(size_t) k] = ((midi % 12) + 12) % 12;
    }

    std::array<float, 12> chroma {};
    const float* l = audio.getReadPointer (0);
    const float* r = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0);
    int frames = 0;
    for (int start = 0; start + size <= juce::jmax (size, n); start += hop)
    {
        std::fill (frame.begin(), frame.end(), 0.0f);
        for (int i = 0; i < size && start + i < n; ++i)
            frame[(size_t) i] = 0.5f * (l[start + i] + r[start + i]);
        window.multiplyWithWindowingTable (frame.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (frame.data(), true);

        for (int k = 1; k < size / 2; ++k)
            if (const int pc = binClass[(size_t) k]; pc >= 0)
                chroma[(size_t) pc] += frame[(size_t) k];
        ++frames;
        if (start + size >= n)
            break;
    }

    float total = 0.0f;
    for (float c : chroma) total += c;
    if (frames == 0 || total < 1e-3f)
        return result;   // silence

    // Score all 24 keys.
    struct Score { int pc; bool minor; float r; };
    std::vector<Score> scores;
    for (int pc = 0; pc < 12; ++pc)
    {
        scores.push_back ({ pc, false, correlate (chroma, majorProfile, pc) });
        scores.push_back ({ pc, true,  correlate (chroma, minorProfile, pc) });
    }
    std::sort (scores.begin(), scores.end(), [] (const Score& a, const Score& b) { return a.r > b.r; });

    const auto& best = scores.front();
    float rival = -1.0f;
    for (auto& s : scores)
        if (family (s.pc, s.minor) != family (best.pc, best.minor)) { rival = s.r; break; }

    result.correlation = best.r;
    result.margin = best.r - rival;
    if (best.r >= 0.55f && result.margin >= 0.04f)
        result.key = KeyInfo { best.pc, best.minor };
    return result;
}

DetectedKey detectKey (juce::AudioFormatReader& reader, double maxSeconds)
{
    if (reader.sampleRate <= 0.0 || reader.lengthInSamples <= 0)
        return {};
    const int n = (int) juce::jmin (reader.lengthInSamples, (juce::int64) (maxSeconds * reader.sampleRate));
    juce::AudioBuffer<float> audio (2, n);
    audio.clear();
    reader.read (&audio, 0, n, 0, true, true);
    if (reader.numChannels == 1)
        audio.copyFrom (1, 0, audio, 0, 0, n);
    return detectKey (audio, reader.sampleRate);
}
}
