#include "Gauges.h"

namespace colossus::ui
{
namespace
{
constexpr float kTop = (float) lay::pillarTop, kGround = (float) lay::ground, kTravel = kGround - kTop;
constexpr float kBarW = 18.0f;
}

// ----------------------------------------------------------------- LevelColumn
LevelColumn::LevelColumn (APVTS& s, UndoHistory& history, Telemetry& t, bool out) : tel (t), output (out), trim (s, out ? P::outGain : P::inTrim)
{
    trim.history = &history;
    setOpaque (true);
    setTooltip (out ? "OUTPUT  |  bar = peak, bright core = RMS, line = peak hold, top box = clip  |  the red block is limiter gain "
                      "reduction (GR), AG is the auto-gain correction"
                    : "INPUT  |  bar = peak, bright core = RMS, line = peak hold, top box = clip  |  measured after the input trim");
    trim.setTooltip (out ? "OUTPUT GAIN  |  -24 to +12 dB, after the dry / wet mix  |  drag up or down, Shift = fine, double-click resets"
                         : "INPUT TRIM  |  -24 to +24 dB, before everything  |  drag up or down, Shift = fine, double-click resets");
    addAndMakeVisible (trim);
}

float LevelColumn::position (float dB) noexcept
{
    return std::pow (juce::jlimit (0.0f, 1.0f, (dB + 60.0f) / 60.0f), 1.5f);   // the top 24 dB get half the height
}

void LevelColumn::resized()
{
    trim.setBounds (output ? 20 : 0, lay::ground + 12, 48, 24);
}

void LevelColumn::tick()
{
    if (tel.levelStamp == shown)
        return;
    shown = tel.levelStamp;
    repaint (0, 0, getWidth(), lay::ground + 2);
    if (output)
        repaint (0, lay::ground + 56, getWidth(), 34);
}

void LevelColumn::paint (juce::Graphics& g)
{
    // the site runs behind the column in every view: sky, ground line, bedrock, grain
    const float scale = juce::jlimit (0.5f, 2.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! backdrop.isValid() || backdropScale != scale)
    {
        backdropScale = scale;
        backdrop = juce::Image (juce::Image::RGB, juce::roundToInt (std::ceil ((float) getWidth() * scale)),
                                juce::roundToInt (std::ceil ((float) getHeight() * scale)), false);
        juce::Graphics ig (backdrop);
        ig.addTransform (juce::AffineTransform::scale (scale));
        paintSite (ig, juce::Rectangle<float> ((float) -getX(), 0.0f, (float) lay::W, (float) lay::siteH));
        ig.setTiledImageFill (grain(), -getX(), 0, 0.028f);
        ig.fillRect (getLocalBounds());
    }
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImageTransformed (backdrop, juce::AffineTransform::scale (1.0f / scale));

    const float bx[2] = { output ? 28.0f : 0.0f, output ? 50.0f : 22.0f };
    const auto* bars = output ? tel.levels.out : tel.levels.in;

    // scale, on the side facing the monument
    g.setFont (label (10.5f));
    for (int dB : { 0, -6, -12, -24, -36, -48 })
    {
        const float y = std::round (kGround - position ((float) dB) * kTravel);
        g.setColour (col::ash);
        g.fillRect (output ? 21.0f : 43.0f, y, 4.0f, 1.0f);
        g.setColour (col::ash.brighter (0.3f));
        if (output)
            drawCaps (g, juce::String (-dB), { 0.0f, y - 6.0f, 18.0f, 13.0f }, juce::Justification::centredRight);
        else
            drawCaps (g, juce::String (-dB), { 50.0f, y - 6.0f, 18.0f, 13.0f }, juce::Justification::centredLeft);
    }

    for (int c = 0; c < 2; ++c)
    {
        const auto& b = bars[c];
        const juce::Rectangle<float> track (bx[c], kTop, kBarW, kTravel);
        g.setColour (col::ink);
        g.fillRect (track);

        // peak: stone that heats up towards the ceiling
        juce::ColourGradient heat (col::alarm, 0.0f, kTop, col::ash.withAlpha (0.7f), 0.0f, kGround, false);
        heat.addColour (1.0 - (double) position (-1.5f), col::alarm);
        heat.addColour (1.0 - (double) position (-4.0f), col::sun);
        heat.addColour (1.0 - (double) position (-15.0f), col::fog.withAlpha (0.8f));
        g.setGradientFill (heat);
        g.fillRect (track.withTop (kGround - position (b.peak) * kTravel));
        // RMS: the bright core
        g.setColour (col::bone);
        g.fillRect (track.withTop (kGround - position (b.rms) * kTravel).reduced (5.0f, 0.0f));
        if (b.hold > -59.0f)
        {
            g.setColour (b.hold > -1.0f ? col::alarm : col::bone);
            g.fillRect (bx[c], std::round (kGround - position (b.hold) * kTravel) - 1.0f, kBarW, 2.0f);
        }
        g.setColour (col::seam);
        g.drawRect (track, 1.0f);

        const juce::Rectangle<float> clip (bx[c], kTop - 9.0f, kBarW, 6.0f);
        g.setColour (b.clipTicks > 0 ? col::alarm : col::stone);
        g.fillRect (clip);
        g.setColour (b.clipTicks > 0 ? col::alarm : col::seam);
        g.drawRect (clip, 1.0f);

        g.setFont (label (10.5f));
        g.setColour (col::ash.brighter (0.3f));
        drawCaps (g, c == 0 ? "L" : "R", { bx[c], kTop - 25.0f, kBarW, 13.0f });
    }

    // the limiter takes this much off the top
    const float reduction = output ? std::max (0.0f, -tel.levels.limiterDb) : 0.0f;
    if (reduction > 0.05f)
    {
        const float y = kGround - position (-reduction) * kTravel;
        const juce::Rectangle<float> block (bx[0], kTop, bx[1] + kBarW - bx[0], std::max (2.0f, y - kTop));
        g.setColour (col::alarm.withAlpha (0.42f));
        g.fillRect (block);
        g.setColour (col::alarm);
        g.fillRect (block.withTop (block.getBottom() - 2.0f));
    }

    // plinth caption, on the pillars' lines
    const auto caption = juce::Rectangle<float> (output ? 20.0f : 0.0f, kGround + 39.0f, 48.0f, 18.0f);
    g.setFont (label (14.0f, 0.2f));
    g.setColour (col::bone.withAlpha (0.88f));
    drawCaps (g, output ? "OUT" : "IN", caption);
    g.setFont (body (11.0f, 1));
    g.setColour (col::ash.brighter (0.25f));
    if (! output)
    {
        g.drawText ("trim dB", caption.translated (0.0f, 18.0f).withHeight (14.0f), juce::Justification::centred, false);
        return;
    }
    g.setFont (label (11.0f, 0.06f));
    const float ag = tel.levels.autoGainDb;
    g.setColour (col::ash.brighter (0.3f));
    drawCaps (g, "AG", { 0.0f, kGround + 58.0f, 20.0f, 14.0f }, juce::Justification::centredLeft);
    drawCaps (g, "GR", { 0.0f, kGround + 73.0f, 20.0f, 14.0f }, juce::Justification::centredLeft);
    g.setColour (col::bone.withAlpha (0.9f));
    drawCaps (g, (ag > 0.049f ? "+" : "") + juce::String (ag, 1), { 20.0f, kGround + 58.0f, 48.0f, 14.0f }, juce::Justification::centredRight);
    g.setColour (reduction > 0.05f ? col::alarm : col::bone.withAlpha (0.9f));
    drawCaps (g, juce::String (-reduction, 1), { 20.0f, kGround + 73.0f, 48.0f, 14.0f }, juce::Justification::centredRight);
}

// ------------------------------------------------------------------- MiniScope
void MiniScope::tick()
{
    if (tel.scopeStamp != shown)
    {
        shown = tel.scopeStamp;
        repaint();
    }
}

MiniScope::MiniScope (Telemetry& t) : tel (t)
{
    setTooltip ("OUTPUT  |  the stereo field (up = mono, a fan = wide, red = out of phase), the spectrum and the correlation, as on the monument");
}

void MiniScope::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float base = r.getBottom() - 14.0f;

    // stereo field
    const float radius = std::min (base - r.getY() - 2.0f, 40.0f);
    const juce::Point<float> c (r.getX() + radius + 2.0f, base);
    auto polar = [c] (float angle, float rad) { return juce::Point<float> (c.x + std::sin (angle) * rad, c.y - std::cos (angle) * rad); };
    juce::Path rim;
    rim.addCentredArc (c.x, c.y, radius, radius, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.setColour (col::ash.withAlpha (0.7f));
    g.strokePath (rim, juce::PathStrokeType (1.0f));
    juce::Path rays, sideRays;
    const float half = juce::degreesToRadians (1.2f);
    for (int k = 0; k < FieldModel::kRays; ++k)
    {
        const float v = tel.field.rays[(size_t) k];
        if (v < 0.02f)
            continue;
        const float a = FieldModel::angleOf (k), tip = 5.0f + (radius - 7.0f) * v;
        auto& dest = std::abs (a) > juce::MathConstants<float>::pi * 0.25f + 0.03f ? sideRays : rays;
        dest.startNewSubPath (polar (a - half, 4.0f));
        dest.lineTo (polar (a - half, tip));
        dest.lineTo (polar (a + half, tip));
        dest.lineTo (polar (a + half, 4.0f));
        dest.closeSubPath();
    }
    g.setColour (col::sun);
    g.fillPath (rays);
    // as on the monument: the wide rays only turn red when the output really is out of phase
    g.setColour (col::ember.interpolatedWith (col::alarm, smoothstep (0.0f, -0.25f, tel.field.correlation)));
    g.fillPath (sideRays);
    juce::Path sun;
    sun.addPieSegment (c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, 0.0f);
    g.setColour (col::sunHi);
    g.fillPath (sun);

    // spectrum
    const float x0 = c.x + radius + 16.0f, x1 = r.getRight(), h = base - r.getY() - 2.0f;
    juce::Path fill, crest;
    fill.startNewSubPath (x0, base);
    for (int k = 0; k < SpectrumModel::kBins; k += 2)
    {
        const float x = x0 + ((float) k + 1.0f) / (float) SpectrumModel::kBins * (x1 - x0);
        const float y = base - SpectrumModel::norm (std::max (tel.spectrum.db[(size_t) k], tel.spectrum.db[(size_t) k + 1])) * h;
        fill.lineTo (x, y);
        if (k == 0)
            crest.startNewSubPath (x, y);
        else
            crest.lineTo (x, y);
    }
    fill.lineTo (x1, base);
    fill.closeSubPath();
    juce::ColourGradient stone (juce::Colour (0xff2a2826), 0.0f, r.getY(), col::ink, 0.0f, base, false);
    g.setGradientFill (stone);
    g.fillPath (fill);
    g.setColour (col::bone.withAlpha (0.92f));
    g.strokePath (crest, juce::PathStrokeType (1.2f));

    // shared ground line
    g.setColour (col::fog.withAlpha (0.6f));
    g.fillRect (r.getX(), base, r.getWidth(), 1.0f);

    // correlation under the field, frequency range under the spectrum
    const float corr = juce::jlimit (-1.0f, 1.0f, tel.field.correlation);
    g.setFont (label (10.5f, 0.08f));
    g.setColour (corr < 0.0f ? col::alarm : col::fog);
    drawCaps (g, "CORR " + juce::String (corr < 0.0f ? "-" : "+") + juce::String (std::abs (corr), 2), { r.getX(), base + 2.0f, radius * 2.0f + 4.0f, 12.0f });
    g.setColour (col::ash.brighter (0.3f));
    drawCaps (g, "20", { x0, base + 2.0f, 30.0f, 12.0f }, juce::Justification::centredLeft);
    drawCaps (g, "1k", { x0 + (x1 - x0) * SpectrumModel::positionOf (1000.0) - 15.0f, base + 2.0f, 30.0f, 12.0f });
    drawCaps (g, "20k", { x1 - 30.0f, base + 2.0f, 30.0f, 12.0f }, juce::Justification::centredRight);
}
} // namespace colossus::ui
