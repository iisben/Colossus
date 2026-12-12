#include "GranularCloud.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr double kSprayMax = 1.5;          // seconds back in time
constexpr float kMinSemis = -36.0f, kMaxSemis = 24.0f;
} // namespace

void GranularCloud::prepare (double sampleRate)
{
    fs = sampleRate;
    // Room for spray + a 500 ms grain read at up to 4x speed (or reversed).
    int64_t size = 1;
    while ((double) size < (kSprayMax + 0.5 * 5.0 + 0.5) * fs)
        size <<= 1;
    for (auto& b : buf)
        b.assign ((size_t) size, 0.0f);
    mask = size - 1;
    for (int i = 0; i <= kWin + 1; ++i)
    {
        const float x = std::min (1.0f, (float) i / (float) kWin);
        win[i] = 0.5f - 0.5f * std::cos (kTwoPi * x);
    }
    reset();
}

// Runs on the audio thread when TIME is switched on.  The rings are not
// cleared (8 MB at 192 kHz): readAt() returns only what was recorded since.
void GranularCloud::reset() noexcept
{
    for (auto& g : grains)
        g.on = false;
    w = 0;
    untilNext = 0.0;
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

float GranularCloud::readAt (int ch, double pos) const noexcept
{
    const auto& b = buf[ch];
    const auto i = (int64_t) std::floor (pos);
    const float f = (float) (pos - (double) i);
    // Samples 0..w exist; anything before the last reset is silence.
    const auto at = [&] (int64_t k) { return k >= 0 && k <= w ? b[(size_t) (k & mask)] : 0.0f; };
    const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

void GranularCloud::spawnGrain() noexcept
{
    Grain* g = nullptr;
    for (auto& v : grains)
        if (! v.on)
        {
            g = &v;
            break;
        }
    if (g == nullptr)
        return;

    const double len = std::max (16.0, (double) prm.sizeMs * 0.001 * fs);
    const float semis = std::clamp (prm.pitch + prm.pitchRand * rng.bi(), kMinSemis, kMaxSemis);
    const double rate = std::pow (2.0, (double) semis / 12.0);
    const bool rev = rng.uni() < prm.reverse;
    // Distance behind the write head: forward grains faster than real time
    // need a head start so they never overtake the writer.
    const double minDelay = 4.0 + (rev ? 0.0 : std::max (0.0, (rate - 1.0) * len));
    const double delay = minDelay + (double) prm.spray * kSprayMax * fs * rng.uni();

    g->on = true;
    g->src = (int) (rng.next() & 1u);
    g->pos = (double) w - delay;
    g->rate = rev ? -rate : rate;
    g->ph = 0.0f;
    g->inc = (float) (1.0 / len);

    // Constant-power pan; x sqrt(2) so a centred grain keeps the source level.
    const float p = clamp01 (0.5f + 0.5f * prm.pan * rng.bi());
    g->gl = std::sqrt (2.0f) * std::cos (0.5f * kPi * p);
    g->gr = std::sqrt (2.0f) * std::sin (0.5f * kPi * p);
}

void GranularCloud::process (const float* inL, const float* inR, float* outL, float* outR, int n, bool spawn) noexcept
{
    const double interval = fs / std::max (0.5f, prm.density);
    // Expected overlap K = density * size; normalise dense clouds by
    // sqrt(K * mean(hann^2)) so the cloud sits near the input level.
    const float overlap = prm.density * prm.sizeMs * 0.001f;
    const float norm = 1.0f / std::sqrt (std::max (1.0f, 0.375f * overlap));

    for (int i = 0; i < n; ++i)
    {
        buf[0][(size_t) (w & mask)] = inL[i];
        buf[1][(size_t) (w & mask)] = inR[i];

        if (spawn)
        {
            untilNext -= 1.0;
            if (untilNext <= 0.0)
            {
                spawnGrain();
                untilNext += interval * (0.5 + (double) rng.uni());
            }
        }

        float sl = 0.0f, sr = 0.0f;
        for (auto& g : grains)
        {
            if (! g.on)
                continue;
            const float x = g.ph * (float) kWin;
            const int xi = (int) x;
            const float env = win[xi] + (x - (float) xi) * (win[xi + 1] - win[xi]);
            const float v = env * readAt (g.src, g.pos);
            sl += g.gl * v;
            sr += g.gr * v;
            g.pos += g.rate;
            g.ph += g.inc;
            if (g.ph >= 1.0f)
                g.on = false;
        }
        outL[i] += norm * sl;
        outR[i] += norm * sr;
        ++w;
    }
}
} // namespace colossus
