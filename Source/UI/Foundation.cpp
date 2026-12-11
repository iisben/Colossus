#include "Foundation.h"
#include "PluginProcessor.h"

namespace colossus::ui
{
namespace
{
constexpr int kStoneY = 10, kStoneH = 52, kStatusY = 70;
constexpr int kHomeW = 128, kModuleW = 120, kModW = 96, kGroupGap = 12, kChainGap = 8;
constexpr float kPowerZone = 30.0f;

juce::Rectangle<int> statusArea()
{
    return { 0, kStatusY, lay::W, lay::footH - kStatusY };
}
} // namespace

class Foundation::Stone final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Stone (Foundation& f, int moduleIndex) : owner (f), module (moduleIndex)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        if (module < 0)
        {
            setTitle ("Monument");
            setTooltip ("MONUMENT  |  the main view: SIZE, the six macros, the mix and every meter");
            return;
        }
        const auto& d = modules()[(size_t) module];
        setTitle (d.name);
        setTooltip (module == kModPage
                        ? juce::String ("MOD  |  ") + d.tagline + "  |  runs while MOTION is on"
                        : juce::String (d.index) + " " + d.name + "  |  " + d.tagline + "  |  click to open its page, click the power mark to switch it");
    }

    bool hasPower() const noexcept { return module >= 0 && module < kModPage; }

    void refresh (bool nowOn, bool nowMacro, float nowFlash, bool nowSelected)
    {
        if (nowOn == on && nowMacro == byMacro && nowSelected == selected && std::abs (nowFlash - flash) < 0.01f)
            return;
        on = nowOn;
        byMacro = nowMacro;
        flash = nowFlash;
        selected = nowSelected;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool live = on || byMacro;
        auto fill = selected ? col::ridge : col::stone;
        if (hover)
            fill = fill.brighter (0.07f);
        fillSlab (g, r, fill);
        if (flash > 0.02f)
        {
            g.setColour (col::sun.withAlpha (0.4f * flash));
            g.fillRect (r.reduced (1.0f));
        }

        // the mark on the left: power for a module, the twin slabs for home, a wave for MOD
        const auto zone = r.withWidth (kPowerZone);
        const auto centre = zone.getCentre();
        if (hasPower())
        {
            if (on)
            {
                g.setColour (col::sunLo);
                g.fillRect (zone.reduced (1.0f));
                g.setColour (col::sun.withAlpha (0.2f));
                g.fillEllipse (juce::Rectangle<float> (26.0f, 26.0f).withCentre (centre));
            }
            else if (overPower)
            {
                g.setColour (col::ridge.brighter (0.1f));
                g.fillRect (zone.reduced (1.0f));
            }
            drawPowerGlyph (g, centre, 7.0f, on ? col::sunHi : byMacro ? col::sun.withAlpha (0.8f) : overPower ? col::bone : col::ash,
                            on ? 2.0f : 1.6f);
        }
        else if (module < 0)
            drawMark (g, juce::Rectangle<float> (13.0f, 24.0f).withCentre (centre), selected ? col::bone : col::fog, col::sun);
        else
            drawGlyph (g, Glyph::motion, juce::Rectangle<float> (14.0f, 14.0f).withCentre (centre), live ? col::sun : col::ash, 1.6f);
        g.setColour (col::seam);
        g.fillRect (zone.getRight(), r.getY() + 1.0f, 1.0f, r.getHeight() - 2.0f);

        const float tx = kPowerZone + 9.0f, tw = r.getWidth() - tx - 5.0f;
        g.setFont (label (10.5f, 0.1f));
        g.setColour (col::ash.brighter (0.3f));
        drawCaps (g, module < 0 ? "00" : module == kModPage ? "LFO / ENV" : modules()[(size_t) module].index, { tx, 9.0f, tw, 13.0f },
                  juce::Justification::centredLeft);
        if (hasPower() && byMacro && ! on)
        {
            g.setColour (col::sun.withAlpha (0.9f));
            drawCaps (g, "MACRO", { tx, 9.0f, tw, 13.0f }, juce::Justification::centredRight);
        }
        g.setFont (label (13.0f, 0.06f));
        g.setColour (selected ? col::sunHi : live || module < 0 ? col::bone : col::fog);
        drawCaps (g, module < 0 ? "MONUMENT" : modules()[(size_t) module].name, { tx, 24.0f, tw + 4.0f, 19.0f }, juce::Justification::centredLeft);

        if (selected)
        {
            g.setColour (col::sun);
            g.fillRect (r.withHeight (3.0f));
        }
    }

    void mouseEnter (const juce::MouseEvent& e) override
    {
        hover = true;
        mouseMove (e);
        repaint();
    }
    void mouseExit (const juce::MouseEvent&) override
    {
        hover = overPower = false;
        repaint();
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool over = hasPower() && e.position.x < kPowerZone;
        if (over != overPower)
        {
            overPower = over;
            repaint();
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition()) || e.mods.isPopupMenu())
            return;
        if (hasPower() && e.position.x < kPowerZone)
        {
            if (auto* p = owner.proc.apvts.getParameter (spec (modules()[(size_t) module].power).key))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
                p->endChangeGesture();
            }
        }
        else if (owner.onSelect)
            owner.onSelect (module);
    }

private:
    Foundation& owner;
    int module;
    bool on = false, byMacro = false, selected = false, hover = false, overPower = false;
    float flash = 0.0f;
};

Foundation::Foundation (ColossusAudioProcessor& p, Telemetry& t) : proc (p), tel (t)
{
    setOpaque (true);
    for (int module = -1; module < kNumModules; ++module)
    {
        stones.push_back (std::make_unique<Stone> (*this, module));
        addAndMakeVisible (*stones.back());
    }
}

Foundation::~Foundation() = default;

void Foundation::resized()
{
    int x = lay::edge;
    stones[0]->setBounds (x, kStoneY, kHomeW, kStoneH);
    x += kHomeW + kGroupGap;
    for (int i = 0; i < kModPage; ++i)
    {
        stones[(size_t) i + 1]->setBounds (x, kStoneY, kModuleW, kStoneH);
        x += kModuleW + (i + 1 < kModPage ? kChainGap : kGroupGap);
    }
    stones.back()->setBounds (x, kStoneY, kModW, kStoneH);
}

void Foundation::setCurrent (int view)
{
    current = view;
    tick();
}

void Foundation::setHint (const juce::String& h)
{
    if (h == hint)
        return;
    hint = h;
    repaint (statusArea());
}

void Foundation::tick()
{
    for (size_t i = 0; i < stones.size(); ++i)
    {
        const int module = (int) i - 1;
        const bool on = module >= 0 && moduleOn (proc.apvts, module);
        const bool macro = module >= 0 && moduleByMacro (proc.apvts, module);
        stones[i]->refresh (on, macro, module == 7 && on ? tel.hitGlow : 0.0f, module == current);
    }

    const double fs = proc.getSampleRate();
    juce::String v;
    if (fs > 0.0)
    {
        const double khz = fs / 1000.0;
        v << "LATENCY " << juce::String (1000.0 * proc.getLatencySamples() / fs, 1) << " ms|"
          << (khz == std::round (khz) ? juce::String (juce::roundToInt (khz)) : juce::String (khz, 1)) << " kHz|";
    }
    v << "COLOSSUS 01  v" << COLOSSUS_VERSION_STRING << "|iisben";
    if (v != vitals)
    {
        vitals = v;
        repaint (statusArea());
    }
}

void Foundation::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    juce::ColourGradient bed (juce::Colour (0xff0f0f11), 0.0f, 0.0f, col::ink, 0.0f, r.getBottom(), false);
    g.setGradientFill (bed);
    g.fillRect (r);
    g.setColour (col::seam);
    g.fillRect (0.0f, 0.0f, r.getWidth(), 1.0f);

    // the chain runs left to right
    for (int i = 1; i < kModPage; ++i)
    {
        const auto& s = *stones[(size_t) i];
        drawGlyph (g, Glyph::next, juce::Rectangle<float> (5.0f, 9.0f).withCentre ({ (float) s.getRight() + (float) kChainGap * 0.5f, (float) s.getBounds().getCentreY() }),
                   col::ash, 1.2f);
    }

    // status line
    const float y = (float) kStatusY + 4.0f, h = 22.0f, right = r.getWidth() - (float) lay::edge;
    g.setColour (col::seam.withAlpha (0.6f));
    g.fillRect ((float) lay::edge, (float) kStatusY, r.getWidth() - 2.0f * (float) lay::edge, 1.0f);

    auto dot = [&] (float x) {
        g.setColour (col::ash.withAlpha (0.8f));
        g.fillRect (x - 1.5f, y + h * 0.5f - 1.5f, 3.0f, 3.0f);
    };

    // vital signs, right-aligned
    float vx = right;
    {
        const auto parts = juce::StringArray::fromTokens (vitals, "|", "");
        const auto font = label (11.0f, 0.14f);
        g.setFont (font);
        for (int i = parts.size(); --i >= 0;)
        {
            const float w = stringWidth (font, parts[i]) + 2.0f;
            g.setColour (i == parts.size() - 1 ? col::sun : col::ash.brighter (0.35f));
            drawCaps (g, parts[i], { vx - w, y, w, h }, juce::Justification::centredRight);
            vx -= w;
            if (i > 0)
            {
                dot (vx - 10.0f);
                vx -= 20.0f;
            }
        }
    }

    // what is under the pointer
    const juce::String text = hint.isNotEmpty() ? hint
                                                : juce::String ("COLOSSUS 01  |  Drag the monument to set SIZE, raise the pillars to shape it  |  "
                                                                "The stones are the signal chain: click one to open its page");
    auto parts = juce::StringArray::fromTokens (text, "|", "");
    parts.trim();
    float x = (float) lay::edge;
    const float limit = vx - 28.0f;
    for (int i = 0; i < parts.size(); ++i)
    {
        if (i > 0)
        {
            if (limit - x < 60.0f)
                break;
            dot (x + 11.0f);
            x += 22.0f;
        }
        const auto font = i == 0 ? label (12.5f, 0.16f) : body (13.0f, 1);
        const auto part = i == 0 ? parts[i].toUpperCase() : parts[i];
        const float w = std::min (stringWidth (font, part) + 3.0f, limit - x);
        g.setFont (font);
        g.setColour (i == 0 ? (hint.isNotEmpty() ? col::sun : col::fog) : i == 1 ? col::bone.withAlpha (0.92f) : col::fog);
        if (i == 0)
            drawCaps (g, part, { x, y, w, h }, juce::Justification::centredLeft);
        else
            g.drawText (part, juce::Rectangle<float> (x, y, w, h), juce::Justification::centredLeft, true);
        x += w;
    }
}
} // namespace colossus::ui
