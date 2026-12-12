#include "TruePeakLimiter.h"

namespace colossus
{
using namespace dsp;

void TruePeakLimiter::prepare (double fs, int maxBlock)
{
    phases = fs < 60000.0 ? 8 : 4;
    taps.assign ((size_t) ((phases - 1) * kTaps), 0.0f);
    for (int p = 1; p < phases; ++p)
    {
        // Point kHalf - 1 + p / phases of the window; Kaiser, beta 5.
        double w[kTaps], sum = 0.0;
        for (int k = 0; k < kTaps; ++k)
        {
            const double d = (double) k - ((double) (kHalf - 1) + (double) p / (double) phases);
            const double u = d / (double) kHalf;
            const double sinc = std::abs (d) < 1.0e-9 ? 1.0 : std::sin (kPiD * d) / (kPiD * d);
            w[k] = sinc * SincTable::bessel (5.0 * std::sqrt (std::max (0.0, 1.0 - u * u)));
            sum += w[k];
        }
        for (int k = 0; k < kTaps; ++k)
            taps[(size_t) ((p - 1) * kTaps + k)] = (float) (w[k] / sum);
    }
    for (auto& h : hist)
        h.assign ((size_t) (kTaps + maxBlock), 0.0f);
    acc.assign ((size_t) maxBlock, 0.0f);
    peak.assign ((size_t) maxBlock, 0.0f);

    // The peak between samples c and c + 1 is known at c + kHalf.  The two boxes
    // then need lengthA + lengthB - 2 samples to bring the gain down.
    const int smooth = std::max (4, (int) std::lround (kLookahead * fs) - kHalf);
    boxA.prepare (smooth / 2 + 1);
    boxB.prepare (smooth - smooth / 2 + 1);
    latency = kHalf + smooth;
    holdMin.prepare (smooth + 2 + (int) std::lround (kHold * fs));
    dl.prepare (latency + 1);
    dr.prepare (latency + 1);
    relFast = 1.0f - onePoleCoeff (0.008f, fs);
    slowDown = 1.0f - onePoleCoeff (0.5f, fs);
    slowUp = 1.0f - onePoleCoeff (0.3f, fs);
    reset();
}

void TruePeakLimiter::reset() noexcept
{
    for (auto& h : hist)
        std::fill (h.begin(), h.end(), 0.0f);
    holdMin.reset();
    boxA.reset();
    boxB.reset();
    dl.reset();
    dr.reset();
    rel = slow = minGain = 1.0f;
}

void TruePeakLimiter::process (float* L, float* R, int n) noexcept
{
    // Largest value between sample c and c + 1, c = i - kHalf.
    std::fill_n (peak.begin(), n, 0.0f);
    float* const io[2] = { L, R };
    for (int c = 0; c < 2; ++c)
    {
        float* const h = hist[c].data();   // kTaps old samples, then the new ones
        std::copy (io[c], io[c] + n, h + kTaps);
        float loudest = 0.0f;
        for (int i = 0; i < kTaps + n; ++i)
            loudest = std::max (loudest, std::abs (h[i]));
        for (int i = 0; i < n; ++i)
            peak[(size_t) i] = std::max (peak[(size_t) i], std::abs (h[i + kHalf]));
        if (loudest > 0.4f * threshold)   // points between the samples never exceed them by 8 dB in practice
            for (int p = 1; p < phases; ++p)
            {
                std::fill_n (acc.begin(), n, 0.0f);
                const float* const t = taps.data() + (p - 1) * kTaps;
                for (int k = 0; k < kTaps; ++k)
                {
                    const float g = t[k];
                    const float* __restrict x = h + 1 + k;
                    float* __restrict y = acc.data();
                    for (int i = 0; i < n; ++i)
                        y[i] += g * x[i];
                }
                for (int i = 0; i < n; ++i)
                    peak[(size_t) i] = std::max (peak[(size_t) i], std::abs (acc[(size_t) i]));
            }
        std::copy (h + n, h + n + kTaps, h);
    }

    for (int i = 0; i < n; ++i)
    {
        const float pk = peak[(size_t) i];
        const float held = holdMin.push (pk > threshold ? threshold / pk : 1.0f);
        slow += (held < slow ? slowDown : slowUp) * (held - slow);
        rel = held < rel ? held : rel + relFast * std::max (0.0f, std::min (held, slow) - rel);
        const float g = std::min (1.0f, boxB.push (boxA.push (rel)));
        minGain = std::min (minGain, g);
        dl.push (L[i]);
        dr.push (R[i]);
        L[i] = dl.read (latency) * g;
        R[i] = dr.read (latency) * g;
    }
}
} // namespace colossus
