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
    void reset() override { engine.restart(); }   // the host stops or jumps: no old tails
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
    colossus::StateProps props;   // preset name, user impulse, editor scale
    colossus::UndoHistory history { apvts, props };
    colossus::PresetManager presets { apvts, history };
    colossus::Meters meters;
    // Effective (macro + modulation) parameter values, for the UI and tests.
    const colossus::ParamEngine& getParamEngine() const noexcept { return paramEngine; }

    // Convolution impulse: a user file (WAV / AIFF / FLAC) selects "User".  The
    // path is stored in the plug-in state.  Message thread.  The name carries
    // "(not found)" when the file could not be loaded (e.g. a session opened
    // on another machine), instead of a silently empty convolution.
    void setUserImpulse (const juce::File& file);
    juce::String getUserImpulseName() const;

private:
    void runEngine (juce::AudioBuffer<float>&, bool bypassed);
    void timerCallback() override;
    // Builds the selected IR kernel and hands it to the convolution engine:
    //   install    - audio stopped (prepareToPlay): build and install directly;
    //   now        - build on the calling thread, hand over lock-free (state recall);
    //   background - build on the loader thread (UI / automation changes).
    enum class IrLoad { install, now, background };
    void loadImpulse (IrLoad how);
    bool impulseChanged();

    colossus::ParamEngine paramEngine;
    colossus::Engine engine { paramEngine, meters };

    std::atomic<double> preparedRate { 0.0 };
    // IR bookkeeping, shared by the message thread (timer, state recall) and
    // the loader thread; never touched by the audio thread.
    juce::CriticalSection irLock;
    int loadedIr = -1;
    juce::String loadedUserPath;
    juce::uint32 irGeneration = 0;   // a newer request supersedes older builds
    std::atomic<bool> userIrFailed { false };
    // Declared last: destroyed first, so no loader job outlives the engine.
    juce::ThreadPool irLoader { juce::ThreadPoolOptions {}.withThreadName ("Colossus IR loader").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ColossusAudioProcessor)
};
