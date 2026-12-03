#include "LoopRenderer.h"
#include "library/LoopLibrary.h"

#if JUCE_MSVC
 #pragma warning (push, 0)
#elif JUCE_CLANG || JUCE_GCC
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
 #pragma GCC diagnostic ignored "-Wshadow"
 #pragma GCC diagnostic ignored "-Wconversion"
 #pragma GCC diagnostic ignored "-Wsign-conversion"
 #pragma GCC diagnostic ignored "-Wfloat-equal"
 #pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
 #pragma GCC diagnostic ignored "-Wunused-parameter"
 #pragma GCC diagnostic ignored "-Wcast-align"
 #pragma GCC diagnostic ignored "-Wswitch-enum"
 #pragma GCC diagnostic ignored "-Wpedantic"
 #pragma GCC diagnostic ignored "-Woverloaded-virtual"
#endif
#include "signalsmith-stretch.h"
#if JUCE_MSVC
 #pragma warning (pop)
#elif JUCE_CLANG || JUCE_GCC
 #pragma GCC diagnostic pop
#endif

namespace mania
{
namespace
{
    std::vector<float> computePeaks (const juce::AudioBuffer<float>& audio, int numPeaks = 512)
    {
        std::vector<float> peaks ((size_t) numPeaks, 0.0f);
        const int n = audio.getNumSamples();
        if (n == 0)
            return peaks;

        const float* l = audio.getReadPointer (0);
        const float* r = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0);
        for (int p = 0; p < numPeaks; ++p)
        {
            const int a = (int) ((int64_t) p * n / numPeaks), b = (int) ((int64_t) (p + 1) * n / numPeaks);
            float m = 0.0f;
            for (int i = a; i < b; ++i)
                m = juce::jmax (m, std::abs (0.5f * (l[i] + r[i])));
            peaks[(size_t) p] = juce::jmin (1.0f, m);
        }
        return peaks;
    }

    void resample (const juce::AudioBuffer<float>& in, double ratio, juce::AudioBuffer<float>& out)
    {
        const int outLen = juce::jmax (1, (int) std::lround (in.getNumSamples() / ratio));
        out.setSize (in.getNumChannels(), outLen);

        // Pad the input so the interpolator never reads past the end.
        juce::AudioBuffer<float> padded (in.getNumChannels(), in.getNumSamples() + 64);
        padded.clear();
        for (int c = 0; c < in.getNumChannels(); ++c)
            padded.copyFrom (c, 0, in, c, 0, in.getNumSamples());

        for (int c = 0; c < in.getNumChannels(); ++c)
        {
            juce::WindowedSincInterpolator interp;
            interp.process (ratio, padded.getReadPointer (c), out.getWritePointer (c), outLen);
        }
    }

    /** Fits 'in' to exactly 'target' samples (time-stretch) and shifts it by 'semitones'. The loop is
        processed three times in a row and the middle copy is kept, so the loop point stays seamless. */
    void stretchLoop (const juce::AudioBuffer<float>& in, int target, int semitones, double sampleRate,
                      juce::AudioBuffer<float>& out)
    {
        const int n = in.getNumSamples(), channels = in.getNumChannels();
        out.setSize (channels, target);

        if (std::abs (n - target) <= 1 && semitones == 0)
        {
            out.clear();
            for (int c = 0; c < channels; ++c)
                out.copyFrom (c, 0, in, c, 0, juce::jmin (n, target));
            return;
        }

        juce::AudioBuffer<float> tiledIn (channels, n * 3), tiledOut (channels, target * 3);
        for (int c = 0; c < channels; ++c)
            for (int k = 0; k < 3; ++k)
                tiledIn.copyFrom (c, k * n, in, c, 0, n);
        tiledOut.clear();

        signalsmith::stretch::SignalsmithStretch<float> stretch (0x4d4e4941);   // fixed seed: renders are repeatable
        stretch.presetDefault (channels, (float) sampleRate);
        stretch.setTransposeSemitones ((float) semitones);

        const bool ok = stretch.exact (tiledIn.getArrayOfReadPointers(), n * 3,
                                       tiledOut.getArrayOfWritePointers(), target * 3);
        if (! ok)
        {
            // Too short for the stretcher: plain resample (changes pitch slightly, never fails).
            juce::AudioBuffer<float> r;
            resample (in, (double) n / (double) target, r);
            for (int c = 0; c < channels; ++c)
                out.copyFrom (c, 0, r, c, 0, juce::jmin (target, r.getNumSamples()));
            return;
        }

        for (int c = 0; c < channels; ++c)
            out.copyFrom (c, 0, tiledOut, c, target, target);
    }
}

//==============================================================================
std::vector<int> detectOnsets (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    std::vector<int> onsets;
    const int n = audio.getNumSamples();
    const int hop = juce::jmax (64, (int) (sampleRate * 0.005));
    const int frames = n / hop;
    if (frames < 4)
        return onsets;

    std::vector<float> db ((size_t) frames);
    const float* l = audio.getReadPointer (0);
    const float* r = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0);
    for (int f = 0; f < frames; ++f)
    {
        double e = 0.0;
        for (int i = f * hop; i < (f + 1) * hop; ++i)
        {
            const double m = 0.5 * (l[i] + r[i]);
            e += m * m;
        }
        db[(size_t) f] = (float) (10.0 * std::log10 (e / hop + 1e-12));
    }

    const int minGap = (int) (0.04 * sampleRate / hop) + 1;
    int last = -minGap;
    for (int f = 0; f < frames; ++f)
    {
        const float prev = juce::jmax (db[(size_t) ((f - 1 + frames) % frames)], db[(size_t) ((f - 2 + frames) % frames)]);
        if (db[(size_t) f] > -50.0f && db[(size_t) f] - prev > 6.0f && f - last >= minGap)
        {
            onsets.push_back (f * hop);
            last = f;
        }
    }
    return onsets;
}

RenderedLoopPtr makeRenderedLoop (juce::AudioBuffer<float>&& audio, double sampleRate, double bpm, int bars,
                                  int semitones, const juce::String& loopId)
{
    auto r = std::make_shared<RenderedLoop>();
    r->audio = std::move (audio);
    r->sampleRate = sampleRate;
    r->bpm = bpm;
    r->bars = bars;
    r->semitones = semitones;
    r->loopId = loopId;
    r->onsets = detectOnsets (r->audio, sampleRate);
    r->peaks = computePeaks (r->audio);
    return r;
}

RenderedLoopPtr renderLoop (const LoopInfo& info, double hostBpm, double hostSampleRate, int semitones,
                            juce::AudioFormatManager& formats, bool reversed)
{
    if (info.bpm <= 0.0 || info.bars <= 0 || hostBpm <= 0.0 || hostSampleRate <= 0.0)
        return nullptr;

    auto reader = LoopLibrary::createReader (info.id, formats);
    if (reader == nullptr || reader->sampleRate <= 0.0)
        return nullptr;

    // 1. Decode exactly 'bars' bars of the source (pad if the file is a little short).
    const double srcRate = reader->sampleRate;
    const int srcLen = (int) std::lround (info.bars * 240.0 / info.bpm * srcRate);
    juce::AudioBuffer<float> source (2, srcLen);
    source.clear();
    const int toRead = (int) juce::jmin ((juce::int64) srcLen, reader->lengthInSamples);
    reader->read (&source, 0, toRead, 0, true, true);
    if (reader->numChannels == 1)
        source.copyFrom (1, 0, source, 0, 0, srcLen);

    // 2. To the host sample rate.
    juce::AudioBuffer<float> atHostRate;
    if (std::abs (srcRate - hostSampleRate) > 0.5)
        resample (source, srcRate / hostSampleRate, atHostRate);
    else
        atHostRate = std::move (source);

    // 3. To the host tempo + KEY shift, as one seamless loop.
    const int target = (int) std::lround (info.bars * 4.0 * 60.0 / hostBpm * hostSampleRate);
    juce::AudioBuffer<float> out;
    stretchLoop (atHostRate, target, semitones, hostSampleRate, out);

    // 4. REVERSE plays the rendered loop backwards (still bar-aligned, so it stays in time).
    if (reversed)
        out.reverse (0, out.getNumSamples());

    auto r = makeRenderedLoop (std::move (out), hostSampleRate, hostBpm, info.bars, semitones, info.id);
    std::const_pointer_cast<RenderedLoop> (r)->reversed = reversed;
    return r;
}
}
