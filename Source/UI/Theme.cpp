#include "Theme.h"

namespace colossus::ui
{
namespace
{
juce::FontOptions withFallbacks (const juce::FontOptions& o)
{
    return o.withFallbacks ({ "Helvetica Neue", "Arial" });
}

// Hash-based value noise on a wrapping lattice, so textures tile seamlessly.
float hash (int x, int y, juce::uint32 seed) noexcept
{
    auto h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float) (h & 0xffffffu) / (float) 0xffffff;
}

float valueNoise (float x, float y, int periodX, int periodY, juce::uint32 seed) noexcept
{
    const int x0 = (int) std::floor (x), y0 = (int) std::floor (y);
    const float fx = x - (float) x0, fy = y - (float) y0;
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    auto at = [&] (int ix, int iy) {
        return hash (((ix % periodX) + periodX) % periodX, ((iy % periodY) + periodY) % periodY, seed);
    };
    const float a = at (x0, y0), b = at (x0 + 1, y0), c = at (x0, y0 + 1), d = at (x0 + 1, y0 + 1);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}

juce::PathStrokeType roundStroke (float w)
{
    return juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
}
} // namespace

juce::Font display (float height, float tracking)
{
    auto f = juce::Font (withFallbacks (juce::FontOptions ("DIN Condensed", "Bold", height)));
    return tracking != 0.0f ? f.withExtraKerningFactor (tracking) : f;
}

juce::Font label (float height, float tracking)
{
    auto f = juce::Font (withFallbacks (juce::FontOptions ("DIN Alternate", "Bold", height)));
    return tracking != 0.0f ? f.withExtraKerningFactor (tracking) : f;
}

juce::Font body (float height, int weight)
{
    static const char* styles[] = { "Regular", "Medium", "Demi Bold" };
    return juce::Font (withFallbacks (juce::FontOptions ("Avenir Next", styles[juce::jlimit (0, 2, weight)], height))
                           .withFeatureEnabled (juce::FontFeatureTag { "tnum" }));
}

float stringWidth (const juce::Font& f, const juce::String& s)
{
    return juce::GlyphArrangement::getStringWidth (f, s);
}

float smoothstep (float e0, float e1, float x) noexcept
{
    const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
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

const juce::Image& rock()
{
    static const juce::Image img = [] {
        constexpr int n = 256;
        juce::Image im (juce::Image::ARGB, n, n, true);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
            {
                const auto fx = (float) x, fy = (float) y;
                const float bedding = valueNoise (fx / 32.0f, fy / 4.0f, 8, 64, 11);
                const float mottle = valueNoise (fx / 8.0f, fy / 8.0f, 32, 32, 23);
                const float v = 0.55f * bedding + 0.30f * mottle + 0.15f * hash (x, y, 5);
                im.setPixelAt (x, y, juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, v * v)));
            }
        return im;
    }();
    return img;
}

const juce::Image& mist()
{
    static const juce::Image img = [] {
        constexpr int w = 512, h = 128;
        juce::Image im (juce::Image::ARGB, w, h, true);
        for (int y = 0; y < h; ++y)
        {
            const float bell = std::pow (std::sin (juce::MathConstants<float>::pi * (float) y / (float) (h - 1)), 1.4f);
            for (int x = 0; x < w; ++x)
            {
                const auto fx = (float) x, fy = (float) y;
                const float v = 0.62f * valueNoise (fx / 64.0f, fy / 22.0f, 8, 64, 31) + 0.38f * valueNoise (fx / 32.0f, fy / 9.0f, 16, 64, 47);
                im.setPixelAt (x, y, juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, (v - 0.22f) * 1.5f) * bell));
            }
        }
        return im;
    }();
    return img;
}

void paintSite (juce::Graphics& g, juce::Rectangle<float> site)
{
    const float gy = site.getY() + (float) lay::ground, cx = site.getCentreX();
    juce::ColourGradient sky (col::ink, 0.0f, site.getY(), juce::Colour (0xff11100e), 0.0f, gy, false);
    sky.addColour (0.55, juce::Colour (0xff09090a));
    g.setGradientFill (sky);
    g.fillRect (site.withBottom (gy));
    {
        // the horizon keeps a little of the day
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (site.withBottom (gy).getSmallestIntegerContainer());
        g.addTransform (juce::AffineTransform::scale (1.0f, 0.34f, cx, gy));
        juce::ColourGradient glow (col::ember.withAlpha (0.15f), cx, gy, col::ember.withAlpha (0.0f), cx + 780.0f, gy, true);
        g.setGradientFill (glow);
        g.fillRect (site.getX(), gy - 800.0f, site.getWidth(), 800.0f);
    }
    // below the line: the section through the bedrock
    juce::ColourGradient bedrock (juce::Colour (0xff0c0c0d), 0.0f, gy, col::ink, 0.0f, site.getBottom(), false);
    g.setGradientFill (bedrock);
    g.fillRect (site.withTop (gy));
    // the ground line and its contact shadow
    g.setColour (col::fog.withAlpha (0.45f));
    g.fillRect (site.getX(), gy, site.getWidth(), 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRect (site.getX(), gy + 1.0f, site.getWidth(), 2.0f);
}

void fillSlab (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, bool lit)
{
    juce::ColourGradient grad (base.brighter (0.07f), r.getX(), r.getY(), base.darker (0.22f), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRect (r);
    if (lit)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (r.withHeight (1.0f));
    }
    g.setColour (col::seam);
    g.drawRect (r, 1.0f);
}

void drawCard (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    g.setColour (col::slate.withAlpha (0.94f));
    g.fillRect (r);
    g.setColour (col::seam);
    g.drawRect (r, 1.0f);
    if (title.isNotEmpty())
    {
        auto head = r.withHeight (34.0f);
        g.setColour (col::sun);
        g.fillRect (head.getX() + 14.0f, head.getCentreY() - 2.5f, 5.0f, 5.0f);
        g.setColour (col::fog);
        g.setFont (label (12.5f, 0.2f));
        drawCaps (g, title.toUpperCase(), head.withTrimmedLeft (28.0f).withTrimmedRight (10.0f), juce::Justification::centredLeft);
        g.setColour (col::seam.withAlpha (0.7f));
        g.fillRect (r.getX() + 1.0f, head.getBottom() - 1.0f, r.getWidth() - 2.0f, 1.0f);
    }
}

void strokeGlow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float glow)
{
    if (glow > 0.0f)
    {
        g.setColour (c.withMultipliedAlpha (0.07f * glow));
        g.strokePath (p, roundStroke (width * 7.0f));
        g.setColour (c.withMultipliedAlpha (0.17f * glow));
        g.strokePath (p, roundStroke (width * 3.0f));
    }
    g.setColour (c);
    g.strokePath (p, roundStroke (width));
}

void drawCaps (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j)
{
    // The DIN faces carry their caps high in the line box; nudge them down to sit optically centred.
    const auto f = g.getCurrentFont();
    const float nudge = f.getTypefaceName().startsWith ("DIN") ? f.getHeight() * (f.getTypefaceName().contains ("Condensed") ? 0.085f : 0.04f) : 0.0f;
    g.drawText (t, r.translated (0.0f, nudge), j, false);
}

void drawMark (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour slabs, juce::Colour suns)
{
    const float bw = r.getWidth() * 0.34f, gap = r.getWidth() - 2.0f * bw;
    const float dot = bw, slabTop = r.getY() + dot + r.getHeight() * 0.13f;
    for (int i = 0; i < 2; ++i)
    {
        const float x = r.getX() + (float) i * (bw + gap);
        g.setColour (suns);
        g.fillRect (x, r.getY(), bw, dot);
        g.setColour (slabs);
        g.fillRect (x, slabTop, bw, r.getBottom() - slabTop);
    }
}

void drawPowerGlyph (juce::Graphics& g, juce::Point<float> c, float rad, juce::Colour colour, float thickness)
{
    juce::Path p;
    p.addCentredArc (c.x, c.y + rad * 0.08f, rad, rad, 0.0f, 0.72f, juce::MathConstants<float>::twoPi - 0.72f, true);
    p.startNewSubPath (c.x, c.y - rad * 1.12f);
    p.lineTo (c.x, c.y - rad * 0.05f);
    g.setColour (colour);
    g.strokePath (p, roundStroke (thickness));
}

void drawGlyph (juce::Graphics& g, Glyph glyph, juce::Rectangle<float> r, juce::Colour colour, float t)
{
    const auto c = r.getCentre();
    const float s = std::min (r.getWidth(), r.getHeight()) * 0.5f;
    juce::Path p;
    switch (glyph)
    {
        case Glyph::width:   // two arrows pushing apart
            p.startNewSubPath (c.x - s, c.y);
            p.lineTo (c.x + s, c.y);
            p.startNewSubPath (c.x - s * 0.5f, c.y - s * 0.5f);
            p.lineTo (c.x - s, c.y);
            p.lineTo (c.x - s * 0.5f, c.y + s * 0.5f);
            p.startNewSubPath (c.x + s * 0.5f, c.y - s * 0.5f);
            p.lineTo (c.x + s, c.y);
            p.lineTo (c.x + s * 0.5f, c.y + s * 0.5f);
            break;
        case Glyph::depth:   // lines receding to a vanishing point
            for (int i = 0; i < 3; ++i)
            {
                const float f = (float) i / 2.0f, half = s * (1.0f - 0.62f * f);
                p.startNewSubPath (c.x - half, c.y + s * (0.75f - 0.75f * f * 1.7f));
                p.lineTo (c.x + half, c.y + s * (0.75f - 0.75f * f * 1.7f));
            }
            break;
        case Glyph::weight:   // a mass bearing down on the ground
            p.addTriangle (c.x - s * 0.8f, c.y - s * 0.75f, c.x + s * 0.8f, c.y - s * 0.75f, c.x, c.y + s * 0.35f);
            p.startNewSubPath (c.x - s, c.y + s * 0.8f);
            p.lineTo (c.x + s, c.y + s * 0.8f);
            break;
        case Glyph::density:   // packed strata
            for (int i = 0; i < 4; ++i)
            {
                const float y = c.y - s * 0.78f + (float) i * s * 0.52f;
                p.startNewSubPath (c.x - s, y);
                p.lineTo (c.x + s, y);
            }
            break;
        case Glyph::air:   // rising
            for (int i = 0; i < 2; ++i)
            {
                const float y = c.y + s * (0.15f + 0.7f * (float) i);
                p.startNewSubPath (c.x - s * 0.8f, y);
                p.lineTo (c.x, y - s * 0.8f);
                p.lineTo (c.x + s * 0.8f, y);
            }
            break;
        case Glyph::motion:   // a wave
            p.startNewSubPath (c.x - s, c.y);
            p.cubicTo (c.x - s * 0.6f, c.y - s * 1.3f, c.x - s * 0.3f, c.y - s * 1.3f, c.x, c.y);
            p.cubicTo (c.x + s * 0.3f, c.y + s * 1.3f, c.x + s * 0.6f, c.y + s * 1.3f, c.x + s, c.y);
            break;
        case Glyph::mix:   // half dry, half wet
        {
            p.addEllipse (c.x - s * 0.85f, c.y - s * 0.85f, s * 1.7f, s * 1.7f);
            juce::Path half;
            half.addPieSegment (c.x - s * 0.85f, c.y - s * 0.85f, s * 1.7f, s * 1.7f, 0.0f, juce::MathConstants<float>::pi, 0.0f);
            g.setColour (colour);
            g.fillPath (half);
            break;
        }
        case Glyph::prev:
            p.startNewSubPath (c.x + s * 0.4f, c.y - s * 0.8f);
            p.lineTo (c.x - s * 0.4f, c.y);
            p.lineTo (c.x + s * 0.4f, c.y + s * 0.8f);
            break;
        case Glyph::next:
            p.startNewSubPath (c.x - s * 0.4f, c.y - s * 0.8f);
            p.lineTo (c.x + s * 0.4f, c.y);
            p.lineTo (c.x - s * 0.4f, c.y + s * 0.8f);
            break;
        case Glyph::undo:
        case Glyph::redo:
        {
            const float dir = glyph == Glyph::undo ? 1.0f : -1.0f;
            p.addCentredArc (c.x, c.y + s * 0.2f, s * 0.8f, s * 0.72f, 0.0f, -dir * juce::MathConstants<float>::halfPi * 1.2f,
                             dir * juce::MathConstants<float>::halfPi, true);
            const juce::Point<float> tip (c.x - dir * s * 0.9f, c.y - s * 0.2f);
            p.startNewSubPath (tip.translated (dir * s * 0.62f, -s * 0.36f));
            p.lineTo (tip);
            p.lineTo (tip.translated (dir * s * 0.62f, s * 0.42f));
            break;
        }
        case Glyph::close:
            p.startNewSubPath (c.x - s * 0.7f, c.y - s * 0.7f);
            p.lineTo (c.x + s * 0.7f, c.y + s * 0.7f);
            p.startNewSubPath (c.x + s * 0.7f, c.y - s * 0.7f);
            p.lineTo (c.x - s * 0.7f, c.y + s * 0.7f);
            break;
        case Glyph::folder:
            p.startNewSubPath (c.x - s, c.y - s * 0.7f);
            p.lineTo (c.x - s * 0.25f, c.y - s * 0.7f);
            p.lineTo (c.x, c.y - s * 0.35f);
            p.lineTo (c.x + s, c.y - s * 0.35f);
            p.lineTo (c.x + s, c.y + s * 0.75f);
            p.lineTo (c.x - s, c.y + s * 0.75f);
            p.closeSubPath();
            break;
        case Glyph::freeze:   // infinity: hold for ever
            p.startNewSubPath (c.x, c.y);
            p.cubicTo (c.x + s * 0.45f, c.y - s * 0.95f, c.x + s * 1.15f, c.y - s * 0.75f, c.x + s * 1.15f, c.y);
            p.cubicTo (c.x + s * 1.15f, c.y + s * 0.75f, c.x + s * 0.45f, c.y + s * 0.95f, c.x, c.y);
            p.cubicTo (c.x - s * 0.45f, c.y - s * 0.95f, c.x - s * 1.15f, c.y - s * 0.75f, c.x - s * 1.15f, c.y);
            p.cubicTo (c.x - s * 1.15f, c.y + s * 0.75f, c.x - s * 0.45f, c.y + s * 0.95f, c.x, c.y);
            break;
        case Glyph::chevron:
            p.startNewSubPath (c.x - s * 0.7f, c.y - s * 0.35f);
            p.lineTo (c.x, c.y + s * 0.35f);
            p.lineTo (c.x + s * 0.7f, c.y - s * 0.35f);
            break;
    }
    g.setColour (colour);
    g.strokePath (p, roundStroke (t));
}

// ------------------------------------------------------------------ LookAndFeel
LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, col::basalt);
    setColour (juce::Label::textColourId, col::bone);
    setColour (juce::TextButton::buttonColourId, col::stone);
    setColour (juce::TextButton::buttonOnColourId, col::sunLo);
    setColour (juce::TextButton::textColourOffId, col::fog);
    setColour (juce::TextButton::textColourOnId, col::bone);
    setColour (juce::ComboBox::backgroundColourId, col::slate);
    setColour (juce::ComboBox::outlineColourId, col::seam);
    setColour (juce::ComboBox::textColourId, col::bone);
    setColour (juce::ComboBox::arrowColourId, col::fog);
    setColour (juce::PopupMenu::backgroundColourId, col::stone);
    setColour (juce::PopupMenu::textColourId, col::bone);
    setColour (juce::PopupMenu::headerTextColourId, col::ash);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::sunLo);
    setColour (juce::PopupMenu::highlightedTextColourId, col::bone);
    setColour (juce::TextEditor::backgroundColourId, col::slate);
    setColour (juce::TextEditor::textColourId, col::bone);
    setColour (juce::TextEditor::outlineColourId, col::seam);
    setColour (juce::TextEditor::focusedOutlineColourId, col::sun);
    setColour (juce::TextEditor::highlightColourId, col::ember.withAlpha (0.55f));
    setColour (juce::TextEditor::highlightedTextColourId, col::bone);
    setColour (juce::CaretComponent::caretColourId, col::sunHi);
    setColour (juce::ScrollBar::thumbColourId, col::ash);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    auto fill = on ? col::sunLo : col::stone;
    if (over && b.isEnabled())
        fill = fill.brighter (0.1f);
    if (down)
        fill = fill.brighter (0.16f);
    fillSlab (g, r, fill, ! on);
    if (on)
    {
        g.setColour (col::sun);
        g.drawRect (r, 1.0f);
        g.fillRect (r.withHeight (2.0f));
    }
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (! b.isEnabled() ? col::ash.withAlpha (0.6f) : b.getToggleState() ? col::sunHi : over ? col::bone : col::fog);
    drawCaps (g, b.getButtonText(), b.getLocalBounds().toFloat().reduced (5.0f, 0.0f));
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return label (std::min (13.5f, (float) h * 0.44f), 0.14f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& cb)
{
    const auto r = juce::Rectangle<int> (0, 0, w, h).toFloat();
    const bool over = cb.isMouseOver (true);
    g.setColour (over ? col::ridge : col::stone);
    g.fillRect (r);
    g.setColour (cb.isPopupActive() ? col::sun : over ? col::ash : col::seam);
    g.drawRect (r, 1.0f);
    drawGlyph (g, Glyph::chevron, juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ (float) w - 12.0f, (float) h * 0.5f }),
               over ? col::bone : col::fog, 1.4f);
}

juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox& cb)
{
    return body (std::min (13.5f, (float) cb.getHeight() * 0.6f), 1);
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& cb, juce::Label& l)
{
    l.setBounds (7, 0, cb.getWidth() - 26, cb.getHeight());
    l.setFont (getComboBoxFont (cb));
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return body (15.0f, 1);
}

void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::stone);
    g.setColour (col::ash.withAlpha (0.7f));
    g.drawRect (0, 0, w, h, 1);
}

void LookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                     bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String&, const juce::Drawable*,
                                     const juce::Colour*)
{
    const auto r = area.toFloat();
    if (isSeparator)
    {
        g.setColour (col::seam);
        g.fillRect (r.withSizeKeepingCentre (r.getWidth() - 16.0f, 1.0f));
        return;
    }
    if (isHighlighted && isActive)
    {
        g.setColour (col::sunLo);
        g.fillRect (r.reduced (1.0f, 0.0f));
        g.setColour (col::sun);
        g.fillRect (r.getX() + 1.0f, r.getY(), 3.0f, r.getHeight());
    }
    if (isTicked)
    {
        g.setColour (col::sun);
        g.fillRect (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ r.getX() + 13.0f, r.getCentreY() }));
    }
    g.setColour (! isActive ? col::ash : isTicked ? col::sunHi : isHighlighted ? col::bone : col::bone.withAlpha (0.86f));
    g.setFont (getPopupMenuFont());
    g.drawText (text, r.withTrimmedLeft (24.0f).withTrimmedRight (hasSubMenu ? 22.0f : 10.0f), juce::Justification::centredLeft, true);
    if (hasSubMenu)
        drawGlyph (g, Glyph::next, juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ r.getRight() - 12.0f, r.getCentreY() }), col::fog, 1.4f);
}

void LookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName)
{
    g.setFont (label (11.0f, 0.22f));
    g.setColour (col::ash.brighter (0.2f));
    drawCaps (g, sectionName.toUpperCase(), area.toFloat().withTrimmedLeft (12.0f), juce::Justification::centredLeft);
}

void LookAndFeel::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int, int& idealWidth, int& idealHeight)
{
    if (isSeparator)
    {
        idealWidth = 60;
        idealHeight = 9;
        return;
    }
    idealHeight = 30;
    idealWidth = juce::roundToInt (stringWidth (getPopupMenuFont(), text)) + 58;
}

juce::Font LookAndFeel::getLabelFont (juce::Label& l)
{
    return l.getFont();
}

void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (col::ink);
    g.fillRect (0, 0, w, h);
}

void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& ed)
{
    g.setColour (ed.hasKeyboardFocus (true) ? col::sun : col::seam);
    g.drawRect (0, 0, w, h, 1);
}

void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart,
                                 int thumbSize, bool over, bool down)
{
    const auto r = vertical ? juce::Rectangle<int> (x + w / 2 - 2, thumbStart, 4, thumbSize) : juce::Rectangle<int> (thumbStart, y + h / 2 - 2, thumbSize, 4);
    g.setColour (down ? col::sun : over ? col::fog : col::ash);
    g.fillRect (r);
}

void LookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging)
{
    g.setColour (dragging ? col::sun : over ? col::fog : col::ash.withAlpha (0.8f));
    for (float f : { 0.35f, 0.65f })
        g.drawLine ((float) w * f, (float) h - 2.0f, (float) w - 2.0f, (float) h * f, 1.3f);
}
} // namespace colossus::ui
