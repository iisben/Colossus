#pragma once

#include <vector>
#include "../Common/DSPCommon.h"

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
// into a rolling 5 s stereo buffer; grains (Hann-windowed, Hermite-
// interpolated reads) start at random points up to 1.5 s back, with random
// pitch, direction and pan.  Grain onsets are jittered (+/-50 % of the mean
// interval) so the cloud never buzzes at the density rate.  Each grain reads
// one input channel (random), so side-only content is not lost; output is
// constant-power panned.  Level: sparse grains play at unity, dense clouds
// are normalised by the expected number of overlapping grains.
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
        int src = 0;
        double pos = 0.0, rate = 1.0;
        float ph = 0.0f, inc = 0.0f, gl = 0.0f, gr = 0.0f;
    };
    void spawnGrain() noexcept;
    float readAt (int ch, double pos) const noexcept;

    double fs = 48000.0;
    std::vector<float> buf[2];
    int64_t mask = 0, w = 0;   // w: samples recorded since the last reset
    Grain grains[kVoices];
    double untilNext = 0.0;
    GranularParams prm;
    float win[kWin + 2] {};
    dsp::Rng rng;
};
} // namespace colossus
