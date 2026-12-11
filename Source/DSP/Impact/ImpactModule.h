#pragma once

#include <vector>
#include "../Common/DSPCommon.h"
#include "../Analysis/TransientSplitter.h"
#include "../Space/SpaceModule.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// IMPACT (cinematic): a control + generator module, not a serial stage.
//  * Hit detector on the shared analysis' fast peak envelope, read through
//    the latency-aligned view so everything it triggers lines up with the hit
//    in the wet path (no look-ahead): a hit is a rise of the envelope over the
//    last 10 ms by more than a Sensitivity-set ratio (15..6 dB) AND by more
//    than a Sensitivity-set absolute jump (-20..-45 dBFS), so fades and swells
//    from silence (big ratio, tiny jump) do not fire; re-armed once the rise
//    is under 3 dB, at most one hit per 60 ms.
//  * Sub drop: a sine whose pitch falls from Start to End over Length on a
//    log-frequency curve that drops fastest at first (808-style), with a 3 ms
//    attack and a (1 - t)^1.5 decay, scaled by hit strength; retriggers keep
//    phase and glide the amplitude (no clicks).  Summed into the wet path
//    just before SAFETY.
//  * Tail boost: on each hit SPACE's reverb send and decay are pushed up and
//    relax over ~0.4 s.
//  * Post-hit contrast: SPACE's reverb / delay wet ducks at each hit for
//    Contrast Time (hold half, release half), up to -20 dB.
// Braam mode is applied by the engine (parameter floors / ceilings).
class ImpactModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged);
    void process (float* L, float* R, int n, const AnalysisView& an) noexcept;
    SpaceImpactControl spaceControl() const noexcept;
    int hitCount() const noexcept { return hits; }

private:
    double fs = 48000.0;
    bool engaged = false;

    // Detector.
    float thrLin = 3.35f, minJump = 0.02f;
    bool armed = true;
    std::vector<float> lvlRing;
    int ringMask = 0, ringPos = 0, lookBack = 480;
    int sinceHit = 1 << 30, minGap = 2880;
    int hits = 0;

    // Sub drop.
    double phase = 0.0;
    float dropT = 1.0f, dropInc = 0.0f, f0 = 120.0f, f1 = 32.0f, vel = 0.0f, amp = 0.0f, ampA = 0.0f;
    dsp::Ramp dropLevel;
    dsp::OnePole dropHp;

    // Tail boost / contrast envelopes.
    float boostEnv = 0.0f, boostRel = 0.0f, tailAmt = 0.0f;
    float duckEnv = 0.0f, duckRel = 0.0f, contrast = 0.0f;
    int duckHold = 0, duckHoldLen = 960;
};
} // namespace colossus
