#pragma once

#include "../Common/DSPCommon.h"
#include "../Analysis/TransientSplitter.h"
#include "FDNReverb.h"
#include "EarlyReflections.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// Control signals IMPACT sends to SPACE (per control tick).
struct SpaceImpactControl
{
    float sendBoost = 0.0f;   // 0..1 momentary reverb send / decay boost
};

// SPACE: pre-delay -> early reflections + late reverb (FDN) -> wet tone
// (Jot tonal correction, low/high cut, air absorption) -> width -> ducking.
// Wet-only: its inherent delay is part of the effect and never reported.
class SpaceModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged, double bpm, const SpaceImpactControl& impact);
    void process (float* L, float* R, int n, const AnalysisView& an) noexcept;
    float getTailSeconds() const noexcept { return tailSeconds; }

private:
    void resetState();
    void designFilters (float loMult, float hiMult, float loX, float hiX, float lowCut, float hiCut, float airHz, float directHz);

    double fs = 48000.0;
    dsp::Enabler enable;
    bool wasIdle = true;

    dsp::DelayLine preL, preR;
    float preTarget = 0.0f, preCur = 0.0f, preA = 0.0f;

    EarlyReflections er;
    FDNReverb fdn;
    FDNControl fdnCtl;
    int fdnLines = 16, fdnMatrix = 1, pendLines = 16, pendMatrix = 1;
    float structFade = 1.0f, structStep = 0.001f;

    dsp::Biquad tcLo[2], tcHi[2];
    dsp::SVF lowCut[2], hiCut[2];
    dsp::OnePole air[2], direct[2];
    float dLoMult = -1, dHiMult = -1, dLoX = -1, dHiX = -1, dLowCut = -1, dHiCut = -1, dAir = -1, dDirect = -1;
    bool useDirectLP = false;

    dsp::Ramp dryGain, wetGain, erGain, lateGain, wetWidth, duckAmt;
    dsp::EnvFollower duckEnv;

    std::array<float, dsp::kTick> pL {}, pR {}, eL {}, eR {}, rL {}, rR {};
    float tailSeconds = 5.0f;
};
} // namespace colossus
