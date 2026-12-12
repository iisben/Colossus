#pragma once

#include "../Common/DSPCommon.h"
#include "../Common/PitchShifter.h"

namespace colossus
{
struct FDNControl
{
    float scale = 1.0f;        // delay-length scale (room size)
    float rt60 = 2.5f;         // mid-band decay (s)
    float loMult = 1.0f, hiMult = 0.5f;
    float loX = 250.0f, hiX = 4000.0f;
    float diffusion = 0.75f;   // 0..1 input diffusion
    float modDepth = 0.3f;     // 0..1
    float modRate = 0.5f;      // Hz
    float freeze = 0.0f;       // 0..1 (crossfaded by the caller)
    float shimmer = 0.0f;      // 0..1 share of the loop that is pitch shifted
    int shimMode = 0;          // 0 single, 1 dual, 2 reverse-grain
    float shimSemis1 = 12.0f, shimSemis2 = -12.0f;
    float inputGain = 1.0f;    // send level (IMPACT tail boost)
};

// Feedback Delay Network reverb after Jot & Chaigne (1991):
//  * 8 or 16 delay lines with mutually prime base lengths (scaled by size),
//  * orthogonal feedback matrix: Hadamard (fast Walsh-Hadamard transform) or
//    Householder (I - 2/N 11^T), both lossless so decay is set purely by the
//  * per-line Jot attenuation filters: three-band (low / mid / high) gains
//    g = 10^(-3 d / (T60 fs)) for every line length d, giving frequency
//    dependent decay with independent low/mid/high multipliers,
//  * input diffusion (4 Schroeder all-passes per channel),
//  * slowly drifting random modulation of every delay length (Lexicon-style)
//    to break up metallic modes,
//  * shimmer: inside the loop a fraction of the output subspace is replaced by
//    its pitch-shifted copy (linear, non-expansive -> always stable),
//  * freeze: all gains -> 1 and input -> 0 (lossless recirculation).
class FDNReverb
{
public:
    static constexpr int kMaxLines = 16;

    void prepare (double fs);
    void reset();
    void setStructure (int numLines, int matrixType); // reset() afterwards
    void setControl (const FDNControl& c);
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;

    // Mean per-pass gain (used by the caller for level normalisation).
    float getMeanLoopGain() const noexcept { return meanGain; }

private:
    void hadamard (float* v) const noexcept;
    void householder (float* v) const noexcept;

    double fs = 48000.0;
    int N = 16, matrix = 1;
    std::array<dsp::DelayLine, kMaxLines> lines;
    std::array<float, kMaxLines> baseLen {}, gMid {}, rLo {}, rHi {}, lo1 {}, lo2 {}, hi1 {}, hi2 {};
    std::array<float, kMaxLines> inL {}, inR {}, outLv {}, outRv {}, dnLv {}, dnRv {};
    std::array<dsp::DriftLFO, kMaxLines> drift;
    std::array<dsp::Ramp, kMaxLines> mod;
    std::array<float, kMaxLines> modScale {};
    dsp::Ramp scaleRamp;
    float aLo = 0.0f, aHi = 0.0f;
    float meanGain = 0.0f;

    // Input diffusion: 4 all-passes per channel.
    std::array<dsp::DelayLine, 8> apLine;
    std::array<int, 8> apLen {};
    float apG = 0.6f;

    // Shimmer pitch shifters (two per side for dual mode).
    std::array<dsp::PitchShifter, 4> shifters;
    float shimmer = 0.0f;
    int shimMode = 0;
    dsp::Ramp shimRamp, inRamp;
    // Shifters that stop running keep old audio; they restart clean when the
    // shimmer (or dual mode) comes back, and dual mode fades in (50 ms).
    dsp::Ramp dualAmt;
    bool shimRun = false, dualRun = false;

    FDNControl ctl;
    float maxModSamples = 0.0f;
};
} // namespace colossus
