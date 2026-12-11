#include "Telemetry.h"
#include <cstring>

namespace colossus::ui
{
namespace
{
float loudness01 (float linear) noexcept
{
    return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (linear, -100.0f) + 60.0f) / 60.0f);
}

void follow (float& state, float target, float attack, float release) noexcept
{
    state += (target - state) * (target > state ? attack : release);
}
} // namespace

// ------------------------------------------------------------------ FieldModel
void FieldModel::tick (Meters& m)
{
    const int n = m.scope.pop (popL.data(), popR.data(), (int) popL.size());
    std::array<float, kRays> fresh {};
    float total = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float l = popL[(size_t) i], r = popR[(size_t) i];
        float mid = (l + r) * 0.70710678f, side = (r - l) * 0.70710678f;
        if (mid < 0.0f)   // the lower half-plane mirrors the upper one
        {
            mid = -mid;
            side = -side;
        }
        const float p = mid * mid + side * side;
        if (p < 1.0e-12f)
            continue;
        const float pos = (std::atan2 (side, mid) / juce::MathConstants<float>::pi + 0.5f) * (float) (kRays - 1);
        const int k = juce::jlimit (0, kRays - 1, (int) pos);
        const float t = pos - (float) k;
        fresh[(size_t) k] += p * (1.0f - t);
        if (k + 1 < kRays)
            fresh[(size_t) k + 1] += p * t;
        total += p;
    }

    // Leaky power per angle (~120 ms), then the shape relative to the strongest ray.
    float strongest = 0.0f, sum = 0.0f, weighted = 0.0f;
    for (int k = 0; k < kRays; ++k)
    {
        auto& pw = power[(size_t) k];
        pw = pw * 0.72f + fresh[(size_t) k];
        strongest = std::max (strongest, pw);
        sum += pw;
        weighted += pw * std::abs (angleOf (k));
    }
    for (int k = 0; k < kRays; ++k)
        shape[(size_t) k] = strongest > 1.0e-10f ? std::sqrt (power[(size_t) k] / strongest) : 0.0f;
    follow (spread, sum > 1.0e-10f ? weighted / (sum * juce::MathConstants<float>::halfPi) : 0.0f, 0.3f, 0.3f);

    // Overall length breathes with the level (auto-ranged so quiet material still reads).
    const float rmsNow = n > 0 ? std::sqrt (total / (float) n) : 0.0f;
    follow (norm, std::max (rmsNow, 1.0e-4f), 0.5f, 0.02f);
    // A present signal always draws a readable fan; its loudness makes the fan breathe.
    const float level = n > 0 && rmsNow > 2.0e-5f ? 0.4f + 0.6f * std::sqrt (juce::jlimit (0.0f, 1.0f, rmsNow / (norm * 1.12f))) : 0.0f;

    for (int k = 0; k < kRays; ++k)
    {
        const float a = shape[(size_t) std::max (0, k - 1)], b = shape[(size_t) k], c = shape[(size_t) std::min (kRays - 1, k + 1)];
        follow (rays[(size_t) k], std::min (1.0f, (0.25f * a + 0.5f * b + 0.25f * c) * 1.25f) * level, 0.6f, 0.2f);
    }

    const float c = m.correlation.load (std::memory_order_relaxed);
    correlation += (c - correlation) * 0.25f;
    lowest = std::min (correlation, lowest + 0.006f);

    const float l = m.outRms[0].load (std::memory_order_relaxed), r = m.outRms[1].load (std::memory_order_relaxed);
    follow (left, loudness01 (l), 0.5f, 0.12f);
    follow (right, loudness01 (r), 0.5f, 0.12f);
    follow (energy, loudness01 (std::sqrt (0.5f * (l * l + r * r))), 0.5f, 0.12f);
}

// --------------------------------------------------------------- SpectrumModel
SpectrumModel::SpectrumModel() : ring ((size_t) kSize, 0.0f), work ((size_t) (2 * kSize), 0.0f), window ((size_t) kSize, 0.0f)
{
    juce::dsp::WindowingFunction<float>::fillWindowingTables (window.data(), (size_t) kSize, juce::dsp::WindowingFunction<float>::hann, false);
    db.fill (kBottomDb);
    hold.fill (kBottomDb);
}

void SpectrumModel::tick (Meters& m, double sampleRate)
{
    const int n = m.spectrum.pop (popL.data(), popR.data(), (int) popL.size());
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) writePos] = 0.5f * (popL[(size_t) i] + popR[(size_t) i]);
        writePos = (writePos + 1) & (kSize - 1);
    }
    if (n == 0)
    {
        for (int k = 0; k < kBins; ++k)
        {
            db[(size_t) k] = std::max (kBottomDb, db[(size_t) k] - 1.5f);
            hold[(size_t) k] = std::max (db[(size_t) k], hold[(size_t) k] - 0.5f);
        }
        low *= 0.9f;
        return;
    }
    for (int i = 0; i < kSize; ++i)
        work[(size_t) i] = ring[(size_t) ((writePos + i) & (kSize - 1))] * window[(size_t) i];
    std::fill (work.begin() + kSize, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);

    const double fs = std::max (8000.0, sampleRate);
    const float scale = 4.0f / (float) kSize;   // Hann coherent gain 0.5, one-sided
    float lowSum = 0.0f;
    int lowCount = 0;
    for (int k = 0; k < kBins; ++k)
    {
        const double f0 = frequencyOf ((float) k / (float) kBins), f1 = frequencyOf ((float) (k + 1) / (float) kBins);
        const double fc = std::sqrt (f0 * f1);
        const double b0 = f0 / fs * kSize, b1 = f1 / fs * kSize;
        float mag = 0.0f;
        if (b1 - b0 < 1.0)
        {
            const double b = juce::jlimit (0.0, (double) (kSize / 2 - 2), fc / fs * kSize);
            const int i0 = (int) b;
            const float t = (float) (b - i0);
            mag = work[(size_t) i0] + t * (work[(size_t) i0 + 1] - work[(size_t) i0]);
        }
        else
            for (int b = (int) b0; b < std::min ((int) b1 + 1, kSize / 2); ++b)
                mag = std::max (mag, work[(size_t) b]);
        const float d = juce::Decibels::gainToDecibels (mag * scale, -140.0f) + 4.5f * (float) std::log2 (fc / 1000.0);
        auto& s = db[(size_t) k];
        s += (d - s) * (d > s ? 0.55f : 0.14f);
        s = std::max (s, kBottomDb);
        hold[(size_t) k] = std::max (s, hold[(size_t) k] - 0.4f);
        if (fc < 120.0)
        {
            lowSum += norm (s);
            ++lowCount;
        }
    }
    const float lowNow = lowCount > 0 ? lowSum / (float) lowCount : 0.0f;
    low += (lowNow - low) * (lowNow > low ? 0.5f : 0.15f);
}

// ------------------------------------------------------------------ LevelModel
void LevelModel::tick (Meters& m)
{
    auto update = [] (Bar& b, float peakLinear, float rmsLinear) {
        const float dp = juce::Decibels::gainToDecibels (peakLinear, -100.0f);
        const float dr = juce::Decibels::gainToDecibels (rmsLinear, -100.0f);
        b.peak = std::max (dp, b.peak - 1.3f);
        b.rms += (dr - b.rms) * 0.3f;
        if (dp >= b.hold)
        {
            b.hold = dp;
            b.holdTicks = 45;
        }
        else if (--b.holdTicks <= 0)
            b.hold = std::max (-100.0f, b.hold - 0.9f);
        b.clipTicks = peakLinear >= 0.999f ? 60 : std::max (0, b.clipTicks - 1);
    };
    for (size_t c = 0; c < 2; ++c)
    {
        update (in[c], m.inPeak[c].load (std::memory_order_relaxed), m.inRms[c].load (std::memory_order_relaxed));
        update (out[c], m.outPeak[c].load (std::memory_order_relaxed), m.outRms[c].load (std::memory_order_relaxed));
    }
    autoGainDb += (m.autoGainDb.load (std::memory_order_relaxed) - autoGainDb) * 0.3f;
    limiterDb += (m.limiterGainDb.load (std::memory_order_relaxed) - limiterDb) * 0.3f;
}

// ------------------------------------------------------------------- Telemetry
void Telemetry::tick (Meters& m, double sampleRate)
{
    field.tick (m);
    spectrum.tick (m, sampleRate);
    levels.tick (m);
    hit = m.impactFlash.exchange (0.0f, std::memory_order_relaxed) > 0.0f;
    hitGlow = hit ? 1.0f : (hitGlow > 0.004f ? hitGlow * 0.86f : 0.0f);

    struct Stamp
    {
        void add (float v) noexcept
        {
            juce::uint32 bits;
            std::memcpy (&bits, &v, sizeof (bits));
            h = (h ^ bits) * 16777619u;
        }
        juce::uint32 h = 2166136261u;
    };
    Stamp scope;
    for (float v : field.rays)
        scope.add (v);
    for (float v : { field.correlation, field.lowest, field.energy, hitGlow, spectrum.low })
        scope.add (v);
    for (float v : spectrum.db)
        scope.add (v);
    for (float v : spectrum.hold)
        scope.add (v);
    scopeStamp = scope.h;

    Stamp level;
    for (const auto* bars : { levels.in, levels.out })
        for (int c = 0; c < 2; ++c)
            for (float v : { bars[c].peak, bars[c].rms, bars[c].hold, bars[c].clipTicks > 0 ? 1.0f : 0.0f })
                level.add (v);
    level.add (levels.autoGainDb);
    level.add (levels.limiterDb);
    levelStamp = level.h;
}
} // namespace colossus::ui
