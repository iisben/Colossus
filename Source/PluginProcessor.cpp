#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Params/ParamLayout.h"

ColossusAudioProcessor::ColossusAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "COLOSSUS", colossus::createParameterLayout())
{
    paramEngine.attach (apvts);
}

void ColossusAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, isNonRealtime());
    setLatencySamples (engine.getLatencySamples());
}

void ColossusAudioProcessor::setNonRealtime (bool isNonRealtime) noexcept
{
    AudioProcessor::setNonRealtime (isNonRealtime);
    engine.setNonRealtime (isNonRealtime);
}

bool ColossusAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo())
        return false;
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

juce::AudioProcessorParameter* ColossusAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter (colossus::spec (colossus::P::bypass).key);
}

void ColossusAudioProcessor::runEngine (juce::AudioBuffer<float>& buffer, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n <= 0)
        return;

    // Mono in -> stereo out: duplicate the single input channel.
    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    colossus::PlayInfo info;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                info.bpm = juce::jlimit (20.0, 999.0, *bpm);

    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, bypassed, info);
}

void ColossusAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    runEngine (buffer, false);
}

void ColossusAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    runEngine (buffer, true);
}

void ColossusAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("pluginVersion", COLOSSUS_VERSION_STRING, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ColossusAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* ColossusAudioProcessor::createEditor()
{
    return new ColossusAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ColossusAudioProcessor();
}
