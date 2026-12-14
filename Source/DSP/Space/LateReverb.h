#pragma once

#include "../Common/DSPCommon.h"
#include "../Common/PitchShifter.h"
#include "../Common/SpectralShifter.h"

namespace colossus
{
struct LateControl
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

// The late field of SPACE: a feedback delay network (Jot & Chaigne 1991) whose
// feedback matrix scatters (Schlecht & Habets 2020).
//  * 8 or 16 long delay lines, read with an 8-point windowed sinc, so that the
//    highs do not fade faster than the decay settings say.
//  * Matrix: Hadamard or Householder, then sixteen short delays, then Hadamard
//    again.  Each pass multiplies the echoes by N x N, and the short delays add
//    resonances.  Lossless, so the decay is set by the attenuation alone.
//  * Jot attenuation in three bands (low / mid / high) per line.
//  * Modulation: every line length drifts a little, and eight slow rotations
//    turn pairs of lines into each other.  The rotations move the resonances
//    without bending the pitch.
//  * Outputs from the line ends and from points inside the lines: the tail
//    starts at once and has no steps.
//  * Shimmer: part of the loop turns into its pitch-shifted copy at the same
//    energy, never more, so the tail keeps its length and stays bounded.
//  * Freeze: all gains 1, input 0, lengths whole numbers: nothing is lost.
//
// Two voices share the engine.  Hall: lengths follow the room size.  Plate:
// dense from the first millisecond and bright, and the highs arrive before the
// lows, as bending waves in a steel sheet do.
//
// Works on blocks of up to kTick samples; the result does not depend on how the
// host divides them.
class LateReverb
{
public:
    enum class Voice { hall, plate };
    static constexpr int kMaxLines = 16;

    void prepare (double sampleRate, Voice voiceToUse);
    // fadeIn > 0 (samples): the input fades in, see kFeedFadeMs.  An engine that
    // restarts in the middle of a sound would otherwise fill its lines with a
    // sound that starts at once, and every line returns that step.
    void reset (int fadeIn = 0);
    void setStructure (int numLines, int matrixType);   // reset() afterwards
    // Once per control tick.  An engine that is not running only keeps its
    // design and its level up to date.
    void setControl (const LateControl& c, bool running);
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;

    // Gain that brings stationary sound to the level of the input.
    float getLevel() const noexcept { return level; }

private:
    static constexpr int kPoints = 8, kPhases = 256, kDiffusers = 4, kDispersion = 40, kGuard = dsp::kTick + kPoints;

    // Circular buffer whose first samples are repeated behind its end, so that
    // a block can be read in one piece.
    struct Ring
    {
        std::vector<float> b;
        int mask = 0;
        void prepare (int length);
        void reset() noexcept { std::fill (b.begin(), b.end(), 0.0f); }
        const float* at (int64_t index) const noexcept { return b.data() + (size_t) (index & mask); }
        void write (int64_t index, const float* x, int n) noexcept;
    };
    struct Diffuser { Ring ring; int length = 64; };

    template <int N> void run (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;
    template <int N> void shimmerBlock (float (*a)[kMaxLines], int n) noexcept;
    void chooseTaps (float scaleNow) noexcept;
    void design() noexcept;

    double fs = 48000.0;
    Voice voice = Voice::hall;
    int N = 16, matrix = 1;
    int64_t t = 0;                      // samples since reset()

    std::array<Ring, kMaxLines> lines, scatter;
    std::array<float, kMaxLines> baseLen {}, scatterGain {};
    std::array<int, kMaxLines> scatterLen {};
    std::array<std::array<int, 2>, kMaxLines> tapNow {}, tapWas {};
    std::array<std::array<float, 2>, kMaxLines> tapAt {}, tapGain {};
    alignas (16) std::array<float, kMaxLines> gMid {}, rLo {}, rHi {}, lo1 {}, lo2 {}, hi1 {}, hi2 {};
    std::array<float, kMaxLines> inL {}, inR {}, endL {}, endR {}, shL {}, shR {}, dnL {}, dnR {}, endGain {};
    std::array<dsp::DriftLFO, kMaxLines> drift;
    std::array<dsp::DriftLFO, kMaxLines / 2> turn;
    std::array<dsp::Ramp, kMaxLines> len;
    std::array<dsp::Ramp, kMaxLines / 2> co, si;
    std::array<float, kMaxLines> modScale {};
    std::vector<std::array<float, kPoints>> table;
    float aLo = 0.0f, aHi = 0.0f, level = 1.0f;
    int tapFade = 0;                    // samples since the points last moved
    bool settle = true;

    std::array<Diffuser, 2 * kDiffusers> diffusers;
    float diffG = 0.6f;
    std::array<std::array<float, kDispersion>, 2> dispZ {};
    std::array<dsp::OnePole, 2> sheet;

    // Shimmer: the spectral shifter forwards, grains backwards.
    std::array<dsp::SpectralShifter, 2> shifter;
    std::array<dsp::PitchShifter, 4> grains;
    std::array<float, 4> eIn {}, eOut {};
    float eCoeff = 0.0f;
    dsp::Ramp shimRamp, dualAmt, reverseAmt, inRamp, feed;
    bool forwardRun = false, reverseRun = false, dualRun = false;

    LateControl ctl;
    std::array<float, 8> designed {};   // the settings design() last worked from
};
} // namespace colossus
