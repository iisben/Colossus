#include "UndoHistory.h"
#include "Params/ParamDefs.h"

namespace colossus
{
bool UndoHistory::isSessionParameter (const juce::AudioProcessorParameter& p)
{
    if (auto* wid = dynamic_cast<const juce::AudioProcessorParameterWithID*> (&p))
        return wid->paramID == spec (P::bypass).key || wid->paramID == spec (P::osMode).key;
    return false;
}

bool UndoHistory::State::sameAs (const State& o) const noexcept
{
    if (values.size() != o.values.size() || name != o.name || userIR != o.userIR)
        return false;
    for (size_t i = 0; i < values.size(); ++i)
        if (std::abs (values[i] - o.values[i]) > 1.0e-5f)
            return false;
    return true;
}

UndoHistory::State UndoHistory::capture() const
{
    State s;
    const auto& params = apvts.processor.getParameters();
    s.values.reserve ((size_t) params.size());
    for (auto* p : params)
        s.values.push_back (isSessionParameter (*p) ? p->getDefaultValue() : p->getValue());
    s.name = props.presetName();
    s.userIR = props.userIR();
    return s;
}

void UndoHistory::apply (const State& s)
{
    const auto& params = apvts.processor.getParameters();
    for (int i = 0; i < params.size() && i < (int) s.values.size(); ++i)
    {
        auto* p = params[i];
        if (isSessionParameter (*p))
            continue;
        const float v = s.values[(size_t) i];
        if (std::abs (p->getValue() - v) > 1.0e-7f)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (v);
            p->endChangeGesture();
        }
    }
    props.setPresetName (s.name);
    props.setUserIR (s.userIR);
}

void UndoHistory::beginGesture()
{
    if (inGesture)
        return;
    before = capture();
    inGesture = true;
}

void UndoHistory::endGesture()
{
    if (! inGesture)
        return;
    inGesture = false;
    if (! capture().sameAs (before))
        push (std::move (before));
}

void UndoHistory::push (State b)
{
    inGesture = false;   // a discrete action records its own "before" state
    undoStack.push_back (std::move (b));
    if (undoStack.size() > kMaxSteps)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void UndoHistory::undo()
{
    inGesture = false;
    if (undoStack.empty())
        return;
    redoStack.push_back (capture());
    auto s = std::move (undoStack.back());
    undoStack.pop_back();
    apply (s);
}

void UndoHistory::redo()
{
    inGesture = false;
    if (redoStack.empty())
        return;
    undoStack.push_back (capture());
    auto s = std::move (redoStack.back());
    redoStack.pop_back();
    apply (s);
}

void UndoHistory::clear()
{
    undoStack.clear();
    redoStack.clear();
    inGesture = false;
}
} // namespace colossus
