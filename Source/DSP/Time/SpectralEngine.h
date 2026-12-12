#pragma once

#include <memory>
#include <juce_dsp/juce_dsp.h>
#include "../Common/DSPCommon.h"
#include "../Common/SharedFft.h"
#include "AttackDetector.h"

namespace colossus
{
// One-resolution STFT "blur / freeze" engine (after PaulStretch, P. Nasca
// 2006, without the time stretch): Hann-windowed frames (75 % overlap) ->
// power spectrum of each side -> sustain per bin (peak hold with exponential
// release, the "Smear") -> optional frozen spectrum (captured, then
// cross-faded in) -> new phases -> inverse FFT -> Hann window -> overlap-add.
//
//  * Phases.  Random ones for every bin and frame turn a held note into a
//    narrow band of noise that flutters.  Here a peak that has the shape of a
//    steady tone keeps its phase running at its own frequency, with a slow
//    random drift, and stands still; everything else is random as before.
//  * Stereo.  Each side keeps its own magnitudes, so sounds stay where they
//    are; the phases of the sides differ (correlation ~0.3).
//  * Attacks.  After a sudden start a frame holds only the beginning of the
//    new sound.  Its level is worked out from the part of the window it fills,
//    and the frames that would already be running are added (three "virtual"
//    ones), so the texture comes in at once instead of swelling up over a
//    whole window.
//
// Real-time safety: the work for one frame is split into 6 steps (15 after an
// attack) spaced H / 20 samples apart, so it is spread over its whole hop and
// over many host callbacks, however large the host block.  The output is placed
// one hop after the frame, so the texture's (unreported, wet-only) delay is
// N + H samples.
class SpectralEngine
{
public:
    static constexpr int kMinOrder = 10, kMaxOrder = 16;

    // stagger (0..1): delays this engine's step schedule by a fraction of a
    // step gap, so engines sharing a hop do not do their heavy steps in the
    // same callback.
    void prepare (double fs, int maxOrder, float stagger = 0.0f);
    void setOrder (int newOrder) noexcept;   // takes effect immediately; call reset() after
    // reset() clears only the state of the current order, so it costs O(N).
    int getOrder() const noexcept { return order; }
    void reset() noexcept;
    // Pass band (power-complementary 1/3-octave edges); <= 0 means open.
    void setBand (float loHz, float hiHz) noexcept;
    void setControl (float sustainSeconds, bool freeze, float stereoSpread) noexcept;
    // Adds the texture of (inL, inR) into outL / outR; n <= 32.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;
    int getDelaySamples() const noexcept { return N + H; }

private:
    using Cplx = juce::dsp::Complex<float>;
    void runStep() noexcept;
    void analyse() noexcept;
    void findTones() noexcept;
    void fillSpectrum (int framesBack) noexcept;
    void overlapAdd (int framesBack) noexcept;
    void updateBandWeights() noexcept;

    double fs = 48000.0;
    int maxOrder = 13, order = 13, N = 8192, H = 2048;
    int wShift = 0;   // the Hann table is built once for 2^maxOrder; order o reads every 2^(maxOrder-o)th point
    int stepGap = 256, stepOffset = 0;
    float staggerFrac = 0.0f;
    SharedFftPtr fftPool;
    std::array<const juce::dsp::FFT*, kMaxOrder + 1> ffts {};
    std::vector<float> ringL, ringR, window, bandW, olaL, olaR;
    std::vector<Cplx> timeBuf, freqBuf;
    // Per bin.  Powers: running average, before the last attack, held, frozen,
    // what is played, and the part of it that is new since the last frame.
    std::vector<float> avg[2], before[2], held[2], frozen[2], play[2], fresh[2];
    std::vector<float> mag, jitter, phase, oldPhase, offset, oldOffset, advance;   // phases in turns
    int mask = 0;
    int64_t t = 0, frameT = 0;
    int step = 0;
    float loHz = 0.0f, hiHz = 0.0f, sustain = 0.5f, rel = 0.0f, avgCoef = 0.5f;
    float freezeAmt = 0.0f, freezeStep = 0.1f, spread = 0.7f;
    bool freezeTarget = false, freezeNow = false, captured = false;
    AttackDetector attacks;
    float stillThere = 0.0f;   // of the sound that began with the last attack
    int64_t attackT = -1;
    bool attackNew = false, bringIn = false;
    dsp::Rng rng;
};
} // namespace colossus
