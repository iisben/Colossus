#pragma once

#include "../Common/DSPCommon.h"
#include "Params/ParamEngine.h"
#include "SpectralEngine.h"
#include "GranularCloud.h"
#include "ResonatorBank.h"

namespace colossus
{
// TIME (vastness): a wet-only texture bus after SPACE, made of
//  * spectral blur / freeze: PaulStretch-style random-phase STFT (one window),
//    or MultiRes (NessStretch-style, after A. Wilson / S. Ness 2021: 3 bands,
//    bigger windows for lows, smaller for highs, power-complementary edges);
//  * granular cloud;
//  * tuned resonator bank.
// The textures are not latency compensated (they are clouds); the module adds
// no reported latency.  Mix is equal-power (dry cos, texture sin).
// Window / mode changes fade the spectral texture out (40 ms), reconfigure,
// and let it rebuild.
class TimeModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged);
    void process (float* L, float* R, int n) noexcept;
    float getTailSeconds() const noexcept { return tail; }

private:
    void applyConfig() noexcept;
    void resetEngines() noexcept;

    double fs = 48000.0;
    int rateShift = 0;
    dsp::Enabler enable;
    bool wasIdle = true;
    bool settle = true;   // nothing processed since reset(): no fades
    dsp::Ramp feed;       // level of what the engines hear (see kFeedFadeMs)

    SpectralEngine spec[3];
    bool specActive[3] { false, true, false };
    int curMode = -1, curWindow = -1, wantMode = 0, wantWindow = 2;
    bool reconfig = true;
    float specFade = 0.0f, specFadeStep = 0.001f;

    GranularCloud grains;
    ResonatorBank res;
    bool resRunning = false;

    dsp::Ramp specGain, grainGain, resGain, dryW, wetW;
    float tail = 0.0f;
};
} // namespace colossus
