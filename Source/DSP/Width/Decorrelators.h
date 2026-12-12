#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
// Velvet-noise decorrelator after Alary, Politis & Välimäki, "Velvet-noise
// decorrelator" (DAFx-17), with the log-distributed impulse positions and
// segmented decay envelope of Schlecht's optimised VND.
//
// Two different sparse sequences (L and R) are generated from the seed.  The
// decorrelated signal is their difference, (V_L*x - V_R*x)/sqrt(2); both
// sequences share an identical first tap so it cancels: no direct (panned)
// copy of the input leaks through, only diffuse, decorrelated energy.
// Convolution is sparse: ~30 taps per sequence, no FFT needed.
class VelvetDecorrelator
{
public:
    static constexpr int kMaxTaps = 40;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        line.prepare ((int) (0.045 * fs) + 8);
        fadeStep = 1.0f / (0.05f * (float) fs);
        reset();
    }
    void reset() noexcept
    {
        line.reset();
        fade = 1.0f;
        prevValid = false;
    }

    // Regenerates the sequences (crossfades from the previous ones unless
    // `crossfade` is false).  Callers wait for fading() to clear before the
    // next call: restarting a fade mid-way would jump the output.
    void generate (uint32_t seed, float lengthMs, bool crossfade = true, int numTaps = 30) noexcept
    {
        prev = cur;
        prevValid = curValid;
        build (cur, seed, lengthMs, std::min (numTaps, kMaxTaps));
        curValid = true;
        fade = (prevValid && crossfade) ? 0.0f : 1.0f;
    }
    bool fading() const noexcept { return fade < 1.0f; }

    float process (float x) noexcept
    {
        line.push (x);
        float y = apply (cur);
        if (fade < 1.0f)
        {
            fade = std::min (1.0f, fade + fadeStep);
            y = apply (prev) + fade * (y - apply (prev));
        }
        return y;
    }

private:
    struct Seq
    {
        std::array<int, kMaxTaps> posL {}, posR {};
        std::array<float, kMaxTaps> gL {}, gR {};
        int n = 0;
    };

    float apply (const Seq& s) const noexcept
    {
        float a = 0.0f, b = 0.0f;
        for (int k = 0; k < s.n; ++k)
        {
            a += s.gL[(size_t) k] * line.read (s.posL[(size_t) k]);
            b += s.gR[(size_t) k] * line.read (s.posR[(size_t) k]);
        }
        return (a - b) * 0.70710678f;
    }

    void build (Seq& s, uint32_t seed, float lengthMs, int m) noexcept
    {
        const float len = std::max (8.0f, lengthMs * 0.001f * (float) fs);
        const float alpha = 2.5f;                        // log distribution: denser at the start
        const float denom = std::exp (alpha) - 1.0f;
        for (int side = 0; side < 2; ++side)
        {
            dsp::Rng rng;
            rng.seed (seed * 2654435761u + (uint32_t) side * 40503u + 17u);
            auto& pos = side == 0 ? s.posL : s.posR;
            auto& g = side == 0 ? s.gL : s.gR;
            double energy = 0.0;
            for (int k = 0; k < m; ++k)
            {
                const float b0 = len * (std::exp (alpha * (float) k / (float) m) - 1.0f) / denom;
                const float b1 = len * (std::exp (alpha * (float) (k + 1) / (float) m) - 1.0f) / denom;
                int p = (int) (b0 + rng.uni() * std::max (0.0f, b1 - b0 - 1.0f));
                if (k == 0)
                    p = 0;
                // Segmented exponential decay: -12 dB over the first half, -30 dB by the end.
                const float t = (float) p / len;
                const float envDb = t < 0.5f ? -24.0f * t : -12.0f - 36.0f * (t - 0.5f);
                const float sign = (k == 0) ? 1.0f : (rng.uni() < 0.5f ? -1.0f : 1.0f);
                pos[(size_t) k] = p;
                g[(size_t) k] = sign * std::pow (10.0f, envDb / 20.0f);
                energy += (double) g[(size_t) k] * g[(size_t) k];
            }
            const float norm = (float) (1.0 / std::sqrt (energy + 1e-12));
            for (int k = 0; k < m; ++k)
                g[(size_t) k] *= norm;
        }
        // Identical first tap in both sequences -> it cancels in the difference.
        s.gR[0] = s.gL[0];
        s.n = m;
    }

    double fs = 48000.0;
    dsp::DelayLine line;
    Seq cur, prev;
    bool curValid = false, prevValid = false;
    float fade = 1.0f, fadeStep = 0.001f;
};

// Randomised-phase all-pass cascade decorrelator (Schroeder pseudo-stereo idea).
// Two different cascades of 2nd-order all-passes (random centre frequencies and
// Qs from the seed); the output is their difference / sqrt(2).  At low
// frequencies both cascades are near zero phase, so the difference vanishes —
// bass is never panned, only the mids/highs are decorrelated.
class AllpassDecorrelator
{
public:
    static constexpr int kStages = 10;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        fadeStep = 1.0f / (0.05f * (float) fs);
        reset();
    }
    void reset() noexcept
    {
        for (auto& st : a) st.reset();
        for (auto& st : b) st.reset();
        for (auto& st : pa) st.reset();
        for (auto& st : pb) st.reset();
        fade = 1.0f;
    }
    void generate (uint32_t seed, bool crossfade = true) noexcept
    {
        pa = a;
        pb = b;
        dsp::Rng rng;
        rng.seed (seed * 747796405u + 991u);
        for (int k = 0; k < kStages; ++k)
        {
            const float fa = 200.0f * std::pow (70.0f, rng.uni());
            const float fb = 200.0f * std::pow (70.0f, rng.uni());
            a[(size_t) k].set (fa, 0.6f + 2.4f * rng.uni(), fs);
            b[(size_t) k].set (fb, 0.6f + 2.4f * rng.uni(), fs);
        }
        fade = (generated && crossfade) ? 0.0f : 1.0f;
        generated = true;
    }
    bool fading() const noexcept { return fade < 1.0f; }
    float process (float x) noexcept
    {
        float ya = x, yb = x;
        for (int k = 0; k < kStages; ++k)
        {
            ya = a[(size_t) k].processAP (ya);
            yb = b[(size_t) k].processAP (yb);
        }
        float y = (ya - yb) * 0.70710678f;
        if (fade < 1.0f)
        {
            float qa = x, qb = x;
            for (int k = 0; k < kStages; ++k)
            {
                qa = pa[(size_t) k].processAP (qa);
                qb = pb[(size_t) k].processAP (qb);
            }
            fade = std::min (1.0f, fade + fadeStep);
            const float old = (qa - qb) * 0.70710678f;
            y = old + fade * (y - old);
        }
        return y;
    }

private:
    double fs = 48000.0;
    std::array<dsp::SVF, kStages> a, b, pa, pb;
    float fade = 1.0f, fadeStep = 0.001f;
    bool generated = false;
};
} // namespace colossus
