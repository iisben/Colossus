#pragma once

#include "Controls.h"
#include "Telemetry.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// The site: the main view, drawn as one architectural elevation.
//
//   - The small figure on the ground is the dry sound.  The twin monoliths
//     behind the mountains are what Colossus makes of it: SIZE is their height
//     (at 0 they are no taller than the figure, at 100 they leave the frame),
//     WIDTH parts them and lets the light through, DEPTH sinks them into haze,
//     WEIGHT broadens the base, DENSITY packs the strata, AIR lights the top,
//     MOTION moves the air.
//   - Every other mark is a meter: the sun's rays are the stereo field (one
//     ray straight up = mono, a full fan = wide; the fan turns red when the
//     output is out of phase), the mountain range is the output spectrum, and
//     an IMPACT hit sends a shock ring across the ground.
//   - Six macro pillars stand on the same ground line; the dry / wet blend
//     lies under it.
class Monument final : public juce::Component
{
public:
    Monument (ColossusAudioProcessor&, Telemetry&);
    ~Monument() override;

    void tick();   // one animation frame
    void paint (juce::Graphics&) override;
    void resized() override;

    static float heightFor (float size01) noexcept;   // monolith height in pixels

private:
    class Stage;

    struct Geometry
    {
        float height = 0.0f, top = 0.0f, drop = 0.0f, gap = 0.0f, gapTop = 0.0f;
        juce::Point<float> outerBase[2], innerBase[2], innerTop[2], outerTop[2];
        juce::Path face[2], fissure, blade;
    };
    struct Mote
    {
        float x, y, vx, vy, age, life, size;
    };
    enum Source { srcSize, srcWidth, srcDepth, srcWeight, srcDensity, srcAir, srcMotion, srcMix, srcBypass, srcFreeze, numSources };

    // Everything the monolith depends on apart from the signal.  While it holds, the stone in
    // its resting light is one cached image, and a frame only draws what the signal really
    // moves: the fire in the fissure, the rays, the range, the mist, the motes.
    struct StatueKey
    {
        float scale = 0.0f, size = 0.0f, width = 0.0f, depth = 0.0f, weight = 0.0f, density = 0.0f, air = 0.0f, mixed = 0.0f;
        bool bypassed = false, frozen = false;
        bool operator== (const StatueKey&) const = default;
    };

    Geometry geometry() const;
    juce::String effectiveText (P) const;
    juce::uint32 stageState() const;

    void paintSky (juce::Graphics&, float scale) const;
    void paintStatue (juce::Graphics&, const Geometry&, float scale) const;
    void renderStatue (juce::Graphics&, const Geometry&) const;
    void drawFissure (juce::Graphics&, const Geometry&, float burn) const;
    void drawSpill (juce::Graphics&, const Geometry&, float spill, float arris) const;
    void paintMist (juce::Graphics&, float scale) const;
    void paintHalo (juce::Graphics&) const;
    void paintRange (juce::Graphics&) const;
    void paintGround (juce::Graphics&) const;
    void paintFigure (juce::Graphics&) const;
    void paintShock (juce::Graphics&) const;
    void paintMotes (juce::Graphics&) const;
    void paintRuler (juce::Graphics&, const Geometry&) const;
    void paintReadouts (juce::Graphics&) const;

    ColossusAudioProcessor& proc;
    Telemetry& tel;
    std::array<std::atomic<float>*, numSources> source {};
    std::unique_ptr<Stage> stage;
    std::vector<std::unique_ptr<Pillar>> pillars;
    MixBar mix;
    FreezeButton freeze;

    // eased copies of the macros (0..1): the monument has inertia
    float size = 0.4f, width = 0.0f, depth = 0.0f, weight = 0.0f, density = 0.0f, air = 0.0f, motion = 0.0f, mixed = 1.0f;
    bool bypassed = false, frozen = false, settled = false, wide = false;
    float clock = 0.0f, drift = 0.0f, shock = -1.0f;
    std::vector<Mote> motes;
    juce::Random random { 0xC0105501 };

    juce::uint32 shownState = 0;   // what the last painted frame showed (see tick)
    float shownDrift = -1.0e9f;
    mutable juce::Image skyCache, statueCache, mistCache[3];
    mutable float skyScale = 0.0f, mistScale = 0.0f;
    mutable StatueKey statueKey;
};
} // namespace colossus::ui
