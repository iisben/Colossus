#pragma once

#include "DSPCommon.h"

namespace colossus::dsp
{
// Delay-line pitch shifter ("rotating tape head" / Dattorro-style): two read
// heads sweep a window W behind the write head, half a window apart, each with
// a sin^2 window so the two always sum to exactly 1 (no level wobble).
//   forward : delay changes by (1 - ratio) per sample  -> pitch = ratio
//   reverse : delay grows by (1 + ratio) per sample    -> each grain is played
//             backwards at `ratio` (smooth, swelling "reverse shimmer")
// Non-expansive (output energy <= input energy), so it is safe inside
// feedback loops such as the shimmer reverb.
class PitchShifter
{
public:
    void prepare (double sampleRate, float maxWindowMs = 150.0f)
    {
        fs = sampleRate;
        maxWindow = std::max (64.0f, maxWindowMs * 0.001f * (float) fs);
        line.prepare ((int) (6.0f * maxWindow) + 16);
        setWindowMs (std::min (80.0f, maxWindowMs));
        reset();
    }
    void reset() noexcept
    {
        line.reset();
        phase = 0.0f;
    }
    void setRatio (float r) noexcept { ratio = std::max (0.05f, std::min (4.0f, r)); }
    float getWindowSamples() const noexcept { return window; }
    void setSemitones (float st) noexcept { setRatio (std::pow (2.0f, st / 12.0f)); }
    void setWindowMs (float ms) noexcept { window = std::min (maxWindow, std::max (32.0f, ms * 0.001f * (float) fs)); }
    void setReverse (bool r) noexcept { reverse = r; }
    void setPhase (float p) noexcept { phase = p - std::floor (p); }

    float process (float x) noexcept
    {
        line.push (x);
        // Forward: d = 2 + phase*W, phase += (1-r)/W  ->  dd/dt = 1 - r.
        // Reverse: d = 2 + phase*(1+r)*W, phase += 1/W ->  dd/dt = 1 + r.
        const float inc = reverse ? 1.0f / window : (1.0f - ratio) / window;
        const float span = reverse ? window * (1.0f + ratio) : window;
        phase += inc;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f;
        if (p2 >= 1.0f)
            p2 -= 1.0f;
        const float w1 = std::sin (kPi * phase), w2 = std::sin (kPi * p2);
        return w1 * w1 * line.readLinear (2.0f + phase * span) + w2 * w2 * line.readLinear (2.0f + p2 * span);
    }

private:
    double fs = 48000.0;
    DelayLine line;
    float phase = 0.0f, ratio = 1.0f, window = 2048.0f, maxWindow = 4096.0f;
    bool reverse = false;
};
} // namespace colossus::dsp
