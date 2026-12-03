#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "session/ManiaSession.h"
#include "engine/MasterFX.h"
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
        std::atomic<bool>   previewing { false };   // PREVIEW is driving the lanes (host stopped)
    };
    HostInfo hostInfo;

    /** PREVIEW: play on Mania's own clock while the host is stopped. Any thread. */
    void setPreview (bool on) noexcept { preview.store (on); if (on) restartPreview.store (true); }
    bool isPreviewOn() const noexcept  { return preview.load(); }

    /** Performance FX (stutter / reverse / filter / tape stop) held from the UI or MIDI. */
    mania::PerformanceFX performanceFx;

    // MIDI notes for the performance FX (held): C4 stutter, C#4 reverse, D4 filter, D#4 tape stop.
    static constexpr int midiFxFirst = 72;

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
        std::atomic<float>* chop = nullptr;
        std::atomic<float>* verb = nullptr;
        std::atomic<float>* delay = nullptr;
    };
    std::array<LaneParams, mania::numLanes> laneParams;
    std::atomic<float>* masterVolParam = nullptr;
    std::atomic<float>* limiterParam = nullptr;
    std::atomic<float>* transientsParam = nullptr;
    std::atomic<float>* trimParam = nullptr;
    std::atomic<float>* fillEveryParam = nullptr;
    std::atomic<float>* fillStyleParam = nullptr;
    std::atomic<float>* energyParam = nullptr;

    static BusesProperties makeBuses();
    void renderChunk (juce::AudioBuffer<float>& buffer, int start, int numSamples, const mania::Transport&);

    juce::AudioBuffer<float> laneScratch, reverbBus, delayBus;
    mania::SendFX sendFx;
    std::atomic<bool> preview { false }, restartPreview { false };
    int fxTailSamples = 0;

    mania::SafetyLimiter limiter;
    juce::SmoothedValue<float> masterGain;
    double currentSampleRate = 44100.0;
    double internalPpq = 0.0;              // standalone / no host transport
    std::atomic<float> masterPeakL { 0.0f }, masterPeakR { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManiaAudioProcessor)
};
