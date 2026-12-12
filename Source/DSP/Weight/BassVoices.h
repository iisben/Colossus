#pragma once

#include "../Common/DSPCommon.h"
#include <complex>

namespace colossus
{
// Finds the partials of the low end (28-260 Hz), up to kVoices at a time, and
// keeps an oscillator locked to each.  A generator that works on one partial at
// a time makes no products between the notes of a chord.
//
// The signal is taken down to about 3 kHz and through 20 complex filters, six
// per octave (a product with a running phasor, then three one-poles).  Every
// 2.7 ms all voices are measured together: what a partial of a known frequency
// leaves in every filter is known, so their levels and phases solve a small
// linear system, and the turn since the last time corrects the frequencies.  A
// peak in what the voices leave unexplained starts a new one.  A voice carries
// the phase and level of its partial in the input at that very sample.
// What lags is the level after a sudden change, by about two cycles and a half;
// the caller treats the rest of the signal (input less voices) the simple way.
class BassVoices
{
public:
    static constexpr int kVoices = 8;

    struct Voice
    {
        bool on = false;
        float freq = 0.0f;                    // Hz
        float amp = 0.0f, ampStep = 0.0f;     // peak level now, change per sample
        float ampTarget = 0.0f, level = 0.0f, usual = 0.0f; // level: as measured, trusted or not; usual: over 30 ms
        std::complex<float> half { 1.0f, 0.0f }, halfStep { 1.0f, 0.0f };   // e^(j phase / 2)
        int age = 0;                          // control steps
        int band = 0;                         // filter it is measured in
        bool leaving = false;
        float trust = 0.0f;                   // 0..1: frequency and phase have settled
    };

    void prepare (double fs);
    void reset() noexcept;
    // One input sample; true when the voices were matched again (control step).
    bool process (float x) noexcept;
    // Call after reading the voices: moves the oscillators on by one sample.
    void advance() noexcept
    {
        for (auto& v : voices)
            if (v.on)
            {
                v.half *= v.halfStep;
                v.amp += v.ampStep;
            }
    }
    std::array<Voice, kVoices>& get() noexcept { return voices; }
    const std::array<Voice, kVoices>& get() const noexcept { return voices; }
    int getStep() const noexcept { return step; }   // samples between control steps
    // The bass note: the lowest voice that is not much weaker than the strongest;
    // -1: none.  It stays the bass note until it fades or a lower one has lasted
    // 160 ms, so a kick drum does not take over.
    int bassNote() noexcept;

private:
    static constexpr int kBands = 20, kEvery = 8;
    static constexpr float kLowest = 28.0f;

    struct Band
    {
        float freq = 0.0f, pole = 0.0f;
        std::complex<float> osc { 1.0f, 0.0f }, oscStep { 1.0f, 0.0f }, z[3], last;
    };

    void match() noexcept;
    int lowest (int minAge) const noexcept;
    std::complex<double> decimatorAt (double freq) const noexcept;
    // Output of filter k for a partial cos at `freq`, per e^(j phase), before the product with its phasor.
    std::complex<double> filterAt (const Band& b, double freq) const noexcept;

    double fs = 48000.0, rate = 3000.0;
    int factor = 16, step = 128, count = 0, sub = 0, leader = -1;
    dsp::SVF lp[3];
    std::array<Band, kBands> bands;
    std::array<Voice, kVoices> voices;
};
} // namespace colossus
