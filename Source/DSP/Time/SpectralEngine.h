#pragma once

#include <memory>
#include <juce_dsp/juce_dsp.h>
#include "../Common/DSPCommon.h"

namespace colossus
{
// One-resolution STFT "blur / freeze" engine (PaulStretch idea, P. Nasca 2006,
// without the time stretch): Hann-windowed frames (75 % overlap) -> power
// spectrum -> per-bin sustain (power peak-hold with exponential release, the
// "Smear") -> optional frozen spectrum (captured, then cross-faded in) ->
// random phase per bin and frame (partially correlated between L and R) ->
// inverse FFT -> Hann synthesis window -> overlap-add.
//
// The magnitude is the mean of the L and R power spectra, so side-only
// content is kept.  Real-time safety: the work for one frame is split into 6
// steps (2 forward FFTs, spectral processing, 2 inverse FFTs, overlap-add)
// that run on successive process() calls (at most one per call; calls carry
// <= 32 samples), so a big frame never lands in a single control tick.  The
// smallest hop (N = 1024 -> H = 256 = 8 calls) leaves room for all 6.  The
// output is placed one hop after the frame, so the texture's (unreported,
// wet-only) delay is N + H samples.
class SpectralEngine
{
public:
    static constexpr int kMinOrder = 10, kMaxOrder = 16;

    void prepare (double fs, int maxOrder);
    void setOrder (int newOrder) noexcept;   // takes effect immediately; call reset() after
    int getOrder() const noexcept { return order; }
    void reset() noexcept;
    // Pass band (power-complementary 1/3-octave edges); <= 0 means open.
    void setBand (float loHz, float hiHz) noexcept;
    void setControl (float sustainSeconds, bool freeze, float stereoSpread) noexcept;
    // Adds the texture of (inL, inR) into outL / outR; n <= 32.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;
    int getDelaySamples() const noexcept { return N + H; }

private:
    void runStep() noexcept;
    void updateBandWeights() noexcept;

    double fs = 48000.0;
    int maxOrder = 13, order = 13, N = 8192, H = 2048;
    std::vector<std::unique_ptr<juce::dsp::FFT>> ffts;
    std::vector<float> ringL, ringR, window, work, workR, avg, held, frozen, bandW, olaL, olaR;
    int mask = 0;
    float levelCorr = 1.0f;
    int64_t t = 0, frameT = 0;
    int step = 0;
    float loHz = 0.0f, hiHz = 0.0f, sustain = 0.5f, rel = 0.0f, avgCoef = 0.5f;
    float freezeAmt = 0.0f, freezeStep = 0.1f, spread = 0.7f;
    bool freezeTarget = false, captured = false;
    dsp::Rng rng;
};
} // namespace colossus
