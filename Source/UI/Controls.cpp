#include "Controls.h"

namespace colossus::ui
{
namespace
{
juce::String paramKey (P p) { return spec (p).key; }

void styleLabel (juce::Label& l, const juce::Font& f, juce::Colour c)
{
    l.setFont (f);
    l.setColour (juce::Label::textColourId, c);
    l.setJustificationType (juce::Justification::centred);
    l.setInterceptsMouseClicks (false, false);
    l.setMinimumHorizontalScale (0.7f);
}
} // namespace

ParamKnob::ParamKnob (APVTS& s, P p, KnobStyle st, const juce::String& label) : param (p), style (st)
{
    const auto& sp = spec (p);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.getProperties().set ("style", st == KnobStyle::Giant ? "giant" : st == KnobStyle::Macro ? "macro" : "small");
    slider.setMouseDragSensitivity (st == KnobStyle::Giant ? 420 : st == KnobStyle::Macro ? 300 : 220);
    slider.setVelocityBasedMode (false);
    slider.setScrollWheelEnabled (true);
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (s, paramKey (p), slider);
    slider.setDoubleClickReturnValue (true, sp.defaultValue);
    if (sp.minValue < 0.0f && sp.maxValue > 0.0f)
    {
        slider.getProperties().set ("bipolar", true);
        slider.getProperties().set ("origin", slider.valueToProportionOfLength (0.0));
    }

    if (st != KnobStyle::Giant)
    {
        const bool macro = st == KnobStyle::Macro;
        styleLabel (name, macro ? font (13.0f, 2, 0.28f) : font (10.5f, 1, 0.04f), macro ? col::text : col::dim.brighter (0.25f));
        styleLabel (value, font (macro ? 11.5f : 10.0f, 0), macro ? col::dim : col::faint.brighter (0.35f));
        name.setText (macro ? (label.isNotEmpty() ? label : juce::String (sp.name)).toUpperCase() : (label.isNotEmpty() ? label : juce::String (sp.name)),
                      juce::dontSendNotification);
        addAndMakeVisible (name);
        addAndMakeVisible (value);
        slider.onValueChange = [this] { updateValueText(); };
        updateValueText();
    }
    slider.setTooltip (juce::String (sp.name));
}

void ParamKnob::updateValueText()
{
    value.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification);
}

void ParamKnob::setEffective (float n)
{
    if (slider.isMouseButtonDown())
        n = (float) slider.valueToProportionOfLength (slider.getValue());   // no ring while dragging
    auto& props = slider.getProperties();
    const float old = props.contains ("eff") ? (float) props["eff"] : -1.0f;
    if (std::abs (old - n) > 0.002f)
    {
        props.set ("eff", n);
        slider.repaint();
    }
}

void ParamKnob::resized()
{
    auto r = getLocalBounds();
    if (style == KnobStyle::Giant)
    {
        slider.setBounds (r);
        return;
    }
    const bool macro = style == KnobStyle::Macro;
    const int nameH = macro ? 18 : 13, valueH = macro ? 15 : 12;
    auto v = r.removeFromBottom (valueH);
    auto nm = r.removeFromBottom (nameH);
    const int side = std::min (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (side, side));
    name.setBounds (nm);
    value.setBounds (v);
}

PillToggle::PillToggle (APVTS& s, P p, const juce::String& label) : juce::Button (label.isNotEmpty() ? label : juce::String (spec (p).name))
{
    setClickingTogglesState (true);
    attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramKey (p), *this);
    setTooltip (spec (p).name);
}

void PillToggle::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat();
    auto text = r.removeFromBottom (25.0f).removeFromTop (13.0f);
    const auto pill = juce::Rectangle<float> (30.0f, 15.0f).withCentre (r.getCentre());
    const bool on = getToggleState();
    g.setColour (on ? col::accentLo.brighter (over ? 0.2f : 0.0f) : col::bg3.brighter (over ? 0.1f : 0.0f));
    g.fillRoundedRectangle (pill, 7.5f);
    g.setColour (on ? col::accent : col::line.brighter (0.2f));
    g.drawRoundedRectangle (pill, 7.5f, 1.0f);
    const auto dot = juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ on ? pill.getRight() - 7.5f : pill.getX() + 7.5f, pill.getCentreY() });
    if (on)
    {
        g.setColour (col::accent.withAlpha (0.3f));
        g.fillEllipse (dot.expanded (3.0f));
    }
    g.setColour (on ? col::accentHi : col::dim);
    g.fillEllipse (dot);
    g.setColour (col::dim.brighter (0.25f));
    g.setFont (font (10.5f, 1, 0.04f));
    g.drawText (getButtonText(), text, juce::Justification::centred, false);
}

ModuleChip::ModuleChip (APVTS& s, P p, const juce::String& label) : juce::Button (label)
{
    setClickingTogglesState (true);
    attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramKey (p), *this);
    setTooltip (juce::String (spec (p).name) + " (click to toggle)");
}

void ModuleChip::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    g.setColour ((on ? col::bg3 : col::bg1).brighter (over ? 0.1f : 0.0f));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (on ? col::accent.withAlpha (0.7f) : engaged ? col::accent.withAlpha (0.4f) : col::line);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    const auto led = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getX() + 14.0f, r.getCentreY() });
    if (on || engaged)
    {
        g.setColour (col::accent.withAlpha (on ? 0.35f : 0.18f));
        g.fillEllipse (led.expanded (3.5f));
    }
    g.setColour (on ? col::accentHi : engaged ? col::accent : col::faint);
    g.fillEllipse (led);
    g.setColour (on ? col::text : engaged ? col::dim.brighter (0.2f) : col::dim);
    g.setFont (font (11.0f, 2, 0.2f));
    g.drawText (getButtonText(), r.withTrimmedLeft (24.0f).withTrimmedRight (8.0f), juce::Justification::centredLeft, false);
}

ParamChoice::ParamChoice (APVTS& s, P p, const juce::String& label, bool show) : showName (show)
{
    const auto& sp = spec (p);
    box.addItemList (juce::StringArray::fromTokens (sp.choices, "|", ""), 1);
    box.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (box);
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (s, paramKey (p), box);
    box.setTooltip (sp.name);
    if (showName)
    {
        styleLabel (name, font (10.5f, 1, 0.04f), col::dim.brighter (0.25f));
        name.setText (label.isNotEmpty() ? label : juce::String (sp.name), juce::dontSendNotification);
        addAndMakeVisible (name);
    }
}

void ParamChoice::resized()
{
    auto r = getLocalBounds();
    if (! showName)
    {
        box.setBounds (r);
        return;
    }
    r.removeFromBottom (12);
    name.setBounds (r.removeFromBottom (13));
    box.setBounds (r.withSizeKeepingCentre (r.getWidth() - 4, 22));
}

ParamBar::ParamBar (APVTS& s, P p)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("bipolar", true);
    slider.getProperties().set ("origin", 0.5f);
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (s, paramKey (p), slider);
    slider.setDoubleClickReturnValue (true, spec (p).defaultValue);
    styleLabel (value, font (11.0f, 1), col::dim);
    value.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (value);
    slider.onValueChange = [this] { value.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification); };
    slider.onValueChange();
}

void ParamBar::resized()
{
    auto r = getLocalBounds();
    value.setBounds (r.removeFromRight (52));
    slider.setBounds (r);
}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool lit = icon == Icon::Power ? (getToggleState() != litWhenOff) : getToggleState();
    g.setColour ((lit && icon == Icon::Power ? col::accentLo : col::bg2).brighter (over ? 0.12f : 0.0f).brighter (down ? 0.1f : 0.0f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (lit && icon == Icon::Power ? col::accent : col::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    const auto c = r.getCentre();
    const float s = std::min (r.getWidth(), r.getHeight()) * 0.22f;
    juce::Path p;
    switch (icon)
    {
        case Icon::Prev:
            p.startNewSubPath (c.x + s * 0.5f, c.y - s);
            p.lineTo (c.x - s * 0.5f, c.y);
            p.lineTo (c.x + s * 0.5f, c.y + s);
            break;
        case Icon::Next:
            p.startNewSubPath (c.x - s * 0.5f, c.y - s);
            p.lineTo (c.x + s * 0.5f, c.y);
            p.lineTo (c.x - s * 0.5f, c.y + s);
            break;
        case Icon::Undo:
        case Icon::Redo:
        {
            const float dir = icon == Icon::Undo ? 1.0f : -1.0f;
            p.addCentredArc (c.x, c.y + s * 0.25f, s, s * 0.9f, 0.0f, -dir * juce::MathConstants<float>::halfPi * 1.2f,
                             dir * juce::MathConstants<float>::halfPi, true);
            const juce::Point<float> tip (c.x - dir * s * 1.12f, c.y - s * 0.25f);
            p.startNewSubPath (tip.translated (dir * s * 0.75f, -s * 0.45f));
            p.lineTo (tip);
            p.lineTo (tip.translated (dir * s * 0.75f, s * 0.5f));
            break;
        }
        case Icon::Power:
            p.addCentredArc (c.x, c.y + s * 0.1f, s, s, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
            p.startNewSubPath (c.x, c.y - s * 1.15f);
            p.lineTo (c.x, c.y - s * 0.1f);
            break;
        case Icon::Folder:
            p.addRoundedRectangle (c.x - s * 1.1f, c.y - s * 0.6f, s * 2.2f, s * 1.5f, 1.5f);
            break;
    }
    g.setColour (! isEnabled() ? col::faint : lit ? col::accentHi : over ? col::text : col::dim);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

std::unique_ptr<juce::Component> makeControl (APVTS& s, P p)
{
    switch (spec (p).kind)
    {
        case Kind::Bool:   return std::make_unique<PillToggle> (s, p);
        case Kind::Choice: return std::make_unique<ParamChoice> (s, p);
        case Kind::Float:
        case Kind::Int:    break;
    }
    return std::make_unique<ParamKnob> (s, p);
}
} // namespace colossus::ui
