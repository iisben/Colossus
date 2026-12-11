#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Params/ParamLayout.h"
#include "DSP/Space/IRLibrary.h"

ColossusAudioProcessor::ColossusAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "COLOSSUS", colossus::createParameterLayout())
{
    paramEngine.attach (apvts);
    startTimerHz (10);
}

ColossusAudioProcessor::~ColossusAudioProcessor()
{
    stopTimer();
    irLoader.removeAllJobs (true, 10000);
}

void ColossusAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    irLoader.removeAllJobs (true, 10000);
    engine.prepare (sampleRate, samplesPerBlock, isNonRealtime());
    setLatencySamples (engine.getLatencySamples());
    preparedRate = sampleRate;
    loadedIr = -1;
    loadImpulse (true);
}

void ColossusAudioProcessor::loadImpulse (bool synchronous)
{
    const auto key = [] (colossus::P p) { return colossus::spec (p).key; };
    if (apvts.getRawParameterValue (key (colossus::P::cOn))->load() < 0.5f)
        return;   // loaded lazily, when the engine is switched on
    const int choice = juce::roundToInt (apvts.getRawParameterValue (key (colossus::P::cIr))->load());
    const juce::String userPath = apvts.state.getProperty ("userIR").toString();
    loadedIr = choice;
    loadedUserPath = userPath;
    const double rate = preparedRate;
    auto build = [choice, userPath, rate] {
        juce::AudioBuffer<float> ir;
        double irRate = 0.0;
        const bool ok = choice == colossus::IRLibrary::kUserIndex
                            ? colossus::IRLibrary::loadFile (juce::File (userPath), ir, irRate)
                            : colossus::IRLibrary::loadFactory (choice, ir, irRate);
        if (! ok)
            ir.setSize (1, 0);
        return colossus::ConvolutionReverb::buildKernel (ir, ok ? irRate : rate, rate);
    };
    if (synchronous)
        engine.getConvolution().installNow (build());
    else
        irLoader.addJob ([this, build] { engine.getConvolution().submit (build()); });
}

void ColossusAudioProcessor::timerCallback()
{
    engine.getConvolution().collectGarbage();
    if (preparedRate <= 0.0)
        return;
    const auto key = [] (colossus::P p) { return colossus::spec (p).key; };
    const int choice = juce::roundToInt (apvts.getRawParameterValue (key (colossus::P::cIr))->load());
    const juce::String userPath = apvts.state.getProperty ("userIR").toString();
    if (choice != loadedIr || (choice == colossus::IRLibrary::kUserIndex && userPath != loadedUserPath))
        loadImpulse (false);
}

void ColossusAudioProcessor::setUserImpulse (const juce::File& file)
{
    apvts.state.setProperty ("userIR", file.getFullPathName(), nullptr);
    if (auto* p = apvts.getParameter (colossus::spec (colossus::P::cIr).key))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) colossus::IRLibrary::kUserIndex));
    loadedIr = -1;
}

juce::String ColossusAudioProcessor::getUserImpulseName() const
{
    const juce::String path = apvts.state.getProperty ("userIR").toString();
    return path.isEmpty() ? juce::String() : juce::File (path).getFileNameWithoutExtension();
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
