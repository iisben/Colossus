#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "StateProps.h"

namespace colossus
{
// Gesture-level undo / redo of the whole parameter state (message thread).
// Snapshots are taken around UI gestures and discrete actions (preset load,
// A/B switch) instead of recording every parameter write, so host automation
// never floods the history.
//
// Session settings (Bypass, Oversampling) are not part of a sound: a preset
// load, an A/B switch or an undo never changes them, and toggling them is not
// an edit (snapshots hold their defaults; apply() leaves them alone).
class UndoHistory
{
public:
    struct State
    {
        std::vector<float> values;   // normalised, in processor parameter order
        juce::String name, userIR;
        bool sameAs (const State& o) const noexcept;
    };

    UndoHistory (juce::AudioProcessorValueTreeState& state, StateProps& properties) : apvts (state), props (properties) {}
    StateProps& stateProps() noexcept { return props; }
    const StateProps& stateProps() const noexcept { return props; }

    State capture() const;
    void apply (const State&);
    static bool isSessionParameter (const juce::AudioProcessorParameter&);

    void beginGesture();
    void endGesture();
    void push (State before);   // a discrete change is about to happen / happened from `before`

    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    void undo();
    void redo();
    void clear();

private:
    juce::AudioProcessorValueTreeState& apvts;
    StateProps& props;
    std::vector<State> undoStack, redoStack;
    State before;
    bool inGesture = false;
    static constexpr size_t kMaxSteps = 200;
};
} // namespace colossus
