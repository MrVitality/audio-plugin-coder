#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ParameterIDs.hpp"

namespace
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;

    juce::String dbToText (float v, int)
    {
        if (v <= -59.95f) return "-inf dB";
        return juce::String (v, 1) + " dB";
    }

    juce::String filterToText (float v, int)
    {
        if (std::abs (v) < 0.03f) return "Off";
        return v < 0.0f ? "LP " + juce::String (juce::roundToInt (200.0 * std::pow (100.0, 1.0 + v))) + " Hz"
                        : "HP " + juce::String (juce::roundToInt (20.0 * std::pow (200.0, (double) v))) + " Hz";
    }

    juce::String panToText (float v, int)
    {
        if (std::abs (v) < 0.02f) return "C";
        return (v < 0.0f ? "L" : "R") + juce::String (juce::roundToInt (std::abs (v) * 100.0f));
    }

    juce::AudioParameterFloatAttributes withText (juce::String (*fn) (float, int), const juce::String& label = {})
    {
        return juce::AudioParameterFloatAttributes().withStringFromValueFunction (fn).withLabel (label);
    }
}

//==============================================================================
ManiaAudioProcessor::ManiaAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "ManiaState", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout ManiaAudioProcessor::createParameterLayout()
{
    namespace ID = ParameterIDs;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto pid = [] (const juce::String& id) { return juce::ParameterID { id, 1 }; };

    // ---- Global ------------------------------------------------------------
    layout.add (std::make_unique<APF> (pid (ID::masterVol), "Master",
                                       juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f, withText (dbToText)));
    layout.add (std::make_unique<APB> (pid (ID::keyOn), "Key", true));
    layout.add (std::make_unique<APC> (pid (ID::keyRoot), "Root", ID::noteNames(), 9));           // A
    layout.add (std::make_unique<APC> (pid (ID::keyScale), "Scale", juce::StringArray { "Minor", "Major" }, 0));
    layout.add (std::make_unique<APC> (pid (ID::transients), "Transients", juce::StringArray { "OFF", "S", "M", "L" }, 0));
    layout.add (std::make_unique<APF> (pid (ID::trim), "Trim",
                                       juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
                                       juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<APB> (pid (ID::limiterOn), "Safety Limiter", true));

    // ---- Per lane ----------------------------------------------------------
    static const char* laneNames[ID::numLanes] = { "Kick", "Bass", "Hats", "Clap", "Perc 1", "Perc 2", "Tops", "Lead", "Vocal" };

    for (int i = 0; i < ID::numLanes; ++i)
    {
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("lane" + juce::String (i + 1),
                                                                            "Lane " + juce::String (i + 1) + " " + laneNames[i], "|");
        const auto name = [i] (const char* what) { return "L" + juce::String (i + 1) + " " + what; };

        group->addChild (std::make_unique<APF> (pid (ID::lane (i, ID::laneVol)), name ("Volume"),
                                                juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f, withText (dbToText)));
        group->addChild (std::make_unique<APF> (pid (ID::lane (i, ID::lanePan)), name ("Pan"),
                                                juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f, withText (panToText)));
        group->addChild (std::make_unique<APF> (pid (ID::lane (i, ID::laneFilter)), name ("Filter"),
                                                juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f, withText (filterToText)));
        group->addChild (std::make_unique<APB> (pid (ID::lane (i, ID::laneMute)), name ("Mute"), false));
        group->addChild (std::make_unique<APB> (pid (ID::lane (i, ID::laneSolo)), name ("Solo"), false));
        group->addChild (std::make_unique<APB> (pid (ID::lane (i, ID::laneLock)), name ("Lock"), false));
        layout.add (std::move (group));
    }

    return layout;
}

//==============================================================================
void ManiaAudioProcessor::prepareToPlay (double, int)
{
}

bool ManiaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ManiaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();

    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto bpm = pos->getBpm())          hostInfo.bpm.store (*bpm, std::memory_order_relaxed);
            if (const auto ppq = pos->getPpqPosition())  hostInfo.ppq.store (*ppq, std::memory_order_relaxed);
            hostInfo.playing.store (pos->getIsPlaying(), std::memory_order_relaxed);
        }
    }

    // Phase 4.0 skeleton: the loop engine is not wired yet, so Mania outputs silence.
    buffer.clear();
}

//==============================================================================
juce::AudioProcessorEditor* ManiaAudioProcessor::createEditor()
{
    return new ManiaAudioProcessorEditor (*this);
}

void ManiaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Session state (packs, lanes, crop/nudge) joins this tree in Phase 4.6.
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ManiaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ManiaAudioProcessor();
}
