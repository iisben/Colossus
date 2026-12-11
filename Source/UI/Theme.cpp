#include "Theme.h"

namespace colossus::ui
{
juce::Font font (float height, int weight, float tracking)
{
    static const char* styles[] = { "Regular", "Medium", "Demi Bold" };
    auto f = juce::Font (juce::FontOptions ("Avenir Next", styles[juce::jlimit (0, 2, weight)], height));
    return tracking != 0.0f ? f.withExtraKerningFactor (tracking) : f;
}

const juce::Image& grain()
{
    static const juce::Image img = [] {
        juce::Image im (juce::Image::ARGB, 160, 160, true);
        juce::Random rnd (0xC0105505);
        for (int y = 0; y < im.getHeight(); ++y)
            for (int x = 0; x < im.getWidth(); ++x)
            {
                const auto v = (juce::uint8) rnd.nextInt (256);
                im.setPixelAt (x, y, juce::Colour (v, v, v, (juce::uint8) (40 + rnd.nextInt (60))));
            }
        return im;
    }();
    return img;
}

void drawCard (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    juce::ColourGradient grad (col::bg2.withAlpha (0.92f), r.getX(), r.getY(), col::bg1.withAlpha (0.92f), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (col::dim);
        g.setFont (font (10.5f, 2, 0.22f));
        g.drawText (title.toUpperCase(), r.withHeight (26.0f).reduced (12.0f, 0.0f), juce::Justification::centredLeft, false);
    }
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, col::bg0);
    setColour (juce::Label::textColourId, col::text);
    setColour (juce::TextButton::buttonColourId, col::bg2);
    setColour (juce::TextButton::buttonOnColourId, col::accentLo);
    setColour (juce::TextButton::textColourOffId, col::dim);
    setColour (juce::TextButton::textColourOnId, col::text);
    setColour (juce::ComboBox::backgroundColourId, col::bg2);
    setColour (juce::ComboBox::outlineColourId, col::line);
    setColour (juce::ComboBox::textColourId, col::text);
    setColour (juce::ComboBox::arrowColourId, col::dim);
    setColour (juce::PopupMenu::backgroundColourId, col::bg2);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::headerTextColourId, col::dim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accentLo);
    setColour (juce::PopupMenu::highlightedTextColourId, col::text);
    setColour (juce::TextEditor::backgroundColourId, col::bg1);
    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::outlineColourId, col::line);
    setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
    setColour (juce::TextEditor::highlightColourId, col::accentLo);
    setColour (juce::CaretComponent::caretColourId, col::accentHi);
    setColour (juce::ScrollBar::thumbColourId, col::faint);
    setColour (juce::TooltipWindow::backgroundColourId, col::bg3);
    setColour (juce::TooltipWindow::textColourId, col::text);
    setColour (juce::TooltipWindow::outlineColourId, col::line);
    setColour (juce::Slider::textBoxTextColourId, col::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, col::bg1);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto style = s.getProperties()["style"].toString();
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
    if (style == "giant")
    {
        drawGiant (g, area, pos, start, end, s);
        return;
    }

    const bool macro = style == "macro";
    const float side = std::min (area.getWidth(), area.getHeight());
    const auto c = area.getCentre();
    const float track = macro ? 4.0f : 2.6f;
    const float ar = side * 0.5f - (macro ? 9.0f : 5.0f);   // value-arc radius (room outside for the effective ring)
    const float angle = start + pos * (end - start);
    const bool enabled = s.isEnabled();

    // body
    const float br = ar - (macro ? 9.0f : 5.5f);
    juce::ColourGradient body (col::bg3.brighter (0.12f), c.x, c.y - br, col::bg1, c.x, c.y + br, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - br, c.y - br, 2.0f * br, 2.0f * br);
    g.setColour (col::line.brighter (0.1f));
    g.drawEllipse (c.x - br, c.y - br, 2.0f * br, 2.0f * br, 1.0f);

    // track + value arc
    juce::Path tr;
    tr.addCentredArc (c.x, c.y, ar, ar, 0.0f, start, end, true);
    g.setColour (col::faint.withAlpha (0.45f));
    g.strokePath (tr, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float origin = (float) s.getProperties().getWithDefault ("origin", 0.5f);
    const float from = bipolar ? start + origin * (end - start) : start;
    const auto accent = enabled ? col::accent : col::faint;
    if (std::abs (angle - from) > 0.002f)
    {
        juce::Path va;
        va.addCentredArc (c.x, c.y, ar, ar, 0.0f, std::min (from, angle), std::max (from, angle), true);
        if (macro)
        {
            g.setColour (accent.withAlpha (0.16f));
            g.strokePath (va, juce::PathStrokeType (track * 3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (accent);
        g.strokePath (va, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // pointer
    g.setColour (enabled ? col::text : col::dim);
    g.drawLine ({ c.getPointOnCircumference (br * 0.3f, angle), c.getPointOnCircumference (br - 2.0f, angle) }, macro ? 2.4f : 1.8f);

    // effective value (macros / modulation) as a thin outer ring
    if (s.getProperties().contains ("eff"))
    {
        const float e = juce::jlimit (0.0f, 1.0f, (float) s.getProperties()["eff"]);
        if (std::abs (e - pos) > 0.004f)
        {
            const float ea = start + e * (end - start);
            const float er = ar + track * 0.5f + (macro ? 4.5f : 3.0f);
            juce::Path ep;
            ep.addCentredArc (c.x, c.y, er, er, 0.0f, std::min (angle, ea), std::max (angle, ea), true);
            g.setColour (col::accentHi.withAlpha (0.85f));
            g.strokePath (ep, juce::PathStrokeType (1.4f));
            g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (c.getPointOnCircumference (er, ea)));
        }
    }
}

void LookAndFeel::drawGiant (juce::Graphics& g, juce::Rectangle<float> area, float pos, float start, float end, juce::Slider& s)
{
    const float R = std::min (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);

    // halo grows with SIZE
    {
        juce::ColourGradient halo (col::accent.withAlpha (0.10f + 0.22f * pos), c.x, c.y, col::accent.withAlpha (0.0f), c.x + R, c.y, true);
        g.setGradientFill (halo);
        g.fillEllipse (c.x - R, c.y - R, 2.0f * R, 2.0f * R);
    }

    // tick ring
    constexpr int kTicks = 60;
    for (int t = 0; t <= kTicks; ++t)
    {
        const float f = (float) t / (float) kTicks;
        const float ta = start + f * (end - start);
        const bool major = t % 10 == 0;
        const bool lit = f <= pos + 1.0e-4f;
        g.setColour (lit ? col::accent.interpolatedWith (col::accentHi, f) : col::faint.withAlpha (0.55f));
        g.drawLine ({ c.getPointOnCircumference (R - (major ? 15.0f : 10.0f), ta), c.getPointOnCircumference (R - 3.0f, ta) },
                    major ? 2.2f : 1.3f);
    }

    // arc with glow
    const float ar = R - 30.0f;
    juce::Path tr;
    tr.addCentredArc (c.x, c.y, ar, ar, 0.0f, start, end, true);
    g.setColour (col::bg3);
    g.strokePath (tr, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (pos > 0.001f)
    {
        juce::Path va;
        va.addCentredArc (c.x, c.y, ar, ar, 0.0f, start, angle, true);
        const juce::PathStrokeType::EndCapStyle cap = juce::PathStrokeType::rounded;
        g.setColour (col::accent.withAlpha (0.06f + 0.06f * pos));
        g.strokePath (va, juce::PathStrokeType (26.0f, juce::PathStrokeType::curved, cap));
        g.setColour (col::accent.withAlpha (0.16f + 0.1f * pos));
        g.strokePath (va, juce::PathStrokeType (13.0f, juce::PathStrokeType::curved, cap));
        juce::ColourGradient arcGrad (col::accent, c.x - ar, c.y + ar, col::accentHi, c.x + ar, c.y - ar, false);
        g.setGradientFill (arcGrad);
        g.strokePath (va, juce::PathStrokeType (5.5f, juce::PathStrokeType::curved, cap));
    }

    // body
    const float br = ar - 22.0f;
    {
        juce::ColourGradient body (col::bg3.brighter (0.18f), c.x, c.y - br, col::bg0, c.x, c.y + br, false);
        g.setGradientFill (body);
        g.fillEllipse (c.x - br, c.y - br, 2.0f * br, 2.0f * br);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawEllipse (c.x - br + 1.0f, c.y - br + 1.0f, 2.0f * br - 2.0f, 2.0f * br - 2.0f, 1.2f);
        g.setColour (col::line.withAlpha (0.55f));
        for (float k : { 0.84f, 0.68f })
            g.drawEllipse (c.x - br * k, c.y - br * k, 2.0f * br * k, 2.0f * br * k, 0.8f);
    }

    // pointer jewel
    {
        const auto p = c.getPointOnCircumference (ar, angle);
        g.setColour (col::accentHi.withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (20.0f, 20.0f).withCentre (p));
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (p));
    }

    // read-out
    g.setColour (col::dim);
    g.setFont (font (13.0f, 2, 0.45f));
    g.drawText ("SIZE", juce::Rectangle<float> (2.0f * br, 20.0f).withCentre ({ c.x, c.y - br * 0.42f }), juce::Justification::centred, false);
    g.setColour (col::text);
    g.setFont (font (br * 0.62f, 1));
    g.drawText (juce::String (juce::roundToInt (s.getValue())), juce::Rectangle<float> (2.0f * br, br * 0.7f).withCentre ({ c.x, c.y + br * 0.06f }),
                juce::Justification::centred, false);
    g.setColour (col::accent.withAlpha (0.35f + 0.4f * pos));
    g.setFont (font (10.0f, 2, 0.35f));
    const char* word = pos < 0.2f ? "UNTOUCHED" : pos < 0.45f ? "ROOM" : pos < 0.7f ? "HALL" : pos < 0.9f ? "CATHEDRAL" : "COLOSSAL";
    g.drawText (word, juce::Rectangle<float> (2.0f * br, 16.0f).withCentre ({ c.x, c.y + br * 0.5f }), juce::Justification::centred, false);
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float cy = r.getCentreY();
    g.setColour (col::bg3);
    g.fillRoundedRectangle (r.getX(), cy - 2.0f, r.getWidth(), 4.0f, 2.0f);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float origin = (float) s.getProperties().getWithDefault ("origin", 0.5f);
    const float from = bipolar ? r.getX() + origin * r.getWidth() : r.getX();
    g.setColour (s.isEnabled() ? col::accent : col::faint);
    g.fillRoundedRectangle (std::min (from, pos), cy - 2.0f, std::abs (pos - from), 4.0f, 2.0f);
    g.setColour (col::text);
    g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ pos, cy }));
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    auto fill = on ? col::accentLo : col::bg2;
    if (over)
        fill = fill.brighter (0.12f);
    if (down)
        fill = fill.brighter (0.2f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? col::accent : col::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.getToggleState() || over ? col::text : col::dim);
    if (! b.isEnabled())
        g.setColour (col::faint);
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, false);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return font (std::min (12.0f, (float) h * 0.5f), 2, 0.12f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& cb)
{
    const auto r = juce::Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
    g.setColour (cb.isMouseOver (true) ? col::bg3 : col::bg2);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (cb.hasKeyboardFocus (false) ? col::accent : col::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 11.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 3.5f, ay - 1.8f);
    arrow.lineTo (ax, ay + 1.8f);
    arrow.lineTo (ax + 3.5f, ay - 1.8f);
    g.setColour (col::dim);
    g.strokePath (arrow, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox& cb)
{
    return font (std::min (12.0f, (float) cb.getHeight() * 0.55f), 1);
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& cb, juce::Label& l)
{
    l.setBounds (4, 0, cb.getWidth() - 20, cb.getHeight());
    l.setFont (getComboBoxFont (cb));
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return font (14.0f, 1);
}

void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::bg2);
    g.setColour (col::line);
    g.drawRect (0, 0, w, h, 1);
}

juce::Font LookAndFeel::getLabelFont (juce::Label& l)
{
    return l.getFont();
}

void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart,
                                 int thumbSize, bool over, bool)
{
    const auto r = vertical ? juce::Rectangle<int> (x + w / 2 - 2, thumbStart, 4, thumbSize) : juce::Rectangle<int> (thumbStart, y + h / 2 - 2, thumbSize, 4);
    g.setColour (over ? col::dim : col::faint);
    g.fillRoundedRectangle (r.toFloat(), 2.0f);
}
} // namespace colossus::ui
