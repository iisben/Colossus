#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
struct ThicknessNLParams
{
    float satGain[3] { 1.0f, 1.0f, 1.0f };   // linear drive per band
    float satWeight[3] { 0.0f, 0.0f, 0.0f }; // 0..1 share of the saturation residual
    int satType[3] { 0, 1, 0 };              // 0 tape, 1 tube, 2 hard, 3 iron
    float x1 = 220.0f, x2 = 3200.0f;
    float air = 0.0f, airFreq = 4500.0f;     // exciter
    float distAmt = 0.0f, distDrive = 1.0f, distTone = 2500.0f;
};

// Two low-passes of linear phase on one input, both late by the same D samples:
// three box averages each (running sums), so a band split costs next to nothing
// and lo + mid + hi is the delayed input, exactly.  A cutoff too low for D gets
// a one-pole low-pass on top.
class LinearSplit
{
public:
    void prepare (double rate, int delay);
    void reset() noexcept;
    void set (int which, float fc) noexcept;
    // The input D samples ago; lp[0], lp[1]: the same, low-passed.
    float process (float x, float* lp) noexcept;

private:
    struct Lowpass
    {
        std::vector<float> ring[4];       // inputs of the three boxes; output, to line it up
        double sum[3] {};
        int m = 1, pad = 0;               // whole samples in a box (odd); alignment
        float edge = 0.0f, norm = 1.0f;   // share of the two samples at its ends
        float pole = 0.0f, state = 0.0f, fc = -1.0f;
    };
    Lowpass lp[2];
    std::vector<float> in;
    double fs = 192000.0;
    int D = 1, mask = 0, pos = 0;
};

// The nonlinear part of THICKNESS, run inside an OversampledStage (4x at
// 44.1/48 kHz).  Every curve is also averaged between neighbouring samples
// (first-order antiderivative), which takes the aliasing down further.
//  * 3-band saturation on linear-phase bands; each band adds the weighted
//    residual w (s model(g x) - x): drive g into the model, output scale s
//    chosen so a band peaking at -10 dBFS keeps its level (quieter material is
//    lifted, louder material squashed, like driving a real stage and trimming
//    its output).  w = 0 is exactly transparent.  Models, all with a memory
//    except "hard":
//      tape  highs lifted into the curve and lowered behind it (they saturate
//            first, their harmonics come out softer), a little hysteresis;
//      tube  lopsided curve whose bias moves with the level (even harmonics
//            that grow as it is driven);
//      hard  cubic knee to a hard ceiling;
//      iron  transformer: lows drive the core hardest, strong hysteresis.
//    A change of model crossfades the old and the new one over 20 ms;
//  * exciter: high-passed side-chain -> second and third harmonic, made with
//    Chebyshev polynomials -> high-pass -> blended in as "Air";
//  * parallel distortion in two stages (soft and lopsided, then harder), lows
//    tightened in front, tone low-pass, level-matched to the input.
class ThicknessNL
{
public:
    static constexpr float kSatRef = 0.3f;         // band peak level kept by the output scale
    static constexpr float kSplitDelay = 0.0025f;  // seconds

    void prepare (double rate, int maxBlock, int factor);
    void reset();
    void setParams (const ThicknessNLParams& p);
    void process (float* L, float* R, int n) noexcept;
    static int baseLatency (double baseRate) noexcept { return (int) std::lround (kSplitDelay * baseRate); }

private:
    static constexpr int kModels = 4;

    // First-order shelf in front of a curve and its exact inverse behind it.
    struct Emphasis
    {
        float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f;
        void set (double fLow, double fHigh, double fs) noexcept;   // gain 1 at DC; fLow/fHigh: zero/pole
    };
    struct ModelState
    {
        float xPre = 0.0f, yPre = 0.0f, xPost = 0.0f, yPost = 0.0f;   // emphasis in and out
        float u = 0.0f, root = 1.0f;                                  // last point on the curve
        float mag = 0.0f, lag = 0.0f;                                 // hysteresis, its smoothed share
        float charge = 0.0f;                                          // tube bias
        double prim = 0.0;                                            // hard: antiderivative at u
    };
    static ModelState tubeAtRest() noexcept;
    float model (int which, ModelState& s, float x, float gain) const noexcept;
    static float scaleFor (int which, float gain) noexcept;

    double fs = 192000.0;
    int rampLen = 128;
    LinearSplit split[2];
    ModelState sat[2][3][kModels];
    float lastBand[2][3] {};
    Emphasis tapeEmph, ironEmph;
    float chargeA = 0.0f, lagA = 0.0f;
    dsp::DCBlocker satDc[2], distDc[2], distMid[2], distOut[2];
    dsp::SVF exHP1[2], exHP2[2], tone[2];
    dsp::EnvFollower exEnv[2], envIn[2], envDist[2];
    float distLow[2] {}, distLowA = 0.0f, distTop[2] {}, distTopA = 0.0f;   // lows in front, highs between the stages
    struct { float u = 0.0f, root = 1.0f; } distA[2], distB[2];
    ThicknessNLParams cur;
    float dAirF = -1.0f, dTone = -1.0f;
    dsp::Ramp g[3], sc[3], scPrev[3], w[3], air, dist, drive;
    int type[3] { 0, 1, 0 }, prevType[3] { 0, 1, 0 };   // model now / model fading out
    float typeMix[3] { 1.0f, 1.0f, 1.0f }, typeStep = 1.0f / 3840.0f;
    int satWait = 0;                       // samples until the bands are filled
    float satFade = 1.0f, satFadeStep = 0.001f;
    bool satOn = false, airOn = false, distOn = false, snapTypes = true;
};
} // namespace colossus
