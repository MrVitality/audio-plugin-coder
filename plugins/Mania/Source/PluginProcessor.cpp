#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ParameterIDs.hpp"
#include "Parameters.h"

//==============================================================================
ManiaAudioProcessor::ManiaAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "ManiaState", createParameterLayout())
{
    namespace ID = ParameterIDs;
    for (int i = 0; i < mania::numLanes; ++i)
    {
        auto& lp = laneParams[(size_t) i];
        lp.vol    = apvts.getRawParameterValue (ID::lane (i, ID::laneVol));
        lp.pan    = apvts.getRawParameterValue (ID::lane (i, ID::lanePan));
        lp.filter = apvts.getRawParameterValue (ID::lane (i, ID::laneFilter));
        lp.mute   = apvts.getRawParameterValue (ID::lane (i, ID::laneMute));
        lp.solo   = apvts.getRawParameterValue (ID::lane (i, ID::laneSolo));
        lp.swing  = apvts.getRawParameterValue (ID::lane (i, ID::laneSwing));
    }
    masterVolParam  = apvts.getRawParameterValue (ID::masterVol);
    limiterParam    = apvts.getRawParameterValue (ID::limiterOn);
    transientsParam = apvts.getRawParameterValue (ID::transients);
    trimParam       = apvts.getRawParameterValue (ID::trim);
    fillEveryParam  = apvts.getRawParameterValue (ID::fillEvery);
    fillStyleParam  = apvts.getRawParameterValue (ID::fillStyle);

    session = std::make_unique<mania::ManiaSession> (apvts, undoManager, lanePlayers);
}

ManiaAudioProcessor::~ManiaAudioProcessor()
{
    session.reset();   // stops render jobs before the players go away
}

juce::AudioProcessorValueTreeState::ParameterLayout ManiaAudioProcessor::createParameterLayout()
{
    return mania::createParameterLayout();
}

//==============================================================================
void ManiaAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    for (auto& p : lanePlayers)
        p.prepare (sampleRate, samplesPerBlock);

    limiter.prepare ({ sampleRate, (juce::uint32) juce::jmax (1, samplesPerBlock), 2 });
    limiter.setThreshold (-0.3f);
    limiter.setRelease (50.0f);
    limiter.reset();

    masterGain.reset (sampleRate, 0.02);
    masterGain.setCurrentAndTargetValue (0.5f * juce::Decibels::decibelsToGain (masterVolParam->load(), -59.9f));
    session->setHostFormat (hostInfo.bpm.load(), sampleRate);
}

bool ManiaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ManiaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
            session->queueMidiNote (msg.getNoteNumber());
    }
    midi.clear();
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0)
        return;

    // ---- Transport: follow the host; without one (standalone) run our own clock -------------
    double bpm = hostInfo.bpm.load (std::memory_order_relaxed);
    bool playing = true;
    double ppq = internalPpq;
    bool hostTransport = false;

    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto b = pos->getBpm(); b && *b > 0.0)
                bpm = *b;
            if (const auto p = pos->getPpqPosition())
            {
                ppq = *p;
                playing = pos->getIsPlaying();
                hostTransport = true;
            }
        }
    }

    const double beatsPerSample = bpm / 60.0 / currentSampleRate;
    if (! hostTransport)
        internalPpq += numSamples * beatsPerSample;

    hostInfo.bpm.store (bpm, std::memory_order_relaxed);
    hostInfo.ppq.store (ppq, std::memory_order_relaxed);
    hostInfo.playing.store (playing, std::memory_order_relaxed);
    session->setHostFormat (bpm, currentSampleRate);

    // ---- Lanes --------------------------------------------------------------------------------
    mania::Transport transport { playing, ppq, beatsPerSample };

    bool anySolo = false;
    for (auto& lp : laneParams)
        anySolo = anySolo || lp.solo->load() > 0.5f;

    const int transients = juce::roundToInt (transientsParam->load());
    const float trim = trimParam->load();
    static constexpr int fillBars[] = { 0, 4, 8 };
    const int fillEvery = fillBars[juce::jlimit (0, 2, juce::roundToInt (fillEveryParam->load()))];
    const int fillStyle = juce::jlimit (0, 2, juce::roundToInt (fillStyleParam->load()));

    for (int i = 0; i < mania::numLanes; ++i)
    {
        const auto& lp = laneParams[(size_t) i];
        mania::LaneControls c;
        c.gainDb = lp.vol->load();
        c.pan = lp.pan->load();
        c.filter = lp.filter->load();
        c.audible = lp.mute->load() < 0.5f && (! anySolo || lp.solo->load() > 0.5f);
        c.transients = transients;
        c.trim = trim;
        c.swing = lp.swing->load() / 100.0f;
        c.fillEvery = fillEvery;
        c.fillStyle = fillStyle;
        lanePlayers[(size_t) i].process (buffer, 0, numSamples, transport, c);
    }

    // ---- Master + safety limiter ---------------------------------------------------------------
    // Nine full-scale loops summed would sit on the limiter, so the mix bus gets 6 dB of headroom.
    constexpr float mixHeadroom = 0.5f;
    masterGain.setTargetValue (mixHeadroom * juce::Decibels::decibelsToGain (masterVolParam->load(), -59.9f));
    masterGain.applyGain (buffer, numSamples);

    if (limiterParam->load() > 0.5f)
    {
        juce::dsp::AudioBlock<float> block (buffer);
        limiter.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    const float pl = buffer.getMagnitude (0, 0, numSamples), pr = buffer.getMagnitude (1, 0, numSamples);
    if (pl > masterPeakL.load()) masterPeakL.store (pl);
    if (pr > masterPeakR.load()) masterPeakR.store (pr);
}

//==============================================================================
juce::AudioProcessorEditor* ManiaAudioProcessor::createEditor()
{
    return new ManiaAudioProcessorEditor (*this);
}

void ManiaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Parameters + session (packs, lanes, crop/nudge, seed). Must run on the message thread.
    if (auto xml = session->createStateXml())
        copyXmlToBinary (*xml, destData);
}

void ManiaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::shared_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes).release());
    if (xml == nullptr)
        return;

    if (juce::MessageManager::existsAndIsCurrentThread())
        session->restoreStateXml (*xml);
    else
        juce::MessageManager::callAsync ([this, xml] { session->restoreStateXml (*xml); });
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ManiaAudioProcessor();
}
