#pragma once

#include "DSPCommon.h"

namespace colossus::dsp
{
// Delay-line pitch shifter ("rotating tape head", Eventide H910 lineage) with
// correlation-aligned splices.
//
// Forward mode: two read heads whose delay changes by (1 - ratio) per sample
// (output pitch = ratio).  Each head lives one window: its sin^2 window rises
// from 0, peaks, falls to 0, then the head restarts.  The heads are half a
// window apart, so the two windows always sum to exactly 1.  When a head
// restarts, its new delay is chosen within a search range to maximise the
// normalised cross-correlation with the other head's current read position
// (as in SOLA/WSOLA time-scale modification), so the two heads are in phase
// during the cross-fade: steady tones do not cancel or warble at the splice.
//
// Reverse mode (shimmer "reverse grain"): grains are played backwards at
// `ratio`, delay growing by (1 + ratio) per sample; no alignment needed.
// Switching direction crossfades the two read paths over 20 ms.
//
// Non-expansive (a convex combination of past input samples), so it is safe
// inside feedback loops.
class PitchShifter
{
public:
    void prepare (double sampleRate, float maxWindowMs = 150.0f)
    {
        fs = sampleRate;
        // Splice search resolution scales with the rate (2 samples at 44.1 /
        // 48 kHz, 8 at 192 kHz): the correlation always spans ~4 ms and the
        // cost of a restart no longer grows with the sample rate.
        step = std::max (2, (int) std::lround (fs / 24000.0));
        maxWindow = std::max (64.0f, maxWindowMs * 0.001f * (float) fs);
        bufLen = (int) (6.0f * maxWindow) + 1024;
        line.prepare (bufLen);
        setWindowMs (std::min (80.0f, maxWindowMs));
        revStep = 1.0f / std::max (1.0f, 0.02f * (float) fs);
        reset();
    }
    // fadeIn > 0 (samples): the input fades in, see kFeedFadeMs.
    void reset (int fadeIn = 0) noexcept
    {
        line.reset();
        setPhase (0.0f);
        revMix = reverse ? 1.0f : 0.0f;
        feed.reset (0.0f);
        feed.set (1.0f, fadeIn);
    }
    void setRatio (float r) noexcept { ratio = std::max (0.05f, std::min (4.0f, r)); }
    float getWindowSamples() const noexcept { return window; }
    void setSemitones (float st) noexcept { setRatio (std::pow (2.0f, st / 12.0f)); }
    void setWindowMs (float ms) noexcept
    {
        window = std::min (maxWindow, std::max (32.0f, ms * 0.001f * (float) fs));
        search = (int) std::min (0.5f * window, 0.02f * (float) fs);
    }
    void setReverse (bool r) noexcept { reverse = r; }
    // Extra fixed delay in front of the heads (micro-pitch doubler, unison).
    void setOffsetMs (float ms) noexcept
    {
        offset = std::min (std::max (2.0f, ms * 0.001f * (float) fs), 4.0f * maxWindow - 2.0f * window);
    }
    // Start the heads at window phase p (decorrelates several shifters).
    void setPhase (float p) noexcept
    {
        p -= std::floor (p);
        for (int h = 0; h < 2; ++h)
        {
            float q = p + 0.5f * (float) h;
            q -= std::floor (q);
            ph[h] = q;
            d[h] = sweepStart() + (rate() >= 0.0f ? q : -q) * sweepSpan();
        }
        revPhase = p;
    }

    float process (float x) noexcept
    {
        line.push (feed.next() * x);
        const float target = reverse ? 1.0f : 0.0f;
        if (revMix == target)
            return reverse ? processReverse() : processForward();
        // Direction change: a smoothstep blend of the two paths stays a convex
        // combination of past input, so it is still safe in a feedback loop.
        revMix = reverse ? std::min (1.0f, revMix + revStep) : std::max (0.0f, revMix - revStep);
        const float m = revMix * revMix * (3.0f - 2.0f * revMix);
        const float f = processForward(), b = processReverse();
        return f + m * (b - f);
    }

private:
    static constexpr float kMinAdvance = 0.002f;
    static constexpr int kCorrLen = 96;

    float processForward() noexcept
    {
        const float r = rate();
        const float adv = std::max (std::abs (r), kMinAdvance) / window;
        const float hi = (float) (bufLen - 8 - kCorrLen * step);
        float out = 0.0f;
        for (int h = 0; h < 2; ++h)
        {
            ph[h] += adv;
            if (ph[h] >= 1.0f)
            {
                ph[h] -= 1.0f;
                restart (h);
            }
            d[h] = std::min (hi, std::max (2.0f, d[h] + r));
            const float w = std::sin (kPi * ph[h]);
            out += w * w * line.readLinear (d[h]);
        }
        return out;
    }

    float rate() const noexcept { return 1.0f - ratio; }
    // Delay travelled over one head lifetime, and where a head starts.
    float sweepSpan() const noexcept { return window * std::abs (rate()) / std::max (std::abs (rate()), kMinAdvance); }
    float sweepStart() const noexcept { return rate() >= 0.0f ? offset : offset + sweepSpan(); }

    void restart (int h) noexcept
    {
        const float start = sweepStart();
        const int other = (int) d[1 - h];
        const int base = (int) start;
        // Normalised cross-correlation between the other head's material and
        // candidate start positions; pick the best lag in [0, search].
        float best = -2.0f;
        int bestLag = 0;
        float eo = 1.0e-9f;
        for (int m = 0; m < kCorrLen; ++m)
        {
            const float v = line.read (other + m * step);
            eo += v * v;
        }
        for (int lag = 0; lag <= search; lag += step)
        {
            float c = 0.0f, e = 1.0e-9f;
            const int at = base + lag;
            for (int m = 0; m < kCorrLen; ++m)
            {
                const float a = line.read (other + m * step), b = line.read (at + m * step);
                c += a * b;
                e += b * b;
            }
            const float score = c / std::sqrt (e * eo);
            if (score > best)
            {
                best = score;
                bestLag = lag;
            }
        }
        d[h] = start + (float) bestLag;
    }

    float processReverse() noexcept
    {
        // d = offset + phase (1 + r) W, phase += 1 / W  ->  dd/dt = 1 + r.
        const float span = window * (1.0f + ratio);
        revPhase += 1.0f / window;
        revPhase -= std::floor (revPhase);
        float p2 = revPhase + 0.5f;
        if (p2 >= 1.0f)
            p2 -= 1.0f;
        const float w1 = std::sin (kPi * revPhase), w2 = std::sin (kPi * p2);
        return w1 * w1 * line.readLinear (offset + revPhase * span) + w2 * w2 * line.readLinear (offset + p2 * span);
    }

    double fs = 48000.0;
    DelayLine line;
    Ramp feed;
    int bufLen = 4096, search = 256, step = 2;
    float ratio = 1.0f, window = 2048.0f, maxWindow = 4096.0f, offset = 2.0f;
    float ph[2] { 0.0f, 0.5f }, d[2] { 2.0f, 2.0f }, revPhase = 0.0f;
    float revMix = 0.0f, revStep = 1.0f / 960.0f;   // 0 forward .. 1 reverse
    bool reverse = false;
};
} // namespace colossus::dsp
