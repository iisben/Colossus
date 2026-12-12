#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
struct ThicknessNLParams
{
    float satGain[3] { 1.0f, 1.0f, 1.0f };   // linear drive per band
    float satWeight[3] { 0.0f, 0.0f, 0.0f }; // 0..1 share of the saturation residual
    int satType[3] { 0, 1, 0 };              // 0 tape, 1 tube, 2 hard
    float x1 = 220.0f, x2 = 3200.0f;
    float air = 0.0f, airFreq = 4500.0f;     // exciter
    float distAmt = 0.0f, distDrive = 1.0f, distTone = 2500.0f;
};

// The nonlinear part of THICKNESS, run inside an OversampledStage (4x at
// 44.1/48 kHz) so the harmonics it creates do not alias:
//  * 3-band saturation (LR4 bands); each band adds the weighted residual
//    w (s shape(g x) - x): drive g into the curve, output scale s chosen so a
//    band peaking at -10 dBFS keeps its level (quieter material is lifted,
//    louder material squashed, like driving a real stage and trimming its
//    output).  w = 0 is exactly transparent.  Curves: tape (tanh), tube
//    (biased tanh, even harmonics), hard (cubic knee to a hard ceiling);
//    a curve change crossfades the old and new curve over 20 ms;
//  * exciter (Aphex-style): high-passed side-chain -> envelope-normalised
//    2nd + 3rd harmonic generator -> high-pass -> blended in as "Air";
//  * parallel distortion: driven, biased tanh -> DC block -> tone low-pass,
//    level-matched to the input by envelope followers, blended in.
class ThicknessNL
{
public:
    static constexpr float kSatRef = 0.3f;   // band peak level kept by the output scale

    void prepare (double rate, int maxBlock, int factor);
    void reset();
    void setParams (const ThicknessNLParams& p);
    void process (float* L, float* R, int n) noexcept;

private:
    static float shape (int curve, float u) noexcept;
    static float scaleFor (int type, float gain) noexcept;

    double fs = 192000.0;
    int rampLen = 128;
    dsp::LR4Crossover xo1[2], xo2[2];
    dsp::DCBlocker satDc[2], distDc[2];
    dsp::SVF exHP1[2], exHP2[2], tone[2];
    dsp::EnvFollower exEnv[2], envIn[2], envDist[2];
    ThicknessNLParams cur;
    float dX1 = -1.0f, dX2 = -1.0f, dAirF = -1.0f, dTone = -1.0f;
    dsp::Ramp g[3], sc[3], scPrev[3], w[3], air, dist, drive;
    int type[3] { 0, 1, 0 }, prevType[3] { 0, 1, 0 };   // curve now / curve fading out
    float typeMix[3] { 1.0f, 1.0f, 1.0f }, typeStep = 1.0f / 3840.0f;
    bool satOn = false, airOn = false, distOn = false, snapTypes = true;
};
} // namespace colossus
