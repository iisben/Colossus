#pragma once

#include "../Common/DSPCommon.h"
#include "../Analysis/TransientSplitter.h"
#include "Params/ParamEngine.h"
#include "LevelDetector.h"

namespace colossus
{
// LOUDNESS (dynamics):
//  * OTT-style 3-band upward + downward compression.  LR4 bands with the low
//    band all-passed at the upper crossover, so the bands sum to
//    AP(x1) AP(x2) x; the dry path gets the same all-pass, so any mix is
//    comb-free (alignDry does it for the plug-in's own dry path).  Per band
//    (stereo-linked LevelDetector, 8 dB knees): downward ratio up to 10:1
//    above -28 dB, upward ratio up to 4:1 below -40 dB (max +18 dB, faded out
//    under -75 dB so the noise floor is not pumped up);
//  * parallel ("New York") compression: fast, heavy compressor on the held
//    peak, with static make-up, blended under the signal;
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
    // Turns the phase of the plug-in's dry signal as the bands turn the wet one,
    // or the two would cancel at the crossovers.  One sample at a time, after
    // process().  Off while the mix is 0 %: the dry signal alone stays as it is.
    void alignDry (float& l, float& r) noexcept;
    void setDryUsed (bool mixed) noexcept { mixedDry = mixed; }

private:
    double fs = 48000.0;
    dsp::Enabler enable;
    bool wasIdle = true;

    // OTT.
    dsp::LR4Crossover xo1[2], xo2[2];
    dsp::SVF apLo[2], dryAp1[2], dryAp2[2];
    LevelDetector level[3];
    float gainNow[3] { 1.0f, 1.0f, 1.0f }, gainStep[3] {};
    dsp::SVF outAp1[2], outAp2[2];   // the plug-in's dry path
    dsp::Enabler dryEnable;
    bool mixedDry = true;
    float dX1 = -1.0f, dX2 = -1.0f, dTime = -1.0f;
    bool ottOn = false;
    dsp::Ramp depthDown, depthUp, outG[3];

    // New York compression.
    dsp::SlidingMin nyHold;   // of the negated square: its largest value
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
