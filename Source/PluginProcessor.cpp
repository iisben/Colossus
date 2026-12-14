#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Params/ParamLayout.h"
#include "DSP/Space/IRLibrary.h"

ColossusAudioProcessor::ColossusAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "COLOSSUS", colossus::createParameterLayout())
{
    paramEngine.attach (apvts);
    // A new preset name or impulse file marks the project as changed (VST3:
    // the host's dirty flag), so it is saved and kept by autosave.
    props.onChange = [this] { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); };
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
    preparedRate.store (sampleRate);
    {
        const juce::ScopedLock sl (irLock);
        loadedIr = -1;
    }
    loadImpulse (IrLoad::install);
    engine.reset();   // again, with the impulse: it is part of the reported tail
}

bool ColossusAudioProcessor::impulseChanged()
{
    const int choice = juce::roundToInt (apvts.getRawParameterValue (colossus::spec (colossus::P::cIr).key)->load());
    const juce::String userPath = props.userIR();
    const juce::ScopedLock sl (irLock);
    return choice != loadedIr || (choice == colossus::IRLibrary::kUserIndex && userPath != loadedUserPath);
}

void ColossusAudioProcessor::loadImpulse (IrLoad how)
{
    const auto key = [] (colossus::P p) { return colossus::spec (p).key; };
    if (apvts.getRawParameterValue (key (colossus::P::cOn))->load() < 0.5f)
        return;   // loaded lazily, when the engine is switched on
    const int choice = juce::roundToInt (apvts.getRawParameterValue (key (colossus::P::cIr))->load());
    const juce::String userPath = props.userIR();
    const double rate = preparedRate.load();
    juce::uint32 generation = 0;
    {
        const juce::ScopedLock sl (irLock);
        loadedIr = choice;
        loadedUserPath = userPath;
        generation = ++irGeneration;
    }
    auto* failed = &userIrFailed;
    auto build = [choice, userPath, rate, failed] {
        juce::AudioBuffer<float> ir;
        double irRate = 0.0;
        const bool user = choice == colossus::IRLibrary::kUserIndex;
        const bool ok = user ? (juce::File::isAbsolutePath (userPath) && colossus::IRLibrary::loadFile (juce::File (userPath), ir, irRate))
                             : colossus::IRLibrary::loadFactory (choice, ir, irRate);
        if (user)
            failed->store (! ok && userPath.isNotEmpty());
        if (! ok)
            ir.setSize (1, 0);
        return colossus::ConvolutionReverb::buildKernel (ir, ok ? irRate : rate, rate, colossus::IRLibrary::trim (choice));
    };
    // Hand over only if no newer request was made meanwhile (a slow build of
    // an old choice must never replace the IR the user picked last).
    auto deliver = [this, generation, how] (std::unique_ptr<colossus::ConvolutionReverb::Kernel> k) {
        const juce::ScopedLock sl (irLock);
        if (generation != irGeneration)
            return;
        auto& conv = engine.getConvolution();
        if (how == IrLoad::install)
            conv.installNow (std::move (k));
        else
            conv.submit (std::move (k));
    };
    if (how == IrLoad::background)
        irLoader.addJob ([build, deliver] { deliver (build()); });
    else
        deliver (build());
}

void ColossusAudioProcessor::timerCallback()
{
    engine.getConvolution().collectGarbage();
    if (preparedRate.load() <= 0.0)
        return;
    if (impulseChanged())
        loadImpulse (IrLoad::background);
}

void ColossusAudioProcessor::setUserImpulse (const juce::File& file)
{
    userIrFailed.store (false);
    props.setUserIR (file.getFullPathName());
    if (auto* p = apvts.getParameter (colossus::spec (colossus::P::cIr).key))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) colossus::IRLibrary::kUserIndex));
    const juce::ScopedLock sl (irLock);
    loadedIr = -1;
}

juce::String ColossusAudioProcessor::getUserImpulseName() const
{
    const juce::String path = props.userIR();
    if (path.isEmpty())
        return {};
    const auto name = juce::File::isAbsolutePath (path) ? juce::File (path).getFileNameWithoutExtension() : path;
    return userIrFailed.load() ? name + " (not found)" : name;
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
        {
            if (auto bpm = pos->getBpm(); bpm.hasValue() && std::isfinite (*bpm))
                info.bpm = juce::jlimit (20.0, 999.0, *bpm);
            if (auto ppq = pos->getPpqPosition(); ppq.hasValue() && std::isfinite (*ppq))
            {
                info.ppq = *ppq;
                info.playing = pos->getIsPlaying();
            }
        }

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
    props.writeTo (state);
    state.setProperty ("pluginVersion", COLOSSUS_VERSION_STRING, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ColossusAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            props.readFrom (tree);
            apvts.replaceState (tree);
            // Recall the impulse right away (not on the next 10 Hz timer tick
            // plus a background build): a bounce or playback that starts right
            // after a session / snapshot load already hears the right IR.
            if (preparedRate.load() > 0.0 && impulseChanged())
                loadImpulse (IrLoad::now);
        }
}

juce::AudioProcessorEditor* ColossusAudioProcessor::createEditor()
{
    return new ColossusAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ColossusAudioProcessor();
}
