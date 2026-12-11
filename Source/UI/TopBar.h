#pragma once

#include "Controls.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// Logo, preset browser (categories), save, A/B compare, undo / redo,
// MAIN / ADVANCED page switch, bypass.
class TopBar final : public juce::Component
{
public:
    explicit TopBar (ColossusAudioProcessor&);
    ~TopBar() override;
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;
    void setPage (int page);

    std::function<void (int)> onPage;

private:
    void showPresetMenu();
    void openSave();
    void closeSave (bool commit);

    ColossusAudioProcessor& proc;
    IconButton prev { IconButton::Icon::Prev }, next { IconButton::Icon::Next }, undo { IconButton::Icon::Undo },
        redo { IconButton::Icon::Redo }, bypass { IconButton::Icon::Power };
    juce::TextButton preset, save { "SAVE" }, slotA { "A" }, slotB { "B" }, copy { "COPY" }, pageMain { "MAIN" }, pageAdv { "ADVANCED" };
    juce::TextEditor saveName;
    juce::TextButton saveOk { "OK" }, saveCancel { "CANCEL" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    bool saving = false;
    juce::String shownName;
};
} // namespace colossus::ui
