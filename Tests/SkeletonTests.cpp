#include <catch2/catch_test_macros.hpp>
#include "PluginProcessor.h"

TEST_CASE ("Skeleton passthrough", "[skeleton]")
{
    ColossusAudioProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 256);
    proc.prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> buf (2, 256);
    for (int i = 0; i < 256; ++i)
    {
        buf.setSample (0, i, std::sin ((float) i * 0.1f));
        buf.setSample (1, i, std::cos ((float) i * 0.1f));
    }
    juce::AudioBuffer<float> ref (buf);
    juce::MidiBuffer midi;
    proc.processBlock (buf, midi);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 256; ++i)
            REQUIRE (buf.getSample (ch, i) == ref.getSample (ch, i));
}
