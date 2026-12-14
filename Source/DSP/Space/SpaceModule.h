#pragma once

#include "../Common/DSPCommon.h"
#include "../Analysis/TransientSplitter.h"
#include "LateReverb.h"
#include "EarlyReflections.h"
#include "StereoDelay.h"
#include "ConvolutionReverb.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// Control signals IMPACT sends to SPACE (per control tick).
struct SpaceImpactControl
{
    float sendBoost = 0.0f;   // 0..1 momentary reverb send / decay boost
    float wetDuck = 1.0f;     // post-hit contrast: gain on the reverb / delay wet
};

// SPACE: delay -> pre-delay -> early reflections + late reverb (hall or
// plate voice, crossfaded on change; shimmer + freeze inside the loop)
// -> wet tone (Jot tonal correction, low/high cut, air absorption) -> width
// -> gate -> swell; + delay echoes -> ducking -> dry/wet.
// Wet-only: its inherent delay is part of the effect and never reported.
class SpaceModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool reverbOn, bool delayOn, double bpm, const SpaceImpactControl& impact);
    void process (float* L, float* R, int n, const AnalysisView& an) noexcept;
    float getTailSeconds() const noexcept { return tailSeconds; }
    ConvolutionReverb& getConvolution() noexcept { return conv; }

private:
    void resetReverb();
    bool takeStructure();
    void designFilters (float loMult, float hiMult, float loX, float hiX, float lowCut, float hiCut, float airHz, float directHz);
    float swellStep (const AnalysisFrame& a) noexcept;

    double fs = 48000.0;
    dsp::Enabler enable, revEnable, dlyEnable;
    bool wasIdle = true, revIdle = true, dlyIdle = true;

    dsp::DelayLine preL, preR;
    float preTarget = 0.0f, preCur = 0.0f, preA = 0.0f;

    EarlyReflections er;
    LateReverb fdn, plate;   // hall and plate voices
    LateControl lateCtl;
    int fdnLines = 16, fdnMatrix = 1, pendLines = 16, pendMatrix = 1;
    float structFade = 1.0f, structStep = 0.001f;
    int feedFade = 0;      // kFeedFadeMs in samples: the input of a restarted late engine fades in
    int engageFade = 0;    // kEngageFadeMs in samples: the input of a reverb / delay that comes on
    dsp::Ramp revFeed;     // what the reverb hears (see engageFade)
    bool fresh = true;     // nothing processed since reset(): no fades

    int algoTarget = 0;
    float algoFade = 0.0f, algoStep = 0.001f;
    bool fdnActive = true, plateActive = false;
    float freezeAmt = 0.0f, freezeStep = 0.01f;
    bool settle = true;   // first control tick after reset(): no fades

    StereoDelay delay;
    DelayControl dlyCtl;

    dsp::Biquad tcLo[2], tcHi[2];
    dsp::SVF lowCut[2], hiCut[2];
    dsp::OnePole air[2], direct[2];
    float dLoMult = -1, dHiMult = -1, dLoX = -1, dHiX = -1, dLowCut = -1, dHiCut = -1, dAir = -1, dDirect = -1;
    bool useDirectLP = false;

    dsp::Ramp dryGain, wetGain, erGain, lateGain, plateGain, wetWidth, duckAmt, dlyLevel, dlySend;
    dsp::EnvFollower duckEnv;

    // Gate (80s gated tail keyed by the dry input).
    dsp::EnvFollower gateKey;
    float gateThr = 0.03f, gateGain = 1.0f, gateAtt = 0.0f, gateRel = 0.0f, gateMix = 0.0f, gateMixTarget = 0.0f, gateMixStep = 0.001f;
    int gateHold = 0, gateCount = 0;

    // Swell (onset-retriggered rise of the reverb wet).
    float swellPos = 1.0f, swellInc = 0.0f, swellFloor = 1.0f, swellGain = 1.0f, swellA = 0.0f;
    bool swellArmed = true, swellGap = true;

    std::array<float, dsp::kTick> pL {}, pR {}, eL {}, eR {}, rL {}, rR {}, qL {}, qR {}, dL {}, dR {};

    // Convolution engine (blended against the algorithmic late field).
    ConvolutionReverb conv;
    dsp::Enabler convEnable;
    dsp::Ramp convLevel;
    bool convIdle = true;
    std::array<float, dsp::kTick> cInL {}, cInR {}, cL {}, cR {};
    float tailSeconds = 5.0f;
};
} // namespace colossus
