#include "BassVoices.h"

namespace colossus
{
using namespace dsp;

namespace
{
using C = std::complex<float>;
constexpr float kDecimatorHz = 280.0f;
constexpr float kDecimatorQ[3] = { 0.51763809f, 0.70710678f, 1.93185165f };   // Butterworth, 36 dB / octave
constexpr float kWidth = 0.18f;         // bandwidth of one pole, share of the centre frequency
constexpr float kQuietest = 1.0e-4f;    // -80 dBFS
} // namespace

void BassVoices::prepare (double sampleRate)
{
    fs = sampleRate;
    factor = std::max (1, (int) std::lround (fs / 3000.0));
    rate = fs / factor;
    step = factor * kEvery;
    for (int i = 0; i < 3; ++i)
        lp[i].set (kDecimatorHz, kDecimatorQ[i], fs);
    for (int k = 0; k < kBands; ++k)
    {
        auto& b = bands[(size_t) k];
        b.freq = kLowest * std::pow (2.0f, (float) k / 6.0f);
        b.pole = std::exp (-kTwoPi * kWidth * b.freq / (float) rate);
        b.oscStep = std::polar (1.0f, -kTwoPi * b.freq / (float) rate);
    }
    reset();
}

void BassVoices::reset() noexcept
{
    for (auto& f : lp)
        f.reset();
    for (auto& b : bands)
    {
        b.osc = { 1.0f, 0.0f };
        b.z[0] = b.z[1] = b.z[2] = b.last = {};
    }
    voices.fill ({});
    count = sub = 0;
    leader = -1;
}

int BassVoices::bassNote() noexcept
{
    if (leader >= 0)
    {
        const auto& v = voices[(size_t) leader];
        float strongest = 0.0f;
        for (const auto& o : voices)
            strongest = std::max (strongest, o.on ? o.usual : 0.0f);
        if (! v.on || v.leaving || v.age < 10 || v.usual < 0.15f * strongest)
            leader = -1;
    }
    const int low = lowest (leader < 0 ? 10 : 60);
    if (leader < 0 || (low >= 0 && voices[(size_t) low].freq < 0.95f * voices[(size_t) leader].freq))
        leader = low;
    return leader;
}

int BassVoices::lowest (int minAge) const noexcept
{
    float strongest = 0.0f;
    for (const auto& v : voices)
        strongest = std::max (strongest, v.on ? v.amp : 0.0f);
    int found = -1;
    for (int i = 0; i < kVoices; ++i)
    {
        const auto& v = voices[(size_t) i];
        if (v.on && v.age > minAge && v.amp > 0.2f * strongest && (found < 0 || v.freq < voices[(size_t) found].freq))
            found = i;
    }
    return found;
}

std::complex<double> BassVoices::decimatorAt (double freq) const noexcept
{
    const double r = std::tan (kPiD * freq / fs) / std::tan (kPiD * (double) kDecimatorHz / fs);
    std::complex<double> h = 1.0;
    for (float q : kDecimatorQ)
        h /= std::complex<double> (1.0 - r * r, r / (double) q);
    return h;
}

std::complex<double> BassVoices::filterAt (const Band& b, double freq) const noexcept
{
    const std::complex<double> one = (1.0 - (double) b.pole) / (1.0 - (double) b.pole * std::polar (1.0, -2.0 * kPiD * (freq - (double) b.freq) / rate));
    return 0.5 * one * one * one;
}

bool BassVoices::process (float x) noexcept
{
    for (auto& f : lp)
        x = f.processLP (x);
    if (++sub < factor)
        return false;
    sub = 0;
    for (auto& b : bands)
    {
        b.osc *= b.oscStep;
        C v = x * b.osc;
        for (auto& z : b.z)
        {
            z = v + b.pole * (z - v);
            v = z;
        }
    }
    if (++count < kEvery)
        return false;
    count = 0;
    match();
    return true;
}

void BassVoices::match() noexcept
{
    using D = std::complex<double>;
    const double gap = (double) kEvery / rate;

    // All filters at their own phase (before: at the last control step).
    std::array<D, kBands> in, inBefore;
    double strongest = 0.0;
    for (size_t k = 0; k < kBands; ++k)
    {
        auto& b = bands[k];
        b.osc /= std::abs (b.osc);
        const D back = std::conj (D (b.osc));
        in[k] = D (b.z[2]) * back;
        inBefore[k] = D (b.last) * back * std::polar (1.0, -2.0 * kPiD * (double) b.freq * gap);
        strongest = std::max (strongest, std::norm (in[k]));
        b.last = b.z[2];
    }

    // Each voice is read from the filter nearest to it that no other one uses.
    std::array<int, kVoices> who;
    int num = 0;
    std::array<bool, kBands> used {};
    for (int j = 0; j < kVoices; ++j)
        if (voices[(size_t) j].on)
            who[(size_t) num++] = j;
    std::sort (who.begin(), who.begin() + num, [this] (int a, int b) { return voices[(size_t) a].level > voices[(size_t) b].level; });
    for (int a = 0; a < num; ++a)
    {
        auto& v = voices[(size_t) who[(size_t) a]];
        float nearest = 1.0e9f;
        for (int k = 0; k < kBands; ++k)
            if (! used[(size_t) k] && std::abs (bands[(size_t) k].freq - v.freq) < nearest)
            {
                nearest = std::abs (bands[(size_t) k].freq - v.freq);
                v.band = k;
            }
        used[(size_t) v.band] = true;
    }

    // Levels and phases, now and before (elimination; the diagonal leads).
    D m[kVoices][kVoices], now[kVoices] {}, before[kVoices] {};
    for (int a = 0; a < num; ++a)
    {
        const int band = voices[(size_t) who[(size_t) a]].band;
        for (int c = 0; c < num; ++c)
            m[a][c] = filterAt (bands[(size_t) band], (double) voices[(size_t) who[(size_t) c]].freq);
        now[a] = in[(size_t) band];
        before[a] = inBefore[(size_t) band];
    }
    for (int p = 0; p < num; ++p)
        for (int a = p + 1; a < num; ++a)
        {
            const D f = m[a][p] / m[p][p];
            for (int c = p + 1; c < num; ++c)
                m[a][c] -= f * m[p][c];
            now[a] -= f * now[p];
            before[a] -= f * before[p];
        }
    for (int a = num - 1; a >= 0; --a)
    {
        for (int c = a + 1; c < num; ++c)
        {
            now[a] -= m[a][c] * now[c];
            before[a] -= m[a][c] * before[c];
        }
        now[a] /= m[a][a];
        before[a] /= m[a][a];
    }

    // What they leave: its highest peak starts a new voice.
    int top = -1;
    double topPower = std::max (0.25 * (double) (kQuietest * kQuietest), 3.0e-4 * strongest), power[kBands];
    float topFreq = 0.0f;
    for (int k = 0; k < kBands; ++k)
    {
        for (int c = 0; c < num; ++c)
        {
            const D r = filterAt (bands[(size_t) k], (double) voices[(size_t) who[(size_t) c]].freq);
            in[(size_t) k] -= now[c] * r;
            inBefore[(size_t) k] -= before[c] * r;
        }
        power[k] = std::norm (in[(size_t) k]);
    }
    for (int k = 0; k < kBands; ++k)
    {
        const auto& b = bands[(size_t) k];
        if (power[k] < topPower || (k > 0 && power[k - 1] > power[k]) || (k + 1 < kBands && power[k + 1] > power[k]))
            continue;
        const double turn = std::arg (in[(size_t) k] * std::conj (inBefore[(size_t) k]) * std::polar (1.0, -2.0 * kPiD * (double) b.freq * gap));
        const float freq = b.freq + (float) (turn / (2.0 * kPiD * gap));
        // (Without a past there is no frequency yet.)
        bool fits = std::norm (inBefore[(size_t) k]) > 0.05 * power[k] && std::abs (freq - b.freq) < 0.2f * b.freq;
        for (int c = 0; c < num; ++c)
            fits = fits && std::abs (freq / voices[(size_t) who[(size_t) c]].freq - 1.0f) > 0.08f;
        if (fits)
        {
            top = k;
            topPower = power[k];
            topFreq = freq;
        }
    }

    for (int a = 0; a < num; ++a)
    {
        auto& v = voices[(size_t) who[(size_t) a]];
        const double turn = std::arg (now[a] * std::conj (before[a]) * std::polar (1.0, -2.0 * kPiD * (double) v.freq * gap));
        const float off = (float) std::clamp (turn / (2.0 * kPiD * gap), -0.1 * (double) v.freq, 0.1 * (double) v.freq);
        v.freq = std::clamp (v.freq + (v.age < 8 || std::abs (off) > 0.03f * v.freq ? 0.5f : 0.15f) * off, 0.8f * kLowest, 1.25f * bands.back().freq);
        const D partial = now[a] / decimatorAt ((double) v.freq);
        const float phase = (float) std::arg (partial);
        if (v.age++ == 0)
            v.half = std::polar (1.0f, 0.5f * phase);
        // (Two voices side by side can trade levels far beyond what is there.)
        v.level = std::min ((float) std::abs (partial), 3.0f * (float) std::sqrt (strongest) / (float) std::abs (decimatorAt ((double) v.freq)));
        float err = phase - 2.0f * std::arg (v.half);
        err -= kTwoPi * std::round (err / kTwoPi);
        v.usual += 0.1f * (v.level - v.usual);
        // While the filters are still filling, the rest of the signal keeps the sound.
        const bool settled = v.age > 3 && std::abs (off) < 0.02f * v.freq && std::abs (err) < 0.35f;
        v.trust = clamp01 (v.trust + (settled ? 0.2f : -0.34f));
        v.ampTarget = v.leaving ? 0.0f : v.level * v.trust;
        v.half /= std::abs (v.half);
        v.halfStep = std::polar (1.0f, 0.5f * (kTwoPi * v.freq / (float) fs + 0.35f * err / (float) step));
        v.ampStep = 0.5f * (v.ampTarget - v.amp) / (float) step;
        // Two voices on one partial, or a voice with nothing left to follow: out.
        for (int c = 0; c < a; ++c)
            if (std::abs (v.freq / voices[(size_t) who[(size_t) c]].freq - 1.0f) < 0.06f)
                v.leaving = true;
        if (v.freq < 0.85f * kLowest || v.freq > 1.2f * bands.back().freq || (v.age > 12 && (double) v.level * v.level < 1.0e-4 * strongest))
            v.leaving = true;
        if (v.leaving && v.amp < 0.1f * kQuietest)
            v = {};
    }
    if (top >= 0)
        for (auto& v : voices)
            if (! v.on)
            {
                v = {};
                v.on = true;
                v.freq = topFreq;
                break;
            }
}
} // namespace colossus
