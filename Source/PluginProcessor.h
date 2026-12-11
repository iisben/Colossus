#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Params/ParamDefs.h"
#include "Params/ParamEngine.h"
#include "Shared/Meters.h"
#include "DSP/Engine.h"
#include "Presets/UndoHistory.h"
#include "Presets/PresetManager.h"

class ColossusAudioProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
{
public:
    ColossusAudioProcessor();
    ~ColossusAudioProcessor() override;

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

    juce::AudioProcessorValueTreeState apvts;
    colossus::UndoHistory history { apvts };
    colossus::PresetManager presets { apvts, history };
    colossus::Meters meters;
    // Effective (macro + modulation) parameter values, for the UI and tests.
    const colossus::ParamEngine& getParamEngine() const noexcept { return paramEngine; }

    // Convolution impulse: a user file (WAV / AIFF) selects "User".  The path
    // is stored in the plug-in state.  Message thread.
    void setUserImpulse (const juce::File& file);
    juce::String getUserImpulseName() const;

private:
    void runEngine (juce::AudioBuffer<float>&, bool bypassed);
    void timerCallback() override;
    // Builds the selected IR kernel (synchronously at prepare time, else on
    // the loader thread) and hands it to the convolution engine.
    void loadImpulse (bool synchronous);

    colossus::ParamEngine paramEngine;
    colossus::Engine engine { paramEngine, meters };

    double preparedRate = 0.0;
    int loadedIr = -1;
    juce::String loadedUserPath;
    // Declared last: destroyed first, so no loader job outlives the engine.
    juce::ThreadPool irLoader { juce::ThreadPoolOptions {}.withThreadName ("Colossus IR loader").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ColossusAudioProcessor)
};
