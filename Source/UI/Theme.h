#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace colossus::ui
{
// Palette: near-black, one accent (cold violet).  Red only for clip / phase alarms.
namespace col
{
    inline const juce::Colour bg0 { 0xff060609 };
    inline const juce::Colour bg1 { 0xff0d0d12 };
    inline const juce::Colour bg2 { 0xff14141b };
    inline const juce::Colour bg3 { 0xff1d1d27 };
    inline const juce::Colour line { 0xff292935 };
    inline const juce::Colour text { 0xffe8e6f1 };
    inline const juce::Colour dim { 0xff8b889c };
    inline const juce::Colour faint { 0xff4a4759 };
    inline const juce::Colour accent { 0xff8c6bff };
    inline const juce::Colour accentHi { 0xffc4b2ff };
    inline const juce::Colour accentLo { 0xff2e2363 };
    inline const juce::Colour alarm { 0xffff3b57 };
}

// weight: 0 regular, 1 medium, 2 demi-bold.  Avenir Next (macOS) with fallback.
juce::Font font (float height, int weight = 0, float tracking = 0.0f);

// Tileable film-grain texture (generated once, deterministic).
const juce::Image& grain();

// Card background with a hairline border and an optional letter-spaced title.
void drawCard (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title = {});

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    // Slider properties: "style" = "giant" | "macro" | (small), "bipolar" (bool),
    // "eff" (effective normalised value incl. macros / modulation).
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getLabelFont (juce::Label&) override;

    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart,
                        int thumbSize, bool over, bool down) override;
    int getDefaultScrollbarWidth() override { return 8; }

private:
    void drawGiant (juce::Graphics&, juce::Rectangle<float>, float pos, float start, float end, juce::Slider&);
};
} // namespace colossus::ui
