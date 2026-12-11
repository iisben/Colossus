#pragma once

#include <map>
#include <juce_audio_processors/juce_audio_processors.h>
#include "FactoryPresets.h"
#include "UndoHistory.h"

namespace colossus
{
// Factory + user presets, A/B compare.  Message thread only.  Loading goes
// through UndoHistory, so a preset load (or A/B switch) is one undo step.
class PresetManager
{
public:
    PresetManager (juce::AudioProcessorValueTreeState&, UndoHistory&);

    struct Entry
    {
        juce::String name, category;
        int factoryIndex = -1;   // >= 0: factory preset, else `file`
        juce::File file;
    };
    juce::Array<Entry> entries() const;   // factory presets in category order, then user presets
    void load (const Entry&);
    void loadFactory (int index);
    void loadInit();
    bool loadFile (const juce::File&);
    bool saveUser (const juce::String& name);
    void step (int delta);                // next / previous in entries()

    juce::String currentName() const;
    bool isModified() const;              // state differs from the last loaded preset

    static juce::File defaultUserFolder();
    void setUserFolder (const juce::File& f) { userFolder = f; }
    const juce::File& getUserFolder() const noexcept { return userFolder; }
    static constexpr const char* kExtension = ".colossuspreset";

    // A/B compare: two whole-state slots; B starts as a copy of A.
    int activeSlot() const noexcept { return slot; }
    void selectSlot (int newSlot);
    void copyActiveToOther();

private:
    void applyPlain (const std::map<juce::String, float>& plain, const juce::String& name, const juce::String& userIR);

    juce::AudioProcessorValueTreeState& apvts;
    UndoHistory& history;
    juce::File userFolder;
    UndoHistory::State loaded;
    bool hasLoaded = false;
    UndoHistory::State slots[2];
    bool slotUsed[2] { false, false };
    int slot = 0;
};
} // namespace colossus
