// COLOSSUS factory impulse-response generator (build time, no JUCE).
//
// Writes IR_<Name>.wav (48 kHz, 16-bit stereo, TPDF-dithered) for the five
// factory spaces.  Each IR is synthesised, never recorded:
//  * a diffuse tail: two decorrelated white noises (partially correlated by
//    the space's width), split into 9 octave bands with an LR4 crossover tree,
//    each band shaped by exp(-6.91 t / RT60(f)) (RT60 interpolated in
//    log-frequency between four anchors), faded in over the build-up time;
//  * early reflections: sparse, randomly timed and panned taps whose level
//    falls with time and which get darker with distance (air absorption);
//  * optional flutter echo (periodic, decaying), long-distance echoes
//    (smeared, dark bursts) and tuned comb resonances (metal / concrete ring);
//  * a cosine fade over the last 10 % and peak normalisation to -1 dBFS.
// Deterministic (fixed seeds), so every build embeds the same IRs.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr double kFs = 48000.0;
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    static Biquad make (bool highPass, double fc)
    {
        const double w = 2.0 * kPi * fc / kFs, c = std::cos (w), s = std::sin (w), alpha = s / (2.0 * 0.70710678);
        const double a0 = 1.0 + alpha;
        Biquad q;
        if (highPass)
        {
            q.b0 = (1.0 + c) / 2.0 / a0;
            q.b1 = -(1.0 + c) / a0;
            q.b2 = q.b0;
        }
        else
        {
            q.b0 = (1.0 - c) / 2.0 / a0;
            q.b1 = (1.0 - c) / a0;
            q.b2 = q.b0;
        }
        q.a1 = -2.0 * c / a0;
        q.a2 = (1.0 - alpha) / a0;
        return q;
    }
    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Linkwitz-Riley 4th order = two cascaded Butterworth sections.
struct LR4
{
    Biquad a, b;
    LR4 (bool hp, double fc) : a (Biquad::make (hp, fc)), b (Biquad::make (hp, fc)) {}
    double process (double x) { return b.process (a.process (x)); }
};

struct OnePoleLP
{
    double a = 0, z = 0;
    explicit OnePoleLP (double fc) : a (std::exp (-2.0 * kPi * fc / kFs)) {}
    double process (double x) { return z = x + a * (z - x); }
};

struct Echo
{
    double time, gainDb, pan, lpHz;
};

struct Spec
{
    std::string name;
    double seconds;
    double rt[4];              // RT60 at 125 Hz, 1 kHz, 4 kHz, 12 kHz
    double width;              // 0 = mono tail, 1 = fully decorrelated
    double onset, buildUp;     // diffuse tail start and fade-in (s)
    double tailDb;             // diffuse tail level
    int erCount;
    double erStart, erEnd, erDb;
    double flutterPeriod = 0.0, flutterGain = 0.0;
    int flutterCount = 0;
    std::vector<Echo> echoes {};
    std::vector<double> combHz {};
    double combFeedback = 0.0, combMix = 0.0;
    double darkHz = 0.0;       // extra final low-pass (0 = none)
    unsigned seed = 1;
};

double rtAt (const Spec& s, double f)
{
    const double anchors[4] = { 125.0, 1000.0, 4000.0, 12000.0 };
    const double lf = std::log (std::clamp (f, anchors[0], anchors[3]));
    for (int i = 0; i < 3; ++i)
    {
        const double l0 = std::log (anchors[i]), l1 = std::log (anchors[i + 1]);
        if (lf <= l1)
        {
            const double u = (lf - l0) / (l1 - l0);
            return std::exp (std::log (s.rt[i]) + u * (std::log (s.rt[i + 1]) - std::log (s.rt[i])));
        }
    }
    return s.rt[3];
}

// One channel of the band-shaped diffuse tail.
std::vector<double> diffuseTail (const Spec& s, const std::vector<double>& noise)
{
    const double xo[8] = { 11360.0, 5680.0, 2840.0, 1420.0, 710.0, 355.0, 177.0, 88.0 };
    const double centre[9] = { 16000.0, 8000.0, 4000.0, 2000.0, 1000.0, 500.0, 250.0, 125.0, 62.0 };
    const size_t n = noise.size();
    std::vector<double> rest (noise), out (n, 0.0);
    for (int b = 0; b < 9; ++b)
    {
        std::vector<double> band (n);
        if (b < 8)
        {
            LR4 hp (true, xo[b]), lp (false, xo[b]);
            for (size_t i = 0; i < n; ++i)
            {
                band[i] = hp.process (rest[i]);
                rest[i] = lp.process (rest[i]);
            }
        }
        else
            band = rest;
        const double k = -6.907755 / (rtAt (s, centre[b]) * kFs);
        for (size_t i = 0; i < n; ++i)
            out[i] += band[i] * std::exp (k * (double) i);
    }
    // Onset and build-up.
    const auto on = (size_t) (s.onset * kFs), bu = (size_t) std::max (1.0, s.buildUp * kFs);
    for (size_t i = 0; i < n; ++i)
    {
        double g = 0.0;
        if (i >= on)
        {
            const double u = std::min (1.0, (double) (i - on) / (double) bu);
            g = u * u * (3.0 - 2.0 * u);
        }
        out[i] *= g;
    }
    return out;
}

void addTap (std::vector<double>& ch, double t, double g, double lpHz)
{
    // A short, softened impulse; darker with distance.
    const int len = std::max (3, (int) (kFs / std::max (800.0, lpHz)));
    const auto at = (size_t) (t * kFs);
    double sum = 0.0;
    for (int i = 0; i < len; ++i)
        sum += std::sin (kPi * (i + 0.5) / len);
    for (int i = 0; i < len && at + (size_t) i < ch.size(); ++i)
        ch[at + (size_t) i] += g * std::sin (kPi * (i + 0.5) / len) / sum;
}

void addBurst (std::vector<double>& ch, double t, double g, double lpHz, std::mt19937& rng)
{
    // A distant echo: 40 ms of dark noise with a fast decay (diffused by the terrain).
    std::normal_distribution<double> nd (0.0, 1.0);
    OnePoleLP lp1 (lpHz), lp2 (lpHz);
    const auto at = (size_t) (t * kFs), len = (size_t) (0.25 * kFs);
    for (size_t i = 0; i < len && at + i < ch.size(); ++i)
    {
        const double env = (1.0 - std::exp (-(double) i / (0.003 * kFs))) * std::exp (-(double) i / (0.035 * kFs));
        ch[at + i] += g * 0.12 * env * lp2.process (lp1.process (nd (rng)));
    }
}

std::vector<double> combRing (const std::vector<double>& x, const Spec& s)
{
    if (s.combHz.empty() || s.combMix <= 0.0)
        return x;
    std::vector<double> y (x.size(), 0.0);
    for (double f : s.combHz)
    {
        const auto d = (size_t) std::lround (kFs / f);
        std::vector<double> buf (x.size(), 0.0);
        OnePoleLP damp (3500.0);
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double fb = i >= d ? damp.process (buf[i - d]) : 0.0;
            buf[i] = x[i] + s.combFeedback * fb;
            y[i] += buf[i] * (1.0 - s.combFeedback) / (double) s.combHz.size();
        }
    }
    std::vector<double> out (x.size());
    for (size_t i = 0; i < x.size(); ++i)
        out[i] = (1.0 - s.combMix) * x[i] + s.combMix * 3.0 * y[i];
    return out;
}

bool writeWav (const std::string& path, const std::vector<double>& L, const std::vector<double>& R, unsigned seed)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (f == nullptr)
        return false;
    const uint32_t frames = (uint32_t) L.size(), dataBytes = frames * 4u;
    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f);
    u32 (36u + dataBytes);
    std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16);
    u16 (1);
    u16 (2);
    u32 ((uint32_t) kFs);
    u32 ((uint32_t) kFs * 4u);
    u16 (4);
    u16 (16);
    std::fwrite ("data", 1, 4, f);
    u32 (dataBytes);
    std::mt19937 rng (seed ^ 0xd17e5u);
    std::uniform_real_distribution<double> ud (-0.5, 0.5);
    std::vector<int16_t> pcm (2 * (size_t) frames);
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < 2; ++c)
        {
            const double v = (c == 0 ? L[i] : R[i]) * 32767.0 + ud (rng) + ud (rng);
            pcm[2 * i + (size_t) c] = (int16_t) std::clamp (std::lround (v), -32768L, 32767L);
        }
    std::fwrite (pcm.data(), 2, pcm.size(), f);
    return std::fclose (f) == 0;
}

bool generate (const Spec& s, const std::string& dir)
{
    const auto n = (size_t) (s.seconds * kFs);
    std::mt19937 rng (s.seed);
    std::normal_distribution<double> nd (0.0, 1.0);
    std::uniform_real_distribution<double> ud (0.0, 1.0);

    // Diffuse tail from two (partially correlated) noises.
    std::vector<double> n1 (n), n2 (n);
    const double rho = 1.0 - s.width, ortho = std::sqrt (1.0 - rho * rho);
    for (size_t i = 0; i < n; ++i)
    {
        const double a = nd (rng), b = nd (rng);
        n1[i] = a;
        n2[i] = rho * a + ortho * b;
    }
    const double tailG = std::pow (10.0, s.tailDb / 20.0) * 0.05;
    auto L = diffuseTail (s, n1), R = diffuseTail (s, n2);
    for (size_t i = 0; i < n; ++i)
    {
        L[i] *= tailG;
        R[i] *= tailG;
    }
    L = combRing (L, s);
    R = combRing (R, s);

    // Direct-ish onset + early reflections.
    const double erG = std::pow (10.0, s.erDb / 20.0);
    for (int k = 0; k < s.erCount; ++k)
    {
        const double t = s.erStart + (s.erEnd - s.erStart) * std::pow (ud (rng), 0.8);
        const double g = erG * std::sqrt (s.erStart / t) * (0.55 + 0.45 * ud (rng)) * (ud (rng) < 0.5 ? -1.0 : 1.0);
        const double pan = 2.0 * ud (rng) - 1.0;
        const double gl = std::cos ((pan + 1.0) * kPi / 4.0), gr = std::sin ((pan + 1.0) * kPi / 4.0);
        const double itd = 0.0006 * pan;
        const double lp = 16000.0 * std::pow (0.5, (t - s.erStart) / 0.05);
        addTap (L, t + std::max (0.0, itd), g * gl * 1.414, lp);
        addTap (R, t + std::max (0.0, -itd), g * gr * 1.414, lp);
    }

    // Flutter echo between parallel walls.
    for (int k = 0; k < s.flutterCount; ++k)
    {
        const double t = s.erStart + s.flutterPeriod * (k + 1);
        const double g = erG * std::pow (s.flutterGain, k + 1);
        const double lp = 12000.0 * std::pow (0.85, k);
        const double side = (k % 2 == 0) ? 0.25 : -0.25;
        addTap (L, t, g * (1.0 + side), lp);
        addTap (R, t + 0.0002, g * (1.0 - side), lp);
    }

    // Distant echoes.
    for (const auto& e : s.echoes)
    {
        const double g = std::pow (10.0, e.gainDb / 20.0);
        const double gl = std::cos ((e.pan + 1.0) * kPi / 4.0), gr = std::sin ((e.pan + 1.0) * kPi / 4.0);
        addBurst (L, e.time, g * gl * 1.414, e.lpHz, rng);
        addBurst (R, e.time + 0.0004 * e.pan, g * gr * 1.414, e.lpHz, rng);
    }

    if (s.darkHz > 0.0)
    {
        LR4 dl (false, s.darkHz), dr (false, s.darkHz);
        for (size_t i = 0; i < n; ++i)
        {
            L[i] = dl.process (L[i]);
            R[i] = dr.process (R[i]);
        }
    }

    // Remove DC, fade the end, normalise to -1 dBFS peak.
    Biquad hl = Biquad::make (true, 20.0), hr = Biquad::make (true, 20.0);
    const size_t fade = n / 10;
    double pk = 1.0e-9;
    for (size_t i = 0; i < n; ++i)
    {
        L[i] = hl.process (L[i]);
        R[i] = hr.process (R[i]);
        if (i >= n - fade)
        {
            const double u = (double) (i - (n - fade)) / (double) fade;
            const double g = 0.5 + 0.5 * std::cos (kPi * u);
            L[i] *= g;
            R[i] *= g;
        }
        pk = std::max ({ pk, std::abs (L[i]), std::abs (R[i]) });
    }
    const double norm = std::pow (10.0, -1.0 / 20.0) / pk;
    for (size_t i = 0; i < n; ++i)
    {
        L[i] *= norm;
        R[i] *= norm;
    }

    const std::string path = dir + "/IR_" + s.name + ".wav";
    if (! writeWav (path, L, R, s.seed))
    {
        std::fprintf (stderr, "IRGen: cannot write %s\n", path.c_str());
        return false;
    }
    std::printf ("IRGen: %s (%.1f s)\n", path.c_str(), s.seconds);
    return true;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: ColossusIRGen <output dir>\n");
        return 1;
    }
    const std::string dir = argv[1];

    std::vector<Spec> specs;
    {
        Spec s { "Cathedral", 6.5, { 6.0, 5.0, 3.4, 1.6 }, 0.9, 0.025, 0.12, 0.0, 40, 0.018, 0.11, -6.0 };
        s.seed = 101;
        specs.push_back (s);
    }
    {
        Spec s { "Silo", 7.5, { 6.5, 6.0, 4.5, 2.4 }, 0.8, 0.010, 0.06, -2.0, 12, 0.008, 0.045, -4.0 };
        s.flutterPeriod = 0.023;
        s.flutterGain = 0.82;
        s.flutterCount = 40;
        s.combHz = { 61.7, 92.5, 138.6 };
        s.combFeedback = 0.9;
        s.combMix = 0.4;
        s.seed = 202;
        specs.push_back (s);
    }
    {
        Spec s { "Tunnel", 5.0, { 4.5, 3.8, 2.0, 0.9 }, 0.6, 0.030, 0.20, 0.0, 20, 0.010, 0.08, -5.0 };
        s.flutterPeriod = 0.031;
        s.flutterGain = 0.72;
        s.flutterCount = 25;
        s.darkHz = 9000.0;
        s.seed = 303;
        specs.push_back (s);
    }
    {
        Spec s { "Canyon", 5.0, { 3.0, 2.6, 1.6, 0.8 }, 1.0, 0.15, 0.5, -8.0, 6, 0.015, 0.06, -6.0 };
        s.echoes = { { 0.21, -4.0, -0.6, 6000.0 }, { 0.38, -7.0, 0.7, 4500.0 }, { 0.62, -9.0, -0.3, 3500.0 },
                     { 0.95, -12.0, 0.5, 2500.0 }, { 1.40, -15.0, -0.7, 2000.0 }, { 2.00, -19.0, 0.2, 1500.0 } };
        s.seed = 404;
        specs.push_back (s);
    }
    {
        Spec s { "Void", 10.0, { 9.0, 8.0, 4.5, 2.0 }, 1.0, 0.04, 0.45, 0.0, 0, 0.02, 0.02, -60.0 };
        s.darkHz = 7000.0;
        s.seed = 505;
        specs.push_back (s);
    }

    for (const auto& s : specs)
        if (! generate (s, dir))
            return 1;
    return 0;
}
