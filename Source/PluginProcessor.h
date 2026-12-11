#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Params/ParamDefs.h"
#include "Params/ParamEngine.h"
#include "Shared/Meters.h"
#include "DSP/Engine.h"

class ColossusAudioProcessor final : public juce::AudioProcessor
{
public:
    ColossusAudioProcessor();
    ~ColossusAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void setNonRealtime (bool isNonRealtime) noexcept override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Colossus"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return engine.getTailSeconds(); }
    juce::AudioProcessorParameter* getBypassParameter() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    colossus::Meters meters;
    // Effective (macro + modulation) parameter values, for the UI and tests.
    const colossus::ParamEngine& getParamEngine() const noexcept { return paramEngine; }

private:
    void runEngine (juce::AudioBuffer<float>&, bool bypassed);

    colossus::ParamEngine paramEngine;
    colossus::Engine engine { paramEngine, meters };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ColossusAudioProcessor)
};
