#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ParamDefs.h"

namespace colossus
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

juce::NormalisableRange<float> makeRange (const ParamSpec& s);
juce::String formatValue (const ParamSpec& s, float plain, int maxChars = 0);
float parseValue (const ParamSpec& s, const juce::String& text);
juce::StringArray choiceNames (const ParamSpec& s);
juce::String noteName (int midiNote);
} // namespace colossus
