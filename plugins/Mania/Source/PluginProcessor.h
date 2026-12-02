#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "session/ManiaSession.h"
#include <atomic>

//==============================================================================
/** Mania - nine-lane loop groove instrument (Manix Entertainment). */
class ManiaAudioProcessor : public juce::AudioProcessor
{
public:
    ManiaAudioProcessor();
    ~ManiaAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }   // notes trigger SPIN / mutes / re-spins
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::UndoManager undoManager;            // parameters + session edits
    juce::AudioProcessorValueTreeState apvts;
    std::array<mania::LanePlayer, mania::numLanes> lanePlayers;
    std::unique_ptr<mania::ManiaSession> session;

    /** Host transport info, written on the audio thread and read by the editor timer. */
    struct HostInfo
    {
        std::atomic<double> bpm { 120.0 };
        std::atomic<double> ppq { 0.0 };
        std::atomic<bool>   playing { false };
    };
    HostInfo hostInfo;

    /** Master meter peaks since the last call (left, right). */
    std::pair<float, float> takeMasterPeaks() noexcept { return { masterPeakL.exchange (0.0f), masterPeakR.exchange (0.0f) }; }

private:
    struct LaneParams
    {
        std::atomic<float>* vol = nullptr;
        std::atomic<float>* pan = nullptr;
        std::atomic<float>* filter = nullptr;
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* solo = nullptr;
        std::atomic<float>* swing = nullptr;
    };
    std::array<LaneParams, mania::numLanes> laneParams;
    std::atomic<float>* masterVolParam = nullptr;
    std::atomic<float>* limiterParam = nullptr;
    std::atomic<float>* transientsParam = nullptr;
    std::atomic<float>* trimParam = nullptr;
    std::atomic<float>* fillEveryParam = nullptr;
    std::atomic<float>* fillStyleParam = nullptr;

    juce::dsp::Limiter<float> limiter;
    juce::SmoothedValue<float> masterGain;
    double currentSampleRate = 44100.0;
    double internalPpq = 0.0;              // standalone / no host transport
    std::atomic<float> masterPeakL { 0.0f }, masterPeakR { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManiaAudioProcessor)
};
