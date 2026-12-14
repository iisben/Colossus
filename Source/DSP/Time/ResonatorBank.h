#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
// Tuned resonator bank: one feedback comb per chord note (Karplus-Strong
// style loop, Jaffe & Smith 1983): delay = one period minus the loop filter's
// phase delay (keeps the comb in tune), a one-pole low-pass in the loop
// ("brightness", relative to the note so the timbre tracks pitch), feedback
// from the decay time (g = 10^(-3 T / T60)), and a soft clip in the loop so a
// resonance driven exactly on pitch saturates instead of running away.
// L and R combs are detuned -/+1.5 cents for a slow, wide beating.
// Root / chord changes glide the delay, the loop gain, the input gain and the
// loop filter (30 ms) instead of jumping (a jump of the loop gain against a
// loud resonance was a step); notes and the 1/sqrt(notes) bus normalisation
// fade over 50 ms, and a note that comes back starts from a silent comb (not
// the resonance it held when it stopped) with its input gliding in.
class ResonatorBank
{
public:
    static constexpr int kMaxNotes = 7;

    void prepare (double fs);
    // softStart: the input glides in (30 ms) instead of starting at once, for
    // a bank that starts in the middle of a sound.
    void reset (bool softStart = false) noexcept;
    void set (int rootNote, int chord, float decaySeconds, float brightness) noexcept;
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;

private:
    struct Comb
    {
        dsp::DelayLine line;
        float d = 100.0f, dTarget = 100.0f, g = 0.0f, inGain = 0.0f, a = 0.0f, lp = 0.0f;
        float gNow = 0.0f, inNow = 0.0f, aNow = 0.0f;   // gliding towards g, inGain, a
    };
    double fs = 48000.0;
    Comb comb[2][kMaxNotes];
    float noteGain[kMaxNotes] {}, noteTarget[kMaxNotes] {};
    float glide = 0.0f, gainStep = 0.0f, busNorm = 1.0f, busTarget = 1.0f;
};
} // namespace colossus
