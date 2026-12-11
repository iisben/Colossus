#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/Foundation.h"
#include "UI/Gauges.h"
#include "UI/ModulePage.h"
#include "UI/Monument.h"
#include "UI/PresetBrowser.h"
#include "UI/Telemetry.h"
#include "UI/Theme.h"
#include "UI/TopBar.h"

// COLOSSUS 01.  One fixed 1440 x 900 canvas, scaled as a whole (70 - 200 %,
// aspect-locked), so the vector UI stays sharp at any size:
//
//   top bar      mark, preset, A / B, undo, power
//   the site     the monument (SIZE, six macro pillars, mix, every meter), or a
//                module page / the preset browser laid over it; the IN and OUT
//                level columns stand at its edges in every view
//   foundation   the nine modules in signal order + MOD, and the status line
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

    static constexpr int kBaseW = colossus::ui::lay::W, kBaseH = colossus::ui::lay::H;
    static constexpr double kMinScale = 0.7, kMaxScale = 2.0;

    void showView (int view);        // -1: the monument, 0..9: a module page (9 = MOD)
    int currentView() const noexcept { return view; }
    void showPresets (bool open);    // the preset browser, over whatever view is current
    void tickForTest() { timerCallback(); }

private:
    class Root final : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
    };

    void timerCallback() override;
    void updateHint();

    ColossusAudioProcessor& proc;
    colossus::ui::LookAndFeel lnf;
    colossus::ui::Telemetry telemetry;
    Root root;
    colossus::ui::Monument monument;
    colossus::ui::ModulePages pages;
    colossus::ui::LevelColumn levelIn, levelOut;
    colossus::ui::Foundation foundation;
    colossus::ui::TopBar top;
    colossus::ui::PresetBrowser browser;
    int view = -1;
    double lastWheelMs = 0.0;
    bool wheelGesture = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ColossusAudioProcessorEditor)
};
