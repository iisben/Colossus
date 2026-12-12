#pragma once

#include "../Common/DSPCommon.h"
#include "../Common/PitchShifter.h"
#include "../Common/SpectralShifter.h"
#include "../Common/OversampledStage.h"
#include "ThicknessNL.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// THICKNESS (density).  Linear layers at the base rate, then the nonlinear
// stage oversampled:
//  * micro-pitch doubler (Eventide H910 trick): L +cents / R -cents through
//    smooth two-head delay-line shifters with independent pre-delays;
//  * ensemble (Roland Dimension D style): one BBD-like line (pre/post
//    low-pass, gentle companding saturation) read by two taps swept by a
//    rounded triangle in anti-phase; L = A - 0.4 B, R = B - 0.4 A, so the
//    pitch wobble cancels in the mono sum.  4 modes + continuous depth;
//  * unison: 2..8 static-detune voices (pitch shifters with spread pre-delays)
//    panned alternately across the stereo field;
//  * octave layers -2, -1, +1 octave and +7 semitones from one polyphonic
//    spectral shifter, with the formants kept as far as wanted (low layers
//    low-passed, high layers high-passed), about 37 ms behind the sound;
//  * ThicknessNL (saturation, exciter, distortion) in an OversampledStage.
// Latency = the oversampler's (fixed); while the module is off the signal
// goes through a matching delay so the plug-in latency never changes.
class ThicknessModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged);
    void process (float* L, float* R, int n) noexcept;
    int getLatency() const noexcept { return latency; }

private:
    void resetLayers();

    double fs = 48000.0;
    dsp::Enabler enable;
    bool wasIdle = true;
    int warm = 0, latency = 0;
    dsp::DelayLine dryL, dryR;

    // Doubler.
    dsp::PitchShifter dbl[2];
    dsp::Ramp dblAmt;
    bool dblRun = false;

    // Ensemble.
    dsp::DelayLine ens;
    dsp::SVF ensPre, ensPostA, ensPostB;
    float ensPhase = 0.0f, ensInc = 0.0f, ensTri = 0.0f, ensTriA = 0.0f;
    dsp::Ramp ensAmt, ensDepth, ensCenter;
    bool ensRun = false;
    dsp::Ramp ensFeed;
    // Mode constants glide (50 ms) so a mode change never jerks the read taps.
    float ensRateS = 0.0f, ensDepthMsS = 0.0f, ensCentreMsS = 0.0f, ensModeA = 0.0f;

    // Unison.
    static constexpr int kMaxVoices = 8;
    dsp::PitchShifter uni[kMaxVoices];
    // Voice gains, pans and the 1/sqrt(V) normalisation fade over 20 ms when
    // the voice count changes (they used to step: clicks).
    dsp::Ramp uniGain[kMaxVoices], uniAmt, uniNorm, uniPanL[kMaxVoices], uniPanR[kMaxVoices];
    bool uniRun = false;
    bool settle = true;   // nothing processed since reset(): land on targets, no fades
    int feedFade = 0;     // kFeedFadeMs in samples

    // Octave layers: -24, -12, +12, +7 semitones.
    dsp::SpectralShifter oct;
    dsp::SVF octFilt[4];
    dsp::SVF octDc[2];   // 30 Hz high-pass: keeps the octave-down layers out of the infrasonic range
    dsp::Ramp octAmt[4];
    bool octRun[4] {};

    // Nonlinear stage + air shelf.
    dsp::OversampledStage<ThicknessNL> nl;
    ThicknessNLParams nlp;
    dsp::Biquad airShelf[2];
    float dShelf = -1.0f, dShelfF = -1.0f;

    dsp::Ramp mix;
    std::array<float, dsp::kTick> wl {}, wr {};
};
} // namespace colossus
