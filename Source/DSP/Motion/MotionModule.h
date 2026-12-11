#pragma once

#include "../Common/DSPCommon.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// MOTION (audio part), after TIME:
//  * motion filter: one TPT state-variable filter (Zavalishin 2012) whose LP /
//    unity-peak BP / HP taps are cross-faded per type (click-free switching);
//    the cutoff is interpolated per sample (modulation-safe);
//  * width "breathing": a slow sine on the side gain only (mono sum untouched);
//  * auto-pan (constant-power balance) or rotary: the same pan path plus
//    front/back (darker and quieter behind), and optional Doppler: a delay
//    that follows the source's distance, d = dd (1 - cos theta), scaled so
//    the pitch swing is ~30 cents at 100 % (capped at 5 ms of travel).
// Mix blends with the unprocessed signal.  Doppler adds 0..10 ms of
// (unreported) delay to the wet path when used.
class MotionModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged);
    void process (float* L, float* R, int n) noexcept;

private:
    double fs = 48000.0;
    dsp::Enabler enable;
    bool wasIdle = true;

    // Filter.
    dsp::SVF svf[2];
    float gCur = 0.1f, gTarget = 0.1f, gStep = 0.0f, kRes = 1.4f;
    dsp::Ramp wDry, wLp, wBp, wHp;

    // Breath.
    double brPhase = 0.0, brInc = 0.0;
    dsp::Ramp brAmt;

    // Pan / rotary / Doppler.
    double panPhase = 0.0, panInc = 0.0;
    dsp::Ramp panDepth, rotAmt, dopDepth;
    float rearLp[2] {}, rearA = 0.0f, rearG = 1.0f;
    dsp::DelayLine dopL, dopR;

    dsp::Ramp mix;
};
} // namespace colossus
