#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "SampleDatabase.h"
#include "SampleScanner.h"
#include "WarpEngine.h"
#include "StemSeparator.h"
#include <atomic>

//==============================================================================
/**
 * myfirstplugin - Sample Intelligence Workstation
 * Phase 4.5: Stems & Dirty Engine
 *
 * Audio processor with sample playback, gain control, parameter state,
 * directory scanning, and audio analysis.
 */
class MyfirstpluginAudioProcessor : public juce::AudioProcessor,
                                     public juce::AsyncUpdater
{
public:
    //==============================================================================
    MyfirstpluginAudioProcessor();
    ~MyfirstpluginAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Parameter Value Tree State
    juce::AudioProcessorValueTreeState apvts;

    //==============================================================================
    // PREVIEW ENGINE - Public interface for Editor
    //==============================================================================

    void loadSampleFile (const juce::File& file);
    void startPlayback();
    void stopPlayback();
    void setPlayheadPosition (double normalizedPosition);
    void setLooping (bool shouldLoop);
    void setReverse (bool shouldReverse);

    // Playback state (atomic for thread-safe UI reads)
    std::atomic<float> playheadNormalized { 0.0f };
    std::atomic<bool> isCurrentlyPlaying { false };
    std::atomic<float> outputPeakLevel { 0.0f };

    // Currently loaded sample info
    std::atomic<double> loadedSampleDuration { 0.0 };
    std::atomic<int> loadedSampleRate { 0 };
    std::atomic<int> loadedChannels { 0 };

    //==============================================================================
    // SCANNER & ANALYZER - Public interface for Editor
    //==============================================================================

    void startScan (const juce::String& directoryPath);
    void stopScan();
    bool isScanActive() const;

    // Sample database (thread-safe access)
    SampleDatabase& getSampleDatabase() { return sampleDatabase; }

    // Waveform peak data for the currently loaded sample
    std::vector<float> getWaveformPeaks (int numPoints) const;

    //==============================================================================
    // WARP ENGINE - Public interface for Editor
    //==============================================================================

    void setWarpMode (int modeIndex);  // 0=Repitch, 1=Granular, 2=Elastique
    void generateTransientSlices (float sensitivity);
    void generateGridSlices (double bpm, int division);
    void clearSlices();
    std::vector<int64_t> getSliceMarkers() const;

    // Warp-enabled playback state
    std::atomic<bool> warpEnabled { false };

    //==============================================================================
    // STEM SEPARATOR - Public interface for Editor
    //==============================================================================

    void startStemSeparation();
    bool hasStemData() const { return stemData.valid; }
    std::atomic<bool> stemSeparationRunning { false };
    std::atomic<float> stemSeparationProgress { 0.0f };
    std::atomic<bool> stemsReady { false };

    // Solo/mute state (managed from UI thread)
    std::atomic<int> stemSolo { 0 }; // 0=none, 1=drums, 2=bass, 3=vocals, 4=other

    //==============================================================================
    // AsyncUpdater: push scan updates to the message thread
    void handleAsyncUpdate() override;

    // Flags for what needs UI update
    std::atomic<bool> scanProgressDirty { false };
    std::atomic<bool> sampleReadyDirty { false };
    std::atomic<bool> scanCompleteDirty { false };

    // Latest scan progress (read from message thread)
    std::atomic<int> scanFilesFound { 0 };
    std::atomic<int> scanFilesAnalyzed { 0 };
    std::atomic<int> scanTotalFiles { 0 };

    // Callback for editor to receive updates
    std::function<void()> onScanUpdate;

private:
    //==============================================================================
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    //==============================================================================
    // Audio format support
    juce::AudioFormatManager formatManager;

    //==============================================================================
    // PREVIEW ENGINE - Internal state
    //==============================================================================
    juce::AudioBuffer<float> sampleBuffer;
    std::atomic<int64_t> playPosition { 0 };
    std::atomic<bool> playing { false };
    std::atomic<bool> looping { false };
    std::atomic<bool> reversed { false };
    int64_t sampleLength { 0 };

    juce::SpinLock sampleLock;
    bool sampleLoaded { false };

    //==============================================================================
    // WARP ENGINE
    //==============================================================================
    WarpEngine warpEngine;

    //==============================================================================
    // STEM SEPARATOR
    //==============================================================================
    StemSeparator stemSeparator;
    StemSeparator::StemBuffers stemData;
    juce::SpinLock stemLock;

    //==============================================================================
    // SCANNER & ANALYZER
    //==============================================================================
    SampleDatabase sampleDatabase;
    std::unique_ptr<SampleScanner> scanner;

    // Cache file location
    juce::File getCacheFile() const;

    //==============================================================================
    // DSP Components
    //==============================================================================

    juce::SmoothedValue<float> smoothedMasterGain;
    juce::SmoothedValue<float> smoothedPreviewGain;
    juce::SmoothedValue<float> smoothedDirtyAmount;
    juce::SmoothedValue<float> smoothedDirtyBits;
    juce::SmoothedValue<float> smoothedStemDrums;
    juce::SmoothedValue<float> smoothedStemBass;
    juce::SmoothedValue<float> smoothedStemVocals;
    juce::SmoothedValue<float> smoothedStemOther;
    juce::SmoothedValue<float> smoothedWarpPitch;
    juce::SmoothedValue<float> smoothedWarpStretch;

    double currentSampleRate { 44100.0 };

    //==============================================================================
    // Dirty engine processing
    float processBitCrush (float sample, float bits);
    float processSaturation (float sample, float amount);

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MyfirstpluginAudioProcessor)
};
