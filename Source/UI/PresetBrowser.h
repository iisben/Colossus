#pragma once

#include "Controls.h"
#include "Presets/PresetManager.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// The preset browser: a sheet over the site with the categories down the left
// and the presets of the chosen category as stones on the right.  Loading a
// preset leaves the browser open, so presets can be auditioned one after
// another; every load is one undo step.
class PresetBrowser final : public juce::Component
{
public:
    explicit PresetBrowser (ColossusAudioProcessor&);
    ~PresetBrowser() override;

    void refresh (bool followCurrent);   // re-reads the preset list; followCurrent: open on the current preset's category
    void tick();                         // keeps the playing preset marked
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose, onSaveAs;

    static constexpr int kHeaderH = 100, kSideW = 250;

private:
    class CategoryButton;
    class PresetStone;

    void selectCategory (int index);
    void layoutGrid();

    ColossusAudioProcessor& proc;
    juce::Array<PresetManager::Entry> all;
    juce::StringArray categories;   // "All", the factory categories, "User"
    int category = 0, factoryCount = 0, userCount = 0;
    std::vector<std::unique_ptr<CategoryButton>> categoryButtons;
    std::vector<std::unique_ptr<PresetStone>> stones;
    juce::Component grid;
    juce::Viewport view;
    juce::TextButton init { "INIT" }, saveAs { "SAVE AS" }, reveal { "SHOW FOLDER" };
    GlyphButton close { Glyph::close };
    juce::String playing;
};
} // namespace colossus::ui
