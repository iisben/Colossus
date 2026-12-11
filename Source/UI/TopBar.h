#pragma once

#include "Controls.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// The lintel: the COLOSSUS 01 mark, the preset (step, browse, save), A / B
// compare, undo / redo and the power switch.
class TopBar final : public juce::Component
{
public:
    explicit TopBar (ColossusAudioProcessor&);
    ~TopBar() override;

    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

    void beginSave();                  // opens the inline name field (also used by the browser's SAVE AS)
    void setBrowserOpen (bool);

    std::function<void()> onBrowse;    // the preset name was clicked
    std::function<void()> onSaved;     // a user preset was written

private:
    class PresetButton;

    void endSave (bool commit);

    ColossusAudioProcessor& proc;
    std::unique_ptr<PresetButton> preset;
    GlyphButton prev { Glyph::prev }, next { Glyph::next }, undo { Glyph::undo }, redo { Glyph::redo };
    juce::TextButton save { "SAVE" }, slotA { "A" }, slotB { "B" }, copy { "COPY" }, saveOk { "SAVE" }, saveCancel { "CANCEL" };
    juce::TextEditor saveName;
    PowerButton power;
    bool saving = false;
    juce::String shownName, shownCategory;
};
} // namespace colossus::ui
