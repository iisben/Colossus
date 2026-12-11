#include "Monument.h"
#include <cstring>
#include "Modules.h"
#include "Params/ParamLayout.h"
#include "PluginProcessor.h"

namespace colossus::ui
{
namespace
{
constexpr float gy = (float) lay::ground;                                   // the ground line
constexpr float sx0 = (float) lay::stageX, sx1 = (float) (lay::stageX + lay::stageW);
constexpr float cx = (sx0 + sx1) * 0.5f;                                    // the monument's axis
constexpr float haloY = 190.0f, haloR = 138.0f, haloR0 = 13.0f;             // the sun and its rays
constexpr float rangeX0 = 476.0f, rangeX1 = 1004.0f, rangeH = 128.0f;       // the mountain range
constexpr float rulerX = 448.0f;
constexpr float figureX = 532.0f;
constexpr float blockR = 1010.0f, blockW = 144.0f;                          // the SIZE block, right-aligned
constexpr float halfPi = juce::MathConstants<float>::halfPi;

const juce::Rectangle<int> stageRect (lay::stageX, 0, lay::stageW, lay::ground + 24);   // all that animates

struct Zone
{
    const char* name;
    float from, to;
};
constexpr Zone kZones[] = { { "UNTOUCHED", 0.0f, 0.20f }, { "ROOM", 0.20f, 0.45f }, { "HALL", 0.45f, 0.70f },
                            { "CATHEDRAL", 0.70f, 0.90f }, { "COLOSSAL", 0.90f, 1.0f } };

int zoneOf (float size01) noexcept
{
    const float v = size01 * 100.0f;
    return v < 20.0f ? 0 : v < 45.0f ? 1 : v < 70.0f ? 2 : v < 90.0f ? 3 : 4;
}

juce::Point<float> polar (juce::Point<float> c, float angle, float radius) noexcept
{
    return { c.x + std::sin (angle) * radius, c.y - std::cos (angle) * radius };
}
} // namespace

// The SIZE drag surface: the whole stage above the ground.  It draws nothing;
// its hint follows what is under the pointer, because everything on the stage
// is a meter.
class Monument::Stage final : public ParamControl
{
public:
    explicit Stage (APVTS& s) : ParamControl (s, P::mSize, Axis::vertical)
    {
        setDragLength (560.0f);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }

    juce::String getTooltip() override
    {
        const auto p = (getMouseXYRelative() + getPosition()).toFloat();   // site coordinates
        if (p.y <= haloY + 16.0f && p.getDistanceFrom ({ cx, haloY }) <= haloR + 22.0f)
            return "STEREO FIELD  |  one ray straight up is mono, a full fan is wide, L and R mark hard-panned sound  |  it turns red when the output is out of phase";
        if (p.x >= blockR - blockW - 8.0f && p.y >= 196.0f && p.y <= 302.0f)
            return "LIVE VALUES  |  decay, pre-delay and width as the macros are driving them right now  |  correlation: +1 mono, 0 wide, below 0 out of phase";
        if (std::abs (p.x - figureX) < 14.0f && p.y > gy - 30.0f)
            return "SOURCE  |  your dry sound, to scale: at SIZE 0 the monument is no taller than this";
        if (p.x >= rangeX0 && p.x <= rangeX1 && p.y > gy - rangeH - 6.0f)
            return "SPECTRUM  |  the output as a mountain range, 20 Hz to 20 kHz, tilted so a balanced mix reads flat  |  the far ridge is the peak hold";
        return "SIZE  |  drag the monument up or down: 0 untouched, 40 your settings exactly as set, 100 colossal  |  Shift = fine, double-click resets to 40";
    }
};

float Monument::heightFor (float s) noexcept
{
    return 22.0f + 560.0f * s + 120.0f * smoothstep (0.82f, 1.0f, s);   // past 82 it outgrows the frame
}

Monument::Monument (ColossusAudioProcessor& p, Telemetry& t)
    : proc (p), tel (t), stage (std::make_unique<Stage> (p.apvts)), mix (p.apvts), freeze (p.apvts)
{
    setOpaque (true);

    static constexpr P sources[numSources] = { P::mSize, P::mWidth, P::mDepth, P::mWeight, P::mDensity,
                                               P::mAir,  P::mMotion, P::mix,   P::bypass,  P::sFreeze };
    for (size_t i = 0; i < (size_t) numSources; ++i)
        source[i] = p.apvts.getRawParameterValue (spec (sources[i]).key);

    stage->history = &p.history;
    mix.history = &p.history;
    addAndMakeVisible (*stage);

    struct Def
    {
        P param;
        const char* name;
        const char* role;
        Glyph glyph;
        const char* tip;
    };
    static const Def defs[] = {
        { P::mWidth, "WIDTH", "left / right", Glyph::width,
          "WIDTH  |  parts the monolith: stereo width, decorrelation, mono-safe Haas, high-band width, doubler, reverb width" },
        { P::mDepth, "DEPTH", "front / back", Glyph::depth,
          "DEPTH  |  sinks it into the haze: distance, air absorption, pre-delay, reverb mix, early reflections" },
        { P::mWeight, "WEIGHT", "low end", Glyph::weight,
          "WEIGHT  |  broadens the base: psycho-bass harmonics, sub synth, sub sine, low shelf, loudness contour" },
        { P::mDensity, "DENSITY", "thickness", Glyph::density,
          "DENSITY  |  packs the strata: multiband and parallel compression, ensemble, unison, saturation" },
        { P::mAir, "AIR", "top end", Glyph::air, "AIR  |  lights the top: exciter, air shelf, shimmer, high-band width, longer high decay" },
        { P::mMotion, "MOTION", "movement", Glyph::motion,
          "MOTION  |  moves the air: modulation depth, auto-pan, width breathing, reverb modulation" },
    };
    for (int i = 0; i < 6; ++i)
    {
        auto pillar = std::make_unique<Pillar> (p.apvts, defs[i].param, defs[i].name, defs[i].role, defs[i].glyph, i < 3);
        pillar->setTooltip (juce::String (defs[i].tip) + "  |  drag up, Shift = fine, double-click resets");
        pillar->history = &p.history;
        addAndMakeVisible (*pillar);
        pillars.push_back (std::move (pillar));
    }
    mix.setTooltip ("MIX  |  dry / wet of the whole effect, phase-aligned so partial settings never comb  |  drag, Shift = fine, double-click resets");
    addAndMakeVisible (mix);
    addAndMakeVisible (freeze);
}

Monument::~Monument() = default;

void Monument::resized()
{
    stage->setBounds (lay::stageX, 0, lay::stageW, lay::ground);
    for (int i = 0; i < 6; ++i)
    {
        const int x = i < 3 ? lay::innerX + i * (lay::pillarW + lay::pillarGap)
                            : lay::W - lay::innerX - (6 - i) * lay::pillarW - (5 - i) * lay::pillarGap;
        pillars[(size_t) i]->setBounds (x, 0, lay::pillarW, lay::ground + 76);
    }
    mix.setBounds (lay::stageX, lay::ground + 30, 444, 36);
    freeze.setBounds (lay::stageX + lay::stageW - 140, lay::ground + 30, 140, 36);
}

void Monument::tick()
{
    auto read = [this] (Source s) { return source[(size_t) s]->load (std::memory_order_relaxed); };
    auto ease = [this] (float& v, float target) {
        v = settled && std::abs (target - v) > 0.0015f ? v + (target - v) * 0.32f : target;
    };
    ease (size, read (srcSize) * 0.01f);
    ease (width, read (srcWidth) * 0.01f);
    ease (depth, read (srcDepth) * 0.01f);
    ease (weight, read (srcWeight) * 0.01f);
    ease (density, read (srcDensity) * 0.01f);
    ease (air, read (srcAir) * 0.01f);
    ease (motion, read (srcMotion) * 0.01f);
    ease (mixed, read (srcMix) * 0.01f);
    bypassed = read (srcBypass) > 0.5f;
    frozen = read (srcFreeze) > 0.5f;
    settled = true;

    constexpr float dt = 1.0f / 30.0f;
    clock += dt;
    if (! frozen)
        drift += dt * (0.06f + 0.94f * motion);

    if (tel.hit)
        shock = 0.0f;
    else if (shock >= 0.0f && (shock += dt / 0.85f) >= 1.0f)
        shock = -1.0f;

    // AIR: motes of light rising off the top of the monument.
    const float top = std::max (10.0f, gy - heightFor (size));
    for (float chance = bypassed ? 0.0f : air * 1.7f * mixed; chance > 0.0f && motes.size() < 96; chance -= 1.0f)
        if (random.nextFloat() < chance)
            motes.push_back ({ cx + (random.nextFloat() * 2.0f - 1.0f) * (56.0f + 60.0f * width), top + random.nextFloat() * 100.0f - 10.0f,
                               (random.nextFloat() - 0.5f) * 0.5f, -(0.3f + 0.9f * random.nextFloat()), 0.0f,
                               46.0f + 70.0f * random.nextFloat(), 1.0f + 1.6f * random.nextFloat() });
    for (auto& m : motes)
    {
        m.age += 1.0f;
        if (! frozen)
        {
            m.x += m.vx + std::sin (clock * 1.3f + m.y * 0.04f) * 0.3f * (0.3f + motion);
            m.y += m.vy * (1.0f + 1.2f * motion);
        }
    }
    std::erase_if (motes, [] (const Mote& m) { return m.age >= m.life || m.y < -4.0f; });

    // The shock ring crosses the whole site; everything else that moves stays on the stage.
    // A frame is only painted when it would differ from the one on screen: silence costs nothing.
    const bool crossing = shock >= 0.0f;
    const auto state = stageState();
    const bool mistMoved = std::abs (drift - shownDrift) * 26.0f >= 1.0f;   // the fastest band, by a pixel
    if (crossing || wide || state != shownState || mistMoved || ! motes.empty())
    {
        shownState = state;
        shownDrift = drift;
        repaint (crossing || wide ? getLocalBounds() : stageRect);
    }
    wide = crossing;
}

// A hash of everything on the stage that the signal or the user can move.
juce::uint32 Monument::stageState() const
{
    juce::uint32 h = 2166136261u;
    auto add = [&h] (float v) {
        juce::uint32 bits;
        std::memcpy (&bits, &v, sizeof (bits));
        h = (h ^ bits) * 16777619u;
    };
    for (float v : { size, width, depth, weight, density, air, mixed, bypassed ? 1.0f : 0.0f, frozen ? 1.0f : 0.0f })
        add (v);
    h = (h ^ tel.scopeStamp) * 16777619u;
    if (proc.getSampleRate() > 0.0)
        for (P p : { P::sDecay, P::sPredelay, P::wdWidth })
            add (proc.getParamEngine().uiNormalised (p));
    for (int m : { 3, 4 })
        add (moduleOn (proc.apvts, m) || moduleByMacro (proc.apvts, m) ? 1.0f : 0.0f);
    return h;
}

Monument::Geometry Monument::geometry() const
{
    Geometry gm;
    gm.height = heightFor (size);
    gm.top = gy - gm.height;
    gm.gap = 4.0f + 92.0f * width;
    gm.gapTop = gm.gap * (1.0f - 0.22f * size);   // we look up: the slabs converge
    gm.drop = 3.0f + 22.0f * size;
    const float baseW = 84.0f + 36.0f * weight;
    const float topW = std::max (22.0f, 84.0f - gm.height * (0.03f + 0.05f * size));
    for (int i = 0; i < 2; ++i)
    {
        const float dir = i == 0 ? -1.0f : 1.0f;
        gm.innerBase[i] = { cx + dir * gm.gap * 0.5f, gy };
        gm.outerBase[i] = { cx + dir * (gm.gap * 0.5f + baseW), gy };
        gm.innerTop[i] = { cx + dir * gm.gapTop * 0.5f, gm.top };
        gm.outerTop[i] = { cx + dir * (gm.gapTop * 0.5f + topW), gm.top + gm.drop };

        auto& f = gm.face[i];
        f.startNewSubPath (gm.outerBase[i]);
        f.lineTo (gm.innerBase[i]);
        f.lineTo (gm.innerTop[i]);
        f.lineTo (gm.outerTop[i]);
        f.closeSubPath();
    }
    // the fissure between the slabs, and the blade of light at its heart
    gm.fissure.startNewSubPath (gm.innerBase[0]);
    gm.fissure.lineTo (gm.innerBase[1]);
    gm.fissure.lineTo (gm.innerTop[1]);
    gm.fissure.lineTo (gm.innerTop[0]);
    gm.fissure.closeSubPath();
    const float core = std::max (0.75f, gm.gap * 0.035f), coreTop = std::max (0.75f, gm.gapTop * 0.035f);
    gm.blade.startNewSubPath (cx - core, gy);
    gm.blade.lineTo (cx + core, gy);
    gm.blade.lineTo (cx + coreTop, gm.top);
    gm.blade.lineTo (cx - coreTop, gm.top);
    gm.blade.closeSubPath();
    return gm;
}

juce::String Monument::effectiveText (P p) const
{
    const auto& s = spec (p);
    // Before the engine has run there are no effective values yet: show the setting itself.
    const float plain = proc.getSampleRate() > 0.0 ? fromNormalised (s, proc.getParamEngine().uiNormalised (p))
                                                   : proc.apvts.getRawParameterValue (s.key)->load (std::memory_order_relaxed);
    return formatValue (s, plain);
}

// ----------------------------------------------------------------------- paint
void Monument::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    // the cached layers are kept at the resolution of the screen (up to 2x: beyond that they are soft anyway)
    const float scale = juce::jlimit (0.5f, 2.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);   // the layers go down pixel for pixel
    paintSky (g, scale);
    if (clip.intersects (stageRect))
    {
        const auto gm = geometry();
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (stageRect);
        paintStatue (g, gm, scale);
        paintMist (g, scale);
        paintMotes (g);
        paintHalo (g);
        paintRange (g);
        paintFigure (g);
        paintRuler (g, gm);
        paintReadouts (g);
    }
    paintGround (g);
    if (shock >= 0.0f)
        paintShock (g);
}

// The sky, the bedrock and the film grain never change: one image.
void Monument::paintSky (juce::Graphics& g, float scale) const
{
    if (! skyCache.isValid() || skyScale != scale)
    {
        skyScale = scale;
        skyCache = juce::Image (juce::Image::RGB, juce::roundToInt (std::ceil ((float) getWidth() * scale)),
                                juce::roundToInt (std::ceil ((float) getHeight() * scale)), false);
        juce::Graphics ig (skyCache);
        ig.addTransform (juce::AffineTransform::scale (scale));
        paintSite (ig, getLocalBounds().toFloat());
        ig.setTiledImageFill (grain(), 0, 0, 0.028f);
        ig.fillRect (getLocalBounds());
    }
    g.drawImageTransformed (skyCache, juce::AffineTransform::scale (1.0f / scale));
}

// The monument: the stone in its resting light (cached), and over it the fire the signal lights.
void Monument::paintStatue (juce::Graphics& g, const Geometry& gm, float scale) const
{
    const StatueKey key { scale, size, width, depth, weight, density, air, mixed, bypassed, frozen };
    if (! statueCache.isValid() || ! (key == statueKey))
    {
        const int w = juce::roundToInt (std::ceil ((float) lay::stageW * scale)), h = juce::roundToInt (std::ceil (gy * scale));
        if (! statueCache.isValid() || statueCache.getWidth() != w || statueCache.getHeight() != h)
            statueCache = juce::Image (juce::Image::ARGB, w, h, true);
        else
            statueCache.clear (statueCache.getBounds());
        statueKey = key;
        juce::Graphics ig (statueCache);
        ig.addTransform (juce::AffineTransform::translation (-sx0, 0.0f).scaled (scale));
        renderStatue (ig, gm);
    }
    g.drawImageTransformed (statueCache, juce::AffineTransform::scale (1.0f / scale).translated (sx0, 0.0f));

    const float presence = bypassed ? 0.0f : mixed;
    const float energy = juce::jlimit (0.0f, 1.0f, tel.field.energy + 0.6f * tel.hitGlow);
    if (presence > 0.004f && energy > 0.004f)
    {
        drawFissure (g, gm, 0.5f + 0.5f * energy);
        drawSpill (g, gm, 0.3f * energy, 0.5f * energy);
        if (tel.hitGlow > 0.01f)   // a hit flashes the outer rims
            for (int i = 0; i < 2; ++i)
            {
                juce::Path rim;
                rim.startNewSubPath (gm.outerBase[i]);
                rim.lineTo (gm.outerTop[i]);
                g.setColour (col::bone.withAlpha (presence * 0.5f * tel.hitGlow));
                g.strokePath (rim, juce::PathStrokeType (1.0f));
            }
    }
}

// WIDTH: the fissure.  Dark at the walls, white-hot at the heart; it sinks into the ground haze.
void Monument::drawFissure (juce::Graphics& g, const Geometry& gm, float burn) const
{
    const float presence = bypassed ? 0.0f : mixed;
    const auto warm = frozen ? col::ice : col::sun, hot = frozen ? juce::Colours::white : col::sunHi;
    const auto mid = frozen ? juce::Colour (0xff3f7396) : col::ember;
    const auto deep = frozen ? juce::Colour (0xff0b1822) : juce::Colour (0xff220d03);   // the walls, out of the light
    const float visibleTop = std::max (0.0f, gm.top);

    burn *= 1.0f - 0.25f * depth;
    const float x0 = cx - gm.gap * 0.5f, x1 = cx + gm.gap * 0.5f;
    juce::ColourGradient across (deep.withAlpha (presence), x0, 0.0f, deep.withAlpha (presence), x1, 0.0f, false);
    const auto shoulder = deep.interpolatedWith (mid, 0.25f + 0.6f * burn).withAlpha (presence);
    const auto flame = deep.interpolatedWith (warm, 0.35f + 0.65f * burn).withAlpha (presence);
    const auto heart = deep.interpolatedWith (hot, 0.45f + 0.55f * burn).withAlpha (presence);
    across.addColour (0.2, shoulder);
    across.addColour (0.39, flame);
    across.addColour (0.5, heart);
    across.addColour (0.61, flame);
    across.addColour (0.8, shoulder);
    g.setGradientFill (across);
    g.fillPath (gm.fissure);
    juce::ColourGradient sink (col::ink.withAlpha (0.0f), 0.0f, visibleTop, col::ink.withAlpha (0.62f * presence), 0.0f, gy, false);
    sink.addColour (0.5, col::ink.withAlpha (0.14f * presence));
    g.setGradientFill (sink);
    g.fillPath (gm.fissure);
    juce::ColourGradient edge (hot.withAlpha (presence * (0.1f + 0.9f * burn)), 0.0f, visibleTop, hot.withAlpha (presence * 0.2f), 0.0f, gy, false);
    g.setGradientFill (edge);
    g.fillPath (gm.blade);
}

// Light spilling round the arrises that face the fissure.
void Monument::drawSpill (juce::Graphics& g, const Geometry& gm, float spill, float arris) const
{
    const float presence = bypassed ? 0.0f : mixed;
    const auto warm = frozen ? col::ice : col::sun, hot = frozen ? juce::Colours::white : col::sunHi;
    const float visibleTop = std::max (0.0f, gm.top);
    for (int i = 0; i < 2; ++i)
    {
        const float dir = i == 0 ? -1.0f : 1.0f;
        const float reach = 26.0f + 46.0f * width;
        auto limit = [dir] (float x, float outer) { return dir < 0.0f ? std::max (x, outer) : std::min (x, outer); };
        juce::Path strip;   // the part of the face the light reaches
        strip.startNewSubPath (gm.innerBase[i]);
        strip.lineTo (limit (gm.innerBase[i].x + dir * reach, gm.outerBase[i].x), gy);
        strip.lineTo (limit (gm.innerTop[i].x + dir * reach, gm.outerTop[i].x), gm.top + gm.drop);
        strip.lineTo (gm.innerTop[i]);
        strip.closeSubPath();
        juce::ColourGradient glow (warm.withAlpha (spill * presence * (0.35f + 0.65f * width)), gm.innerBase[i].x, 0.0f, warm.withAlpha (0.0f),
                                   gm.innerBase[i].x + dir * reach, 0.0f, false);
        g.setGradientFill (glow);
        g.fillPath (strip);

        juce::Path edge;
        edge.startNewSubPath (gm.innerBase[i]);
        edge.lineTo (gm.innerTop[i]);
        juce::ColourGradient lit (hot.withAlpha (presence * arris), 0.0f, visibleTop, warm.withAlpha (presence * arris * 0.4f), 0.0f, gy, false);
        g.setGradientFill (lit);
        g.strokePath (edge, juce::PathStrokeType (1.0f));
    }
}

void Monument::renderStatue (juce::Graphics& g, const Geometry& gm) const
{
    const float presence = bypassed ? 0.0f : mixed;
    const auto warm = frozen ? col::ice : col::sun, hot = frozen ? juce::Colours::white : col::sunHi;
    const auto mid = frozen ? juce::Colour (0xff3f7396) : col::ember;
    const float visibleTop = std::max (0.0f, gm.top);

    // the glow behind it: the slabs are silhouettes
    {
        const float radius = std::min (298.0f, 150.0f + 190.0f * size);
        const float cyGlow = gy - std::min (gm.height, 600.0f) * 0.55f;
        const float a = 0.05f + presence * 0.2f;
        juce::ColourGradient glow (warm.withAlpha (a), cx, cyGlow, warm.withAlpha (0.0f), cx + radius, cyGlow, true);
        glow.addColour (0.42, warm.withAlpha (a * 0.36f));
        g.setGradientFill (glow);
        g.fillRect (juce::Rectangle<float> (cx - radius, cyGlow - radius, radius * 2.0f, radius * 2.0f).withBottom (gy));
    }

    if (presence > 0.004f)
    {
        // AIR: a beam leaves the top
        if (air > 0.004f && gm.top > 4.0f)
        {
            juce::ColourGradient grad (warm.withAlpha (0.11f * air * presence), cx, gm.top, warm.withAlpha (0.0f), cx,
                                       std::max (0.0f, gm.top - 430.0f), false);
            g.setGradientFill (grad);
            for (int layer = 0; layer < 4; ++layer)   // nested wedges: a soft-edged beam
            {
                const float w0 = gm.gapTop * 0.5f + 2.0f + 3.0f * (float) layer, w1 = w0 + (10.0f + 22.0f * air) * (float) (layer + 1) * 0.5f;
                juce::Path beam;
                beam.startNewSubPath (cx - w0, gm.top);
                beam.lineTo (cx + w0, gm.top);
                beam.lineTo (cx + w1, 0.0f);
                beam.lineTo (cx - w1, 0.0f);
                beam.closeSubPath();
                g.fillPath (beam);
            }
        }
        drawFissure (g, gm, 0.5f);   // at rest it smoulders
    }

    for (int i = 0; i < 2; ++i)
    {
        const auto& f = gm.face[i];
        if (presence > 0.004f)
        {
            // the face: basalt, a silhouette against the light behind it
            juce::ColourGradient basalt (juce::Colour (0xff1d1c20).withAlpha (0.2f + 0.8f * presence), 0.0f, visibleTop,
                                         col::ink.withAlpha (0.3f + 0.7f * presence), 0.0f, gy, false);
            g.setGradientFill (basalt);
            g.fillPath (f);
            g.setTiledImageFill (rock(), 0, 0, 0.075f * presence);
            g.fillPath (f);

            // DENSITY: the courses pack closer
            {
                juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (f);
                const float step = juce::jmap (density, 44.0f, 8.0f);
                const float xa = std::min (gm.outerBase[i].x, gm.innerBase[i].x), w = std::abs (gm.outerBase[i].x - gm.innerBase[i].x);
                int k = 1;
                for (float y = gy - step; y > visibleTop; y -= step, ++k)
                {
                    g.setColour (col::bone.withAlpha ((k % 4 == 0 ? 0.085f : 0.04f) * (0.5f + 1.1f * density) * presence));
                    g.fillRect (xa, std::round (y), w, 1.0f);
                }
            }

            // AIR: the top catches the sun
            juce::ColourGradient cap (hot.interpolatedWith (warm, 0.45f).withAlpha ((0.05f + 0.3f * air) * presence), 0.0f, gm.top,
                                      warm.withAlpha (0.0f), 0.0f, gm.top + 60.0f + 120.0f * air, false);
            g.setGradientFill (cap);
            g.fillPath (f);

            // DEPTH: distance pales it, from the ground up
            if (depth > 0.004f)
            {
                const auto veil = col::fog.interpolatedWith (mid, 0.22f);
                juce::ColourGradient haze (veil.withAlpha (0.05f * depth * presence), 0.0f, visibleTop, veil.withAlpha (0.2f * depth * presence), 0.0f,
                                           gy, false);
                g.setGradientFill (haze);
                g.fillPath (f);
            }

            juce::Path rim;
            rim.startNewSubPath (gm.outerBase[i]);
            rim.lineTo (gm.outerTop[i]);
            g.setColour (col::bone.withAlpha (presence * 0.14f));
            g.strokePath (rim, juce::PathStrokeType (1.0f));

            juce::Path crown;
            crown.startNewSubPath (gm.outerTop[i]);
            crown.lineTo (gm.innerTop[i]);
            strokeGlow (g, crown, hot.withAlpha (presence * (0.45f + 0.55f * air)), 1.6f, 0.5f + 1.5f * air);
        }
        if (presence < 0.996f)   // MIX: dry leaves only the outline of what could stand here
        {
            juce::Path dashed;
            const float dashes[] = { 5.0f, 5.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, f, dashes, 2);
            g.setColour (col::fog.withAlpha ((1.0f - presence) * 0.6f));
            g.fillPath (dashed);
        }
    }
    if (presence > 0.004f)
        drawSpill (g, gm, 0.1f, 0.5f);
}

// DEPTH settles haze round the monument and MOTION moves it (so MOTION alone raises a little
// ground mist to move).  Each band is the mist texture stretched once and kept as a mask,
// then slid sideways pixel for pixel.
void Monument::paintMist (juce::Graphics& g, float scale) const
{
    struct Band
    {
        float centre, height, stretch, speed, alpha;
    };
    const float ground = std::max (depth, 0.45f * motion);
    const Band bands[3] = { { gy - 6.0f, 170.0f, 2.2f, 26.0f, 0.3f * ground * (0.4f + 0.6f * ground) },
                            { gy - 110.0f, 210.0f, 3.0f, -15.0f, 0.18f * depth },
                            { gy - 270.0f, 280.0f, 3.7f, 9.0f, 0.11f * depth * depth } };
    const auto& img = mist();
    if (mistScale != scale)
    {
        mistScale = scale;
        for (auto& cache : mistCache)
            cache = {};
    }
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (lay::stageX, 0, lay::stageW, lay::ground);
    const auto tint = frozen ? col::ice : col::fog;
    for (int i = 0; i < 3; ++i)
    {
        const auto& b = bands[i];
        if (b.alpha < 0.02f)
            continue;
        const float tile = (float) img.getWidth() * b.stretch;
        auto& cache = mistCache[i];
        if (! cache.isValid())
        {
            juce::Image stretched (juce::Image::ARGB, juce::roundToInt (tile * scale), juce::roundToInt (b.height * scale), true);
            {
                juce::Graphics ig (stretched);
                ig.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                ig.drawImage (img, stretched.getBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
            }
            cache = stretched.convertedToFormat (juce::Image::SingleChannel);
        }
        float offset = std::fmod (drift * b.speed, tile);
        if (offset < 0.0f)
            offset += tile;
        g.setColour (tint.withAlpha (b.alpha));
        const float step = 1.0f / scale;   // whole device pixels: no resampling
        for (float x = sx0 - offset; x < sx1; x += tile)
            g.drawImageTransformed (cache,
                                    juce::AffineTransform::scale (step).translated (std::round (x * scale) * step,
                                                                                    std::round ((b.centre - b.height * 0.5f) * scale) * step),
                                    true);
    }
}

void Monument::paintMotes (juce::Graphics& g) const
{
    if (bypassed)
        return;
    const auto hot = frozen ? col::ice : col::sunHi;
    for (const auto& m : motes)
    {
        g.setColour (hot.withAlpha (0.85f * std::sin (juce::MathConstants<float>::pi * m.age / m.life)));
        g.fillEllipse (m.x, m.y, m.size, m.size);
    }
}

void Monument::paintHalo (juce::Graphics& g) const
{
    const auto& f = tel.field;
    const juce::Point<float> c (cx, haloY);
    const auto warm = frozen ? col::ice : col::sun, hot = frozen ? juce::Colours::white : col::sunHi;

    // Once the monument rises behind the dial, a dark glass keeps the rays readable (it lies
    // over the fire in the fissure, so it cannot be kept with the stone).
    const float covered = smoothstep (haloY + 40.0f, haloY - 70.0f, gy - heightFor (size)) * (bypassed ? 0.0f : mixed);
    if (covered > 0.01f)
    {
        const float outer = haloR + 46.0f;
        juce::ColourGradient glass (col::ink.withAlpha (0.8f * covered), c.x, c.y, col::ink.withAlpha (0.0f), c.x + outer, c.y, true);
        glass.addColour ((double) (haloR + 24.0f) / (double) outer, col::ink.withAlpha (0.72f * covered));
        g.setGradientFill (glass);
        g.fillRect (c.x - outer, c.y - outer, outer * 2.0f, outer);
    }

    // the instrument: rim, horizon, ticks
    juce::Path rim;
    rim.addCentredArc (c.x, c.y, haloR, haloR, 0.0f, -halfPi, halfPi, true);
    g.setColour (col::ash.withAlpha (0.6f));
    g.strokePath (rim, juce::PathStrokeType (1.0f));
    g.fillRect (c.x - haloR - 10.0f, c.y, 2.0f * haloR + 20.0f, 1.0f);
    // Beyond a hard-panned source there is more side than mid.  A wide, decorrelated sound lives
    // there too, so it only turns red when the correlation really goes negative.
    const float alarm = bypassed ? 0.0f : smoothstep (0.0f, -0.25f, f.correlation);
    for (int side = -1; side <= 1; side += 2)
    {
        juce::Path zone;
        zone.addCentredArc (c.x, c.y, haloR + 4.0f, haloR + 4.0f, 0.0f, (float) side * halfPi * 0.5f, (float) side * halfPi, true);
        g.setColour (col::ash.interpolatedWith (col::alarm, alarm).withAlpha (0.5f + 0.4f * alarm));
        g.strokePath (zone, juce::PathStrokeType (2.0f));
    }
    for (int d = -90; d <= 90; d += 15)
    {
        const float a = juce::degreesToRadians ((float) d);
        const bool major = d % 45 == 0;
        g.setColour (col::fog.withAlpha (major ? 0.85f : 0.42f));
        g.drawLine ({ polar (c, a, haloR - (major ? 8.0f : 4.0f)), polar (c, a, haloR) }, 1.0f);
    }
    g.setFont (label (11.0f, 0.18f));
    g.setColour (col::fog);
    drawCaps (g, "L", juce::Rectangle<float> (16.0f, 14.0f).withCentre (polar (c, -halfPi * 0.5f, haloR + 17.0f)));
    drawCaps (g, "R", juce::Rectangle<float> (16.0f, 14.0f).withCentre (polar (c, halfPi * 0.5f, haloR + 17.0f)));
    drawCaps (g, "MONO", juce::Rectangle<float> (60.0f, 14.0f).withCentre ({ c.x, c.y - haloR - 13.0f }));
    g.setFont (label (10.5f, 0.2f));
    g.setColour (col::ash.brighter (0.2f));
    drawCaps (g, "STEREO FIELD", { c.x - haloR - 6.0f, c.y - haloR - 20.0f, 110.0f, 13.0f }, juce::Justification::centredLeft);
    if (alarm > 0.35f)
    {
        g.setColour (col::alarm.withAlpha (alarm));
        drawCaps (g, "OUT OF PHASE", { c.x + haloR - 104.0f, c.y - haloR - 20.0f, 110.0f, 13.0f }, juce::Justification::centredRight);
    }

    // the rays
    juce::Path rays, sideRays;
    const float base = haloR0 + 5.0f, half = juce::degreesToRadians (1.1f);
    for (int k = 0; k < FieldModel::kRays; ++k)
    {
        const float v = f.rays[(size_t) k];
        if (v < 0.012f)
            continue;
        const float a = FieldModel::angleOf (k), tip = base + (haloR - base - 9.0f) * v;
        auto& dest = std::abs (a) > halfPi * 0.5f + 0.03f ? sideRays : rays;
        dest.startNewSubPath (polar (c, a - half, base));
        dest.lineTo (polar (c, a - half * 0.5f, tip));
        dest.lineTo (polar (c, a + half * 0.5f, tip));
        dest.lineTo (polar (c, a + half, base));
        dest.closeSubPath();
    }
    if (! bypassed)
    {
        juce::ColourGradient heat (hot, c.x, c.y, warm, c.x + haloR, c.y, true);
        g.setGradientFill (heat);
        g.fillPath (rays);
        g.setColour ((frozen ? col::ice.darker (0.35f) : col::ember).interpolatedWith (col::alarm, alarm));
        g.fillPath (sideRays);
    }

    // the sun itself, rising
    const float glowR = 46.0f + (bypassed ? 0.0f : 30.0f * f.energy);
    juce::ColourGradient glow (warm.withAlpha (bypassed ? 0.1f : 0.22f + 0.3f * f.energy), c.x, c.y, warm.withAlpha (0.0f), c.x + glowR, c.y, true);
    g.setGradientFill (glow);
    g.fillRect (c.x - glowR, c.y - glowR, glowR * 2.0f, glowR);
    juce::Path sun;
    sun.addPieSegment (c.x - haloR0, c.y - haloR0, haloR0 * 2.0f, haloR0 * 2.0f, -halfPi, halfPi, 0.0f);
    g.setColour (bypassed ? col::ash : hot);
    g.fillPath (sun);
}

void Monument::paintRange (juce::Graphics& g) const
{
    const auto& sp = tel.spectrum;
    const float w = rangeX1 - rangeX0;
    auto xOf = [w] (int k) { return rangeX0 + ((float) k + 0.5f) / (float) SpectrumModel::kBins * w; };
    auto yOf = [] (float dB) { return gy - SpectrumModel::norm (dB) * rangeH; };

    juce::Path farCrest, nearFill, nearCrest;
    juce::RectangleList<float> hachure;
    nearFill.startNewSubPath (rangeX0, gy);
    for (int k = 0; k < SpectrumModel::kBins; ++k)
    {
        const float x = xOf (k), yn = yOf (sp.db[(size_t) k]), yf = yOf (sp.hold[(size_t) k]);
        nearFill.lineTo (x, yn);
        if (k == 0)
        {
            farCrest.startNewSubPath (x, yf);
            nearCrest.startNewSubPath (x, yn);
        }
        else
        {
            farCrest.lineTo (x, yf);
            nearCrest.lineTo (x, yn);
        }
        if (k % 3 == 1 && gy - yn > 3.0f)   // engraver's hachures down the slopes
            hachure.addWithoutMerging ({ std::round (x), yn + 2.0f, 1.0f, gy - yn - 2.0f });
    }
    nearFill.lineTo (rangeX1, gy);
    nearFill.closeSubPath();

    // the far ridge: where the peaks have been
    g.setColour (col::ash.withAlpha (0.7f));
    g.strokePath (farCrest, juce::PathStrokeType (1.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::butt));

    // the near range: the spectrum now
    juce::ColourGradient stone (juce::Colour (0xff24221f).withAlpha (0.66f), 0.0f, gy - rangeH, col::ink.withAlpha (0.8f), 0.0f, gy, false);
    g.setGradientFill (stone);
    g.fillPath (nearFill);
    g.setColour (col::bone.withAlpha (0.075f));
    g.fillRectList (hachure);
    const auto crest = frozen ? col::ice : col::bone;
    g.setColour (crest.withAlpha (bypassed ? 0.5f : 0.95f));
    g.strokePath (nearCrest, juce::PathStrokeType (1.25f, juce::PathStrokeType::beveled, juce::PathStrokeType::butt));

    // survey marks under the line
    static constexpr struct
    {
        double hz;
        const char* text;
    } marks[] = { { 20.0, "20" },   { 50.0, "50" },   { 100.0, "100" },  { 200.0, "200" },    { 500.0, "500" },
                  { 1000.0, "1k" }, { 2000.0, "2k" }, { 5000.0, "5k" }, { 10000.0, "10k" }, { 20000.0, "20k" } };
    g.setFont (label (10.5f, 0.06f));
    for (const auto& m : marks)
    {
        const float x = std::round (rangeX0 + SpectrumModel::positionOf (m.hz) * w);
        g.setColour (col::ash);
        g.fillRect (x, gy + 2.0f, 1.0f, 4.0f);
        g.setColour (col::ash.brighter (0.3f));
        drawCaps (g, m.text, { x - 20.0f, gy + 7.0f, 40.0f, 13.0f });
    }
}

void Monument::paintGround (juce::Graphics& g) const
{
    // the low end shakes the ground
    if (! bypassed && tel.spectrum.low > 0.02f)
    {
        const auto warm = frozen ? col::ice : col::sun;
        juce::ColourGradient rumble (warm.withAlpha (0.34f * tel.spectrum.low), 0.0f, gy, warm.withAlpha (0.0f), 0.0f, gy - 16.0f, false);
        g.setGradientFill (rumble);
        g.fillRect (rangeX0, gy - 16.0f, rangeX1 - rangeX0, 16.0f);
    }
    // the line is brightest where the monument stands
    juce::ColourGradient lit (col::bone.withAlpha (0.0f), sx0, 0.0f, col::bone.withAlpha (0.0f), sx1, 0.0f, false);
    lit.addColour (0.5, col::bone.withAlpha (0.5f + 0.5f * tel.hitGlow));
    g.setGradientFill (lit);
    g.fillRect (sx0, gy, sx1 - sx0, 1.0f);
}

void Monument::paintFigure (juce::Graphics& g) const
{
    // 20 px of human: the dry sound, for scale
    const float x = figureX;
    juce::Path body;
    body.addEllipse (x - 2.3f, gy - 20.0f, 4.6f, 4.6f);
    body.startNewSubPath (x - 2.8f, gy - 14.6f);
    body.lineTo (x + 2.8f, gy - 14.6f);
    body.lineTo (x + 1.9f, gy - 7.4f);
    body.lineTo (x - 1.9f, gy - 7.4f);
    body.closeSubPath();
    g.setColour (col::bone);
    g.fillPath (body);
    juce::Path legs;
    legs.startNewSubPath (x - 1.1f, gy - 7.6f);
    legs.lineTo (x - 2.2f, gy);
    legs.startNewSubPath (x + 1.1f, gy - 7.6f);
    legs.lineTo (x + 2.2f, gy);
    g.strokePath (legs, juce::PathStrokeType (1.5f));
}

void Monument::paintShock (juce::Graphics& g) const
{
    const float t = shock, out = 1.0f - (1.0f - t) * (1.0f - t), a = (1.0f - t) * (1.0f - t);
    const float reach = 30.0f + 700.0f * out;
    const auto hot = frozen ? col::ice : col::sunHi;
    for (int dir = -1; dir <= 1; dir += 2)   // along the ground
    {
        const float head = cx + (float) dir * reach, tail = cx + (float) dir * std::max (0.0f, reach - 170.0f);
        juce::ColourGradient streak (hot.withAlpha (a), head, 0.0f, hot.withAlpha (0.0f), tail, 0.0f, false);
        g.setGradientFill (streak);
        g.fillRect (juce::Rectangle<float> (std::min (head, tail), gy - 1.0f, std::abs (head - tail), 3.0f));
    }
    // the ring seen from the ground: only its far half rises over the horizon
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (0, 0, getWidth(), lay::ground);
    juce::Path ring;
    ring.addEllipse (cx - reach, gy - reach * 0.12f, reach * 2.0f, reach * 0.24f);
    g.setColour (hot.withAlpha (a * 0.55f));
    g.strokePath (ring, juce::PathStrokeType (1.5f));
}

void Monument::paintRuler (juce::Graphics& g, const Geometry& gm) const
{
    const int zone = zoneOf (stage->norm());
    auto yOf = [] (float v) { return std::round (gy - heightFor (v)); };

    // the spine runs off the top of the frame, like the monument
    g.setColour (col::ash.withAlpha (0.75f));
    g.fillRect (rulerX, 0.0f, 1.0f, gy);
    g.setFont (label (10.5f));
    for (int v = 0; v <= 95; v += 5)
    {
        const float y = yOf ((float) v * 0.01f);
        if (y < 4.0f)
            continue;
        const bool major = v % 10 == 0;
        g.setColour (col::fog.withAlpha (major ? 0.85f : 0.42f));
        g.fillRect (rulerX + 1.0f, y, major ? 8.0f : 4.0f, 1.0f);
        if (v % 20 == 0)
        {
            g.setColour (v == 40 ? col::sun : col::fog);
            drawCaps (g, juce::String (v), { rulerX + 13.0f, y - 7.0f, 26.0f, 14.0f }, juce::Justification::centredLeft);
        }
    }
    // 40 is the neutral point: the settings exactly as set on the module pages
    g.setColour (col::sun.withAlpha (0.85f));
    drawCaps (g, "AS SET", { rulerX + 13.0f, yOf (0.4f) + 6.0f, 50.0f, 13.0f }, juce::Justification::centredLeft);

    // zones: words run up the ruler, the last one is beyond the frame
    g.setFont (label (10.5f, 0.22f));
    for (int z = 0; z < 4; ++z)
    {
        const float y0 = yOf (kZones[z].from), y1 = yOf (kZones[z].to), mid = (y0 + y1) * 0.5f;
        g.setColour (col::ash.withAlpha (0.9f));
        g.fillRect (rulerX - 12.0f, y1, 12.0f, 1.0f);
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (-halfPi, rulerX - 20.0f, mid));
        g.setColour (z == zone ? col::sun : col::ash.brighter (0.25f));
        drawCaps (g, kZones[z].name, juce::Rectangle<float> (130.0f, 13.0f).withCentre ({ rulerX - 20.0f, mid }));
    }
    g.setColour (zone == 4 ? col::sun : col::ash.brighter (0.25f));
    drawCaps (g, "COLOSSAL", { rulerX + 13.0f, 6.0f, 80.0f, 13.0f }, juce::Justification::centredLeft);
    juce::Path arrow;
    arrow.addTriangle (rulerX + 0.5f, 1.0f, rulerX - 3.5f, 9.0f, rulerX + 4.5f, 9.0f);
    g.fillPath (arrow);

    // where the monument stands now
    const float y = juce::jlimit (5.0f, gy, gm.top);
    const auto warm = bypassed ? col::fog : col::sun;
    juce::Path pointer;
    pointer.addTriangle (rulerX - 10.0f, y - 5.5f, rulerX - 10.0f, y + 5.5f, rulerX - 1.0f, y);
    g.setColour (warm.withAlpha (0.25f));
    g.strokePath (pointer, juce::PathStrokeType (4.0f));
    g.setColour (warm);
    g.fillPath (pointer);
    if (gm.top > 5.0f)
    {
        const float dashes[] = { 3.0f, 4.0f };
        g.setColour (warm.withAlpha (0.5f));
        g.drawDashedLine ({ rulerX + 12.0f, y + 0.5f, gm.outerTop[0].x - 6.0f, y + 0.5f }, dashes, 2, 1.0f);
    }
}

void Monument::paintReadouts (juce::Graphics& g) const
{
    const float x0 = blockR - blockW;
    const int value = juce::roundToInt (stage->plain());
    const int zone = zoneOf (stage->norm());
    const bool hot = stage->isHot();

    g.setFont (label (13.0f, 0.3f));
    g.setColour (col::fog);
    drawCaps (g, "SIZE", { x0, 8.0f, blockW, 16.0f }, juce::Justification::centredRight);

    // three fixed cells, so the number never jumps sideways
    const auto digits = juce::String (value).paddedLeft ('0', 3);
    const int leading = 3 - juce::String (value).length();
    const auto numerals = display (132.0f);
    const float cell = std::ceil (stringWidth (numerals, "0")) + 2.0f;
    g.setFont (numerals);
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (i < leading ? col::ash.withAlpha (0.3f) : bypassed ? col::fog : zone == 4 ? col::sunHi : col::bone);
        drawCaps (g, digits.substring (i, i + 1),
                  juce::Rectangle<float> (cell + 40.0f, 104.0f).withCentre ({ blockR - (2.5f - (float) i) * cell, 86.0f }));
    }

    g.setFont (label (17.0f, 0.2f));
    g.setColour (bypassed ? col::ash : col::sun);
    drawCaps (g, kZones[zone].name, { x0 - 60.0f, 144.0f, blockW + 60.0f, 20.0f }, juce::Justification::centredRight);

    {
        const juce::String hint ("DRAG TO RAISE");
        const auto font = label (10.5f, 0.2f);
        g.setFont (font);
        g.setColour (hot ? col::bone : col::ash.brighter (0.2f));
        drawCaps (g, hint, { x0, 168.0f, blockW, 14.0f }, juce::Justification::centredRight);
        const float ax = blockR - stringWidth (font, hint) - 9.0f, ay = 175.0f;
        juce::Path arrows;
        arrows.addTriangle (ax, ay - 6.0f, ax - 3.5f, ay - 1.5f, ax + 3.5f, ay - 1.5f);
        arrows.addTriangle (ax, ay + 6.0f, ax - 3.5f, ay + 1.5f, ax + 3.5f, ay + 1.5f);
        g.fillPath (arrows);
    }

    // what the macros are doing to the space right now
    const bool spaceLive = moduleOn (proc.apvts, 4) || moduleByMacro (proc.apvts, 4);
    const bool widthLive = moduleOn (proc.apvts, 3) || moduleByMacro (proc.apvts, 3);
    struct Row
    {
        const char* name;
        juce::String value;
        bool live;
    };
    const Row rows[] = { { "DECAY", effectiveText (P::sDecay), spaceLive },
                         { "PRE-DELAY", effectiveText (P::sPredelay), spaceLive },
                         { "WIDTH", effectiveText (P::wdWidth), widthLive } };
    float y = 202.0f;
    for (const auto& row : rows)
    {
        g.setFont (label (10.5f, 0.2f));
        g.setColour (col::ash.brighter (0.25f));
        drawCaps (g, row.name, { x0, y, blockW, 18.0f }, juce::Justification::centredLeft);
        g.setFont (label (13.5f));
        g.setColour (row.live && ! bypassed ? col::bone : col::ash);
        drawCaps (g, row.live ? row.value : juce::String ("OFF"), { x0, y, blockW, 18.0f }, juce::Justification::centredRight);
        g.setColour (col::seam.withAlpha (0.8f));
        g.fillRect (x0, y + 19.0f, blockW, 1.0f);
        y += 22.0f;
    }

    // correlation: +1 mono, 0 wide, below 0 out of phase
    const float c = juce::jlimit (-1.0f, 1.0f, tel.field.correlation), lowest = juce::jlimit (-1.0f, 1.0f, tel.field.lowest);
    g.setFont (label (10.5f, 0.2f));
    g.setColour (col::ash.brighter (0.25f));
    drawCaps (g, "CORRELATION", { x0, y, blockW, 18.0f }, juce::Justification::centredLeft);
    g.setFont (label (13.5f));
    g.setColour (c < 0.0f ? col::alarm : col::bone);
    drawCaps (g, (c < 0.0f ? "-" : "+") + juce::String (std::abs (c), 2), { x0, y, blockW, 18.0f }, juce::Justification::centredRight);
    const juce::Rectangle<float> bar (x0, y + 20.0f, blockW, 5.0f);
    const float mid = bar.getCentreX(), cxBar = mid + c * bar.getWidth() * 0.5f;
    g.setColour (col::ink);
    g.fillRect (bar);
    g.setColour (col::alarm.withAlpha (0.28f));
    g.fillRect (bar.withWidth (bar.getWidth() * 0.5f));
    g.setColour (c < 0.0f ? col::alarm : col::sun);
    g.fillRect (juce::Rectangle<float> (std::min (mid, cxBar), bar.getY(), std::abs (cxBar - mid), bar.getHeight()));
    g.setColour (lowest < 0.0f ? col::alarm : col::fog);
    g.fillRect (mid + lowest * bar.getWidth() * 0.5f - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);
    g.setColour (col::bone);
    g.fillRect (mid - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);

    if (bypassed)
    {
        g.setFont (display (60.0f, 0.12f));
        g.setColour (col::fog.withAlpha (0.7f));
        drawCaps (g, "BYPASSED", { sx0, 262.0f, sx1 - sx0, 64.0f });
    }
}
} // namespace colossus::ui
