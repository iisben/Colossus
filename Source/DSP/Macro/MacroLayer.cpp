#include "MacroLayer.h"

namespace colossus
{
namespace
{
constexpr P kMacros[7] = { P::mSize, P::mWidth, P::mDepth, P::mWeight, P::mDensity, P::mAir, P::mMotion };
constexpr float kNone = -1.0e9f;

struct Def
{
    P macro, target;
    float up, upCurve;
    float down = kNone, downCurve = 1.0f;   // SIZE only: neutral value at 0 %
};

// Hand-tuned curves (targets and measurements in PROGRESS.md / DECISIONS.md).
const Def kDefs[] = {
    // SIZE: everything together.  0 = untouched, 40 = the Advanced values, 100 = colossal.
    { P::mSize, P::sSize, 100.0f, 0.8f, 25.0f },
    { P::mSize, P::sDecay, 10.5f, 1.0f, 1.0f },
    { P::mSize, P::sPredelay, 55.0f, 1.0f, 0.0f },
    { P::mSize, P::sMix, 42.0f, 1.0f, 0.0f, 0.8f },
    { P::mSize, P::sDiff, 90.0f, 1.0f },
    { P::mSize, P::sModDepth, 50.0f, 1.0f },
    { P::mSize, P::sShimAmt, 12.0f, 2.0f, 0.0f },
    { P::mSize, P::sDamp, 45.0f, 1.0f },
    { P::mSize, P::sDistance, 20.0f, 1.0f, 0.0f },   // only below 40: distance darkens the direct sound
    { P::mSize, P::wdWidth, 135.0f, 1.0f, 100.0f },
    { P::mSize, P::wdHiWidth, 130.0f, 1.0f, 100.0f },
    { P::mSize, P::wdDecor, 45.0f, 1.0f, 0.0f },
    { P::mSize, P::wdHaasAmt, 0.0f, 1.0f, 0.0f },
    { P::mSize, P::wPbAmt, 45.0f, 1.0f, 0.0f },
    { P::mSize, P::wContour, 25.0f, 1.0f, 0.0f },
    // WIDTH: M/S width, decorrelation, Haas, micro-pitch (doubler).
    { P::mWidth, P::wdWidth, 170.0f, 1.0f },
    { P::mWidth, P::wdDecor, 70.0f, 1.0f },
    { P::mWidth, P::wdHaasAmt, 45.0f, 1.0f },
    { P::mWidth, P::wdHiWidth, 150.0f, 1.0f },
    { P::mWidth, P::tDblAmt, 45.0f, 1.0f },
    { P::mWidth, P::sWidth, 130.0f, 1.0f },
    // DEPTH: distance, direct-to-reverb ratio, air absorption, pre-delay.
    { P::mDepth, P::sDistance, 85.0f, 1.0f },
    { P::mDepth, P::sDamp, 75.0f, 1.0f },
    { P::mDepth, P::sPredelay, 70.0f, 1.0f },
    { P::mDepth, P::sMix, 45.0f, 1.0f },
    { P::mDepth, P::sErLevel, 55.0f, 1.0f },
    // WEIGHT: psychoacoustic bass, sub synth, low shelf.
    { P::mWeight, P::wPbAmt, 80.0f, 1.0f },
    { P::mWeight, P::wSubAmt, 45.0f, 1.2f },
    { P::mWeight, P::wSineAmt, 25.0f, 1.5f },
    { P::mWeight, P::wShelf, 4.5f, 1.0f },
    { P::mWeight, P::wContour, 50.0f, 1.0f },
    // DENSITY: OTT, parallel compression, ensemble, unison, saturation.
    { P::mDensity, P::lOttDepth, 55.0f, 1.0f },
    { P::mDensity, P::lNyAmt, 30.0f, 1.0f },
    { P::mDensity, P::tEnsAmt, 45.0f, 1.0f },
    { P::mDensity, P::tUniAmt, 30.0f, 1.2f },
    { P::mDensity, P::tSatDrive, 35.0f, 1.0f },
    // AIR: exciter, high shelf, shimmer, brighter tail.
    { P::mAir, P::tAir, 55.0f, 1.0f },
    { P::mAir, P::tAirShelf, 4.0f, 1.0f },
    { P::mAir, P::sShimAmt, 35.0f, 1.3f },
    { P::mAir, P::wdHiWidth, 135.0f, 1.0f },
    { P::mAir, P::sHiMult, 0.8f, 1.0f },
    // MOTION: modulation depth, rotation, width breathing, reverb modulation.
    { P::mMotion, P::moDepth, 100.0f, 1.0f },
    { P::mMotion, P::moPanDepth, 30.0f, 1.2f },
    { P::mMotion, P::moBreathe, 60.0f, 1.0f },
    { P::mMotion, P::sModDepth, 70.0f, 1.0f },
};
} // namespace

MacroLayer::MacroLayer()
{
    for (const auto& d : kDefs)
    {
        const auto& s = spec (d.target);
        const int mi = (int) (std::find (std::begin (kMacros), std::end (kMacros), d.macro) - std::begin (kMacros));
        const bool down = d.down > kNone * 0.5f;
        maps.push_back ({ mi, d.target, toNormalised (s, d.up) - toNormalised (s, s.defaultValue), d.upCurve, down,
                          down ? toNormalised (s, d.down) : 0.0f, d.downCurve });
    }
}

void MacroLayer::apply (ParamEngine& pe) noexcept
{
    pe.clearMacroOffsets();
    float m[7] {}, up[7] {}, dn[7] {};
    for (int i = 0; i < 7; ++i)
    {
        m[i] = std::clamp (pe.base (kMacros[i]) * 0.01f, 0.0f, 1.0f);
        const float m0 = i == 0 ? kSizeNeutral : 0.0f;
        up[i] = m[i] > m0 ? (m[i] - m0) / (1.0f - m0) : 0.0f;
        dn[i] = m[i] < m0 ? (m0 - m[i]) / m0 : 0.0f;
    }

    // Offsets accumulate per target (several macros may share one).
    std::array<float, kNumParams> off {};
    for (const auto& mp : maps)
    {
        float o = 0.0f;
        if (up[mp.macro] > 0.0f)
            o = mp.upDelta * std::pow (up[mp.macro], mp.upCurve);
        else if (mp.hasDown && dn[mp.macro] > 0.0f)
            o = (mp.downN - toNormalised (spec (mp.target), pe.base (mp.target))) * std::pow (dn[mp.macro], mp.downCurve);
        off[(size_t) idx (mp.target)] += o;
    }
    for (const auto& mp : maps)
        pe.setMacroOffset (mp.target, off[(size_t) idx (mp.target)]);

    const bool size = up[0] > 0.0f, wid = up[1] > 0.0f, depth = up[2] > 0.0f, wgt = up[3] > 0.0f,
               dens = up[4] > 0.0f, air = up[5] > 0.0f, mot = up[6] > 0.0f;
    thick = wid || dens || air;
    loud = dens;
    motion = mot;
    space = size || depth;
    width = size || wid;
    weight = size || wgt;
}
} // namespace colossus
