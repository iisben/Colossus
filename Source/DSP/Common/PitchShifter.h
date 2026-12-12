#pragma once

#include "DSPCommon.h"

namespace colossus::dsp
{
// Delay-line pitch shifter for small detunes and for the shimmer loops
// (Eventide H910 / H949 lineage).
//
// Forward mode: one read head moves by (1 - ratio) samples per sample (output
// pitch = ratio).  When it reaches the end of its range, a second head starts
// at the other end and takes over in a short cross-fade.  The second head
// starts where the normalised cross-correlation with the first one is highest,
// to a fraction of a sample, so steady tones pass the splice without a dip.
// Between splices a single head plays: no comb filter.
//
// Reverse mode (shimmer "reverse grain"): grains are played backwards at
// `ratio`, delay growing by (1 + ratio) per sample; no alignment needed.
// Switching direction crossfades the two read paths over 20 ms.
//
// In a feedback loop (setConvex) the output is a convex combination of past
// input samples, so it cannot grow.  Otherwise a splice of unlike material
// keeps its power instead.
class PitchShifter
{
public:
    void prepare (double sampleRate, float maxWindowMs = 150.0f)
    {
        fs = sampleRate;
        // Splice search resolution scales with the rate (2 samples at 44.1 /
        // 48 kHz, 8 at 192 kHz): the correlation always spans ~4 ms and the
        // cost of a splice does not grow with the sample rate.
        step = std::max (2, (int) std::lround (fs / 24000.0));
        maxWindow = std::max (64.0f, maxWindowMs * 0.001f * (float) fs);
        bufLen = (int) (6.0f * maxWindow + 0.025f * (float) fs) + 1024;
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
    void setSemitones (float st) noexcept { setRatio (std::pow (2.0f, st / 12.0f)); }
    // The way a head travels before it is spliced.
    void setWindowMs (float ms) noexcept
    {
        window = std::min (maxWindow, std::max (32.0f, ms * 0.001f * (float) fs));
        search = (int) std::min (0.02f * (float) fs, std::max (0.012f * (float) fs, 0.5f * window));
    }
    float getWindowSamples() const noexcept { return window; }
    void setReverse (bool r) noexcept { reverse = r; }
    void setConvex (bool c) noexcept { convex = c; }
    // Extra fixed delay in front of the heads (micro-pitch doubler, unison).
    void setOffsetMs (float ms) noexcept
    {
        offset = std::min (std::max (kMinDelay, ms * 0.001f * (float) fs), 4.0f * maxWindow - 2.0f * window);
    }
    // Start part of the way along the range (decorrelates several shifters).
    void setPhase (float p) noexcept
    {
        p -= std::floor (p);
        head = 0;
        fade = 1.0f;
        headOffset = offset;
        d[0] = d[1] = offset + (rate() >= 0.0f ? p : 1.0f - p) * window;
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
    static constexpr float kMinDelay = DelayLine::kMinSinc + 1.0f;
    static constexpr float kFadeSeconds = 0.02f;
    static constexpr int kCorrLen = 96;

    float processForward() noexcept
    {
        const float r = rate();
        const float hi = (float) (bufLen - 8 - kCorrLen * step);
        for (auto& v : d)
            v = std::min (hi, std::max (kMinDelay, v + r));
        if (fade >= 1.0f)
        {
            // The range is window + search long.  A head that moves away from
            // the input starts at the near end, one that approaches it at the
            // far end; it must be out of the fade before it gets there.
            const float far = offset + window + (float) search, v = d[head], moved = offset - headOffset;
            const bool nearEnd = v > far || v < offset || v + r * fadeLength() > far || v + r * fadeLength() < offset;
            if (nearEnd || std::abs (moved) > 0.0005f * (float) fs)   // at the end, or the delay was changed
            {
                splice (nearEnd ? (r < 0.0f ? offset + window : offset) : v + moved);
                headOffset = offset;
                fadeStep = 1.0f / fadeLength();
                fade = 0.0f;
            }
            else
                return line.readSinc (*sinc, v);
        }
        fade = std::min (1.0f, fade + fadeStep);
        const float s = std::sin (0.5f * kPi * fade), in = s * s, out = 1.0f - in;
        const float norm = convex ? 1.0f : 1.0f / std::sqrt (in * in + out * out + 2.0f * likeness * in * out);
        return norm * (out * line.readSinc (*sinc, d[1 - head]) + in * line.readSinc (*sinc, d[head]));
    }

    float rate() const noexcept { return 1.0f - ratio; }
    float fadeLength() const noexcept
    {
        return std::max (16.0f, std::min (kFadeSeconds * (float) fs, 0.5f * window / std::max (1.0e-3f, std::abs (rate()))));
    }

    // Starts the other head between `start` and `start` + search.
    void splice (float start) noexcept
    {
        const float from = d[head];
        const int other = (int) from, base = (int) start;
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
        likeness = clamp01 (best);
        head = 1 - head;
        d[head] = (float) (base + bestLag) + refine (from, base + bestLag);
    }

    // The search above steps by `step` samples, which is half a cycle at 12 kHz.
    // Now sample by sample around the best lag, and between samples from the
    // shape of the peak, so that the heads agree in the highs too.
    float refine (float otherDelay, int at) const noexcept
    {
        constexpr int kMaxSpan = 9;
        const int reach = step + 1, count = 2 * reach + 1;
        if (count > 2 * kMaxSpan + 1 || at - reach < 1)
            return 0.0f;
        const int other = (int) otherDelay;
        float score[2 * kMaxSpan + 1] {};
        int best = 0;
        for (int i = 0; i < count; ++i)
        {
            float c = 0.0f, e = 1.0e-9f;
            for (int m = 0; m < kCorrLen; ++m)
            {
                const float a = line.read (other + m), b = line.read (at + i - reach + m);
                c += a * b;
                e += b * b;
            }
            score[i] = c / std::sqrt (e);
            if (score[i] > score[best])
                best = i;
        }
        float shift = (float) (best - reach);
        if (best > 0 && best < count - 1)
        {
            const float a = score[best - 1], b = score[best], c = score[best + 1], q = a - 2.0f * b + c;
            if (q < 0.0f)
                shift += 0.5f * (a - c) / q;
        }
        return shift + otherDelay - (float) other;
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
        return w1 * w1 * line.readSinc (*sinc, offset + revPhase * span) + w2 * w2 * line.readSinc (*sinc, offset + p2 * span);
    }

    double fs = 48000.0;
    DelayLine line;
    const SincTable* sinc = &SincTable::get();
    Ramp feed;
    int bufLen = 4096, search = 256, step = 2, head = 0;
    float ratio = 1.0f, window = 2048.0f, maxWindow = 4096.0f, offset = kMinDelay, headOffset = kMinDelay;
    float d[2] { kMinDelay, kMinDelay }, revPhase = 0.0f;
    float fade = 1.0f, fadeStep = 1.0f, likeness = 1.0f;   // 1: the splice is over
    float revMix = 0.0f, revStep = 1.0f / 960.0f;   // 0 forward .. 1 reverse
    bool reverse = false, convex = false;
};
} // namespace colossus::dsp
