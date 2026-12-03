#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace mania
{
    /** All Mania parameters (.ideas/parameter-spec.md section A). */
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
