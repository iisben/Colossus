#include "PluginEditor.h"

ColossusAudioProcessorEditor::ColossusAudioProcessorEditor (ColossusAudioProcessor& p)
    : AudioProcessorEditor (&p)
{
    setSize (960, 600);
}

void ColossusAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0b0b0f));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (32.0f));
    g.drawFittedText ("COLOSSUS", getLocalBounds(), juce::Justification::centred, 1);
}
