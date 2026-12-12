#include "Controls.h"
#include "DSP/Space/IRLibrary.h"
#include "Params/ParamLayout.h"

namespace colossus::ui
{
namespace
{
juce::String keyOf (P p) { return spec (p).key; }

juce::RangedAudioParameter& paramRef (APVTS& s, P p)
{
    auto* rp = s.getParameter (keyOf (p));
    jassert (rp != nullptr);
    return *rp;
}

class ValueInterface final : public juce::AccessibilityRangedNumericValueInterface
{
public:
    explicit ValueInterface (ParamControl& c) : owner (c) {}
    bool isReadOnly() const override { return false; }
    double getCurrentValue() const override { return owner.plain(); }
    void setValue (double v) override { owner.setPlain ((float) v); }
    AccessibleValueRange getRange() const override
    {
        const auto& s = spec (owner.getParam());
        return { { (double) s.minValue, (double) s.maxValue }, s.kind == Kind::Float ? 0.0 : 1.0 };
    }

private:
    ParamControl& owner;
};

juce::String rowName (P p, const juce::String& custom)
{
    return custom.isNotEmpty() ? custom : juce::String (spec (p).name);
}

// Every control carries the key of the parameter it edits (the tests check
// that no parameter is left without a control).
void tag (juce::Component& c, P p)
{
    c.getProperties().set ("param", spec (p).key);
}
} // namespace

juce::String rangeHint (P p)
{
    const auto& s = spec (p);
    if (s.kind == Kind::Bool)
        return "switch";
    if (s.kind == Kind::Choice)
        return choiceNames (s).joinIntoString (" / ");
    return formatValue (s, s.minValue) + " to " + formatValue (s, s.maxValue) + ", default " + formatValue (s, s.defaultValue);
}

// ---------------------------------------------------------------- ParamControl
ParamControl::ParamControl (APVTS& s, P p, Axis a)
    : param (p), axis (a), rp (paramRef (s, p)),
      attachment (rp, [this] (float v) {
          value = rp.convertTo0to1 (v);
          if (onValueChange)
              onValueChange();
          repaint();
      })
{
    value = rp.getValue();
    setTitle (spec (p).name);
    tag (*this, p);
}

float ParamControl::plain() const
{
    return rp.convertFrom0to1 (value);
}

juce::String ParamControl::valueText() const
{
    return rp.getText (value, 0);
}

void ParamControl::setPlain (float v)
{
    attachment.setValueAsCompleteGesture (rp.getNormalisableRange().snapToLegalValue (v));
}

void ParamControl::discrete (const std::function<void()>& change)
{
    if (history != nullptr)
    {
        history->endGesture();   // close whatever was open: this change is its own step
        history->beginGesture();
    }
    change();
    if (history != nullptr)
        history->endGesture();
}

void ParamControl::setFromText (const juce::String& t)
{
    if (t.trim().isNotEmpty())
        discrete ([&] { setPlain (rp.convertFrom0to1 (rp.getValueForText (t))); });
}

void ParamControl::resetToDefault()
{
    discrete ([this] { setPlain (rp.convertFrom0to1 (rp.getDefaultValue())); });
}

void ParamControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    if (e.mods.isAltDown())
    {
        resetToDefault();
        return;
    }
    dragging = true;
    accum = rp.getValue();
    last = axis == Axis::vertical ? e.position.y : e.position.x;
    attachment.beginGesture();
    repaint();
}

void ParamControl::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    const float pos = axis == Axis::vertical ? e.position.y : e.position.x;
    float d = (axis == Axis::vertical ? last - pos : pos - last) / dragLength;
    last = pos;
    if (e.mods.isShiftDown())
        d *= 0.1f;
    accum = juce::jlimit (0.0f, 1.0f, accum + d);
    attachment.setValueAsPartOfGesture (rp.getNormalisableRange().snapToLegalValue (rp.convertFrom0to1 (accum)));
}

void ParamControl::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;
    dragging = false;
    attachment.endGesture();
    repaint();
}

void ParamControl::mouseDoubleClick (const juce::MouseEvent&)
{
    resetToDefault();
}

void ParamControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! wheel)
    {
        juce::Component::mouseWheelMove (e, w);   // let the page scroll
        return;
    }
    if (dragging)
        return;
    float d = (std::abs (w.deltaY) >= std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    if (d == 0.0f)
        return;
    d *= e.mods.isShiftDown() ? 0.03f : 0.14f;
    const auto& range = rp.getNormalisableRange();
    float target = juce::jlimit (0.0f, 1.0f, rp.getValue() + d);
    float v = range.snapToLegalValue (rp.convertFrom0to1 (target));
    if (range.interval > 0.0f && std::abs (v - rp.convertFrom0to1 (rp.getValue())) < range.interval * 0.5f)
        v = juce::jlimit (range.start, range.end, rp.convertFrom0to1 (rp.getValue()) + (d > 0.0f ? range.interval : -range.interval));
    if (history != nullptr)
        history->beginGesture();   // the editor closes the step once the wheel has been still for a moment
    attachment.setValueAsCompleteGesture (v);
}

void ParamControl::mouseEnter (const juce::MouseEvent&)
{
    hover = true;
    repaint();
}

void ParamControl::mouseExit (const juce::MouseEvent&)
{
    hover = false;
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> ParamControl::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<ValueInterface> (*this) });
}

// ---------------------------------------------------------------------- Pillar
Pillar::Pillar (APVTS& s, P p, const juce::String& n, const juce::String& r, Glyph gl, bool fromRight)
    : ParamControl (s, p, Axis::vertical), name (n), role (r), glyph (gl), litFromRight (fromRight)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void Pillar::resized()
{
    setDragLength ((float) (lay::ground - lay::pillarTop));
}

void Pillar::paint (juce::Graphics& g)
{
    const float gy = (float) lay::ground, top = (float) lay::pillarTop, travel = gy - top;
    const float cx = (float) getWidth() * 0.5f, x0 = cx - kBodyW * 0.5f;
    const float v = norm();
    const float h = 6.0f + v * (travel - 6.0f);   // a low plinth even at zero
    const juce::Rectangle<float> shaft (x0, gy - h, kBodyW, h);
    const bool hot = isHot();

    // The outline of what could be built: full height, dashed.
    {
        const float dashes[] = { 2.0f, 5.0f };
        g.setColour (col::ash.withAlpha (hot ? 0.75f : 0.34f));
        g.drawDashedLine ({ x0 + 0.5f, top, x0 + 0.5f, shaft.getY() }, dashes, 2, 1.0f);
        g.drawDashedLine ({ x0 + kBodyW - 0.5f, top, x0 + kBodyW - 0.5f, shaft.getY() }, dashes, 2, 1.0f);
        g.drawDashedLine ({ x0, top + 0.5f, x0 + kBodyW, top + 0.5f }, dashes, 2, 1.0f);
        // survey marks at the quarters, on the outer side
        g.setColour (col::ash.withAlpha (0.55f));
        for (int q = 1; q <= 3; ++q)
        {
            const float y = std::round (gy - 6.0f - (float) q * 0.25f * (travel - 6.0f));
            g.fillRect (litFromRight ? x0 - 7.0f : x0 + kBodyW + 2.0f, y, 5.0f, 1.0f);
        }
    }

    // Stone shaft: lighter the higher it reaches into the light.
    {
        juce::ColourGradient grad (juce::Colour (0xff5c4a31), 0.0f, top, juce::Colour (0xff121214), 0.0f, gy, false);
        grad.addColour (0.4, juce::Colour (0xff2e2a27));
        g.setGradientFill (grad);
        g.fillRect (shaft);
        g.setTiledImageFill (rock(), 0, 0, 0.11f);
        g.fillRect (shaft);

        // shade on the side turned away from the sun, light on the side facing it
        const float sw = 16.0f;
        const auto shadeArea = litFromRight ? shaft.withWidth (sw) : shaft.withLeft (shaft.getRight() - sw);
        juce::ColourGradient shade (juce::Colours::black.withAlpha (0.42f), litFromRight ? shadeArea.getX() : shadeArea.getRight(), 0.0f,
                                    juce::Colours::transparentBlack, litFromRight ? shadeArea.getRight() : shadeArea.getX(), 0.0f, false);
        g.setGradientFill (shade);
        g.fillRect (shadeArea);

        const auto edge = litFromRight ? shaft.withLeft (shaft.getRight() - 2.0f) : shaft.withWidth (2.0f);
        juce::ColourGradient lit (col::sunHi.withAlpha (hot ? 0.95f : 0.7f), 0.0f, shaft.getY(), col::ember.withAlpha (0.0f), 0.0f,
                                  std::min (gy, shaft.getY() + 260.0f), false);
        g.setGradientFill (lit);
        g.fillRect (edge);
    }

    // Capital: the amber slab you hold.
    {
        const juce::Rectangle<float> cap (x0 - 4.0f, shaft.getY() - 4.0f, kBodyW + 8.0f, 4.0f);
        juce::ColourGradient bloom (col::sun.withAlpha (hot ? 0.36f : 0.22f), 0.0f, shaft.getY(), col::sun.withAlpha (0.0f), 0.0f,
                                    shaft.getY() + std::min (h, 54.0f), false);
        g.setGradientFill (bloom);
        g.fillRect (shaft.withHeight (std::min (h, 54.0f)));
        g.setColour (col::sun.withAlpha (hot ? 0.3f : 0.16f));
        g.fillRect (cap.expanded (3.0f, 3.0f));
        g.setColour (hot ? col::sunHi : col::sun);
        g.fillRect (cap);
    }

    // Value rides on the capital.
    g.setFont (label (20.0f));
    g.setColour (v > 0.0005f ? col::bone : col::ash);
    drawCaps (g, juce::String (juce::roundToInt (plain())), { 0.0f, shaft.getY() - 33.0f, (float) getWidth(), 24.0f });

    // Plinth caption, below the ground line.
    drawGlyph (g, glyph, juce::Rectangle<float> (15.0f, 15.0f).withCentre ({ cx, gy + 25.0f }), hot ? col::sun : col::fog, 1.5f);
    g.setFont (label (14.0f, 0.2f));
    g.setColour (hot ? col::bone : col::bone.withAlpha (0.88f));
    drawCaps (g, name, { 0.0f, gy + 39.0f, (float) getWidth(), 18.0f });
    g.setFont (body (11.0f, 1));
    g.setColour (col::ash.brighter (0.25f));
    g.drawText (role, juce::Rectangle<float> (-12.0f, gy + 57.0f, (float) getWidth() + 24.0f, 14.0f), juce::Justification::centred, false);
}

// ---------------------------------------------------------------------- MixBar
MixBar::MixBar (APVTS& s) : ParamControl (s, P::mix, Axis::horizontal)
{
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void MixBar::resized()
{
    setDragLength ((float) getWidth() - 110.0f);
}

void MixBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const bool hot = isHot();
    auto nameArea = r.removeFromLeft (50.0f);
    auto valueArea = r.removeFromRight (60.0f);
    const auto bar = r.reduced (0.0f, 7.0f);
    const float v = norm();

    g.setFont (label (14.0f, 0.2f));
    g.setColour (col::bone.withAlpha (hot ? 1.0f : 0.88f));
    drawCaps (g, "MIX", nameArea, juce::Justification::centredLeft);

    g.setColour (col::ink);
    g.fillRect (bar);
    const auto fill = bar.withWidth (bar.getWidth() * v);
    juce::ColourGradient grad (col::ash.withAlpha (0.55f), bar.getX(), 0.0f, col::sun.withAlpha (hot ? 0.95f : 0.8f), bar.getRight(), 0.0f, false);
    g.setGradientFill (grad);
    g.fillRect (fill);
    g.setTiledImageFill (rock(), 0, 0, 0.12f);
    g.fillRect (fill);
    g.setColour (hot ? col::ash : col::seam);
    g.drawRect (bar, 1.0f);
    if (v > 0.002f && v < 0.998f)
    {
        g.setColour (col::sunHi);
        g.fillRect (fill.getRight() - 1.0f, bar.getY() - 3.0f, 2.0f, bar.getHeight() + 6.0f);
    }

    g.setFont (label (11.0f, 0.24f));
    g.setColour (v < 0.12f ? col::fog : col::ink.withAlpha (0.85f));
    drawCaps (g, "DRY", bar.withTrimmedLeft (10.0f), juce::Justification::centredLeft);
    g.setColour (v > 0.93f ? col::ink.withAlpha (0.85f) : col::fog);
    drawCaps (g, "WET", bar.withTrimmedRight (10.0f), juce::Justification::centredRight);

    g.setFont (label (15.0f));
    g.setColour (col::bone);
    drawCaps (g, juce::String (juce::roundToInt (plain())) + " %", valueArea, juce::Justification::centredRight);
}

// ------------------------------------------------------------------ DragNumber
DragNumber::DragNumber (APVTS& s, P p) : ParamControl (s, p, Axis::vertical)
{
    setDragLength (220.0f);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void DragNumber::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const bool hot = isHot();
    fillSlab (g, r, hot ? col::ridge : col::stone);
    if (hot)
    {
        g.setColour (isDragging() ? col::sun : col::ash);
        g.drawRect (r, 1.0f);
    }
    g.setFont (label (12.5f));
    const bool moved = std::abs (plain() - spec (getParam()).defaultValue) > 0.049f;
    g.setColour (moved ? col::sunHi : col::bone.withAlpha (0.9f));
    drawCaps (g, valueText().upToLastOccurrenceOf (" dB", false, false), r);
}

// -------------------------------------------------------------------- ParamRow
ParamRow::ParamRow (APVTS& s, P p, const juce::String& displayName, bool show)
    : ParamControl (s, p, Axis::horizontal), name (rowName (p, displayName)), showName (show)
{
    const auto& sp = spec (p);
    setWheelEnabled (false);   // rows live in scrolling pages: the wheel scrolls
    if (sp.minValue < 0.0f && sp.maxValue > 0.0f)
    {
        bipolar = true;
        origin = toNormalised (sp, 0.0f);
    }
    setTooltip (juce::String (sp.name) + "  |  " + rangeHint (p) + "  |  drag, Shift = fine, double-click resets, double-click the value to type");

    editor.setFont (label (12.5f));
    editor.setJustification (juce::Justification::centredRight);
    editor.setIndents (4, 0);
    editor.setSelectAllWhenFocused (true);
    editor.onReturnKey = [this] { endEdit (true); };
    editor.onEscapeKey = [this] { endEdit (false); };
    editor.onFocusLost = [this] { endEdit (false); };
    addChildComponent (editor);
}

void ParamRow::resized()
{
    setDragLength ((float) getWidth());
    editor.setBounds (getWidth() - kValueW, 4, kValueW - 1, getHeight() - 8);
}

void ParamRow::setEffective (float n)
{
    if (isDragging())
        n = -1.0f;   // no ghost while the hand is on it
    if (std::abs (n - effective) > 0.002f)
    {
        effective = n;
        repaint();
    }
}

void ParamRow::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.x >= (float) (getWidth() - kValueW))
        beginEdit();
    else
        resetToDefault();
}

void ParamRow::beginEdit()
{
    editor.setText (valueText(), false);
    editor.setVisible (true);
    editor.grabKeyboardFocus();
    editor.selectAll();
}

void ParamRow::endEdit (bool commit)
{
    if (! editor.isVisible())
        return;
    const auto text = editor.getText();
    editor.setVisible (false);
    if (commit)
        setFromText (text);
}

void ParamRow::paint (juce::Graphics& g)
{
    const auto bar = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
    const bool hot = isHot();
    const float v = norm();
    auto xOf = [&] (float n) { return bar.getX() + juce::jlimit (0.0f, 1.0f, n) * bar.getWidth(); };

    g.setColour (hot ? col::basalt.brighter (0.05f) : col::ink);
    g.fillRect (bar);

    const float from = bipolar ? xOf (origin) : bar.getX(), to = xOf (v);
    if (std::abs (to - from) > 0.5f)
    {
        g.setColour (col::sun.withAlpha (hot ? 0.36f : 0.25f));
        g.fillRect (juce::Rectangle<float> (std::min (from, to), bar.getY(), std::abs (to - from), bar.getHeight()));
    }
    if (bipolar)
    {
        g.setColour (col::ash.withAlpha (0.8f));
        g.fillRect (std::round (from), bar.getY(), 1.0f, bar.getHeight());
    }

    // A marker never strikes through the name or the value: where it would, it is cut to a
    // tick above and below the text.
    const auto nameFont = body (13.5f, 1);
    const auto valueFont = label (12.5f);
    const auto text = valueText();
    const juce::Range<float> nameSpan (bar.getX() + 6.0f, bar.getX() + 14.0f + (showName ? stringWidth (nameFont, name) : -8.0f));
    const juce::Range<float> valueSpan (bar.getRight() - 13.0f - stringWidth (valueFont, text), bar.getRight() - 5.0f);
    auto marker = [&] (float x, juce::Colour c, float inset) {
        const float left = juce::jlimit (bar.getX(), bar.getRight() - 2.0f, x - 1.0f);
        g.setColour (c);
        if (nameSpan.contains (left + 1.0f) || (! editor.isVisible() && valueSpan.contains (left + 1.0f)))
        {
            g.fillRect (left, bar.getY(), 2.0f, 4.0f);
            g.fillRect (left, bar.getBottom() - 4.0f, 2.0f, 4.0f);
        }
        else
            g.fillRect (left, bar.getY() + inset, 2.0f, bar.getHeight() - 2.0f * inset);
    };

    // effective value (macros + modulation): a lighter reach and a bright tick
    if (effective >= 0.0f && std::abs (effective - v) > 0.004f)
    {
        const float ex = xOf (effective);
        g.setColour (col::sunHi.withAlpha (0.13f));
        g.fillRect (juce::Rectangle<float> (std::min (to, ex), bar.getY(), std::abs (ex - to), bar.getHeight()));
        marker (ex, col::sunHi, 5.0f);
    }

    // the value's leading edge
    marker (to, hot ? col::sunHi : col::sun, 0.0f);

    if (showName)
    {
        g.setFont (nameFont);
        g.setColour (hot ? col::bone : col::bone.withAlpha (0.8f));
        g.drawText (name, bar.withTrimmedLeft (10.0f).withTrimmedRight ((float) kValueW - 4.0f), juce::Justification::centredLeft, true);
    }
    if (! editor.isVisible())
    {
        g.setFont (valueFont);
        g.setColour (col::bone);
        drawCaps (g, text, bar.withTrimmedRight (9.0f), juce::Justification::centredRight);
    }
}

// ------------------------------------------------------------------- ToggleRow
ToggleRow::ToggleRow (APVTS& s, P p, const juce::String& displayName) : juce::Button (rowName (p, displayName))
{
    setClickingTogglesState (true);
    attachment = std::make_unique<APVTS::ButtonAttachment> (s, keyOf (p), *this);
    setTooltip (juce::String (spec (p).name) + "  |  click to switch");
    tag (*this, p);
}

void ToggleRow::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto bar = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
    const bool on = getToggleState();
    g.setColour (over ? col::basalt.brighter (0.05f) : col::ink);
    g.fillRect (bar);
    g.setFont (body (13.5f, 1));
    g.setColour (over || on ? col::bone : col::bone.withAlpha (0.8f));
    g.drawText (getButtonText(), bar.withTrimmedLeft (10.0f).withTrimmedRight (70.0f), juce::Justification::centredLeft, true);

    const auto sw = juce::Rectangle<float> (38.0f, 16.0f).withCentre ({ bar.getRight() - 28.0f, bar.getCentreY() });
    g.setColour (on ? col::sunLo : col::stone);
    g.fillRect (sw);
    g.setColour (on ? col::sun : (over ? col::ash : col::seam));
    g.drawRect (sw, 1.0f);
    const auto thumb = juce::Rectangle<float> (14.0f, 10.0f).withCentre ({ on ? sw.getRight() - 10.0f : sw.getX() + 10.0f, sw.getCentreY() });
    if (on)
    {
        g.setColour (col::sun.withAlpha (0.3f));
        g.fillRect (thumb.expanded (2.0f));
    }
    g.setColour (on ? col::sunHi : col::ash);
    g.fillRect (thumb);
}

// ------------------------------------------------------------------- ChoiceRow
ChoiceRow::ChoiceRow (APVTS& s, P p, UndoHistory* h, const juce::String& displayName, bool show)
    : name (rowName (p, displayName)), showName (show), options (choiceNames (spec (p))), history (h)
{
    int chars = 0;
    for (auto& o : options)
        chars += o.length();
    segmented = show && options.size() <= 4 && chars <= 20;
    setTooltip (juce::String (spec (p).name) + "  |  " + options.joinIntoString (" / "));
    setTitle (spec (p).name);
    tag (*this, p);

    if (! segmented)
    {
        if (p == P::cIr)   // the list grew at its end; the menu is in order
        {
            setTooltip (juce::String (spec (p).name) + "  |  the space of the convolution  |  recorded spaces: Sonic Palimpsest, University of Kent, CC BY 4.0, adapted");
            box.addSectionHeading ("Recorded");
            for (int i = IRLibrary::kUserIndex + 1; i < options.size(); ++i)
                box.addItem (options[i], i + 1);
            box.addSectionHeading ("Computed");
            for (int i = 0; i < IRLibrary::kUserIndex; ++i)
                box.addItem (options[i], i + 1);
            box.addSectionHeading ("Your file");
            box.addItem (options[IRLibrary::kUserIndex], IRLibrary::kUserIndex + 1);
        }
        else
            box.addItemList (options, 1);
        box.setJustificationType (juce::Justification::centredLeft);
        box.setTooltip (getTooltip());
        box.onChange = [this] { choose (box.getSelectedId() - 1); };
        addAndMakeVisible (box);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (paramRef (s, p), [this] (float v) {
        index = juce::roundToInt (v);
        if (! segmented)
            box.setSelectedId (index + 1, juce::dontSendNotification);
        repaint();
    });
    attachment->sendInitialUpdate();
}

// A choice is one undo step of its own (a menu pick arrives long after the mouse-up that opened it).
void ChoiceRow::choose (int newIndex)
{
    if (newIndex < 0 || newIndex == index)
        return;
    if (history != nullptr)
    {
        history->endGesture();
        history->beginGesture();
    }
    attachment->setValueAsCompleteGesture ((float) newIndex);
    if (history != nullptr)
        history->endGesture();
}

void ChoiceRow::resized()
{
    const auto bar = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
    if (! segmented)
    {
        const int w = showName ? std::min (156, getWidth() * 58 / 100) : getWidth();
        box.setBounds (getWidth() - w, 4, w, getHeight() - 8);
        return;
    }
    // segment widths follow their text, right-aligned in the row
    const auto f = label (11.0f, 0.1f);
    std::vector<float> widths;
    float total = 0.0f;
    for (auto& o : options)
    {
        widths.push_back (std::max (30.0f, stringWidth (f, o.toUpperCase()) + 16.0f));
        total += widths.back();
    }
    const float maxW = bar.getWidth() * 0.66f, scale = total > maxW ? maxW / total : 1.0f;
    segments.clear();
    float x = bar.getRight() - 4.0f - total * scale;
    for (float w : widths)
    {
        segments.push_back ({ x, bar.getY() + 3.0f, w * scale, bar.getHeight() - 6.0f });
        x += w * scale;
    }
}

int ChoiceRow::segmentAt (juce::Point<float> p) const
{
    for (size_t i = 0; i < segments.size(); ++i)
        if (segments[i].expanded (0.0f, 4.0f).contains (p))
            return (int) i;
    return -1;
}

void ChoiceRow::mouseUp (const juce::MouseEvent& e)
{
    if (! segmented || ! getLocalBounds().toFloat().contains (e.position) || e.mods.isPopupMenu())
        return;
    int i = segmentAt (e.position);
    if (i < 0)   // a click on the name steps to the next option
        i = (index + 1) % std::max (1, options.size());
    choose (i);
}

void ChoiceRow::mouseMove (const juce::MouseEvent& e)
{
    const int h = segmented ? segmentAt (e.position) : -1;
    if (h != hoverSegment)
    {
        hoverSegment = h;
        repaint();
    }
}

void ChoiceRow::mouseExit (const juce::MouseEvent&)
{
    if (hoverSegment != -1)
    {
        hoverSegment = -1;
        repaint();
    }
}

void ChoiceRow::paint (juce::Graphics& g)
{
    const auto bar = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
    g.setColour (col::ink);
    g.fillRect (bar);
    if (showName)
    {
        const float right = segmented && ! segments.empty() ? segments.front().getX() - 6.0f : (float) box.getX() - 6.0f;
        g.setFont (body (13.5f, 1));
        g.setColour (col::bone.withAlpha (0.8f));
        g.drawText (name, juce::Rectangle<float> (bar.getX() + 10.0f, bar.getY(), right - bar.getX() - 10.0f, bar.getHeight()),
                    juce::Justification::centredLeft, true);
    }
    if (! segmented)
        return;
    g.setFont (label (11.0f, 0.1f));
    for (int i = 0; i < (int) segments.size(); ++i)
    {
        const auto r = segments[(size_t) i];
        const bool sel = i == index, over = i == hoverSegment;
        g.setColour (sel ? col::sunLo : over ? col::ridge : col::stone);
        g.fillRect (r);
        g.setColour (sel ? col::sun : col::seam);
        g.drawRect (r.withWidth (r.getWidth() + (i + 1 < (int) segments.size() && ! sel ? 1.0f : 0.0f)), 1.0f);
        g.setColour (sel ? col::sunHi : over ? col::bone : col::fog);
        drawCaps (g, options[i].toUpperCase(), r);
    }
    // the selected segment's frame sits on top of its neighbours' shared edges
    if (index >= 0 && index < (int) segments.size())
    {
        g.setColour (col::sun);
        g.drawRect (segments[(size_t) index], 1.0f);
    }
}

// ----------------------------------------------------------------- GlyphButton
void GlyphButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();
    auto fill = on ? col::sunLo : col::stone;
    if (over && isEnabled())
        fill = fill.brighter (0.1f);
    if (down)
        fill = fill.brighter (0.16f);
    fillSlab (g, r, fill, ! on);
    if (on)
    {
        g.setColour (col::sun);
        g.drawRect (r, 1.0f);
    }
    const float s = std::min (r.getWidth(), r.getHeight()) * 0.36f;
    drawGlyph (g, glyph, juce::Rectangle<float> (s, s).withCentre (r.getCentre()),
               ! isEnabled() ? col::ash.withAlpha (0.45f) : on ? col::sunHi : over ? col::bone : col::fog, 1.7f);
}

// ----------------------------------------------------------------- PowerButton
PowerButton::PowerButton (APVTS& s, P p, juce::String on, juce::String off, bool inv)
    : juce::Button (spec (p).name), onText (std::move (on)), offText (std::move (off)), inverted (inv)
{
    setClickingTogglesState (true);
    attachment = std::make_unique<APVTS::ButtonAttachment> (s, keyOf (p), *this);
    tag (*this, p);
}

void PowerButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat();
    const bool lit = isLit();
    auto fill = lit ? col::sunLo : col::stone;
    if (over)
        fill = fill.brighter (0.1f);
    if (down)
        fill = fill.brighter (0.16f);
    fillSlab (g, r, fill, ! lit);
    g.setColour (lit ? col::sun : (over ? col::ash : col::seam));
    g.drawRect (r, 1.0f);
    const float gr = std::min (9.0f, r.getHeight() * 0.24f);
    const bool hasText = onText.isNotEmpty() && r.getWidth() > r.getHeight() * 1.6f;
    const juce::Point<float> gc (hasText ? r.getX() + r.getHeight() * 0.5f + 2.0f : r.getCentreX(), r.getCentreY());
    if (lit)
    {
        g.setColour (col::sun.withAlpha (0.2f));
        g.fillEllipse (juce::Rectangle<float> (gr * 3.6f, gr * 3.6f).withCentre (gc));
    }
    drawPowerGlyph (g, gc, gr, lit ? col::sunHi : (over ? col::fog : col::ash), 1.9f);
    if (hasText)
    {
        g.setFont (label (13.0f, 0.18f));
        g.setColour (lit ? col::sunHi : col::fog);
        drawCaps (g, lit ? onText : offText, r.withTrimmedLeft (r.getHeight() + 2.0f).withTrimmedRight (8.0f), juce::Justification::centredLeft);
    }
}

// ---------------------------------------------------------------- FreezeButton
FreezeButton::FreezeButton (APVTS& s) : juce::Button ("Freeze")
{
    setClickingTogglesState (true);
    attachment = std::make_unique<APVTS::ButtonAttachment> (s, keyOf (P::sFreeze), *this);
    tag (*this, P::sFreeze);
    setTooltip ("FREEZE  |  holds the reverb tail for ever; the input is muted into the tank, so you can play over it");
}

void FreezeButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.0f, 7.0f);
    const bool on = getToggleState();
    auto fill = on ? juce::Colour (0xff0d1f2e) : col::stone;
    if (over)
        fill = fill.brighter (0.1f);
    if (down)
        fill = fill.brighter (0.16f);
    fillSlab (g, r, fill, ! on);
    g.setColour (on ? col::ice : (over ? col::ash : col::seam));
    g.drawRect (r, 1.0f);
    const juce::Point<float> gc (r.getX() + 24.0f, r.getCentreY());
    if (on)
    {
        g.setColour (col::ice.withAlpha (0.16f));
        g.fillEllipse (juce::Rectangle<float> (34.0f, 26.0f).withCentre (gc));
    }
    drawGlyph (g, Glyph::freeze, juce::Rectangle<float> (15.0f, 15.0f).withCentre (gc), on ? col::ice : (over ? col::bone : col::fog), 1.7f);
    g.setFont (label (13.5f, 0.2f));
    g.setColour (on ? col::ice : (over ? col::bone : col::fog));
    drawCaps (g, on ? "FROZEN" : "FREEZE", r.withTrimmedLeft (46.0f).withTrimmedRight (6.0f), juce::Justification::centredLeft);
}

std::unique_ptr<juce::Component> makeRow (APVTS& s, P p, UndoHistory* history, const juce::String& displayName)
{
    switch (spec (p).kind)
    {
        case Kind::Bool:   return std::make_unique<ToggleRow> (s, p, displayName);
        case Kind::Choice: return std::make_unique<ChoiceRow> (s, p, history, displayName);
        case Kind::Float:
        case Kind::Int:    break;
    }
    auto row = std::make_unique<ParamRow> (s, p, displayName);
    row->history = history;
    return row;
}
} // namespace colossus::ui
