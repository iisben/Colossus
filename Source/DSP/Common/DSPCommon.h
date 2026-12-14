#pragma once

// Small, header-only DSP building blocks shared by every COLOSSUS module.
// Everything here is allocation-free after prepare() and safe for the audio thread.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace colossus::dsp
{
constexpr double kPiD = 3.14159265358979323846;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr int kTick = 32;   // control-rate interval and maximum processing chunk (samples)

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -144.0f) noexcept { return g > 1.0e-8f ? 20.0f * std::log10 (g) : floorDb; }
inline float msToSamples (float ms, double fs) noexcept { return ms * 0.001f * (float) fs; }
inline float clamp01 (float x) noexcept { return std::min (1.0f, std::max (0.0f, x)); }
inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }

// Equal-power crossfade weights for x in 0..1: `out` for what leaves, `in`
// for what arrives.  Sine and cosine, not square roots: sqrt has a vertical
// tangent at 0, and the end of such a fade was a click.
inline void equalPower (float x, float& out, float& in) noexcept
{
    if (x <= 0.0f)      { out = 1.0f; in = 0.0f; }
    else if (x >= 1.0f) { out = 0.0f; in = 1.0f; }
    else                { out = std::cos (0.5f * kPi * x); in = std::sin (0.5f * kPi * x); }
}

// Bit-level finiteness test (NaN / +-Inf have an all-ones exponent).  Robust even
// if the build ever enables -ffinite-math-only, where std::isfinite may fold to true.
inline bool isFinite (float x) noexcept
{
    std::uint32_t b;
    std::memcpy (&b, &x, sizeof b);
    return (b & 0x7f800000u) != 0x7f800000u;
}

// True when every sample of the block is finite (branch-free scan).
inline bool allFinite (const float* x, int n) noexcept
{
    std::uint32_t bad = 0;
    for (int i = 0; i < n; ++i)
    {
        std::uint32_t b;
        std::memcpy (&b, x + i, sizeof b);
        bad |= (std::uint32_t) ((b & 0x7f800000u) == 0x7f800000u);
    }
    return bad == 0;
}

// Coefficient for a one-pole smoother reaching ~63 % in `seconds`.
inline float onePoleCoeff (float seconds, double fs) noexcept
{
    return seconds <= 0.0f ? 0.0f : std::exp (-1.0f / (seconds * (float) fs));
}

// Rational tanh approximation (accurate to ~1e-3, monotone, |y| < 1).
inline float fastTanh (float x) noexcept
{
    x = std::max (-4.97f, std::min (4.97f, x));
    const float x2 = x * x;
    const float y = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
    return std::max (-1.0f, std::min (1.0f, y));
}

// Linear ramp that spans one control tick (continues across chunk boundaries).
struct Ramp
{
    float cur = 0.0f, target = 0.0f, step = 0.0f;
    int remaining = 0;

    void reset (float v) noexcept { cur = target = v; step = 0.0f; remaining = 0; }
    void set (float t, int samples) noexcept
    {
        target = t;
        if (samples <= 0 || t == cur) { cur = t; remaining = 0; step = 0.0f; return; }
        step = (t - cur) / (float) samples;
        remaining = samples;
    }
    float next() noexcept
    {
        if (remaining > 0)
        {
            cur += step;
            if (--remaining == 0)
                cur = target;
        }
        return cur;
    }
};

// A part that comes in during playback starts with empty delay lines, so it
// fades its input in over this time.  Otherwise it would record the middle of
// a sound as a step and play that step one delay later.
constexpr float kFeedFadeMs = 10.0f;
// A reverb or delay switched on in the middle of a sound lets its input in
// over this time: long enough that the sound's start is no longer a step when
// the lines return it (a step of 1 becomes a kink of 1/96 at 48 kHz), short
// enough to keep the attack of a hit it is switched on for.
constexpr float kEngageFadeMs = 2.0f;

// One-pole low-pass / complementary high-pass.
struct OnePole
{
    float a = 0.0f, z = 0.0f;
    void setCutoff (float fc, double fs) noexcept { a = std::exp (-kTwoPi * std::min (fc, 0.49f * (float) fs) / (float) fs); }
    void reset (float v = 0.0f) noexcept { z = v; }
    float lp (float x) noexcept { z = x + a * (z - x); return z; }
    float hp (float x) noexcept { return x - lp (x); }
};

// First-order DC blocker (~5 Hz).
struct DCBlocker
{
    float r = 0.9995f, x1 = 0.0f, y1 = 0.0f;
    void prepare (double fs, float fc = 5.0f) noexcept { r = std::exp (-kTwoPi * fc / (float) fs); }
    void reset() noexcept { x1 = y1 = 0.0f; }
    float process (float x) noexcept
    {
        const float y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

// Topology-preserving-transform state-variable filter (Zavalishin / Simper).
struct SVF
{
    float g = 0.0f, k = 1.41421356f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
    float lp = 0.0f, bp = 0.0f, hp = 0.0f;

    void set (float fc, float q, double fs) noexcept
    {
        fc = std::min (std::max (fc, 5.0f), 0.48f * (float) fs);
        g = std::tan (kPi * fc / (float) fs);
        k = 1.0f / std::max (q, 0.05f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = lp = bp = hp = 0.0f; }
    void tick (float v0) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = v0 - k * v1 - v2;
    }
    float processLP (float x) noexcept { tick (x); return lp; }
    float processHP (float x) noexcept { tick (x); return hp; }
    float processBP (float x) noexcept { tick (x); return bp; }
    // Unity-peak band-pass.
    float processBPn (float x) noexcept { tick (x); return k * bp; }
    // 2nd-order all-pass sharing the same pole pair.
    float processAP (float x) noexcept { tick (x); return x - 2.0f * k * bp; }
};

// Transposed direct-form II biquad with RBJ cookbook designs.
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    void reset() noexcept { z1 = z2 = 0.0f; }
    float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void setIdentity() noexcept { b0 = 1.0f; b1 = b2 = a1 = a2 = 0.0f; }

    void setNormalised (double B0, double B1, double B2, double A0, double A1, double A2) noexcept
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    void lowShelf (double fs, double f, double gainDb, double q = 0.7071) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * kPiD * std::min (f, 0.45 * fs) / fs;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * q), sA = 2.0 * std::sqrt (A) * al;
        setNormalised (A * ((A + 1) - (A - 1) * cw + sA), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sA),
                       (A + 1) + (A - 1) * cw + sA, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sA);
    }
    void highShelf (double fs, double f, double gainDb, double q = 0.7071) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * kPiD * std::min (f, 0.45 * fs) / fs;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * q), sA = 2.0 * std::sqrt (A) * al;
        setNormalised (A * ((A + 1) + (A - 1) * cw + sA), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sA),
                       (A + 1) - (A - 1) * cw + sA, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sA);
    }
    void peak (double fs, double f, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * kPiD * std::min (f, 0.45 * fs) / fs;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * q);
        setNormalised (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
    }
    void lowPass (double fs, double f, double q = 0.7071) noexcept
    {
        const double w = 2.0 * kPiD * std::min (f, 0.45 * fs) / fs, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
        setNormalised ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + al, -2 * cw, 1 - al);
    }
    void highPass (double fs, double f, double q = 0.7071) noexcept
    {
        const double w = 2.0 * kPiD * std::min (f, 0.45 * fs) / fs, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
        setNormalised ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + al, -2 * cw, 1 - al);
    }
};

// Linkwitz-Riley 4th-order crossover: two cascaded Butterworth SVF sections.
// The first section is shared (it yields both LP and HP from one state).
struct LR4Crossover
{
    SVF s1, s2lp, s2hp;
    void set (float fc, double fs) noexcept
    {
        s1.set (fc, 0.70710678f, fs);
        s2lp.set (fc, 0.70710678f, fs);
        s2hp.set (fc, 0.70710678f, fs);
    }
    void reset() noexcept { s1.reset(); s2lp.reset(); s2hp.reset(); }
    void process (float x, float& lo, float& hi) noexcept
    {
        s1.tick (x);
        lo = s2lp.processLP (s1.lp);
        hi = s2hp.processHP (s1.hp);
    }
};

// Single-path LR4 low-pass or high-pass.
struct LR4
{
    SVF a, b;
    void set (float fc, double fs) noexcept { a.set (fc, 0.70710678f, fs); b.set (fc, 0.70710678f, fs); }
    void reset() noexcept { a.reset(); b.reset(); }
    float lp (float x) noexcept { return b.processLP (a.processLP (x)); }
    float hp (float x) noexcept { return b.processHP (a.processHP (x)); }
};

// Windowed-sinc interpolation: 12 points (Kaiser window), flat to 0.1 dB up to
// 16 kHz at 44.1 kHz, where 4 points already lose several dB above 10 kHz.
struct SincTable
{
    // Modified Bessel function of order 0, for Kaiser windows.
    static double bessel (double x) noexcept
    {
        double s = 1.0, term = 1.0;
        for (int k = 1; k < 30; ++k)
        {
            term *= (0.5 * x / k) * (0.5 * x / k);
            s += term;
        }
        return s;
    }

    static constexpr int kPoints = 12, kPhases = 256;
    std::array<std::array<float, kPoints>, kPhases + 1> row {};
    SincTable() noexcept
    {
        constexpr double beta = 6.5;
        for (int p = 0; p <= kPhases; ++p)
        {
            const double f = (double) p / kPhases;
            double sum = 0.0;
            for (int i = 0; i < kPoints; ++i)
            {
                // Point i lies (i - 5) samples behind the integer delay.
                const double x = (double) (i - (kPoints / 2 - 1)) - f, u = x / (0.5 * kPoints);
                const double w = std::abs (u) >= 1.0 ? 0.0 : bessel (beta * std::sqrt (1.0 - u * u)) / bessel (beta);
                const double v = w * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPiD * x) / (kPiD * x));
                row[(size_t) p][(size_t) i] = (float) v;
                sum += v;
            }
            for (auto& v : row[(size_t) p])
                v = (float) (v / sum);
        }
    }
    static const SincTable& get() noexcept
    {
        static const SincTable table;
        return table;
    }
};

// Power-of-two circular delay line.  After push(x): read(0) == x.
class DelayLine
{
public:
    void prepare (int maxDelaySamples)
    {
        int size = 1;
        while (size < maxDelaySamples + 4)
            size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        w = 0;
    }
    void reset() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    int capacity() const noexcept { return mask - 3; }

    void push (float x) noexcept
    {
        w = (w + 1) & mask;
        buf[(size_t) w] = x;
    }
    float read (int d) const noexcept { return buf[(size_t) ((w - d) & mask)]; }
    float readLinear (float d) const noexcept
    {
        const int i = (int) d;
        const float f = d - (float) i;
        const float a = read (i), b = read (i + 1);
        return a + f * (b - a);
    }
    // 4-point, 3rd-order Hermite interpolation.
    float readHermite (float d) const noexcept
    {
        d = std::max (d, 1.0f);
        const int i = (int) d;
        const float f = d - (float) i;
        const float xm1 = read (i - 1), x0 = read (i), x1 = read (i + 1), x2 = read (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    // For moving reads of full-range sound; d is at least 5 samples.
    static constexpr float kMinSinc = (float) (SincTable::kPoints / 2 - 1);
    float readSinc (const SincTable& table, float d) const noexcept
    {
        d = std::max (d, kMinSinc);
        const int i = (int) d;
        const float f = (d - (float) i) * (float) SincTable::kPhases;
        const int p = (int) f;
        const float g = f - (float) p;
        const auto& a = table.row[(size_t) p];
        const auto& b = table.row[(size_t) p + 1];
        const int first = w - i + (SincTable::kPoints / 2 - 1);
        float y = 0.0f;
        for (int k = 0; k < SincTable::kPoints; ++k)
            y += (a[(size_t) k] + g * (b[(size_t) k] - a[(size_t) k])) * buf[(size_t) ((first - k) & mask)];
        return y;
    }

private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

// Peak envelope follower with separate attack / release.
struct EnvFollower
{
    float att = 0.0f, rel = 0.0f, env = 0.0f;
    void set (float attackSeconds, float releaseSeconds, double fs) noexcept
    {
        att = onePoleCoeff (attackSeconds, fs);
        rel = onePoleCoeff (releaseSeconds, fs);
    }
    void reset() noexcept { env = 0.0f; }
    float process (float x) noexcept
    {
        x = std::abs (x);
        const float c = x > env ? att : rel;
        env = x + c * (env - x);
        return env;
    }
};

// xorshift32 random generator (deterministic, seedable).
struct Rng
{
    uint32_t s = 0x9e3779b9u;
    void seed (uint32_t v) noexcept { s = v == 0 ? 0x9e3779b9u : v; for (int i = 0; i < 4; ++i) next(); }
    uint32_t next() noexcept
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float uni() noexcept { return (float) (next() >> 8) * (1.0f / 16777216.0f); }   // [0, 1)
    float bi() noexcept { return uni() * 2.0f - 1.0f; }                             // [-1, 1)
};

// Random value in [-1, 1) number `index` of a seeded sequence, computed
// directly (SplitMix64, Steele et al. 2014): the same index always gives the
// same value, whatever was asked for before.
inline float indexedRandom (uint32_t seed, int64_t index) noexcept
{
    uint64_t z = (uint64_t) seed + (uint64_t) index * 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    z ^= z >> 31;
    return (float) (z >> 40) * (1.0f / 8388608.0f) - 1.0f;
}

// Smooth random modulator: cosine-interpolated random targets ("drift").
struct DriftLFO
{
    float phase = 0.0f, inc = 0.0f, from = 0.0f, to = 0.0f;
    Rng rng;
    void prepare (uint32_t seed) noexcept { rng.seed (seed); from = rng.bi(); to = rng.bi(); phase = rng.uni(); }
    void setRate (float hz, double fs) noexcept { inc = hz / (float) fs; }
    float next() noexcept
    {
        phase += inc;
        if (phase >= 1.0f)
        {
            phase -= 1.0f;
            from = to;
            to = rng.bi();
        }
        const float t = 0.5f - 0.5f * std::cos (kPi * phase);
        return from + (to - from) * t;
    }
    // Advance by n samples at once (control-rate use).
    float advance (int n) noexcept
    {
        phase += inc * (float) (n - 1);
        return next();
    }
};

// Click-free module enable/disable.
struct Enabler
{
    float fade = 0.0f, step = 0.001f;
    bool target = false;
    void prepare (double fs, float ms = 20.0f) noexcept { step = 1.0f / std::max (1.0f, ms * 0.001f * (float) fs); }
    void setTarget (bool on) noexcept { target = on; }
    void snap() noexcept { fade = target ? 1.0f : 0.0f; }
    bool active() const noexcept { return target || fade > 0.0f; }
    bool fullyOn() const noexcept { return target && fade >= 1.0f; }
    bool idle() const noexcept { return ! target && fade <= 0.0f; }
    float next() noexcept
    {
        fade = target ? std::min (1.0f, fade + step) : std::max (0.0f, fade - step);
        return fade;
    }
};

// Sliding-window minimum (monotonic deque) over the last `window` values.
class SlidingMin
{
public:
    void prepare (int window)
    {
        win = std::max (1, window);
        cap = 1;
        while (cap < win + 2)
            cap <<= 1;
        vals.assign ((size_t) cap, 1.0f);
        idxs.assign ((size_t) cap, 0);
        reset();
    }
    void reset() noexcept { head = tail = 0; t = 0; }
    float push (float v) noexcept
    {
        const int m = cap - 1;
        while (tail != head && vals[(size_t) ((tail - 1) & m)] >= v)
            tail = (tail - 1) & m;
        vals[(size_t) tail] = v;
        idxs[(size_t) tail] = t;
        tail = (tail + 1) & m;
        while (idxs[(size_t) head] <= t - win)
            head = (head + 1) & m;
        ++t;
        return vals[(size_t) head];
    }

private:
    std::vector<float> vals;
    std::vector<int64_t> idxs;
    int win = 1, cap = 2, head = 0, tail = 0;
    int64_t t = 0;
};

// Mid/side helpers.
inline void toMS (float l, float r, float& m, float& s) noexcept { m = 0.5f * (l + r); s = 0.5f * (l - r); }
inline void fromMS (float m, float s, float& l, float& r) noexcept { l = m + s; r = m - s; }

} // namespace colossus::dsp
