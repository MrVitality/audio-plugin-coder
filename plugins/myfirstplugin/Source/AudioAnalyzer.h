#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "SampleDatabase.h"
#include <cmath>

//==============================================================================
/**
 * AudioAnalyzer - Feature extraction engine for audio samples
 *
 * Analyzes: BPM, Key, Transient Density, Spectral Centroid, Brightness, Category
 * Uses FFT-based analysis with onset detection and chromagram matching.
 *
 * Thread: Runs on juce::ThreadPool workers (NOT audio thread)
 */
class AudioAnalyzer
{
public:
    AudioAnalyzer()
    {
        formatManager.registerBasicFormats();
    }

    //==========================================================================
    // Analyze a single file and return populated SampleInfo
    // MUST be called from background thread (does file I/O + FFT)
    SampleInfo analyze (const SampleInfo& basicInfo)
    {
        SampleInfo result = basicInfo;

        // Load audio
        std::unique_ptr<juce::AudioFormatReader> reader (
            formatManager.createReaderFor (juce::File (basicInfo.path)));

        if (reader == nullptr)
            return result;

        const int totalSamples = (int) reader->lengthInSamples;
        const double sampleRate = reader->sampleRate;

        if (totalSamples == 0 || sampleRate == 0)
            return result;

        // Read mono-mixed audio (max 10 seconds for analysis)
        const int maxAnalysisSamples = (int) std::min ((double) totalSamples, sampleRate * 10.0);

        juce::AudioBuffer<float> buffer (1, maxAnalysisSamples);
        buffer.clear();

        if (reader->numChannels == 1)
        {
            reader->read (&buffer, 0, maxAnalysisSamples, 0, true, false);
        }
        else
        {
            // Mix to mono
            juce::AudioBuffer<float> stereo ((int) reader->numChannels, maxAnalysisSamples);
            reader->read (&stereo, 0, maxAnalysisSamples, 0, true, true);

            for (int i = 0; i < maxAnalysisSamples; ++i)
            {
                float sum = 0.0f;
                for (int ch = 0; ch < (int) reader->numChannels; ++ch)
                    sum += stereo.getSample (ch, i);
                buffer.setSample (0, i, sum / (float) reader->numChannels);
            }
        }

        const float* audio = buffer.getReadPointer (0);

        // Run analysis pipeline
        result.rmsLevel = computeRMS (audio, maxAnalysisSamples);
        result.bpm = detectBPM (audio, maxAnalysisSamples, sampleRate);
        result.key = detectKey (audio, maxAnalysisSamples, sampleRate);
        result.transientDensity = detectTransients (audio, maxAnalysisSamples, sampleRate);
        result.spectralCentroid = computeSpectralCentroid (audio, maxAnalysisSamples, sampleRate);
        result.brightness = normalizeBrightness (result.spectralCentroid);
        result.category = categorize (result);
        result.analyzed = true;
        result.scanDate = juce::Time::getCurrentTime().toISO8601 (true);

        return result;
    }

private:
    juce::AudioFormatManager formatManager;

    static constexpr int fftOrder = 11;         // 2048-point FFT
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int hopSize = 512;

    //==========================================================================
    // RMS Level
    float computeRMS (const float* data, int numSamples)
    {
        float sum = 0.0f;
        for (int i = 0; i < numSamples; ++i)
            sum += data[i] * data[i];
        float rms = std::sqrt (sum / (float) numSamples);
        return (rms > 0.0f) ? 20.0f * std::log10 (rms) : -100.0f;
    }

    //==========================================================================
    // BPM Detection via onset strength + autocorrelation
    float detectBPM (const float* data, int numSamples, double sampleRate)
    {
        if (numSamples < fftSize * 4)
            return 0.0f;

        juce::dsp::FFT fft (fftOrder);
        juce::dsp::WindowingFunction<float> window (
            (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann);

        // Compute spectral flux (onset strength)
        const int numFrames = (numSamples - fftSize) / hopSize;
        if (numFrames < 4)
            return 0.0f;

        std::vector<float> onsetStrength ((size_t) numFrames, 0.0f);
        std::vector<float> prevMagnitudes ((size_t) (fftSize / 2 + 1), 0.0f);
        std::vector<float> fftData ((size_t) fftSize * 2, 0.0f);

        for (int frame = 0; frame < numFrames; ++frame)
        {
            // Copy and window frame
            std::fill (fftData.begin(), fftData.end(), 0.0f);
            for (int i = 0; i < fftSize; ++i)
                fftData[(size_t) i] = data[frame * hopSize + i];
            window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);

            // FFT
            fft.performRealOnlyForwardTransform (fftData.data());

            // Compute magnitudes and spectral flux
            float flux = 0.0f;
            for (int bin = 0; bin < fftSize / 2 + 1; ++bin)
            {
                float re = fftData[(size_t) (bin * 2)];
                float im = fftData[(size_t) (bin * 2 + 1)];
                float mag = std::sqrt (re * re + im * im);

                float diff = mag - prevMagnitudes[(size_t) bin];
                if (diff > 0.0f)
                    flux += diff;

                prevMagnitudes[(size_t) bin] = mag;
            }
            onsetStrength[(size_t) frame] = flux;
        }

        // Autocorrelation of onset strength
        // Search BPM range: 60-200 BPM
        const float minBPM = 60.0f;
        const float maxBPM = 200.0f;
        const float framesPerSecond = (float) sampleRate / (float) hopSize;

        float bestCorr = 0.0f;
        float bestBPM = 0.0f;

        for (float bpm = minBPM; bpm <= maxBPM; bpm += 0.5f)
        {
            float periodFrames = framesPerSecond * 60.0f / bpm;
            int lag = (int) std::round (periodFrames);

            if (lag <= 0 || lag >= numFrames)
                continue;

            float corr = 0.0f;
            int count = 0;
            for (int i = 0; i < numFrames - lag; ++i)
            {
                corr += onsetStrength[(size_t) i] * onsetStrength[(size_t) (i + lag)];
                count++;
            }
            if (count > 0)
                corr /= (float) count;

            if (corr > bestCorr)
            {
                bestCorr = corr;
                bestBPM = bpm;
            }
        }

        return bestBPM;
    }

    //==========================================================================
    // Key Detection via chromagram + Krumhansl-Kessler key profiles
    juce::String detectKey (const float* data, int numSamples, double sampleRate)
    {
        if (numSamples < fftSize)
            return "?";

        juce::dsp::FFT fft (fftOrder);
        juce::dsp::WindowingFunction<float> window (
            (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann);

        // Accumulate chromagram (12 pitch classes)
        float chroma[12] = {};
        std::vector<float> fftData ((size_t) fftSize * 2, 0.0f);

        const int numFrames = (numSamples - fftSize) / hopSize;

        for (int frame = 0; frame < numFrames; ++frame)
        {
            std::fill (fftData.begin(), fftData.end(), 0.0f);
            for (int i = 0; i < fftSize; ++i)
                fftData[(size_t) i] = data[frame * hopSize + i];
            window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);

            fft.performRealOnlyForwardTransform (fftData.data());

            // Map FFT bins to pitch classes
            for (int bin = 1; bin < fftSize / 2; ++bin)
            {
                float freq = (float) bin * (float) sampleRate / (float) fftSize;
                if (freq < 65.0f || freq > 2000.0f)
                    continue;

                float re = fftData[(size_t) (bin * 2)];
                float im = fftData[(size_t) (bin * 2 + 1)];
                float mag = re * re + im * im; // power spectrum

                // Convert frequency to pitch class (0-11)
                float midiNote = 12.0f * std::log2 (freq / 440.0f) + 69.0f;
                int pitchClass = ((int) std::round (midiNote)) % 12;
                if (pitchClass < 0) pitchClass += 12;

                chroma[pitchClass] += mag;
            }
        }

        // Normalize chroma
        float maxChroma = *std::max_element (chroma, chroma + 12);
        if (maxChroma > 0.0f)
            for (auto& c : chroma)
                c /= maxChroma;

        // Krumhansl-Kessler major and minor key profiles
        static constexpr float majorProfile[12] = {
            6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f,
            2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f
        };
        static constexpr float minorProfile[12] = {
            6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f,
            2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f
        };

        static const char* const noteNames[12] = {
            "C", "C#", "D", "Eb", "E", "F",
            "F#", "G", "Ab", "A", "Bb", "B"
        };

        float bestCorr = -999.0f;
        int bestRoot = 0;
        bool bestIsMajor = true;

        for (int root = 0; root < 12; ++root)
        {
            float corrMajor = 0.0f, corrMinor = 0.0f;
            for (int i = 0; i < 12; ++i)
            {
                int rotated = (i + root) % 12;
                corrMajor += chroma[rotated] * majorProfile[i];
                corrMinor += chroma[rotated] * minorProfile[i];
            }

            if (corrMajor > bestCorr) { bestCorr = corrMajor; bestRoot = root; bestIsMajor = true; }
            if (corrMinor > bestCorr) { bestCorr = corrMinor; bestRoot = root; bestIsMajor = false; }
        }

        return juce::String (noteNames[bestRoot]) + (bestIsMajor ? "" : "m");
    }

    //==========================================================================
    // Transient Density (hits per second)
    float detectTransients (const float* data, int numSamples, double sampleRate)
    {
        if (numSamples < 1024)
            return 0.0f;

        // Simple energy-based onset detection
        const int frameSize = 1024;
        const int hop = 512;
        const int numFrames = (numSamples - frameSize) / hop;
        if (numFrames < 2)
            return 0.0f;

        std::vector<float> energy ((size_t) numFrames);
        for (int f = 0; f < numFrames; ++f)
        {
            float sum = 0.0f;
            for (int i = 0; i < frameSize; ++i)
            {
                float s = data[f * hop + i];
                sum += s * s;
            }
            energy[(size_t) f] = sum / (float) frameSize;
        }

        // Count onsets (energy increase above threshold)
        int onsetCount = 0;
        float meanEnergy = 0.0f;
        for (auto& e : energy)
            meanEnergy += e;
        meanEnergy /= (float) numFrames;

        float threshold = meanEnergy * 2.0f;
        bool wasAbove = false;

        for (int f = 1; f < numFrames; ++f)
        {
            float diff = energy[(size_t) f] - energy[(size_t) (f - 1)];
            bool isAbove = diff > threshold;

            if (isAbove && !wasAbove)
                onsetCount++;

            wasAbove = isAbove;
        }

        double durationSecs = (double) numSamples / sampleRate;
        return (durationSecs > 0.0) ? (float) onsetCount / (float) durationSecs : 0.0f;
    }

    //==========================================================================
    // Spectral Centroid (brightness indicator in Hz)
    float computeSpectralCentroid (const float* data, int numSamples, double sampleRate)
    {
        if (numSamples < fftSize)
            return 0.0f;

        juce::dsp::FFT fft (fftOrder);
        juce::dsp::WindowingFunction<float> window (
            (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann);

        std::vector<float> fftData ((size_t) fftSize * 2, 0.0f);

        // Average spectral centroid across frames
        const int numFrames = (numSamples - fftSize) / hopSize;
        float totalCentroid = 0.0f;
        int validFrames = 0;

        for (int frame = 0; frame < numFrames; frame += 4) // Skip frames for speed
        {
            std::fill (fftData.begin(), fftData.end(), 0.0f);
            for (int i = 0; i < fftSize; ++i)
                fftData[(size_t) i] = data[frame * hopSize + i];
            window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);

            fft.performRealOnlyForwardTransform (fftData.data());

            float weightedSum = 0.0f;
            float magSum = 0.0f;

            for (int bin = 1; bin < fftSize / 2; ++bin)
            {
                float re = fftData[(size_t) (bin * 2)];
                float im = fftData[(size_t) (bin * 2 + 1)];
                float mag = std::sqrt (re * re + im * im);
                float freq = (float) bin * (float) sampleRate / (float) fftSize;

                weightedSum += freq * mag;
                magSum += mag;
            }

            if (magSum > 0.0f)
            {
                totalCentroid += weightedSum / magSum;
                validFrames++;
            }
        }

        return (validFrames > 0) ? totalCentroid / (float) validFrames : 0.0f;
    }

    //==========================================================================
    // Normalize spectral centroid to 0-1 range for scatter plot
    float normalizeBrightness (float centroidHz)
    {
        // Map ~100 Hz (dark) to ~8000 Hz (bright) → 0.0 to 1.0
        // Using log scale for perceptual mapping
        if (centroidHz <= 0.0f)
            return 0.0f;

        float logVal = std::log2 (centroidHz / 100.0f) / std::log2 (8000.0f / 100.0f);
        return juce::jlimit (0.0f, 1.0f, logVal);
    }

    //==========================================================================
    // Auto-Categorization (rule-based decision tree)
    juce::String categorize (const SampleInfo& info)
    {
        // Very short = one-shot percussion
        if (info.duration < 0.15)
        {
            if (info.spectralCentroid < 500.0f)
                return "Kick";
            if (info.spectralCentroid > 4000.0f)
                return "HiHat";
            if (info.transientDensity > 5.0f)
                return "HiHat";
            return "Snare";
        }

        // Short with high transients = percussion
        if (info.duration < 0.5 && info.transientDensity > 3.0f)
        {
            if (info.spectralCentroid < 400.0f)
                return "Kick";
            if (info.spectralCentroid > 3000.0f)
                return "HiHat";
            return "Snare";
        }

        // Low frequency content = bass
        if (info.spectralCentroid < 350.0f && info.duration > 0.3)
            return "Bass";

        // Medium frequency, sustained = vocal or pad
        if (info.spectralCentroid > 500.0f && info.spectralCentroid < 3000.0f && info.duration > 1.0)
        {
            if (info.transientDensity < 2.0f)
                return "Pad";
            return "Vocal";
        }

        // Long with rhythm = loop
        if (info.duration > 1.5 && info.transientDensity > 2.0f)
            return "Loop";

        // Short misc = one-shot
        if (info.duration < 1.0)
            return "OneShot";

        // High brightness, short = FX
        if (info.spectralCentroid > 4000.0f)
            return "FX";

        return "OneShot";
    }
};
