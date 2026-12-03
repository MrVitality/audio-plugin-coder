#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

namespace mania::test
{
    /** A synthetic loop: a short decaying click (kick-like) on every beat, plus an optional tone. */
    inline juce::AudioBuffer<float> makeClickLoop (double sampleRate, double bpm, int bars, float toneHz = 0.0f)
    {
        const int n = (int) std::lround (bars * 240.0 / bpm * sampleRate);
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        const double samplesPerBeat = sampleRate * 60.0 / bpm;
        for (int beat = 0; beat < bars * 4; ++beat)
        {
            const int s0 = (int) std::lround (beat * samplesPerBeat);
            for (int i = 0; i < (int) (sampleRate * 0.08) && s0 + i < n; ++i)
            {
                const float env = std::exp (-(float) i / (float) (sampleRate * 0.012));
                const float v = 0.8f * env * std::sin (2.0f * juce::MathConstants<float>::pi * 60.0f * (float) i / (float) sampleRate);
                b.addSample (0, s0 + i, v);
                b.addSample (1, s0 + i, v);
            }
        }
        if (toneHz > 0.0f)
            for (int i = 0; i < n; ++i)
            {
                const float v = 0.2f * std::sin (2.0f * juce::MathConstants<float>::pi * toneHz * (float) i / (float) sampleRate);
                b.addSample (0, i, v);
                b.addSample (1, i, v);
            }
        return b;
    }

    inline bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sampleRate)
    {
        f.getParentDirectory().createDirectory();
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        if (os == nullptr) return false;
        auto opts = juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                    .withNumChannels (b.getNumChannels())
                                                    .withBitsPerSample (24);
        auto writer = wav.createWriterFor (os, opts);
        if (writer == nullptr) return false;
        return writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    /** Estimated fundamental (Hz) of a buffer region by zero-crossing counting (good enough for pure tones). */
    inline double zeroCrossingFrequency (const juce::AudioBuffer<float>& b, int start, int len, double sampleRate)
    {
        int crossings = 0;
        const float* d = b.getReadPointer (0);
        for (int i = start + 1; i < start + len; ++i)
            if ((d[i - 1] < 0.0f) != (d[i] < 0.0f))
                ++crossings;
        return crossings * 0.5 * sampleRate / len;
    }
}

namespace mania::test
{
    /** A loop of sustained harmonic notes (MIDI numbers), one per beat, cycling: for key detection. */
    inline juce::AudioBuffer<float> makeArpeggio (double sampleRate, double bpm, int bars, const std::vector<int>& notes)
    {
        const int n = (int) std::lround (bars * 240.0 / bpm * sampleRate);
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        const double samplesPerBeat = sampleRate * 60.0 / bpm;
        for (int i = 0; i < n; ++i)
        {
            const int beat = (int) (i / samplesPerBeat);
            const double f = 440.0 * std::pow (2.0, (notes[(size_t) beat % notes.size()] - 69) / 12.0);
            const double t = i / sampleRate;
            float v = 0.0f;
            for (int h = 1; h <= 4; ++h)
                v += (float) (0.25 / h * std::sin (2.0 * juce::MathConstants<double>::pi * f * h * t));
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        return b;
    }
}
