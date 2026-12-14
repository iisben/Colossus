#pragma once

#include "../Common/DSPCommon.h"
#include "../Analysis/TransientSplitter.h"
#include "Decorrelators.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// WIDTH (left/right).  Everything that adds width is injected into the SIDE
// channel only, so the mono fold-down (L+R) is never altered:
//   mono->stereo (optional)  ->  M/S  ->  mid/side gain
//   side: frequency-dependent width (complementary low/high split)
//         + Haas (delayed mid, optional micro-detune)       [mono-safe mode]
//         + decorrelated mid (velvet or all-pass engine), reduced during
//           transients ("transient guard", after the DAFx-24 open stereo widener)
//   side *= width
// Classic Haas mode (delay the right channel) is offered but is not mono-safe.
class WidthModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged);
    void process (float* L, float* R, int n, const AnalysisView& an) noexcept;

private:
    void resetState() noexcept;

    double fs = 48000.0;
    dsp::Enabler enable;
    bool wasIdle = true;
    bool settle = true;   // nothing processed since reset(): no fades
    // What the delay lines and the decorrelators hear fades in (kFeedFadeMs)
    // when they start in the middle of a sound: a module that re-engages, and
    // a decorrelator that takes over.  Otherwise the Haas delay returned the
    // sound's abrupt start one delay time later.
    dsp::Ramp feed, velvetFeed, allpassFeed;
    int feedFade = 0;
    dsp::Ramp mix, midGain, sideGain, width, loW, hiW, haasAmt, decorAmt;
    // Switch fades (set only when the switch changes, so they land exactly):
    // mono input, classic Haas, decorrelator engine (0 velvet .. 1 all-pass).
    dsp::Ramp monoAmt, classicAmt, typeFade;
    dsp::SVF xover;
    dsp::DelayLine midLine, rightLine;
    dsp::SVF haasHP, decorHP;
    dsp::OnePole haasTime;
    VelvetDecorrelator velvet;
    AllpassDecorrelator allpass;
    float haasMs = 12.0f, haasDetune = 0.0f, lfoPhase = 0.0f, lfoInc = 0.0f, protect = 0.7f, guard = 0.0f, guardRel = 0.0f;
    int seed = -1, apSeed = -1, type = -1;
    float vndLen = -1.0f, designedX = -1.0f;
};
} // namespace colossus
