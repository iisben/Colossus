#include "Modules.h"

namespace colossus::ui
{
const std::vector<ModuleDef>& modules()
{
    static const std::vector<ModuleDef> defs = {
        { "01", "WEIGHT", "Low end you can feel: psycho-acoustic bass, sub synthesis, loudness contour", P::wOn, { Group::Weight }, {}, {} },
        { "02", "THICKNESS", "Density: doubling, ensemble, unison, octaves, three-band saturation, air", P::tOn, { Group::Thick }, {}, {} },
        { "03", "LOUDNESS", "Power: multiband upward / downward compression, parallel squash, transients", P::lOn, { Group::Loud }, {}, {} },
        { "04", "WIDTH", "Left to right: width per band, mono-safe Haas, decorrelation", P::wdOn, { Group::Width }, {}, {} },
        { "05", "SPACE", "Size, distance and time: reverb, early reflections, shimmer, delay, convolution", P::sOn, { Group::Space }, {}, {} },
        { "06", "TIME", "Vastness: spectral blur, granular clouds, tuned resonators", P::tmOn, { Group::Time }, {}, {} },
        { "07", "MOTION", "Movement: auto-pan and rotary, width breathing, a sweeping filter", P::moOn, { Group::Motion }, {},
          { "LFO 1", "LFO 2", "Envelope" } },
        { "08", "IMPACT", "Cinematic hits: a sub drop, a blooming tail and contrast on every transient", P::imOn, { Group::Impact }, {}, {} },
        { "09", "SAFETY", "Always last: bass mono, mono compatibility, matched loudness, a true ceiling", P::sfOn,
          { Group::Safety, Group::Global }, {}, {} },
        { "", "MOD", "Modulation: two LFOs and an envelope follower, routed through eight slots", P::moOn, { Group::Motion, Group::Mod },
          { "LFO 1", "LFO 2", "Envelope", "Matrix" }, {} },
    };
    return defs;
}

namespace
{
float raw (APVTS& s, P p)
{
    return s.getRawParameterValue (spec (p).key)->load (std::memory_order_relaxed);
}
} // namespace

bool moduleOn (APVTS& s, int module)
{
    return raw (s, modules()[(size_t) module].power) > 0.5f;
}

// Mirrors MacroLayer::apply and Engine::controlTick: a macro above its neutral
// point engages the modules it drives, and Braam forces THICKNESS and SPACE.
bool moduleByMacro (APVTS& s, int module)
{
    const bool size = raw (s, P::mSize) > 40.0f, width = raw (s, P::mWidth) > 0.0f, depth = raw (s, P::mDepth) > 0.0f,
               weight = raw (s, P::mWeight) > 0.0f, density = raw (s, P::mDensity) > 0.0f, air = raw (s, P::mAir) > 0.0f,
               motion = raw (s, P::mMotion) > 0.0f;
    const bool braam = raw (s, P::imOn) > 0.5f && raw (s, P::imBraam) > 0.5f;
    switch (module)
    {
        case 0: return size || weight;
        case 1: return width || density || air || braam;
        case 2: return density;
        case 3: return size || width;
        case 4: return size || depth || braam;
        case 6:
        case kModPage: return motion;
        default: return false;
    }
}
} // namespace colossus::ui
