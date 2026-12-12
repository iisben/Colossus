#pragma once

#include "../Common/DSPCommon.h"
#include "../Common/PitchShifter.h"

namespace colossus
{
struct PlateControl
{
    float scale = 1.0f;        // tank size scale (0.3 .. 1.5)
    float rt60 = 2.5f;         // mid-band decay (s)
    float loMult = 1.0f, hiMult = 0.5f;
    float loX = 250.0f, hiX = 4000.0f;
    float diffusion = 0.75f;   // 0..1 input diffusion
    float modDepth = 0.3f, modRate = 0.5f;
    float freeze = 0.0f;       // 0..1 (crossfaded by the caller)
    float shimmer = 0.0f;      // 0..1 share of the cross-feed that is pitch shifted
    int shimMode = 0;          // 0 single, 1 dual, 2 reverse-grain
    float shimSemis1 = 12.0f, shimSemis2 = -12.0f;
    float inputGain = 1.0f;
};

// Plate reverb after J. Dattorro, "Effect Design Part 1: Reverberator and
// Other Filters", JAES 45(9), 1997:
//   bandwidth LPF -> 4 input diffusers (142/107/379/277 @ 29761 Hz)
//   -> figure-8 tank: two halves [modulated all-pass 672/908 (g -0.70)
//      -> delay 4453/4217 -> damping LPF -> decay -> all-pass 1800/2656
//      -> delay 3720/3163 -> decay], each feeding the other half,
//   -> Dattorro's 7-tap stereo output sums (Table 2).
// Additions: delays scale with sample rate and Size; the per-stage decay is
// derived from RT60 (applied 4x per trip around the figure-8); a low shelf in
// each half gives the low-band multiplier; the damping LPF is solved so the
// high band at hiX decays with RT60 * hiMult; shimmer replaces part of each
// cross-feed by its pitch-shifted copy (convex mix, non-expansive); freeze
// sets decay -> ~1, removes damping and mutes the input.
class DattorroPlate
{
public:
    void prepare (double fs);
    void reset();
    void setControl (const PlateControl& c);
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;

    // Gain of one full trip around the tank (mid band), for level normalisation.
    float getLoopGain() const noexcept { return loopGain; }

private:
    struct AP
    {
        dsp::DelayLine line;
        // Schroeder all-pass; reads before writing, so a delay of d samples is read(d - 1).
        float process (float x, float g, float d) noexcept
        {
            const float z = line.readLinear (d);
            const float v = x + g * z;
            line.push (v);
            return z - g * v;
        }
        float tap (float t) const noexcept { return line.readLinear (t); }
    };

    double fs = 48000.0;
    float k = 1.0f;            // fs / 29761
    AP inAP[4];
    AP tankAP1[2], tankAP2[2];
    dsp::DelayLine tankD1[2], tankD2[2];
    dsp::OnePole bandwidth;
    float dampZ[2] {}, loZ[2] {}, feedback[2] {};
    float inDiff1 = 0.75f, inDiff2 = 0.625f, decDiff2 = 0.5f, aLo = 0.0f;
    float lfoPhase = 0.0f, lfoInc = 0.0f, loopGain = 0.0f;
    dsp::Ramp scale, decay, damp, rLo, shim, inGain, excursion;
    dsp::PitchShifter shifters[4];
    int shimMode = 0;
    dsp::Ramp dualAmt;                     // dual mode fades in / out (50 ms)
    bool shimRun = false, dualRun = false; // restart idle shifters clean
};
} // namespace colossus
