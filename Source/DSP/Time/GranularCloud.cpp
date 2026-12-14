#include "GranularCloud.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr double kSprayMax = 1.5;          // seconds back in time
constexpr float kMinSemis = -36.0f, kMaxSemis = 24.0f;
} // namespace

const std::array<GranularCloud::Kernel, GranularCloud::kKernels>& GranularCloud::kernels()
{
    static const std::array<Kernel, kKernels> all = [] {
        std::array<Kernel, kKernels> set;
        for (int n = 0; n < kKernels; ++n)
        {
            const double speed = std::pow (2.0, 0.25 * n);
            auto& k = set[(size_t) n];
            k.points = std::min (kMaxPoints, 4 * (int) std::ceil (3.0 * speed));
            k.taps.resize ((size_t) ((kKernelPhases + 1) * k.points));
            const double cutoff = n == 0 ? 0.97 : 0.9 / speed, beta = 6.5;
            for (int p = 0; p <= kKernelPhases; ++p)
            {
                float* row = k.taps.data() + p * k.points;
                double sum = 0.0;
                for (int i = 0; i < k.points; ++i)
                {
                    const double x = (double) (i - (k.points / 2 - 1)) - (double) p / kKernelPhases, u = x / (0.5 * k.points);
                    const double win = std::abs (u) >= 1.0 ? 0.0 : SincTable::bessel (beta * std::sqrt (1.0 - u * u));
                    const double v = win * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPiD * cutoff * x) / (kPiD * cutoff * x));
                    row[i] = (float) v;
                    sum += v;
                }
                for (int i = 0; i < k.points; ++i)
                    row[i] = (float) (row[i] / sum);
            }
        }
        return set;
    }();
    return all;
}

void GranularCloud::prepare (double sampleRate)
{
    fs = sampleRate;
    // Room for spray + a 500 ms grain read at up to 4x speed (or reversed).
    int64_t size = 1;
    while ((double) size < (kSprayMax + 0.5 * 5.0 + 0.5) * fs)
        size <<= 1;
    for (auto& b : buf)
        b.assign ((size_t) size + kGuard, 0.0f);
    mask = size - 1;
    thin = 8 * std::max (1, (int) std::lround (fs / 48000.0));
    slim.assign ((size_t) (size / thin), 0.0f);
    lpA = onePoleCoeff ((float) (1.0 / (2.0 * kPiD * 1500.0)), fs);
    attacks.prepare (fs);
    (void) kernels();
    for (int i = 0; i <= kWin + 1; ++i)
    {
        const float x = std::min (1.0f, (float) i / (float) kWin);
        win[i] = 0.5f - 0.5f * std::cos (kTwoPi * x);
    }
    reset();
}

// Runs on the audio thread when TIME is switched on.  The rings are not
// cleared (8 MB at 192 kHz): only what was recorded since is read.
void GranularCloud::reset() noexcept
{
    for (auto& g : grains)
        g.on = false;
    w = 0;
    untilNext = 0.0;
    thinCount = attackCount = 0;
    last = -1;
    lp1 = lp2 = fit = 0.0f;
    crowd = 0.0f;
    attacks.reset();
    rng.seed (0x51ab1e5u);
}

bool GranularCloud::busy() const noexcept
{
    for (const auto& g : grains)
        if (g.on)
            return true;
    return false;
}

float GranularCloud::getTailSeconds() const noexcept
{
    return (float) (prm.spray * kSprayMax) + prm.sizeMs * 0.001f;
}

void GranularCloud::read (const Grain& g, float& l, float& r) const noexcept
{
    const auto& k = kernels()[(size_t) g.kernel];
    const auto i = (int64_t) std::floor (g.pos);
    const float x = (float) (g.pos - (double) i) * (float) kKernelPhases;
    // A fraction a hair under 1 rounds to 1.0f in single precision, which would
    // pick the row after the last one: stay on the last row with f = 1.
    const int p = std::min ((int) x, kKernelPhases - 1);
    const float f = x - (float) p;
    const float* __restrict a = k.taps.data() + p * k.points;
    const float* __restrict b = a + k.points;
    const int64_t first = i - (k.points / 2 - 1);
    float sl = 0.0f, sr = 0.0f;
    // Samples 0..w exist; anything before the last reset is silence.
    if (first >= 0 && first + k.points - 1 <= w)
    {
        const float* __restrict pl = buf[0].data() + (first & mask);
        const float* __restrict pr = buf[1].data() + (first & mask);
        for (int n = 0; n < k.points; ++n)
        {
            const float t = a[n] + f * (b[n] - a[n]);
            sl += t * pl[n];
            sr += t * pr[n];
        }
    }
    else
        for (int n = 0; n < k.points; ++n)
            if (first + n >= 0 && first + n <= w)
            {
                const float t = a[n] + f * (b[n] - a[n]);
                sl += t * buf[0][(size_t) ((first + n) & mask)];
                sr += t * buf[1][(size_t) ((first + n) & mask)];
            }
    l = sl;
    r = sr;
}

// Moves a start at `pos` by up to `range` samples to where the wave looks most
// like the one at `ref`.  Returns the shift (samples) and updates `fit`.
float GranularCloud::align (double pos, double ref, double range) noexcept
{
    constexpr int kLen = 128;
    const auto newest = w / thin - 1;
    const auto smask = (int64_t) slim.size() - 1;
    const int reach = std::clamp ((int) (range / thin), 1, 64);
    // What follows the two places is compared; where that is not there yet,
    // what comes before them.
    auto a0 = (int64_t) (ref / thin), b0 = (int64_t) (pos / thin);
    const double inner = (ref - (double) (a0 * thin)) - (pos - (double) (b0 * thin));
    if (std::max (a0, b0 + reach) + kLen > newest)
    {
        a0 -= kLen;
        b0 -= kLen;
    }
    if (a0 < 0 || b0 - reach < 0 || std::max (a0, b0 + reach) + kLen > newest)
    {
        fit += 0.3f * (0.0f - fit);
        return 0.0f;
    }
    float a[kLen], b[kLen + 2 * 64 + 1], ea = 1.0e-12f;
    for (int i = 0; i < kLen; ++i)
    {
        a[i] = slim[(size_t) ((a0 + i) & smask)];
        ea += a[i] * a[i];
    }
    for (int i = 0; i < kLen + 2 * reach + 1; ++i)
        b[i] = slim[(size_t) ((b0 - reach + i) & smask)];
    float score[2 * 64 + 1], best = -1.0f;
    int at = reach;
    for (int s = 0; s <= 2 * reach; ++s)
    {
        float c = 0.0f, eb = 1.0e-12f;
        for (int i = 0; i < kLen; ++i)
        {
            c += a[i] * b[s + i];
            eb += b[s + i] * b[s + i];
        }
        score[s] = c / std::sqrt (ea * eb);
        // (Of equally good places the nearest.)
        const float v = score[s] - 0.02f * (float) std::abs (s - reach) / (float) reach;
        if (v > best)
        {
            best = v;
            at = s;
        }
    }
    float part = 0.0f;
    if (at > 0 && at < 2 * reach)
    {
        const float d = score[at - 1] - 2.0f * score[at] + score[at + 1];
        if (d < -1.0e-9f)
            part = std::clamp (0.5f * (score[at - 1] - score[at + 1]) / d, -0.5f, 0.5f);
    }
    fit += 0.3f * (clamp01 (score[at]) - fit);
    return (float) (((double) (at - reach) + (double) part) * thin + inner);
}

void GranularCloud::spawnGrain() noexcept
{
    int free = -1;
    for (int i = 0; i < kVoices && free < 0; ++i)
        if (! grains[i].on)
            free = i;
    if (free < 0)
        return;
    auto& g = grains[free];

    const double len = std::max (16.0, (double) prm.sizeMs * 0.001 * fs);
    const float semis = std::clamp (prm.pitch + prm.pitchRand * rng.bi(), kMinSemis, kMaxSemis);
    const double rate = std::pow (2.0, (double) semis / 12.0);
    const bool rev = rng.uni() < prm.reverse;
    g.kernel = rate <= 1.001 ? 0 : std::min (kKernels - 1, (int) std::ceil (4.0 * std::log2 (rate) - 0.01));
    // Distance behind the write head: forward grains faster than real time
    // need a head start so they never overtake the writer.
    const double least = 0.5 * kernels()[(size_t) g.kernel].points + 2.0 + (rev ? 0.0 : std::max (0.0, (rate - 1.0) * len));
    double delay = least + (double) prm.spray * kSprayMax * fs * rng.uni();

    // An attack in the first 60 % of what the grain would play?
    g.sharp = false;
    if (! rev)
        for (int i = std::max (0, attackCount - (int) attackAt.size()); i < attackCount && ! g.sharp; ++i)
        {
            const double back = (double) (w - attackAt[(size_t) i % attackAt.size()]);
            if (back <= delay && back > delay - 0.6 * len * rate && back >= least)
            {
                delay = back;
                g.sharp = true;
            }
        }

    g.rate = rev ? -rate : rate;
    g.pos = (double) w - delay;
    // The wave of the previous grain, if that still plays at this pitch.
    if (! g.sharp && ! rev && last >= 0 && grains[last].on && std::abs (grains[last].rate - g.rate) < 1.0e-6)
    {
        const double range = std::min (0.01 * fs * std::max (1.0, rate), delay - least);
        if (prm.spray > 0.0f)
            g.pos = std::min ((double) w - least, g.pos + align (g.pos, grains[last].pos, std::max ((double) thin, range)));
        else
            fit += 0.3f * (1.0f - fit);
    }
    else
        fit += 0.3f * (0.0f - fit);
    g.on = true;
    g.ph = 0.0f;
    g.inc = (float) (1.0 / len);
    if (! rev)
        last = free;

    // Constant-power pan; x sqrt(2) so a centred grain keeps the source level.
    // M moves; S stays where it is as far as the grain is centred, the rest of
    // it joins M (at the far left that gives the left input, at the far right
    // the right one).
    const float p = clamp01 (0.5f + 0.5f * prm.pan * rng.bi());
    const float gl = std::sqrt (2.0f) * std::cos (0.5f * kPi * p), gr = std::sqrt (2.0f) * std::sin (0.5f * kPi * p);
    const float stay = gl * gr, join = (p < 0.5f ? 1.0f : -1.0f) * std::sqrt (std::max (0.0f, 1.0f - stay * stay));
    // out L = gl (M + join S) + stay S, out R = gr (M + join S) - stay S
    g.ll = 0.5f * (gl * (1.0f + join) + stay);
    g.rl = 0.5f * (gl * (1.0f - join) - stay);
    g.lr = 0.5f * (gr * (1.0f + join) - stay);
    g.rr = 0.5f * (gr * (1.0f - join) + stay);
}

void GranularCloud::process (const float* inL, const float* inR, float* outL, float* outR, int n, bool spawn) noexcept
{
    const double interval = fs / std::max (0.5f, prm.density);
    const float follow = 1.0f - onePoleCoeff (0.006f, fs);

    for (int i = 0; i < n; ++i)
    {
        const auto at = (size_t) (w & mask);
        buf[0][at] = inL[i];
        buf[1][at] = inR[i];
        if (at < (size_t) kGuard)
        {
            buf[0][at + (size_t) mask + 1] = inL[i];
            buf[1][at + (size_t) mask + 1] = inR[i];
        }
        const float m = 0.5f * (inL[i] + inR[i]);
        lp1 = m + lpA * (lp1 - m);
        lp2 = lp1 + lpA * (lp2 - lp1);
        if (++thinCount == thin)
        {
            thinCount = 0;
            slim[(size_t) ((w / thin) & ((int64_t) slim.size() - 1))] = lp2;
        }
        if (attacks.push (inL[i] * inL[i] + inR[i] * inR[i], (int) (0.05 * fs)))
            attackAt[(size_t) (attackCount++) % attackAt.size()] = std::max ((int64_t) 0, w - attacks.lookBack());

        if (spawn)
        {
            untilNext -= 1.0;
            if (untilNext <= 0.0)
            {
                spawnGrain();
                untilNext += interval * (0.5 + (double) rng.uni());
            }
        }
        float sl = 0.0f, sr = 0.0f, sum = 0.0f, squares = 0.0f;
        for (auto& g : grains)
        {
            if (! g.on)
                continue;
            float env;
            if (g.sharp)
            {
                // 2 ms up, then the second half of the Hann window, stretched.
                const float x = (0.5f + 0.5f * g.ph) * (float) kWin;
                const int xi = (int) x;
                env = (win[xi] + (x - (float) xi) * (win[xi + 1] - win[xi])) * std::min (1.0f, g.ph / (g.inc * 0.002f * (float) fs));
            }
            else
            {
                const float x = g.ph * (float) kWin;
                const int xi = (int) x;
                env = win[xi] + (x - (float) xi) * (win[xi + 1] - win[xi]);
            }
            sum += env;
            squares += env * env;
            float l, r;
            read (g, l, r);
            sl += env * (g.ll * l + g.rl * r);
            sr += env * (g.lr * l + g.rr * r);
            g.pos += g.rate;
            g.ph += g.inc;
            if (g.ph >= 1.0f)
                g.on = false;
        }
        // Grains in step add up, others only their powers do.
        const float power = squares + fit * fit * std::max (0.0f, sum * sum - squares);
        crowd += follow * (power - crowd);
        const float normNow = 1.0f / std::sqrt (std::max (1.0f, crowd));
        outL[i] += normNow * sl;
        outR[i] += normNow * sr;
        ++w;
    }
}
} // namespace colossus
