#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/Theme.h"
#include "UI/TopBar.h"
#include "UI/MainPage.h"
#include "UI/AdvancedPage.h"

// The whole UI is laid out at a fixed design size (1120 x 700) and scaled
// with an affine transform, so it is resizable (aspect-locked) and stays
// vector-sharp at any size / retina scale.
class ColossusAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ColossusAudioProcessorEditor (ColossusAudioProcessor&);
    ~ColossusAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Gesture boundaries for undo / redo (from any child component).
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static constexpr int kBaseW = 1120, kBaseH = 700;

    // For tests / screenshots.
    void tickForTest() { timerCallback(); }
    void showPage (int page);
    colossus::ui::AdvancedPage& getAdvancedPage() noexcept { return advanced; }

private:
    class Root final : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
        bool mainPage = true;
    };

    void timerCallback() override;

    ColossusAudioProcessor& proc;
    colossus::ui::LookAndFeel lnf;
    Root root;
    colossus::ui::TopBar top;
    colossus::ui::MainPage main;
    colossus::ui::AdvancedPage advanced;
    juce::TooltipWindow tooltips { nullptr, 600 };
    double lastWheelMs = 0.0;
    bool wheelGesture = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ColossusAudioProcessorEditor)
};
