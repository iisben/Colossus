#pragma once

#include "../Common/DSPCommon.h"
#include "../Common/OversampledStage.h"
#include "Params/ParamEngine.h"
#include "TruePeakLimiter.h"

namespace colossus
{
// ITU-R BS.1770 K-weighting (pre-filter shelf + RLB high-pass), RBJ realisation.
struct KWeighting
{
    dsp::Biquad pre, rlb;
    void prepare (double fs)
    {
        pre.highShelf (fs, 1681.974450955533, 3.999843853973347, 0.7071752369554196);
        rlb.highPass (fs, 38.13547087602444, 0.5003270373238773);
    }
    void reset() noexcept { pre.reset(); rlb.reset(); }
    float process (float x) noexcept { return rlb.process (pre.process (x)); }
};

// Short-term loudness estimate: K-weighted mean square with a slow integrator
// (~1 s, comparable to the EBU short-term window) and a fast one (50 ms) used
// for gating.
struct LoudnessMeter
{
    KWeighting kl, kr;
    float ms = 0.0f, fast = 0.0f, aSlow = 0.0f, aFast = 0.0f;
    void prepare (double fs)
    {
        kl.prepare (fs);
        kr.prepare (fs);
        aSlow = dsp::onePoleCoeff (1.0f, fs);
        aFast = dsp::onePoleCoeff (0.05f, fs);
    }
    void reset() noexcept { kl.reset(); kr.reset(); ms = fast = 0.0f; }
    void process (float l, float r) noexcept
    {
        const float a = kl.process (l), b = kr.process (r);
        const float e = a * a + b * b;
        ms = e + aSlow * (ms - e);
        fast = e + aFast * (fast - e);
    }
};

// Soft clipper, run at the oversampled rate: takes the tips off short peaks.
// Nothing below -2 dB of the ceiling is touched; the most that gets through is
// 3 dB above it, which is left to the limiter.
class OutputKernel
{
public:
    void prepare (double rate, int, int) { clip.prepare (rate, 30.0f); reset(); }
    void reset() { clip.snap(); }
    // settle: the soft clipper is in or out at once, without a fade.
    void setParams (float ceilingGain, bool clipOn, bool settle) noexcept
    {
        ceiling = ceilingGain;
        clip.setTarget (clipOn);
        if (settle)
            clip.snap();
    }
    void process (float* L, float* R, int n) noexcept;

private:
    float softClip (float x) const noexcept;
    float ceiling = 1.0f;
    dsp::Enabler clip;
};

// SAFETY: always the last stage.
//   wet path : DC block -> bass mono -> mono-safe -> tilt -> auto-gain -> loudness comp
//   then (engine) phase-aligned dry/wet mix + output gain
//   output   : levelling -> oversampled soft clip -> true-peak limiter
//              (levelling: with Soft Clip on, sound that stays above the ceiling
//              is turned down slowly, so that only its peaks are clipped)
class SafetyModule
{
public:
    void prepare (double fs, int maxBlock);
    void reset (bool keepAutoGain = false);
    void updateControl (const ParamEngine& pe, int osTargetLog2, const LoudnessMeter& input);
    void processWet (float* L, float* R, int n) noexcept;
    void processOutput (float* L, float* R, int n) noexcept;

    int getOutputLatency() const noexcept { return outStage.getLatency() + limiter.getLatency(); }
    float getAutoGainDb() const noexcept { return agDb; }
    float takeLimiterGainDb() noexcept;

private:
    void designTone();
    void clearUnusedFilters (bool all) noexcept;

    double fs = 48000.0;
    dsp::Enabler enable, bassMono, monoSafe;
    bool settle = true;   // first control tick after reset(): no fades
    dsp::DCBlocker dcL, dcR;
    dsp::LR4 sideHP;
    dsp::Biquad tiltLoL, tiltLoR, tiltHiL, tiltHiR, lcLoL, lcLoR, lcHiL, lcHiR;
    LoudnessMeter outMeter;
    dsp::Ramp agRamp;

    bool autoGain = true;
    float bassFreq = 120.0f, tilt = 0.0f, lcAmt = 0.5f;
    float designedBassFreq = -1.0f, designedTilt = 1000.0f, designedLcLo = 1000.0f, designedLcHi = 1000.0f;
    float agDb = 0.0f, agSmoothA = 0.0f;
    float eM = 0.0f, eS = 0.0f, msA = 0.0f, msGain = 1.0f, msDown = 0.0f, msUp = 0.0f;

    dsp::OversampledStage<OutputKernel> outStage;
    TruePeakLimiter limiter;
    dsp::Enabler levelling;
    dsp::SlidingMin levelHold;
    float levelGain = 1.0f, levelDown = 0.0f, levelUp = 0.0f;
    float ceiling = 1.0f;
    float limiterMinGain = 1.0f;
};
} // namespace colossus
