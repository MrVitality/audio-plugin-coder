#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>
#include <atomic>
#include <functional>

//==============================================================================
/**
 * StemSeparator - 4-band spectral separation
 *
 * Splits audio into 4 stems using STFT + frequency band masking:
 *   - Drums:  High transient energy + high-frequency content
 *   - Bass:   Low-frequency band (20-300 Hz)
 *   - Vocals: Mid-frequency band (300-4000 Hz)
 *   - Other:  Residual signal
 *
 * Thread: Background (compute-heavy, NOT real-time safe)
 * Results cached per sample for playback on audio thread.
 */
class StemSeparator
{
public:
    struct StemBuffers
    {
        juce::AudioBuffer<float> drums;
        juce::AudioBuffer<float> bass;
        juce::AudioBuffer<float> vocals;
        juce::AudioBuffer<float> other;
        bool valid { false };
    };

    using ProgressCallback = std::function<void (float)>; // 0.0 - 1.0

    StemSeparator() = default;

    //==========================================================================
    // Perform separation (call from background thread)
    // Returns true on success
    bool separate (const juce::AudioBuffer<float>& input, double sampleRate,
                   StemBuffers& output, ProgressCallback progress = nullptr)
    {
        const int numChannels = input.getNumChannels();
        const int numSamples = input.getNumSamples();

        if (numSamples == 0 || numChannels == 0)
            return false;

        // Allocate output buffers
        output.drums.setSize (numChannels, numSamples);
        output.bass.setSize (numChannels, numSamples);
        output.vocals.setSize (numChannels, numSamples);
        output.other.setSize (numChannels, numSamples);
        output.drums.clear();
        output.bass.clear();
        output.vocals.clear();
        output.other.clear();

        // Frequency band boundaries (in Hz)
        const float bassMax = 300.0f;
        const float vocalMin = 300.0f;
        const float vocalMax = 4000.0f;

        // Process each channel
        for (int ch = 0; ch < numChannels; ++ch)
        {
            separateChannel (input.getReadPointer (ch), numSamples, sampleRate,
                             output.drums.getWritePointer (ch),
                             output.bass.getWritePointer (ch),
                             output.vocals.getWritePointer (ch),
                             output.other.getWritePointer (ch),
                             bassMax, vocalMin, vocalMax);

            if (progress)
                progress ((float) (ch + 1) / (float) numChannels);
        }

        output.valid = true;
        return true;
    }

private:
    //==========================================================================
    // Separate a single channel using STFT + spectral masking
    void separateChannel (const float* input, int numSamples, double sampleRate,
                          float* drumsOut, float* bassOut, float* vocalsOut, float* otherOut,
                          float bassMax, float vocalMin, float vocalMax)
    {
        static constexpr int fftOrder = 12;       // 4096 FFT
        static constexpr int fftSize = 1 << fftOrder;
        static constexpr int hopSize = fftSize / 4; // 75% overlap

        juce::dsp::FFT fft (fftOrder);
        const int numBins = fftSize / 2 + 1;
        const float binWidth = (float) sampleRate / (float) fftSize;

        // Compute bin boundaries
        const int bassBin  = (int) (bassMax / binWidth);
        const int vocalMinBin = (int) (vocalMin / binWidth);
        const int vocalMaxBin = (int) (vocalMax / binWidth);

        // Hann window
        std::vector<float> window ((size_t) fftSize);
        for (int i = 0; i < fftSize; ++i)
            window[(size_t) i] = 0.5f * (1.0f - std::cos (2.0f * juce::MathConstants<float>::pi
                                                            * (float) i / (float) (fftSize - 1)));

        // Output accumulation buffers
        std::vector<float> drumsAccum ((size_t) numSamples, 0.0f);
        std::vector<float> bassAccum ((size_t) numSamples, 0.0f);
        std::vector<float> vocalsAccum ((size_t) numSamples, 0.0f);
        std::vector<float> otherAccum ((size_t) numSamples, 0.0f);
        std::vector<float> windowAccum ((size_t) numSamples, 0.0f);

        // FFT work buffers (interleaved real/imag)
        std::vector<float> fftBuffer ((size_t) (fftSize * 2), 0.0f);
        std::vector<float> drumsBuf ((size_t) (fftSize * 2), 0.0f);
        std::vector<float> bassBuf ((size_t) (fftSize * 2), 0.0f);
        std::vector<float> vocalsBuf ((size_t) (fftSize * 2), 0.0f);
        std::vector<float> otherBuf ((size_t) (fftSize * 2), 0.0f);

        // Transient detection: compare energy between frames
        float prevFrameEnergy = 0.0f;

        const int numFrames = (numSamples - fftSize) / hopSize + 1;

        for (int frame = 0; frame < numFrames; ++frame)
        {
            int offset = frame * hopSize;

            // Window input
            std::fill (fftBuffer.begin(), fftBuffer.end(), 0.0f);
            for (int i = 0; i < fftSize; ++i)
            {
                int idx = offset + i;
                if (idx < numSamples)
                    fftBuffer[(size_t) i] = input[idx] * window[(size_t) i];
            }

            // Forward FFT
            fft.performRealOnlyForwardTransform (fftBuffer.data());

            // Compute frame energy for transient detection
            float frameEnergy = 0.0f;
            for (int bin = 0; bin < numBins; ++bin)
            {
                float re = fftBuffer[(size_t) (bin * 2)];
                float im = fftBuffer[(size_t) (bin * 2 + 1)];
                frameEnergy += re * re + im * im;
            }

            // Transient factor: energy increase = likely transient (drums)
            float transientFactor = 0.0f;
            if (prevFrameEnergy > 0.0f)
            {
                float energyRatio = frameEnergy / (prevFrameEnergy + 1e-10f);
                transientFactor = juce::jlimit (0.0f, 1.0f, (energyRatio - 1.5f) / 3.0f);
            }
            prevFrameEnergy = frameEnergy;

            // Create spectral masks and apply
            std::fill (drumsBuf.begin(), drumsBuf.end(), 0.0f);
            std::fill (bassBuf.begin(), bassBuf.end(), 0.0f);
            std::fill (vocalsBuf.begin(), vocalsBuf.end(), 0.0f);
            std::fill (otherBuf.begin(), otherBuf.end(), 0.0f);

            for (int bin = 0; bin < numBins; ++bin)
            {
                float re = fftBuffer[(size_t) (bin * 2)];
                float im = fftBuffer[(size_t) (bin * 2 + 1)];

                // Soft masks based on frequency band
                float bassMask = 0.0f;
                float vocalMask = 0.0f;
                float otherMask = 0.0f;
                float drumMask = 0.0f;

                if (bin <= bassBin)
                {
                    // Low-frequency band: primarily bass
                    bassMask = 1.0f;

                    // But transients in low-freq go to drums too
                    if (transientFactor > 0.1f)
                    {
                        drumMask = transientFactor * 0.6f;
                        bassMask = 1.0f - drumMask;
                    }
                }
                else if (bin >= vocalMinBin && bin <= vocalMaxBin)
                {
                    // Mid-frequency band: primarily vocals
                    vocalMask = 0.7f;
                    otherMask = 0.3f;

                    // Transient mid-freq content → drums
                    if (transientFactor > 0.2f)
                    {
                        drumMask = transientFactor * 0.5f;
                        vocalMask = 0.7f * (1.0f - drumMask);
                        otherMask = 0.3f * (1.0f - drumMask);
                    }
                }
                else if (bin > vocalMaxBin)
                {
                    // High-frequency band: transients go to drums, rest to other
                    otherMask = 1.0f;

                    if (transientFactor > 0.15f)
                    {
                        drumMask = transientFactor * 0.8f;
                        otherMask = 1.0f - drumMask;
                    }
                }
                else
                {
                    // Transition zone (bassBin to vocalMinBin)
                    float t = (float) (bin - bassBin) / (float) (vocalMinBin - bassBin);
                    bassMask = 1.0f - t;
                    vocalMask = t * 0.7f;
                    otherMask = t * 0.3f;
                }

                // Apply masks
                drumsBuf[(size_t) (bin * 2)]     = re * drumMask;
                drumsBuf[(size_t) (bin * 2 + 1)] = im * drumMask;
                bassBuf[(size_t) (bin * 2)]      = re * bassMask;
                bassBuf[(size_t) (bin * 2 + 1)]  = im * bassMask;
                vocalsBuf[(size_t) (bin * 2)]    = re * vocalMask;
                vocalsBuf[(size_t) (bin * 2 + 1)]= im * vocalMask;
                otherBuf[(size_t) (bin * 2)]     = re * otherMask;
                otherBuf[(size_t) (bin * 2 + 1)] = im * otherMask;
            }

            // Inverse FFT for each stem
            fft.performRealOnlyInverseTransform (drumsBuf.data());
            fft.performRealOnlyInverseTransform (bassBuf.data());
            fft.performRealOnlyInverseTransform (vocalsBuf.data());
            fft.performRealOnlyInverseTransform (otherBuf.data());

            // Overlap-add with window
            for (int i = 0; i < fftSize; ++i)
            {
                int idx = offset + i;
                if (idx >= numSamples) break;

                float w = window[(size_t) i];
                drumsAccum[(size_t) idx]  += drumsBuf[(size_t) i] * w;
                bassAccum[(size_t) idx]   += bassBuf[(size_t) i] * w;
                vocalsAccum[(size_t) idx] += vocalsBuf[(size_t) i] * w;
                otherAccum[(size_t) idx]  += otherBuf[(size_t) i] * w;
                windowAccum[(size_t) idx] += w * w;
            }
        }

        // Normalize by window accumulation and copy to output
        for (int i = 0; i < numSamples; ++i)
        {
            float norm = (windowAccum[(size_t) i] > 1e-6f) ? (1.0f / windowAccum[(size_t) i]) : 0.0f;
            drumsOut[i]  = drumsAccum[(size_t) i] * norm;
            bassOut[i]   = bassAccum[(size_t) i] * norm;
            vocalsOut[i] = vocalsAccum[(size_t) i] * norm;
            otherOut[i]  = otherAccum[(size_t) i] * norm;
        }
    }
};
