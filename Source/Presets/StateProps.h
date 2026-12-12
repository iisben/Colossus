#pragma once

#include <cmath>
#include <juce_data_structures/juce_data_structures.h>

namespace colossus
{
// The part of the plug-in state that is not a parameter: preset name, user
// impulse path, editor scale.  The message thread changes these while a host
// may save the state on another thread, and an APVTS state copy is only
// atomic with respect to parameters, so they are not kept in the APVTS tree:
// they live here behind a lock (a leaf lock: nothing else is called while it
// is held), and the processor merges them into the saved tree and reads them
// back from a loaded one.  The stored format is unchanged.
class StateProps
{
public:
    juce::String presetName() const
    {
        const juce::ScopedLock l (lock);
        return name;
    }
    juce::String userIR() const
    {
        const juce::ScopedLock l (lock);
        return ir;
    }
    // 0 when no scale has been stored (the editor then picks its default).
    double uiScale() const
    {
        const juce::ScopedLock l (lock);
        return scale;
    }
    void setPresetName (const juce::String& s)
    {
        const juce::ScopedLock l (lock);
        name = s;
    }
    void setUserIR (const juce::String& s)
    {
        const juce::ScopedLock l (lock);
        ir = s;
    }
    void setUiScale (double s)
    {
        const juce::ScopedLock l (lock);
        scale = std::isfinite (s) && s > 0.0 ? s : 0.0;
    }

    void writeTo (juce::ValueTree& t) const
    {
        juce::String n, i;
        double sc = 0.0;
        {
            const juce::ScopedLock l (lock);
            n = name;
            i = ir;
            sc = scale;
        }
        t.setProperty ("presetName", n, nullptr);
        t.setProperty ("userIR", i, nullptr);
        if (sc > 0.0)
            t.setProperty ("uiScale", sc, nullptr);
        else
            t.removeProperty ("uiScale", nullptr);
    }
    void readFrom (const juce::ValueTree& t)
    {
        const juce::String n = t.getProperty ("presetName", "Init").toString(), i = t.getProperty ("userIR").toString();
        const double sc = t.hasProperty ("uiScale") ? (double) t.getProperty ("uiScale") : 0.0;
        {
            const juce::ScopedLock l (lock);
            name = n;
            ir = i;
        }
        setUiScale (sc);
    }

private:
    juce::CriticalSection lock;
    juce::String name { "Init" }, ir;
    double scale = 0.0;
};
} // namespace colossus
