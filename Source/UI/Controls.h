#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Params/ParamDefs.h"
#include "Presets/UndoHistory.h"
#include "Theme.h"

namespace colossus::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

// COLOSSUS 01 has no knobs.  Everything is a slab you drag: pillars rise,
// bars extend.  Length is magnitude, which is the whole idea of the plug-in.
//
// ParamControl is the shared behaviour: a parameter-bound value moved by a
// relative drag along one axis (Shift = fine), the wheel, and reset by
// double-click or Alt-click.  Drags are linear on the parameter's own curve.
class ParamControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Axis { vertical, horizontal };

    ParamControl (APVTS&, P, Axis);

    P getParam() const noexcept { return param; }
    float norm() const noexcept { return value; }   // 0..1 on the parameter's curve
    float plain() const;                            // in the parameter's units
    juce::String valueText() const;                 // as the host shows it ("2.80 s")
    void setPlain (float plainValue);               // one complete gesture
    void setFromText (const juce::String&);
    void resetToDefault();

    void setDragLength (float pixelsForFullRange) noexcept { dragLength = std::max (1.0f, pixelsForFullRange); }
    void setWheelEnabled (bool e) noexcept { wheel = e; }
    bool isHot() const noexcept { return hover || dragging; }
    bool isDragging() const noexcept { return dragging; }

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    std::function<void()> onValueChange;
    // Drags are bracketed into undo steps by the editor (mouse down .. up).  Changes
    // that happen outside a drag (reset, typed value, wheel) open their own step here.
    UndoHistory* history = nullptr;

protected:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void discrete (const std::function<void()>& change);   // one self-contained undo step

private:
    P param;
    Axis axis;
    juce::RangedAudioParameter& rp;
    float value = 0.0f, accum = 0.0f, last = 0.0f, dragLength = 200.0f;
    bool hover = false, dragging = false, wheel = true;
    juce::ParameterAttachment attachment;
};

// A macro: a stone pillar you raise from the ground.
class Pillar final : public ParamControl
{
public:
    Pillar (APVTS&, P, const juce::String& name, const juce::String& role, Glyph, bool litFromRight);
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr float kBodyW = 58.0f;

private:
    juce::String name, role;
    Glyph glyph;
    bool litFromRight;
};

// The global dry / wet blend, lying on the ground under the monument.
class MixBar final : public ParamControl
{
public:
    explicit MixBar (APVTS&);
    void paint (juce::Graphics&) override;
    void resized() override;
};

// A draggable number (input trim, output gain).
class DragNumber final : public ParamControl
{
public:
    DragNumber (APVTS&, P);
    void paint (juce::Graphics&) override;
};

// One parameter as a labelled bar: name left, value right, the bar behind.
// A bright tick shows the effective value when macros or modulation move it.
// Double-click the value to type one; double-click the bar to reset.
class ParamRow final : public ParamControl
{
public:
    ParamRow (APVTS&, P, const juce::String& displayName = {}, bool showName = true);
    void setEffective (float normalised);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr int kHeight = 30, kValueW = 84;

private:
    void beginEdit();
    void endEdit (bool commit);

    juce::String name;
    bool showName, bipolar = false;
    float origin = 0.0f, effective = -1.0f;
    juce::TextEditor editor;
};

// A switch parameter as a row.
class ToggleRow final : public juce::Button
{
public:
    ToggleRow (APVTS&, P, const juce::String& displayName = {});
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// A choice parameter as a row: a segmented switch when the options are few
// and short (every option visible, one click), otherwise a menu.
class ChoiceRow final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceRow (APVTS&, P, UndoHistory*, const juce::String& displayName = {}, bool showName = true);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    int segmentAt (juce::Point<float>) const;
    void choose (int newIndex);

    juce::String name;
    bool showName;
    juce::StringArray options;
    UndoHistory* history;
    bool segmented = false;
    int index = 0, hoverSegment = -1;
    std::vector<juce::Rectangle<float>> segments;
    juce::ComboBox box;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// A square slab button carrying a glyph.
class GlyphButton final : public juce::Button
{
public:
    explicit GlyphButton (Glyph g) : juce::Button ({}), glyph (g) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    Glyph glyph;
};

// Power switch.  inverted: lit while the parameter is OFF (the bypass button).
class PowerButton final : public juce::Button
{
public:
    PowerButton (APVTS&, P, juce::String onText, juce::String offText, bool inverted = false);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool isLit() const { return getToggleState() != inverted; }

private:
    juce::String onText, offText;
    bool inverted;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// FREEZE: hold the tail for ever.  The only place ice-blue appears.
class FreezeButton final : public juce::Button
{
public:
    explicit FreezeButton (APVTS&);
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// Builds the right row for a parameter kind.
std::unique_ptr<juce::Component> makeRow (APVTS&, P, UndoHistory*, const juce::String& displayName = {});

juce::String rangeHint (P);   // "0 - 100 %, default 40 %"
} // namespace colossus::ui
