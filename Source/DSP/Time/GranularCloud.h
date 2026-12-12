#pragma once

#include <vector>
#include "../Common/DSPCommon.h"
#include "AttackDetector.h"

namespace colossus
{
struct GranularParams
{
    float sizeMs = 120.0f;     // grain length
    float density = 18.0f;     // grains per second
    float spray = 0.4f;        // 0..1: random start up to 1.5 s back in time
    float pitch = 0.0f;        // semitones
    float pitchRand = 0.0f;    // +/- semitones
    float reverse = 0.2f;      // probability
    float pan = 0.7f;          // random pan width
};

// Granular cloud (after Roads, "Microsound", 2001): the input is recorded
// into a rolling 5 s stereo buffer; grains (Hann-windowed) start at random
// points up to 1.5 s back, with random pitch, direction and pan.  Grain onsets
// are jittered (+/-50 % of the mean interval) so the cloud never buzzes at the
// density rate.
//  * Reading: windowed sinc, its cutoff lowered with the pitch, so nothing
//    folds back.
//  * Stereo: a grain plays both sides; panning moves the middle and leans
//    towards the side it moves to.  Pan 0 leaves the picture as it is.
//  * Attacks: a forward grain that would run over an attack starts right at
//    it, at full level, instead of fading across it.
//  * Held notes: the start of a grain moves by up to 10 ms to where its wave
//    lies on that of the previous one (same pitch only), so overlapping grains
//    add up instead of cancelling at random.
// Level: sparse grains play at unity, dense clouds are normalised by the
// grains that sound at the moment and by how well they add up.
class GranularCloud
{
public:
    void prepare (double fs);
    void reset() noexcept;
    void setParams (const GranularParams& p) noexcept { prm = p; }
    // Records (inL, inR) and adds the grains into (outL, outR).  New grains
    // start only while `spawn` is true; running grains always finish.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, bool spawn) noexcept;
    float getTailSeconds() const noexcept;
    bool busy() const noexcept;

private:
    static constexpr int kVoices = 48, kWin = 1024;
    struct Grain
    {
        bool on = false;
        bool sharp = false;        // begins at an attack
        int kernel = 0;
        double pos = 0.0, rate = 1.0;
        float ph = 0.0f, inc = 0.0f;
        float ll = 1.0f, rl = 0.0f, lr = 0.0f, rr = 1.0f;   // L/R in -> L/R out
    };
    // Sinc kernels for pitches a quarter octave apart (1x to 4x speed).
    static constexpr int kKernels = 9, kKernelPhases = 256, kMaxPoints = 48, kGuard = 64;
    struct Kernel { int points = 12; std::vector<float> taps; };
    static const std::array<Kernel, kKernels>& kernels();
    void read (const Grain& g, float& l, float& r) const noexcept;
    float align (double pos, double ref, double range) noexcept;
    void spawnGrain() noexcept;

    double fs = 48000.0;
    std::vector<float> buf[2];
    int64_t mask = 0, w = 0;   // w: samples recorded since the last reset
    // Every 8th sample of the low-passed middle, for the alignment.
    int thin = 8, thinCount = 0, last = -1;
    std::vector<float> slim;
    float lpA = 0.0f, lp1 = 0.0f, lp2 = 0.0f, fit = 0.0f, crowd = 0.0f;
    AttackDetector attacks;
    std::array<int64_t, 16> attackAt {};
    int attackCount = 0;
    Grain grains[kVoices];
    double untilNext = 0.0;
    GranularParams prm;
    float win[kWin + 2] {};
    dsp::Rng rng;
};
} // namespace colossus
