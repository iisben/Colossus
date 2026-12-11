#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Params/ParamDefs.h"
#include "Theme.h"

namespace colossus::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

enum class KnobStyle { Small, Macro, Giant };

// Rotary knob bound to a parameter, with name and value read-out.  Shows the
// effective value (base + macros + modulation) as a thin outer ring.
class ParamKnob final : public juce::Component
{
public:
    ParamKnob (APVTS&, P, KnobStyle = KnobStyle::Small, const juce::String& label = {});
    void setEffective (float normalised);
    void resized() override;
    P getParam() const noexcept { return param; }

    juce::Slider slider;

private:
    void updateValueText();
    P param;
    KnobStyle style;
    juce::Label name, value;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// On/off pill with its name underneath (Advanced grid).
class PillToggle final : public juce::Button
{
public:
    PillToggle (APVTS&, P, const juce::String& label = {});
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// Module chip with an LED (main page module strip, Advanced tab headers).
class ModuleChip final : public juce::Button
{
public:
    ModuleChip (APVTS&, P, const juce::String& label);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void setEngagedByMacro (bool e) { if (e != engaged) { engaged = e; repaint(); } }

private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
    bool engaged = false;
};

// Choice parameter as a combo box with its name underneath.
class ParamChoice final : public juce::Component
{
public:
    ParamChoice (APVTS&, P, const juce::String& label = {}, bool showName = true);
    void resized() override;

    juce::ComboBox box;

private:
    juce::Label name;
    bool showName;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

// Bipolar horizontal slider (mod matrix amounts).
class ParamBar final : public juce::Component
{
public:
    ParamBar (APVTS&, P);
    void resized() override;
    void setEffective (float) {}

    juce::Slider slider;

private:
    juce::Label value;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

class IconButton final : public juce::Button
{
public:
    enum class Icon { Prev, Next, Undo, Redo, Power, Folder };
    explicit IconButton (Icon i) : juce::Button ({}), icon (i) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool litWhenOff = false;   // Power: lit = active = not bypassed

private:
    Icon icon;
};

// Builds the right control for a parameter kind.
std::unique_ptr<juce::Component> makeControl (APVTS&, P);
} // namespace colossus::ui
