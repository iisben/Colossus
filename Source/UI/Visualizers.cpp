#include "Visualizers.h"

namespace colossus::ui
{
// ---------------------------------------------------------------- Vectorscope
void Vectorscope::tick()
{
    const int n = meters.scope.pop (popL.data(), popR.data(), (int) popL.size());
    float pk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float x = (popR[(size_t) i] - popL[(size_t) i]) * 0.70710678f;
        const float y = (popL[(size_t) i] + popR[(size_t) i]) * 0.70710678f;
        pk = std::max (pk, std::sqrt (x * x + y * y));
        if (i >= n - kPoints)
        {
            pts[(size_t) head] = { x, y };
            head = (head + 1) % kPoints;
            count = std::min (count + 1, kPoints);
        }
    }
    if (n > 0 && pk > 1.0e-5f)
    {
        const float target = juce::jlimit (1.0f, 24.0f, 0.85f / pk);
        zoom += (target - zoom) * (target < zoom ? 0.4f : 0.04f);
    }
    else
        count = std::max (0, count - kPoints / 10);
    repaint();
}

void Vectorscope::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const auto c = r.getCentre();
    const float rad = std::min (r.getWidth(), r.getHeight()) * 0.5f - 8.0f;

    juce::ColourGradient bg (col::bg2.withAlpha (0.6f), c.x, c.y, col::bg0.withAlpha (0.0f), c.x + rad, c.y, true);
    g.setGradientFill (bg);
    g.fillEllipse (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad);
    g.setColour (col::line);
    g.drawEllipse (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad, 1.0f);
    g.setColour (col::line.withAlpha (0.55f));
    g.drawEllipse (c.x - rad * 0.5f, c.y - rad * 0.5f, rad, rad, 0.8f);
    const float pi = juce::MathConstants<float>::pi;
    for (float a : { 0.0f, 0.25f * pi, -0.25f * pi, 0.5f * pi })
        g.drawLine ({ c.getPointOnCircumference (rad, a), c.getPointOnCircumference (rad, a + pi) }, 0.8f);

    g.setFont (font (9.5f, 2, 0.1f));
    g.setColour (col::faint.brighter (0.3f));
    auto label = [&] (const char* t, float a) {
        g.drawText (t, juce::Rectangle<float> (16.0f, 12.0f).withCentre (c.getPointOnCircumference (rad + 1.0f, a).translated (0.0f, 0.0f)),
                    juce::Justification::centred, false);
    };
    label ("M", 0.0f);
    label ("L", -0.25f * pi);
    label ("R", 0.25f * pi);

    juce::RectangleList<float> buckets[4];
    for (int k = 0; k < count; ++k)
    {
        const auto p = pts[(size_t) ((head - count + k + kPoints) % kPoints)];
        float x = p.x * zoom, y = p.y * zoom;
        const float m = std::sqrt (x * x + y * y);
        if (m > 0.98f)
        {
            x *= 0.98f / m;
            y *= 0.98f / m;
        }
        const int b = std::min (3, (k * 4) / std::max (1, count));
        buckets[b].addWithoutMerging ({ c.x + x * rad - 0.8f, c.y - y * rad - 0.8f, 1.7f, 1.7f });
    }
    const float alpha[4] = { 0.10f, 0.22f, 0.42f, 0.85f };
    for (int b = 0; b < 4; ++b)
    {
        g.setColour (col::accent.interpolatedWith (col::accentHi, (float) b / 3.0f).withAlpha (alpha[b]));
        g.fillRectList (buckets[b]);
    }
}

// ----------------------------------------------------------- CorrelationMeter
void CorrelationMeter::tick()
{
    const float v = meters.correlation.load (std::memory_order_relaxed);
    shown += (v - shown) * 0.25f;
    low = std::min (shown, low + 0.006f);
    repaint();
}

void CorrelationMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto labels = r.removeFromBottom (12.0f);
    auto readout = r.removeFromRight (44.0f);
    const auto bar = r.withSizeKeepingCentre (r.getWidth(), 8.0f);
    g.setColour (col::bg3);
    g.fillRoundedRectangle (bar, 4.0f);
    const float cx = bar.getCentreX();
    const float x = bar.getX() + (shown + 1.0f) * 0.5f * bar.getWidth();
    g.setColour (shown >= 0.0f ? col::accent : col::alarm);
    g.fillRoundedRectangle (juce::Rectangle<float> (std::min (cx, x), bar.getY(), std::abs (x - cx), bar.getHeight()), 3.0f);
    g.setColour (col::text);
    g.fillRect (juce::Rectangle<float> (2.0f, bar.getHeight() + 6.0f).withCentre ({ x, bar.getCentreY() }));
    const float lx = bar.getX() + (low + 1.0f) * 0.5f * bar.getWidth();
    g.setColour (low < 0.0f ? col::alarm : col::dim);
    g.fillRect (juce::Rectangle<float> (1.0f, bar.getHeight() + 2.0f).withCentre ({ lx, bar.getCentreY() }));
    g.setColour (col::line.brighter (0.3f));
    g.fillRect (juce::Rectangle<float> (1.0f, bar.getHeight()).withCentre ({ cx, bar.getCentreY() }));

    g.setFont (font (9.5f, 1));
    g.setColour (col::faint.brighter (0.3f));
    g.drawText ("-1", labels.withWidth (20.0f), juce::Justification::centredLeft, false);
    g.drawText ("0", labels.withX (cx - 10.0f).withWidth (20.0f), juce::Justification::centred, false);
    g.drawText ("+1", labels.withX (bar.getRight() - 20.0f).withWidth (20.0f), juce::Justification::centredRight, false);
    g.setFont (font (12.0f, 2));
    g.setColour (shown < 0.0f ? col::alarm : col::text);
    g.drawText ((shown >= 0.0f ? "+" : "") + juce::String (shown, 2), readout, juce::Justification::centredRight, false);
}

// ---------------------------------------------------------------- LevelMeters
void LevelMeters::tick()
{
    const float pk[4] = { meters.inPeak[0].load(), meters.inPeak[1].load(), meters.outPeak[0].load(), meters.outPeak[1].load() };
    const float rm[4] = { meters.inRms[0].load(), meters.inRms[1].load(), meters.outRms[0].load(), meters.outRms[1].load() };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = bars[i];
        const float dp = juce::Decibels::gainToDecibels (pk[i], -100.0f);
        const float dr = juce::Decibels::gainToDecibels (rm[i], -100.0f);
        b.peak = std::max (dp, b.peak - 1.3f);
        b.rms += (dr - b.rms) * 0.3f;
        if (dp >= b.hold)
        {
            b.hold = dp;
            b.holdTicks = 45;
        }
        else if (--b.holdTicks <= 0)
            b.hold -= 0.9f;
        b.clipTicks = pk[i] >= 0.999f ? 60 : std::max (0, b.clipTicks - 1);
    }
    agDb += (meters.autoGainDb.load() - agDb) * 0.3f;
    limDb += (meters.limiterGainDb.load() - limDb) * 0.3f;
    repaint();
}

void LevelMeters::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto footer = r.removeFromBottom (16.0f);
    auto scale = r.removeFromBottom (12.0f);
    auto names = r.removeFromLeft (30.0f);
    constexpr float lo = -60.0f, hi = 6.0f;
    auto xOf = [&] (float db) { return r.getX() + (juce::jlimit (lo, hi, db) - lo) / (hi - lo) * r.getWidth(); };
    const float rowH = r.getHeight() / 4.0f;

    g.setFont (font (9.5f, 2, 0.15f));
    for (int i = 0; i < 4; ++i)
    {
        const auto row = juce::Rectangle<float> (r.getX(), r.getY() + rowH * (float) i, r.getWidth(), rowH);
        const auto bar = row.withSizeKeepingCentre (row.getWidth(), std::min (7.0f, rowH - 3.0f));
        if (i % 2 == 0)
        {
            g.setColour (col::dim);
            g.drawText (i == 0 ? "IN" : "OUT", names.withY (row.getY()).withHeight (rowH * 2.0f), juce::Justification::centredLeft, false);
        }
        g.setColour (col::bg3);
        g.fillRoundedRectangle (bar, 2.0f);
        const auto& b = bars[i];
        g.setColour (col::accent.withAlpha (0.35f));
        g.fillRoundedRectangle (bar.withRight (xOf (b.peak)), 2.0f);
        juce::ColourGradient grad (col::accentLo.brighter (0.4f), bar.getX(), 0.0f, col::accent, xOf (0.0f), 0.0f, false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bar.withRight (xOf (b.rms)), 2.0f);
        g.setColour (col::text.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float> (1.5f, bar.getHeight() + 2.0f).withCentre ({ xOf (b.hold), bar.getCentreY() }));
        if (b.clipTicks > 0)
        {
            g.setColour (col::alarm);
            g.fillRoundedRectangle (juce::Rectangle<float> (5.0f, bar.getHeight()).withCentre ({ bar.getRight() + 5.0f, bar.getCentreY() }), 1.0f);
        }
    }
    g.setFont (font (9.0f, 1));
    g.setColour (col::faint.brighter (0.3f));
    for (float d : { -48.0f, -24.0f, -12.0f, -6.0f, 0.0f })
        g.drawText (juce::String ((int) d), juce::Rectangle<float> (28.0f, 12.0f).withCentre ({ xOf (d), scale.getCentreY() }), juce::Justification::centred, false);
    g.setColour (col::line.brighter (0.2f));
    g.fillRect (juce::Rectangle<float> (1.0f, r.getHeight()).withPosition (xOf (0.0f), r.getY()));

    g.setFont (font (10.0f, 2, 0.12f));
    auto left = footer.removeFromLeft (footer.getWidth() * 0.5f);
    g.setColour (col::dim);
    g.drawText ("AUTO-GAIN " + juce::String (agDb, 1) + " dB", left, juce::Justification::centredLeft, false);
    g.setColour (limDb < -0.5f ? col::accentHi : col::dim);
    g.drawText ("LIMITER " + juce::String (limDb, 1) + " dB", footer, juce::Justification::centredRight, false);
}

// --------------------------------------------------------------- SpectrumView
SpectrumView::SpectrumView (Meters& m, std::function<double()> sampleRate)
    : meters (m), rate (std::move (sampleRate)), ring ((size_t) kSize, 0.0f), work ((size_t) (2 * kSize), 0.0f), window ((size_t) kSize, 0.0f)
{
    juce::dsp::WindowingFunction<float>::fillWindowingTables (window.data(), (size_t) kSize, juce::dsp::WindowingFunction<float>::hann, false);
    db.fill (kBottomDb);
}

void SpectrumView::tick()
{
    const int n = meters.spectrum.pop (popL.data(), popR.data(), (int) popL.size());
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) writePos] = 0.5f * (popL[(size_t) i] + popR[(size_t) i]);
        writePos = (writePos + 1) & (kSize - 1);
    }
    if (n == 0)
    {
        for (auto& d : db)
            d = std::max (kBottomDb, d - 1.5f);
        repaint();
        return;
    }
    for (int i = 0; i < kSize; ++i)
        work[(size_t) i] = ring[(size_t) ((writePos + i) & (kSize - 1))] * window[(size_t) i];
    std::fill (work.begin() + kSize, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);

    const double fs = std::max (8000.0, rate());
    const float norm = 4.0f / (float) kSize;   // Hann coherent gain 0.5, one-sided
    for (int k = 0; k < kBins; ++k)
    {
        const double f0 = 20.0 * std::pow (1000.0, (double) k / kBins), f1 = 20.0 * std::pow (1000.0, (double) (k + 1) / kBins);
        const double fc = std::sqrt (f0 * f1);
        const double b0 = f0 / fs * kSize, b1 = f1 / fs * kSize;
        float mag = 0.0f;
        if (b1 - b0 < 1.0)
        {
            const double b = juce::jlimit (0.0, (double) (kSize / 2 - 1), fc / fs * kSize);
            const int i0 = (int) b;
            const float t = (float) (b - i0);
            mag = work[(size_t) i0] + t * (work[(size_t) i0 + 1] - work[(size_t) i0]);
        }
        else
            for (int b = (int) b0; b < std::min ((int) b1 + 1, kSize / 2); ++b)
                mag = std::max (mag, work[(size_t) b]);
        const float d = juce::Decibels::gainToDecibels (mag * norm, -140.0f) + 4.5f * (float) std::log2 (fc / 1000.0);
        auto& s = db[(size_t) k];
        s += (d - s) * (d > s ? 0.55f : 0.12f);
    }
    repaint();
}

void SpectrumView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    auto xOf = [&] (double f) { return r.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * r.getWidth(); };
    auto yOf = [&] (float d) { return r.getY() + (kTopDb - juce::jlimit (kBottomDb, kTopDb, d)) / (kTopDb - kBottomDb) * r.getHeight(); };

    g.setColour (col::line.withAlpha (0.6f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        g.fillRect (juce::Rectangle<float> (1.0f, r.getHeight()).withPosition (xOf (f), r.getY()));
    for (float d : { -24.0f, -48.0f, -72.0f })
        g.fillRect (juce::Rectangle<float> (r.getWidth(), 1.0f).withPosition (r.getX(), yOf (d)));
    g.setFont (font (9.0f, 1));
    g.setColour (col::faint.brighter (0.3f));
    for (auto [f, t] : { std::pair<double, const char*> { 100.0, "100" }, { 1000.0, "1k" }, { 10000.0, "10k" } })
        g.drawText (t, juce::Rectangle<float> (30.0f, 11.0f).withPosition (xOf (f) + 3.0f, r.getBottom() - 12.0f), juce::Justification::centredLeft, false);

    juce::Path line;
    for (int k = 0; k < kBins; ++k)
    {
        const float x = r.getX() + ((float) k + 0.5f) / (float) kBins * r.getWidth();
        const float y = yOf (db[(size_t) k]);
        if (k == 0)
            line.startNewSubPath (r.getX(), y);
        line.lineTo (x, y);
    }
    line.lineTo (r.getRight(), yOf (db[(size_t) kBins - 1]));
    juce::Path fill (line);
    fill.lineTo (r.getRight(), r.getBottom());
    fill.lineTo (r.getX(), r.getBottom());
    fill.closeSubPath();
    juce::ColourGradient grad (col::accent.withAlpha (0.38f), 0.0f, r.getY(), col::accent.withAlpha (0.02f), 0.0f, r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillPath (fill);
    g.setColour (col::accentHi.withAlpha (0.9f));
    g.strokePath (line, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved));
}
} // namespace colossus::ui
