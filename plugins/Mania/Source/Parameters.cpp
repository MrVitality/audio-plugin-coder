#include "Parameters.h"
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

namespace mania
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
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
    layout.add (std::make_unique<APC> (pid (ID::fillEvery), "Fill Every", juce::StringArray { "Off", "4 bars", "8 bars" }, 0));
    layout.add (std::make_unique<APC> (pid (ID::fillStyle), "Fill Style", juce::StringArray { "Swap", "Drop", "Roll" }, 0));
    layout.add (std::make_unique<APF> (pid (ID::energy), "Energy",
                                       juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                       juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<APC> (pid (ID::launchQ), "Start/Stop Quantise",
                                       juce::StringArray { "Off", "1 Beat", "1 Bar", "2 Bars", "4 Bars" }, 2));
    layout.add (std::make_unique<APB> (pid (ID::masterPlay), "Master Start/Stop", true));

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
        group->addChild (std::make_unique<APF> (pid (ID::lane (i, ID::laneSwing)), name ("Swing"),
                                                juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        const auto percent = [&] (const char* suffix, const char* what)
        {
            group->addChild (std::make_unique<APF> (pid (ID::lane (i, suffix)), name (what),
                                                    juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                                                    juce::AudioParameterFloatAttributes().withLabel ("%")));
        };
        percent (ID::laneChop, "Chop");
        percent (ID::laneVerb, "Reverb Send");
        percent (ID::laneDelay, "Delay Send");
        layout.add (std::move (group));
    }

    return layout;
}
}
