#pragma once

#include "../Common/DSPCommon.h"
#include "../Analysis/TransientSplitter.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// LOUDNESS (dynamics):
//  * OTT-style 3-band upward + downward compression.  LR4 bands with the low
//    band all-passed at the upper crossover, so the bands sum to
//    AP(x1) AP(x2) x; the dry path gets the same all-pass, so any mix is
//    comb-free.  Per band (stereo-linked RMS envelope): downward ratio up to
//    10:1 above -28 dB, upward ratio up to 4:1 below -40 dB (max +18 dB,
//    faded out under -75 dB so the noise floor is not pumped up);
//  * parallel ("New York") compression: fast, heavy compressor with static
//    make-up, blended under the signal;
//  * transient shaper: attack / sustain gains from the shared transient /
//    tonal splitter (latency-aligned view), +/-12 dB;
//  * "smile" tilt: low shelf + high shelf lift, broad mid dip, one knob.
class LoudnessModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged);
    void process (float* L, float* R, int n, const AnalysisView& an) noexcept;

private:
    double fs = 48000.0;
    dsp::Enabler enable;
    bool wasIdle = true;

    // OTT.
    dsp::LR4Crossover xo1[2], xo2[2];
    dsp::SVF apLo[2], dryAp1[2], dryAp2[2];
    float env[3] {}, att[3] {}, rel[3] {};
    float dX1 = -1.0f, dX2 = -1.0f, dTime = -1.0f;
    bool ottOn = false;
    dsp::Ramp depthDown, depthUp, outG[3];

    // New York compression.
    float nyEnv = 0.0f, nyAtt = 0.0f, nyRel = 0.0f, nyThr = -30.0f, nySlope = 0.9f, nyMakeup = 0.0f;
    dsp::Ramp nyAmt;

    // Transient shaper.
    dsp::Ramp tsAtt, tsSus;
    float tsDb = 0.0f, tsA = 0.0f;

    // Smile.
    dsp::Biquad smLo[2], smMid[2], smHi[2];
    float dSmile = -1.0f;

    dsp::Ramp mix;
};
} // namespace colossus
