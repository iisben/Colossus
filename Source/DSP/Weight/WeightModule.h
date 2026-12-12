#pragma once

#include "../Common/DSPCommon.h"
#include "Params/ParamEngine.h"
#include "BassVoices.h"

namespace colossus
{
// Zero-crossing tracker for the bass band.  A crossing is an upward zero
// crossing that follows a dip below -h (Schmitt-style hysteresis, h = 10 % of
// the envelope), so noise near zero cannot re-trigger it.  Gives the
// flip-flop for the octave divider and the period for the sine oscillator.
class BassTracker
{
public:
    void prepare (double fs);
    void reset();
    // Returns true on a crossing; `ago` = how many samples before the current
    // sample it happened (0..1, linear interpolation).
    bool process (float x, float env, float& ago) noexcept;
    float period() const noexcept { return periodEst; }
    float sinceCrossing() const noexcept { return sinceCross; }
    bool tracking() const noexcept { return periodEst > 0.0f && sinceCross < 2.5f * periodEst; }
    // One note alone: the last periods were alike.
    bool regular() const noexcept { return alike >= 2; }

private:
    float prev = 0.0f, periodEst = 0.0f, sinceCross = 1.0e9f, minP = 100.0f, maxP = 3000.0f;
    int alike = 0;
    bool armed = false;
};

// WEIGHT (low end).  The bass is taken apart into its partials (BassVoices);
// the generators work on each partial alone and, the simple way, on what the
// voices do not explain (attacks, noise).  Voices and rest add up to the bass,
// so one takes over from the other without a switch.
//  * psychoacoustic bass (MaxxBass-style "missing fundamental", Larsen &
//    Aarts, "Audio Bandwidth Extension", 2004): LR4 low-pass isolates the bass,
//    a nonlinear device (full-wave / half-wave rectifier, Chebyshev polynomial
//    on the envelope-normalised signal, or feedback multiplier) makes
//    harmonics, a band-pass keeps 2nd..~12th harmonics, blended back;
//  * sub-harmonic synth (dbx 120-style): the tracked bass times a flip-flop
//    square that toggles on every crossing gives an octave below that follows
//    the input envelope; for a voice: half its phase; low-passed;
//  * sub sine: a phase-locked (PLL) sine at the fundamental or an octave
//    below.  A single note is followed by its zero crossings, a chord or a mix
//    by its lowest strong voice;
//  * loudness contour (Fletcher-Munson-ish): low/high shelves boosted more
//    the quieter the input, plus a static low shelf.
// Everything is generated from the mid channel and added to both sides (the
// low end stays mono).  Not oversampled: the generated harmonics of a
// <= 250 Hz band are > 80 dB down before they could alias (logged decision).
class WeightModule
{
public:
    void prepare (double fs);
    void reset();
    void updateControl (const ParamEngine& pe, bool engaged);
    void process (float* L, float* R, int n) noexcept;

private:
    // Output for a partial of peak level 1; x: its momentary value.
    float shape (int type, float x, float& feedback) const noexcept;
    void updateVoices() noexcept;

    double fs = 48000.0;
    dsp::Enabler enable;
    bool wasIdle = true;

    // Psychoacoustic bass.
    dsp::LR4 pbIso, pbHP;
    dsp::SVF pbLP;
    dsp::EnvFollower pbEnv;   // of what the voices leave
    float fbY = 0.0f, kFb = 0.5f, w3 = 0.4f, w4 = 0.2f, w5 = 0.1f;
    // Generator switches cross-fade (20 ms) from the previous device.
    int pbType = 2, pbPrev = 2;
    dsp::Ramp pbFade;
    float dPbFreq = -1.0f, dPbChar = -1.0f;

    // The partials as each generator sees them, behind its low-pass.
    struct Seen
    {
        std::complex<float> pb, pbStep, tr, trStep, sub, subStep;
        float fb = 0.0f;
    };
    BassVoices voices;
    std::array<Seen, BassVoices::kVoices> seen;
    bool voicesRun = false;
    bool onVoice = false;                        // the sine follows a voice ...
    float voiceShare = 0.0f, voiceLevel = 0.0f;  // ... and takes its level from it (20 ms)

    // Tracking: sub octave + sine.
    dsp::LR4 trackLP, subLP;
    dsp::EnvFollower trackEnv, sineEnv;
    BassTracker tracker;
    float flip = 1.0f, phase = 0.0f, inc = 0.0f, gdSamples = 0.0f, sineGate = 0.0f, gateA = 0.0f;
    int octBit = 0;
    dsp::Ramp octFade;   // 0 = sine at the fundamental, 1 = an octave below (20 ms fade)
    float dRange = -1.0f;

    // Shelves.
    dsp::Biquad shelf[2], contourLo[2], contourHi[2];
    float dShelf = -100.0f, dShelfFreq = -1.0f, dBoost = -1.0f;
    float inMs = 0.0f, msA = 0.0f;

    dsp::Ramp pbGain, subGain, sineGain, mix;
    bool settle = true;   // first control tick after reset(): no fades
};
} // namespace colossus
