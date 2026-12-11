#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

class ColossusAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ColossusAudioProcessorEditor (ColossusAudioProcessor&);
    void paint (juce::Graphics&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ColossusAudioProcessorEditor)
};
