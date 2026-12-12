// COLOSSUS factory impulse-response generator (build time, no JUCE).
//
// Writes IR_<Name>.wav (48 kHz, 16-bit, four channels: L-L, L-R, R-L, R-R) for
// the five factory spaces.  Each is computed from a geometry, never recorded.
//
//  * Two sources and two microphones stand in the space, so the result is true
//    stereo.  The microphones are cardioids, some way apart.
//  * Mirror images of the sources (Allen & Berkley 1979) give every reflection
//    its time, level and direction, up to the point where they are too dense to
//    tell apart.  Each image is displaced a little, as by walls that are not
//    flat, and splits into several as it meets more walls.
//  * Pillars, ledges and rough walls scatter: the images lose their energy to a
//    noise field, steadily, and the sum stays the same.  Left and right of the
//    noise are related as in a diffuse field: alike in the lows, unrelated above.
//  * The decay is applied to images and noise together, per frequency, with a
//    short-time Fourier transform: RT60(f) follows five anchors, the highs
//    include the absorption of the air.
//  * Extras: resonances of a steel cylinder (Silo), cliffs made of thousands of
//    facets (Canyon), a slowly moving spectrum (Void).
//  * The tail is stored with its decay taken out and the loader puts it back
//    ("expd" chunk: dB per second), so 16 bits are enough down to silence.
// Deterministic (fixed seeds), so every build embeds the same IRs.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr double kFs = 48000.0, kPi = 3.14159265358979323846, kSound = 343.0;
using Signal = std::vector<double>;
using Paths = std::array<Signal, 4>;   // source L -> mics L, R; source R -> mics L, R

struct Vec { double x, y, z; };
double length (const Vec& a) { return std::sqrt (a.x * a.x + a.y * a.y + a.z * a.z); }
Vec sub (const Vec& a, const Vec& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }

struct Space
{
    std::string name;
    double seconds;
    std::array<double, 5> rt;     // RT60 at 63 Hz, 250 Hz, 1 kHz, 4 kHz, 12 kHz
    Vec room, source, mic;        // source and mic: the middle between left and right
    double sourceWidth, micWidth; // metres between left and right
    double rough;                 // wall unevenness, metres
    int split;                    // how many parts an image has after several walls
    double scatter;               // seconds until 63 % of the images' energy is scattered
    double darkHz = 0.0;          // extra low-pass, 0 = none
    unsigned seed = 1;
};

// ---------------------------------------------------------------------- tools
void fft (std::vector<std::complex<double>>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * kPi / (double) len * (inverse ? 1.0 : -1.0);
        const std::complex<double> step (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= step;
            }
        }
    }
    if (inverse)
        for (auto& v : a)
            v /= (double) n;
}

double rtAt (const Space& s, double f)
{
    static constexpr double anchors[5] = { 63.0, 250.0, 1000.0, 4000.0, 12000.0 };
    if (f >= anchors[4])   // the air takes more and more above
        return s.rt[4] * std::pow (anchors[4] / f, 1.3);
    const double lf = std::log (std::max (f, anchors[0]));
    for (size_t i = 0; i < 4; ++i)
    {
        const double l0 = std::log (anchors[i]), l1 = std::log (anchors[i + 1]);
        if (lf <= l1)
        {
            const double u = (lf - l0) / (l1 - l0);
            return std::exp (std::log (s.rt[i]) + u * (std::log (s.rt[i + 1]) - std::log (s.rt[i])));
        }
    }
    return s.rt[4];
}

// Multiplies each frequency and time by `gain (bin frequency, seconds)`.
template <class Gain> void shape (Signal& x, Gain&& gain)
{
    constexpr size_t N = 1024, hop = 256;
    Signal out (x.size() + N, 0.0);
    std::vector<double> win (N);
    for (size_t i = 0; i < N; ++i)
        win[i] = std::sin (kPi * ((double) i + 0.5) / (double) N);
    std::vector<std::complex<double>> a (N);
    for (int64_t start = -(int64_t) (N - hop); start < (int64_t) x.size(); start += hop)
    {
        for (size_t i = 0; i < N; ++i)
        {
            const int64_t p = start + (int64_t) i;
            a[i] = p >= 0 && p < (int64_t) x.size() ? win[i] * x[(size_t) p] : 0.0;
        }
        fft (a, false);
        const double t = std::max (0.0, ((double) start + 0.5 * (double) N) / kFs);
        for (size_t k = 0; k <= N / 2; ++k)
        {
            const double g = gain ((double) k * kFs / (double) N, t);
            a[k] *= g;
            if (k > 0 && k < N / 2)
                a[N - k] *= g;
        }
        fft (a, true);
        for (size_t i = 0; i < N; ++i)
        {
            const int64_t p = start + (int64_t) i;
            if (p >= 0 && p < (int64_t) x.size())
                out[(size_t) p] += win[i] * a[i].real() * 0.5;   // sin^2 at 75 % overlap sums to 2
        }
    }
    out.resize (x.size());
    x.swap (out);
}

// A short band-limited impulse between two samples.
void addImpulse (Signal& y, double t, double g)
{
    constexpr int half = 12;
    const double at = t * kFs;
    const auto mid = (int64_t) std::floor (at);
    for (int64_t i = mid - half + 1; i <= mid + half; ++i)
    {
        if (i < 0 || i >= (int64_t) y.size())
            continue;
        const double d = at - (double) i, u = d / half;
        const double w = 0.5 + 0.5 * std::cos (kPi * u);
        y[(size_t) i] += g * w * (std::abs (d) < 1.0e-9 ? 1.0 : std::sin (kPi * d) / (kPi * d));
    }
}

// A pair of noises related like the two microphones in a diffuse field.
void diffusePair (Signal& l, Signal& r, double distance, std::mt19937& rng)
{
    std::normal_distribution<double> nd (0.0, 1.0);
    for (auto& v : l) v = nd (rng);
    for (auto& v : r) v = nd (rng);
    constexpr size_t N = 2048, hop = 1024;
    Signal shared (r.size() + N, 0.0);
    std::vector<double> win (N);
    for (size_t i = 0; i < N; ++i)
        win[i] = std::sin (kPi * ((double) i + 0.5) / (double) N);
    std::vector<std::complex<double>> a (N), b (N);
    for (int64_t start = -(int64_t) hop; start < (int64_t) r.size(); start += hop)
    {
        for (size_t i = 0; i < N; ++i)
        {
            const int64_t p = start + (int64_t) i;
            const bool in = p >= 0 && p < (int64_t) r.size();
            a[i] = in ? win[i] * l[(size_t) p] : 0.0;
            b[i] = in ? win[i] * r[(size_t) p] : 0.0;
        }
        fft (a, false);
        fft (b, false);
        for (size_t k = 0; k < N; ++k)
        {
            const double f = (double) std::min (k, N - k) * kFs / (double) N, x = 2.0 * kPi * f * distance / kSound;
            const double c = x < 1.0e-6 ? 1.0 : std::sin (x) / x;
            b[k] = c * a[k] + std::sqrt (std::max (0.0, 1.0 - c * c)) * b[k];
        }
        fft (b, true);
        for (size_t i = 0; i < N; ++i)
        {
            const int64_t p = start + (int64_t) i;
            if (p >= 0 && p < (int64_t) r.size())
                shared[(size_t) p] += win[i] * b[i].real();
        }
    }
    shared.resize (r.size());
    r.swap (shared);
}

double energy (const Signal& x, double from, double to)
{
    double e = 0.0;
    for (auto i = (size_t) (from * kFs); i < std::min (x.size(), (size_t) (to * kFs)); ++i)
        e += x[i] * x[i];
    return e;
}

// ----------------------------------------------------------------- the spaces
// Images, then noise, all at constant energy: the decay comes later.
Paths roomField (const Space& s, std::mt19937& rng)
{
    const auto n = (size_t) (s.seconds * kFs);
    Paths out;
    for (auto& p : out)
        p.assign (n, 0.0);
    std::normal_distribution<double> nd (0.0, 1.0);
    std::uniform_real_distribution<double> ud (0.0, 1.0);
    const double last = 5.0 * s.scatter, reach = kSound * last;   // the images end 22 dB down
    const Vec mics[2] = { { s.mic.x, s.mic.y - 0.5 * s.micWidth, s.mic.z }, { s.mic.x, s.mic.y + 0.5 * s.micWidth, s.mic.z } };
    for (int src = 0; src < 2; ++src)
    {
        const Vec from { s.source.x, s.source.y + (src == 0 ? -0.5 : 0.5) * s.sourceWidth, s.source.z };
        const double direct = std::min (length (sub (from, mics[0])), length (sub (from, mics[1])));
        double steady = 0.0;   // energy of the images without scattering, second half
        const int nx = (int) std::ceil ((reach + direct) / s.room.x) + 1, ny = (int) std::ceil ((reach + direct) / s.room.y) + 1, nz = (int) std::ceil ((reach + direct) / s.room.z) + 1;
        auto image = [] (int k, double size, double at) { return k % 2 == 0 ? k * size + at : (k + 1) * size - at; };
        for (int ix = -nx; ix <= nx; ++ix)
            for (int iy = -ny; iy <= ny; ++iy)
                for (int iz = -nz; iz <= nz; ++iz)
                {
                    const int order = std::abs (ix) + std::abs (iy) + std::abs (iz);
                    if (order == 0)
                        continue;
                    const Vec at { image (ix, s.room.x, from.x), image (iy, s.room.y, from.y), image (iz, s.room.z, from.z) };
                    if (length (sub (at, s.mic)) > reach + direct + 2.0)
                        continue;
                    // Uneven walls: the image moves, and splits after a few of them.
                    const int parts = order == 1 ? 1 : std::min (s.split, order);
                    for (int q = 0; q < parts; ++q)
                    {
                        const double wobble = s.rough * std::sqrt ((double) std::min (order, 12));
                        const Vec p { at.x + wobble * nd (rng), at.y + wobble * nd (rng), at.z + wobble * nd (rng) };
                        const double sign = order == 1 || ud (rng) < 0.5 ? 1.0 : -1.0;
                        for (int m = 0; m < 2; ++m)
                        {
                            const Vec d = sub (p, mics[m]);
                            const double dist = length (d), t = (dist - direct) / kSound;
                            if (t <= 0.0 || t >= last)
                                continue;
                            // Cardioids 45 degrees to each side, facing the sources.
                            const double ax = (s.source.x > s.mic.x ? 1.0 : -1.0) * std::sqrt (0.5), ay = (m == 0 ? -1.0 : 1.0) * std::sqrt (0.5);
                            const double front = (d.x * ax + d.y * ay) / dist;
                            // Floor, pews and people take much of what comes back first.
                            const double g = sign * (order == 1 ? 0.35 : (order == 2 ? 0.7 : 1.0)) * (0.55 + 0.45 * front) / (std::max (1.0, dist) * std::sqrt ((double) parts));
                            if (t > 0.5 * last)
                                steady += g * g;
                            addImpulse (out[(size_t) (2 * src + m)], t, g * std::exp (-0.5 * t / s.scatter));
                        }
                    }
                }

        // The noise field takes what the images lose.
        Signal l (n), r (n);
        diffusePair (l, r, s.micWidth, rng);
        const double level = std::sqrt (steady / (2.0 * 0.5 * last * kFs));
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / kFs;
            const double g = std::sqrt (1.0 - std::exp (-t / s.scatter));
            out[(size_t) (2 * src)][i] += level * g * l[i];
            out[(size_t) (2 * src + 1)][i] += level * g * r[i];
        }
    }
    return out;
}

// Resonances of an upright cylinder with hard walls: f = c/2 sqrt ((x / (pi r))^2 + (q / h)^2).
void addCylinderModes (Paths& out, double radius, double height, double upTo, double gainDb, std::mt19937& rng)
{
    static constexpr double zeros[] = { 0.0, 1.8412, 3.0542, 3.8317, 4.2012, 5.3176, 5.3314, 6.4156, 6.7061, 7.0156, 7.5013, 8.0152, 8.5363, 8.5778, 9.2824, 9.6474, 9.9695, 10.1735 };
    std::uniform_real_distribution<double> ud (0.0, 1.0);
    const double level = std::pow (10.0, gainDb / 20.0) * std::sqrt (energy (out[0], 0.3, 0.8) / (0.5 * kFs));
    int count = 0;
    for (double z : zeros)
        for (int q = z > 0.0 ? 0 : 1; q < 40; ++q)
            if (0.5 * kSound * std::hypot (z / (kPi * radius), q / height) < upTo)
                ++count;
    for (double z : zeros)
        for (int q = z > 0.0 ? 0 : 1; q < 40; ++q)
        {
            const double f = 0.5 * kSound * std::hypot (z / (kPi * radius), q / height);
            if (f >= upTo || f < 20.0)
                continue;
            for (auto& p : out)
            {
                const double g = level * std::sqrt (2.0 / count) * (0.5 + ud (rng)), ph = 2.0 * kPi * ud (rng);
                for (size_t i = 0; i < p.size(); ++i)
                {
                    const double t = (double) i / kFs;
                    p[i] += g * (1.0 - std::exp (-t / 0.03)) * std::sin (2.0 * kPi * f * t + ph);
                }
            }
        }
}

// The flutter of a round wall: sound returns to the axis every diameter.
void addFocus (Paths& out, double period, double perPass, int count, double gain, std::mt19937& rng)
{
    std::normal_distribution<double> nd (0.0, 1.0);
    for (int k = 1; k <= count; ++k)
        for (int part = 0; part < 6; ++part)
        {
            const double t = period * k + 0.00025 * std::sqrt ((double) k) * nd (rng), g = gain * std::pow (perPass, k) * (part == 0 ? 1.0 : 0.35 * nd (rng));
            for (size_t p = 0; p < 4; ++p)
                addImpulse (out[p], t + 0.00008 * nd (rng), g * (p == 0 || p == 3 ? 1.0 : 0.8));
        }
}

struct Cliff
{
    Vec middle;             // where it stands, from the listener
    double angle;           // direction it faces, radians
    double width, height, depth, gain;
};

// Cliffs: each facet returns the sound once, at its own time and from its own
// direction.  Echoes of echoes follow from pairs of cliffs.
Paths canyonField (const Space& s, std::mt19937& rng)
{
    const auto n = (size_t) (s.seconds * kFs);
    Paths out;
    for (auto& p : out)
        p.assign (n, 0.0);
    std::normal_distribution<double> nd (0.0, 1.0);
    std::uniform_real_distribution<double> ud (-0.5, 0.5);
    const std::vector<Cliff> cliffs {
        { { 5.0, -3.5, 0.6 }, 2.4, 4.0, 2.0, 0.8, 0.05 },      { { -4.5, 7.5, 1.0 }, -0.9, 6.0, 3.0, 1.2, 0.10 },
        { { 22.0, -27.0, 6.0 }, 1.9, 70.0, 26.0, 2.5, 1.0 },   { { -14.0, 52.0, 10.0 }, -1.4, 110.0, 45.0, 4.0, 1.1 },
        { { 95.0, 34.0, 18.0 }, 3.4, 90.0, 60.0, 7.0, 1.2 },   { { 30.0, -135.0, 25.0 }, 1.7, 180.0, 80.0, 9.0, 1.3 },
        { { -190.0, 60.0, 30.0 }, 0.1, 200.0, 90.0, 14.0, 2.0 }, { { 290.0, -110.0, 40.0 }, 2.9, 260.0, 120.0, 22.0, 2.6 } };
    auto facets = [&] (const Cliff& c, const Vec& origin, double extra, double gain, int src) {
        constexpr int count = 5200;
        for (int k = 0; k < count; ++k)
        {
            const double u = c.width * ud (rng), v = c.height * ud (rng), w = c.depth * std::abs (nd (rng));
            const Vec p { c.middle.x - std::sin (c.angle) * u - std::cos (c.angle) * w, c.middle.y + std::cos (c.angle) * u - std::sin (c.angle) * w, std::max (0.5, c.middle.z + v) };
            const Vec back = sub (p, origin);
            const double there = length (back);
            for (int m = 0; m < 2; ++m)
            {
                const Vec d { p.x, p.y - (m == 0 ? -0.5 : 0.5) * s.micWidth, p.z };
                const double dist = length (d), t = (there + dist + extra) / kSound;
                const double front = (d.x * std::sqrt (0.5) + d.y * (m == 0 ? -1.0 : 1.0) * std::sqrt (0.5)) / dist;
                addImpulse (out[(size_t) (2 * src + m)], t, gain * c.gain * (nd (rng) > 0.0 ? 1.0 : -1.0) * (0.6 + 0.4 * front) * 40.0 / ((there + extra + dist) * std::sqrt ((double) count)));
            }
        }
    };
    for (int src = 0; src < 2; ++src)
    {
        const Vec from { 0.0, (src == 0 ? -0.5 : 0.5) * s.sourceWidth, 0.0 };
        for (const auto& c : cliffs)
            facets (c, from, 0.0, 1.0, src);
        for (size_t a = 0; a < cliffs.size(); ++a)
            for (size_t b = 0; b < cliffs.size(); ++b)
                if (a != b && a > 1 && b > 1 && length (sub (cliffs[a].middle, cliffs[b].middle)) < 320.0)
                    facets (cliffs[b], cliffs[a].middle, length (cliffs[a].middle), 0.45, src);

        // The valley floor and everything on it: a thin, dark haze that swells.
        Signal l (n), r (n);
        diffusePair (l, r, 3.0 * s.micWidth, rng);
        const double level = 0.10 * std::sqrt (energy (out[(size_t) (2 * src)], 0.1, 0.9) / (0.8 * kFs));
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / kFs, g = level * (1.0 - std::exp (-t / 0.35));
            out[(size_t) (2 * src)][i] += g * l[i];
            out[(size_t) (2 * src + 1)][i] += g * r[i];
        }
    }
    return out;
}

// No walls at all: dense from the start, rising slowly, its colours in motion.
Paths voidField (const Space& s, std::mt19937& rng)
{
    const auto n = (size_t) (s.seconds * kFs);
    Paths out;
    std::uniform_real_distribution<double> ud (0.0, 1.0);
    for (int src = 0; src < 2; ++src)
    {
        Signal l (n), r (n);
        diffusePair (l, r, s.micWidth, rng);
        for (int m = 0; m < 2; ++m)
        {
            double ph[6], rate[6];
            for (int k = 0; k < 6; ++k)
            {
                ph[k] = 2.0 * kPi * ud (rng);
                rate[k] = 0.07 + 0.25 * ud (rng);
            }
            auto& x = m == 0 ? l : r;
            shape (x, [&] (double f, double t) {
                const double o = std::log2 (std::max (40.0, f) / 40.0);
                double a = 0.0;
                for (int k = 0; k < 6; ++k)
                    a += std::sin (2.0 * kPi * (rate[k] * t + 0.31 * (k + 1) * o) + ph[k]);
                return std::pow (10.0, 1.3 * a / 20.0);
            });
            for (size_t i = 0; i < n; ++i)
            {
                const double u = std::min (1.0, (double) i / kFs / 0.5);
                x[i] *= 0.12 + 0.88 * u * u * (3.0 - 2.0 * u);
            }
            out[(size_t) (2 * src + m)] = x;
        }
    }
    return out;
}

bool writeWav (const std::string& path, const Paths& x, double dbPerSecond, unsigned seed)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (f == nullptr)
        return false;
    const uint32_t frames = (uint32_t) x[0].size(), dataBytes = frames * 8u;
    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f);
    u32 (36u + 12u + dataBytes);
    std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16);
    u16 (1);
    u16 (4);
    u32 ((uint32_t) kFs);
    u32 ((uint32_t) kFs * 8u);
    u16 (8);
    u16 (16);
    std::fwrite ("expd", 1, 4, f);
    u32 (4);
    const float rate = (float) dbPerSecond;
    std::fwrite (&rate, 4, 1, f);
    std::fwrite ("data", 1, 4, f);
    u32 (dataBytes);
    std::mt19937 rng (seed ^ 0xd17e5u);
    std::uniform_real_distribution<double> ud (-0.5, 0.5);
    std::vector<int16_t> pcm (4 * (size_t) frames);
    for (size_t i = 0; i < frames; ++i)
        for (size_t c = 0; c < 4; ++c)
            pcm[4 * i + c] = (int16_t) std::clamp (std::lround (x[c][i] * 32767.0 + ud (rng) + ud (rng)), -32768L, 32767L);
    std::fwrite (pcm.data(), 2, pcm.size(), f);
    return std::fclose (f) == 0;
}

bool generate (const Space& s, const std::string& dir)
{
    std::mt19937 rng (s.seed);
    Paths x = s.name == "Canyon" ? canyonField (s, rng) : (s.name == "Void" ? voidField (s, rng) : roomField (s, rng));
    if (s.name == "Silo")
    {
        addCylinderModes (x, 0.5 * s.room.x, s.room.z, 190.0, -10.0, rng);
        addFocus (x, s.room.x / kSound, 0.87, 48, 0.10, rng);
    }

    const size_t n = x[0].size(), fade = n / 10;
    for (auto& p : x)
    {
        shape (p, [&s] (double f, double t) {
            const double low = f < 25.0 ? (f / 25.0) * (f / 25.0) : 1.0;
            const double dark = s.darkHz > 0.0 ? 1.0 / std::sqrt (1.0 + std::pow (f / s.darkHz, 4.0)) : 1.0;
            return low * dark * std::pow (10.0, -3.0 * t / rtAt (s, f));
        });
        for (size_t i = n - fade; i < n; ++i)
            p[i] *= 0.5 + 0.5 * std::cos (kPi * (double) (i - (n - fade)) / (double) fade);
    }

    // Decay out for storage, then to -0.1 dBFS.
    const double dbPerSecond = std::min (50.0 / rtAt (s, 500.0), 75.0 / s.seconds);
    double top = 1.0e-12;
    for (auto& p : x)
        for (size_t i = 0; i < n; ++i)
        {
            p[i] *= std::pow (10.0, dbPerSecond * (double) i / kFs / 20.0);
            top = std::max (top, std::abs (p[i]));
        }
    for (auto& p : x)
        for (auto& v : p)
            v *= 0.988 / top;

    const std::string path = dir + "/IR_" + s.name + ".wav";
    if (! writeWav (path, x, dbPerSecond, s.seed))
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
    std::vector<Space> spaces;
    {
        // Nave 96 x 31 x 34 m, stone.
        Space s { "Cathedral", 8.0, { 7.2, 6.4, 5.0, 3.0, 1.3 }, { 96.0, 31.0, 34.0 }, { 24.0, 14.3, 2.2 }, { 58.0, 15.2, 4.6 }, 7.0, 0.5, 0.55, 5, 0.085 };
        s.seed = 101;
        spaces.push_back (s);
    }
    {
        // Steel cylinder, 7.6 m across and 31 m high.
        Space s { "Silo", 8.0, { 7.6, 7.2, 6.0, 4.0, 2.2 }, { 7.6, 7.6, 31.0 }, { 2.2, 3.4, 1.7 }, { 5.2, 4.1, 1.6 }, 2.4, 0.35, 0.05, 3, 0.09 };
        s.seed = 202;
        spaces.push_back (s);
    }
    {
        // Road tunnel 420 x 9.5 x 6.2 m, concrete.
        Space s { "Tunnel", 5.5, { 4.6, 4.4, 3.4, 1.9, 0.8 }, { 420.0, 9.5, 6.2 }, { 130.0, 4.1, 1.8 }, { 240.0, 5.3, 1.7 }, 3.0, 0.4, 0.12, 3, 0.12 };
        s.seed = 303;
        spaces.push_back (s);
    }
    {
        Space s { "Canyon", 5.5, { 6.0, 5.6, 4.6, 2.6, 1.0 }, { 1.0, 1.0, 1.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, 3.0, 0.6, 0.0, 1, 1.0 };
        s.seed = 404;
        spaces.push_back (s);
    }
    {
        Space s { "Void", 11.0, { 10.5, 9.5, 8.0, 4.5, 2.0 }, { 1.0, 1.0, 1.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, 1.0, 0.8, 0.0, 1, 1.0 };
        s.darkHz = 7000.0;
        s.seed = 505;
        spaces.push_back (s);
    }
    for (const auto& s : spaces)
        if (! generate (s, argv[1]))
            return 1;
    return 0;
}
