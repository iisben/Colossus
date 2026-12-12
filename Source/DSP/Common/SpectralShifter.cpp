#include "SpectralShifter.h"

namespace colossus::dsp
{
namespace
{
constexpr float kSplitHz = 1400.0f, kSplitWidth = 200.0f;
constexpr int kLowOrder = 13, kHighOrder = 11;
constexpr float kFloor = 1.0e-7f;
constexpr float kJump = 6.0f;           // energy ratio that counts as an attack
constexpr float kEnvHz = 200.0f;        // resolution of the spectral envelope
constexpr float kMaxBoost = 2.0f, kMaxCut = -2.5f;   // nepers: +17 / -22 dB

float wrapPi (float x) noexcept { return x - kTwoPi * std::round (x * (1.0f / kTwoPi)); }

// Sine and cosine to 1e-6, several times faster than the library's.
void sinCos (float x, float& s, float& c) noexcept
{
    const float q = std::round (x * (2.0f / kPi));
    const float r = x - q * (0.5f * kPi), z = r * r;
    const float sr = r * (1.0f + z * (-1.6666654e-1f + z * (8.3321609e-3f - z * 1.9515296e-4f)));
    const float cr = 1.0f + z * (-0.5f + z * (4.1666646e-2f + z * (-1.3887316e-3f + z * 2.4433157e-5f)));
    const int n = (int) q & 3;
    const float a = (n & 1) != 0 ? cr : sr, b = (n & 1) != 0 ? sr : cr;
    s = (n & 2) != 0 ? -a : a;
    c = ((n + 1) & 2) != 0 ? -b : b;
}
} // namespace

void SpectralShifter::HalfBand::design() noexcept
{
    // Windowed sinc (Blackman-Harris), cut-off at a quarter of the high rate.
    constexpr int mid = kTaps / 2;
    double sum = 0.0;
    for (int i = 0; i < kTaps; ++i)
    {
        const double n = i - mid, x = 2.0 * kPiD * (i + 1) / (kTaps + 1);
        const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2.0 * x) - 0.01168 * std::cos (3.0 * x);
        const double s = i == mid ? 0.5 : std::sin (0.5 * kPiD * n) / (kPiD * n);
        c[(size_t) i] = (float) (s * w);
        sum += s * w;
    }
    for (auto& v : c)
        v = (float) (v / sum);
}

float SpectralShifter::HalfBand::get() const noexcept
{
    float y = 0.0f;
    const int first = kTaps - w;
    for (int i = 0; i < first; ++i)
        y += c[(size_t) i] * z[(size_t) (w + i)];
    for (int i = first; i < kTaps; ++i)
        y += c[(size_t) i] * z[(size_t) (i - first)];
    return y;
}

void SpectralShifter::prepareBand (Band& b, int order, float loHz, float hiHz)
{
    b.order = order;
    b.n = 1 << order;
    b.fft = std::make_unique<juce::dsp::FFT> (order);
    const int bins = b.n / 2 + 1;

    // Analysis: a slow sin^2 rise over the past, a short cosine fall.  The
    // product of both windows is a Hann window over the last kSynth samples.
    const int fall = kSynth / 2, rise = b.n - fall;
    b.window.assign ((size_t) b.n, 0.0f);
    for (int i = 0; i < rise; ++i)
    {
        const double s = std::sin (0.5 * kPiD * (i + 0.5) / rise);
        b.window[(size_t) i] = (float) (s * s);
    }
    for (int i = 0; i < fall; ++i)
        b.window[(size_t) (rise + i)] = (float) std::cos (0.5 * kPiD * (i + 0.5) / fall);
    b.synth.assign ((size_t) kSynth, 0.0f);
    const double overlapSum = 0.5 * kSynth / kHop;
    for (int i = 0; i < kSynth; ++i)
    {
        const double s = std::sin (kPiD * (i + 0.5) / kSynth);
        b.synth[(size_t) i] = (float) (s * s / overlapSum / (double) b.window[(size_t) (b.n - kSynth + i)]);
    }

    const float binHz = (float) fs / (float) b.n;
    b.weight.assign ((size_t) bins, 0.0f);
    b.kLo = bins;
    b.kHi = 0;
    for (int k = 1; k < bins - 1; ++k)
    {
        const float f = (float) k * binHz;
        const float up = loHz <= 0.0f ? 1.0f : std::sin (0.5f * kPi * clamp01 ((f - loHz) / kSplitWidth + 0.5f));
        const float dn = hiHz <= 0.0f ? 1.0f : std::cos (0.5f * kPi * clamp01 ((f - hiHz) / kSplitWidth + 0.5f));
        const float g = up * up * dn * dn;
        b.weight[(size_t) k] = g;
        if (g > 0.0f)
        {
            b.kLo = std::min (b.kLo, k);
            b.kHi = k + 1;
        }
    }
    b.spec.assign ((size_t) (2 * b.n), 0.0f);
    b.mag.assign ((size_t) bins, 0.0f);
    for (auto* v : { &b.now, &b.last })
        v->assign ((size_t) (2 * bins), 0.0f);
    b.peak.assign ((size_t) bins, 0);
    b.mark.assign ((size_t) bins, 0);
    b.edge.assign ((size_t) bins + 1, 0);
    b.freq.assign ((size_t) bins, 0.0f);
    b.env.assign ((size_t) bins, 0.0f);
}

void SpectralShifter::prepare (double sampleRate)
{
    rateLog2 = sampleRate > 150000.0 ? 2 : (sampleRate > 75000.0 ? 1 : 0);
    fs = sampleRate / (double) (1 << rateLog2);
    for (auto& d : down)
        d.design();
    for (auto& stage : up)
        for (auto& u : stage)
            u.design();
    prepareBand (band[0], kLowOrder, 0.0f, kSplitHz);
    prepareBand (band[1], kHighOrder, kSplitHz, 0.0f);
    const int n = band[0].n;
    ring.assign ((size_t) n, 0.0f);
    ringMask = n - 1;
    work.assign ((size_t) (2 * n), 0.0f);
    int size = 1;
    while (size < kSynth + 2 * kHop)
        size <<= 1;
    olaMask = size - 1;
    for (auto& l : layers)
    {
        l.ola.assign ((size_t) size, 0.0f);
        for (size_t i = 0; i < 2; ++i)
            l.theta[i].assign ((size_t) (band[i].n / 2 + 1), 0.0f);
    }
    for (auto* v : { &envNow, &envTmp, &envRaw })
        v->assign ((size_t) (band[1].n / 2 + 1), 0.0f);
    envSmooth = 1.0f - std::exp (-(float) kHop / (0.06f * (float) fs));
    delaySeconds = (float) ((kSynth + kHop) / fs + (rateLog2 == 0 ? 0.0 : (HalfBand::kTaps - 1) * (rateLog2 == 2 ? 1.5 : 1.0) / sampleRate));
    reset();
}

void SpectralShifter::reset (int fadeIn) noexcept
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    feed.reset (0.0f);
    feed.set (1.0f, fadeIn);
    for (auto& d : down)
        d.reset();
    for (auto& stage : up)
        for (auto& u : stage)
            u.reset();
    downPos = 0;
    for (auto& h : held)
        h.fill (0.0f);
    for (int k = 0; k < kLayers; ++k)
        resetLayer (k);
    for (auto& b : band)
    {
        std::fill (b.now.begin(), b.now.end(), 0.0f);
        std::fill (b.last.begin(), b.last.end(), 0.0f);
        b.numPeaks = 0;
    }
    t = frameEnd = 0;
    slowEnergy = 0.0f;
    jumpAt = -1;
    envValid = anyFrame = false;
}

void SpectralShifter::resetLayer (int k) noexcept
{
    auto& l = layers[(size_t) k];
    std::fill (l.ola.begin(), l.ola.end(), 0.0f);
    for (auto& th : l.theta)
        std::fill (th.begin(), th.end(), 0.0f);
}

void SpectralShifter::setSemitones (int k, float st) noexcept
{
    layers[(size_t) k].ratio = std::pow (2.0f, st / 12.0f);
}

void SpectralShifter::process (float x, std::array<float, kLayers>& out) noexcept
{
    x *= feed.next();
    if (rateLog2 == 0)
    {
        core (x, out);
        return;
    }
    // Two or four samples in for one sample of the core.
    const int factor = 1 << rateLog2;
    auto& lo = held[2];
    down[0].push (x);
    if (rateLog2 == 1)
    {
        if (downPos == 0)
            core (down[0].get(), lo);
        for (size_t k = 0; k < kLayers; ++k)
        {
            if (! layers[k].active)
                continue;
            up[0][k].push (downPos == 0 ? 2.0f * lo[k] : 0.0f);
            out[k] = up[0][k].get();
        }
    }
    else
    {
        if ((downPos & 1) == 0)
        {
            down[1].push (down[0].get());
            if (downPos == 0)
                core (down[1].get(), lo);
        }
        for (size_t k = 0; k < kLayers; ++k)
        {
            if (! layers[k].active)
                continue;
            if ((downPos & 1) == 0)
            {
                up[1][k].push (downPos == 0 ? 2.0f * lo[k] : 0.0f);
                held[1][k] = up[1][k].get();
            }
            up[0][k].push ((downPos & 1) == 0 ? 2.0f * held[1][k] : 0.0f);
            out[k] = up[0][k].get();
        }
    }
    downPos = (downPos + 1) & (factor - 1);
}

void SpectralShifter::core (float x, std::array<float, kLayers>& out) noexcept
{
    ring[(size_t) (t & ringMask)] = x;
    ++t;
    if ((t & (kStep - 1)) == 0)
        runStep ((int) (t & (kHop - 1)) / kStep);

    // A frame that ends at sample e covers e - kSynth .. e - 1; its last step
    // runs within one hop, so sample t - kSynth - kHop is complete at time t.
    const auto at = (size_t) ((t - kSynth - kHop) & olaMask);
    for (size_t k = 0; k < kLayers; ++k)
    {
        auto& l = layers[k];
        if (! l.active)
        {
            out[k] = 0.0f;
            continue;
        }
        out[k] = l.ola[at];
        l.ola[at] = 0.0f;
    }
}

// Step 0: both analyses start from the newest samples; steps 2 to 5: one
// output each.  Never more than one long transform pair in a tick.
void SpectralShifter::runStep (int step) noexcept
{
    if (step == 0)
    {
        frameEnd = t;
        double e = 0.0;
        float top = 0.0f;
        for (int i = 1; i <= kHop; ++i)
        {
            const float v = ring[(size_t) ((t - i) & ringMask)];
            e += (double) (v * v);
            top = std::max (top, std::abs (v));
        }
        const float energy = (float) (e / kHop);
        jumpAt = -1;
        if (energy > 1.0e-8f && energy > kJump * slowEnergy)
        {
            for (int i = kHop; i >= 1 && jumpAt < 0; --i)
                if (std::abs (ring[(size_t) ((t - i) & ringMask)]) > 0.5f * top)
                    jumpAt = i;
            slowEnergy = energy;
        }
        else
            slowEnergy = std::max (energy, 0.75f * slowEnergy);
        analyse (band[0]);
    }
    else if (step == 1)
    {
        analyse (band[1]);
        updateEnvelope();
        anyFrame = true;
    }
    else if (step < 2 + kLayers && anyFrame && layers[(size_t) (step - 2)].active)
        shiftLayer (step - 2);
}

void SpectralShifter::analyse (Band& b) noexcept
{
    const int64_t start = frameEnd - b.n;
    const int from0 = (int) (start & ringMask), first = std::min (b.n, ringMask + 1 - from0);
    juce::FloatVectorOperations::multiply (b.spec.data(), b.window.data(), ring.data() + from0, first);
    juce::FloatVectorOperations::multiply (b.spec.data() + first, b.window.data() + first, ring.data(), b.n - first);
    std::fill (b.spec.begin() + b.n, b.spec.end(), 0.0f);
    b.fft->performRealOnlyForwardTransform (b.spec.data(), true);

    // The envelope needs the magnitudes of all bins of the short transform.
    const bool all = &b == &band[1];
    const int bins = b.n / 2 + 1;
    const int from = all ? 0 : std::max (0, b.kLo - 2), to = all ? bins : std::min (bins, b.kHi + 2);
    float* __restrict m = b.mag.data();
    const float* __restrict sp = b.spec.data();
    for (int k = from; k < to; ++k)
        m[k] = std::sqrt (sp[2 * k] * sp[2 * k] + sp[2 * k + 1] * sp[2 * k + 1]);
    const float top = juce::FloatVectorOperations::findMaximum (m + from, to - from);

    b.numPeaks = 0;
    const float binW = kTwoPi / (float) b.n, hop = (float) kHop;
    const int lo = std::max (2, b.kLo), hi = std::min (bins - 2, b.kHi);
    // The last frame's bins, for the phase steps of the peaks.
    std::swap (b.now, b.last);
    std::copy (b.spec.begin() + 2 * lo, b.spec.begin() + 2 * hi, b.now.begin() + 2 * lo);
    if (top < kFloor)
        return;
    // Peaks: above two neighbours on each side.  Marked for all bins at once.
    int* __restrict mark = b.mark.data();
    for (int k = lo; k < hi; ++k)
        mark[k] = (int) (m[k] > m[k - 1]) & (int) (m[k] >= m[k + 1]) & (int) (m[k] > m[k - 2]) & (int) (m[k] >= m[k + 2]);
    for (int k = lo; k < hi; ++k)
    {
        if (mark[k] == 0)
            continue;
        const auto u = (size_t) k;
        const auto j = (size_t) b.numPeaks;
        if (j > 0)
        {
            // Regions meet at the minimum between two peaks.
            int e = b.peak[j - 1];
            for (int q = e; q <= k; ++q)
                e = m[q] < m[e] ? q : e;
            b.edge[j] = e;
        }
        else
            b.edge[0] = b.kLo;
        b.peak[j] = k;
        // The exact frequency comes from the phase step since the last frame; at
        // an attack, or where that makes no sense, from the shape of the peak.
        const float re = b.now[2 * u], im = b.now[2 * u + 1], re0 = b.last[2 * u], im0 = b.last[2 * u + 1];
        const float turned = std::atan2 (im * re0 - re * im0, re * re0 + im * im0);
        float offset = wrapPi (turned - (float) k * binW * hop) / (hop * binW);
        if (jumpAt > 0 || std::abs (offset) > 1.2f)
        {
            const float a = std::log (m[u - 1] + kFloor), c = std::log (m[u] + kFloor), d = std::log (m[u + 1] + kFloor);
            offset = 0.5f * (a - d) / std::min (-1.0e-6f, a - 2.0f * c + d);
            offset = std::min (0.5f, std::max (-0.5f, offset));
        }
        b.freq[j] = ((float) k + offset) * binW;
        ++b.numPeaks;
        ++k;   // the next bin cannot be a peak
    }
    b.edge[(size_t) b.numPeaks] = b.kHi;
}

// Log magnitude over the peaks: the local maximum, smoothed twice, then over
// 60 ms (an attack takes it over at once).
void SpectralShifter::updateEnvelope() noexcept
{
    if (formant <= 0.0f)
    {
        envValid = false;
        return;
    }
    const auto& b = band[1];
    const int bins = b.n / 2 + 1;
    const int r = std::max (1, (int) std::lround (kEnvHz * (float) b.n / (float) fs)), half = std::max (1, r / 2);
    for (int k = 0; k < bins; ++k)
        envRaw[(size_t) k] = std::log (b.mag[(size_t) k] + kFloor);
    for (int k = 0; k < bins; ++k)
    {
        float v = envRaw[(size_t) k];
        for (int q = std::max (0, k - r); q <= std::min (bins - 1, k + r); ++q)
            v = std::max (v, envRaw[(size_t) q]);
        envTmp[(size_t) k] = v;
    }
    for (int pass = 0; pass < 2; ++pass)
    {
        auto& in = pass == 0 ? envTmp : envRaw;
        auto& out = pass == 0 ? envRaw : envTmp;
        for (int k = 0; k < bins; ++k)
        {
            float s = 0.0f;
            const int q0 = std::max (0, k - half), q1 = std::min (bins - 1, k + half);
            for (int q = q0; q <= q1; ++q)
                s += in[(size_t) q];
            out[(size_t) k] = s / (float) (q1 - q0 + 1);
        }
    }
    const float a = envValid && jumpAt < 0 ? envSmooth : 1.0f;
    for (int k = 0; k < bins; ++k)
        envNow[(size_t) k] += a * (envTmp[(size_t) k] - envNow[(size_t) k]);
    envValid = true;
}

float SpectralShifter::envelopeAt (float bin) const noexcept
{
    const int last = (int) envNow.size() - 1;
    bin = std::min ((float) last, std::max (0.0f, bin));
    const int i = std::min (last - 1, (int) bin);
    const float f = bin - (float) i;
    return envNow[(size_t) i] + f * (envNow[(size_t) i + 1] - envNow[(size_t) i]);
}

void SpectralShifter::shiftLayer (int layer) noexcept
{
    auto& l = layers[(size_t) layer];
    for (size_t bi = 0; bi < band.size(); ++bi)
    {
        auto& b = band[bi];
        if (b.numPeaks == 0)
            continue;
        const int bins = b.n / 2 + 1;
        const float binW = kTwoPi / (float) b.n, centre = (float) (b.n - kSynth / 2);
        const float toEnv = (float) band[1].n / kTwoPi;
        auto& th = l.theta[bi];
        std::fill_n (work.begin(), 2 * b.n, 0.0f);
        for (int j = 0; j < b.numPeaks; ++j)
        {
            const auto uj = (size_t) j;
            const int p = b.peak[uj], lo = b.edge[uj], hi = b.edge[uj + 1];
            // The region turns by dw per sample; theta is the angle it has
            // reached at the centre of the output.  The move by whole bins
            // brings its own rotation, which is taken off.
            const float dw = (l.ratio - 1.0f) * b.freq[uj];
            const float theta = wrapPi (jumpAt > 0 ? dw * (centre - (float) (b.n - jumpAt)) : th[(size_t) p] + dw * (float) kHop);
            const int shift = (int) std::lround (dw / binW);
            const float phi = theta - wrapPi ((float) shift * binW * centre);
            float g = 1.0f;
            if (envValid)
            {
                const float w = b.freq[uj] * toEnv;
                g = std::exp (formant * std::min (kMaxBoost, std::max (kMaxCut, envelopeAt (w * l.ratio) - envelopeAt (w))));
            }
            float c, s;
            sinCos (phi, s, c);
            c *= g;
            s *= g;
            // `theta` keeps the rotation per bin, for the peaks of the next frame.
            std::fill (th.begin() + lo, th.begin() + hi, theta);
            const int from = std::max (lo, 1 - shift), to = std::min (hi, bins - 1 - shift);
            for (int k = from; k < to; ++k)
            {
                const float w = b.weight[(size_t) k], re = w * b.spec[(size_t) (2 * k)], im = w * b.spec[(size_t) (2 * k + 1)];
                work[(size_t) (2 * (k + shift))] += c * re - s * im;
                work[(size_t) (2 * (k + shift) + 1)] += c * im + s * re;
            }
        }
        b.fft->performRealOnlyInverseTransform (work.data());
        const int64_t start = frameEnd - kSynth;
        for (int i = 0; i < kSynth; ++i)
            l.ola[(size_t) ((start + i) & olaMask)] += b.synth[(size_t) i] * work[(size_t) (b.n - kSynth + i)];
    }
}
} // namespace colossus::dsp
