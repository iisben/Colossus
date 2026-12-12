#include "SpectralEngine.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr int kPhaseBits = 12, kPhases = 1 << kPhaseBits;

// Unit phasors for random phases (cheaper than sin/cos per bin).
const std::array<float, 2 * kPhases>& phaseTable()
{
    static const std::array<float, 2 * kPhases> table = [] {
        std::array<float, 2 * kPhases> t {};
        for (int i = 0; i < kPhases; ++i)
        {
            const double a = 2.0 * kPiD * i / kPhases;
            t[(size_t) (2 * i)] = (float) std::cos (a);
            t[(size_t) (2 * i + 1)] = (float) std::sin (a);
        }
        return t;
    }();
    return table;
}

// Hann analysis x Hann synthesis at 75 % overlap.  Random phases: output
// variance = sigma^2 * mean(w^2) * sum_overlap(w^2) = 0.375 * 1.5.  Running
// phases: the amplitudes add up, sum_overlap(w^2) = 1.5.
constexpr float kRandomPower = 0.5625f, kRunningPower = 2.25f;
constexpr int kOverlap = 4, kStepsPerFrame = 3, kGapsPerHop = 20;
constexpr float kDriftLive = 0.10f, kDriftFrozen = 0.04f;   // of a running phase, turns per frame

// Share of the energy under a Hann window that lies in its last `x` (0..1).
float energyUnder (float x) noexcept
{
    const float a = kTwoPi * x;
    return (0.375f * x - std::sin (a) / (2.0f * kTwoPi) + std::sin (2.0f * a) / (16.0f * kTwoPi)) / 0.375f;
}

// Random numbers do not need to be wrapped: the table index is masked.
int tableIndex (float turns) noexcept { return (int) std::floor (turns * (float) kPhases) & (kPhases - 1); }
} // namespace

void SpectralEngine::prepare (double sampleRate, int maxOrd, float stagger)
{
    fs = sampleRate;
    staggerFrac = clamp01 (stagger);
    maxOrder = std::clamp (maxOrd, kMinOrder, kMaxOrder);
    ffts.clear();
    for (int o = 0; o <= maxOrder; ++o)
        ffts.push_back (o >= kMinOrder ? std::make_unique<juce::dsp::FFT> (o) : nullptr);
    const int maxN = 1 << maxOrder;
    for (auto* v : { &ringL, &ringR, &olaL, &olaR })
        v->assign ((size_t) (2 * maxN), 0.0f);
    timeBuf.assign ((size_t) maxN, {});
    freqBuf.assign ((size_t) maxN, {});
    // Hann window for the largest order; smaller orders decimate it exactly
    // (w_o[j] = w_max[j << (maxOrder - o)]), so changing the window size never
    // recomputes a table on the audio thread.
    window.assign ((size_t) maxN, 0.0f);
    for (int i = 0; i < maxN; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPiD * (double) i / (double) maxN));
    for (auto* side : { &avg, &before, &held, &frozen, &play, &fresh })
        for (int c = 0; c < 2; ++c)
            side[0][c].assign ((size_t) (maxN / 2 + 1), 0.0f);
    for (auto* v : { &mag, &jitter, &phase, &oldPhase, &offset, &oldOffset, &advance })
        v->assign ((size_t) (maxN / 2 + 1), 0.0f);
    bandW.assign ((size_t) (maxN / 2 + 1), 1.0f);
    attacks.prepare (fs);
    (void) phaseTable();
    setOrder (std::min (13, maxOrder));
    reset();
}

void SpectralEngine::setOrder (int newOrder) noexcept
{
    order = std::clamp (newOrder, kMinOrder, maxOrder);
    N = 1 << order;
    H = N / kOverlap;
    mask = 2 * N - 1;
    wShift = maxOrder - order;
    stepGap = std::max (1, H / kGapsPerHop);
    stepOffset = (int) (staggerFrac * (float) stepGap * 0.9f);
    updateBandWeights();
    setControl (sustain, freezeTarget, spread);
}

void SpectralEngine::reset() noexcept
{
    // Only the current order's region is ever read (ring / OLA indices are
    // masked with 2N - 1, spectra use N / 2 + 1 bins); setOrder() is always
    // followed by reset(), so a larger order starts from a cleared region.
    const auto ringLen = (size_t) (2 * N), bins = (size_t) (N / 2 + 1);
    for (auto* v : { &ringL, &ringR, &olaL, &olaR })
        std::fill_n (v->begin(), ringLen, 0.0f);
    for (auto* side : { &avg, &before, &held, &frozen })
        for (int c = 0; c < 2; ++c)
            std::fill_n (side[0][c].begin(), bins, 0.0f);
    for (auto* v : { &phase, &offset })
        std::fill_n (v->begin(), bins, 0.0f);
    t = frameT = 0;
    step = 0;
    freezeAmt = 0.0f;
    captured = freezeNow = false;
    attacks.reset();
    stillThere = 0.0f;
    attackT = -1;
    attackNew = bringIn = false;
    rng.seed (0x7f4a7c15u);
}

void SpectralEngine::setBand (float lo, float hi) noexcept
{
    if (lo != loHz || hi != hiHz)
    {
        loHz = lo;
        hiHz = hi;
        updateBandWeights();
    }
}

void SpectralEngine::updateBandWeights() noexcept
{
    // Power-complementary edges spanning 1/3 octave around each corner.  The
    // weight is exactly 0 or 1 outside the two transition zones, so the
    // transcendental maths only runs on the few bins inside them (this is
    // called on the audio thread when the window or mode changes).
    const int half = N / 2;
    const float binHz = (float) fs / (float) N;
    const float edge = std::exp2 (1.0f / 6.0f);
    auto freq = [&] (int k) { return std::max (1.0f, (float) k * (float) fs / (float) N); };
    auto zone = [&] (float corner, int& k0, int& k1) {
        k0 = std::clamp ((int) std::floor (corner / edge / binHz) - 1, 0, half);
        k1 = std::clamp ((int) std::ceil (corner * edge / binHz) + 1, 0, half);
    };

    std::fill_n (bandW.begin(), half + 1, 1.0f);
    if (loHz > 0.0f)
    {
        int k0 = 0, k1 = 0;
        zone (loHz, k0, k1);
        std::fill_n (bandW.begin(), k0, 0.0f);
        for (int k = k0; k <= k1; ++k)
            bandW[(size_t) k] *= std::sin (0.5f * kPi * clamp01 ((std::log2 (freq (k) / loHz) + 1.0f / 6.0f) * 3.0f));
    }
    if (hiHz > 0.0f)
    {
        int k0 = 0, k1 = 0;
        zone (hiHz, k0, k1);
        for (int k = k0; k <= k1; ++k)
            bandW[(size_t) k] *= std::cos (0.5f * kPi * clamp01 ((std::log2 (freq (k) / hiHz) + 1.0f / 6.0f) * 3.0f));
        std::fill (bandW.begin() + k1 + 1, bandW.begin() + half + 1, 0.0f);
    }
    bandW[0] = bandW[(size_t) half] = 0.0f;
}

void SpectralEngine::setControl (float sustainSeconds, bool freeze, float stereoSpread) noexcept
{
    sustain = std::max (0.01f, sustainSeconds);
    // Power falls 60 dB over `sustain` seconds: 10^-6 per sustain.
    rel = std::pow (10.0f, -6.0f * (float) H / ((float) fs * sustain));
    // A peak hold over many frames rides the per-bin power fluctuations
    // upward; average longer as the hold gets longer (M = frames per 60 dB)
    // so a steady input keeps its level at any smear.
    const float M = sustain * (float) fs / (float) H;
    avgCoef = std::clamp (2.0f / std::sqrt (std::max (1.0f, M)), 0.15f, 0.5f);
    freezeTarget = freeze;
    freezeStep = std::min (1.0f, (float) H / (0.25f * (float) fs));   // ~250 ms cross-fade
    spread = clamp01 (stereoSpread);
}

void SpectralEngine::process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const auto o = (size_t) (t & mask);
        ringL[o] = inL[i];
        ringR[o] = inR[i];
        outL[i] += olaL[o];
        outR[i] += olaR[o];
        olaL[o] = olaR[o] = 0.0f;
        if (attacks.push (inL[i] * inL[i] + inR[i] * inR[i], N / 2))
        {
            attackT = std::max ((int64_t) 0, t - attacks.lookBack());
            attackNew = true;
        }
        ++t;
        if (t - frameT >= H)
        {
            frameT = t;
            step = 1;
            freezeNow = freezeTarget;
            stillThere = attacks.stillThere();
        }
    }
    // Step s of the current frame runs (s - 1) gaps (+ this engine's stagger)
    // after the frame boundary.
    while (step > 0 && t - frameT >= (int64_t) (step - 1) * stepGap + stepOffset)
        runStep();
}

void SpectralEngine::runStep() noexcept
{
    auto& fft = *ffts[(size_t) order];
    if (step == 1)        // both sides in one complex buffer
    {
        const int64_t start = frameT - N;
        for (int j = 0; j < N; ++j)
        {
            const auto o = (size_t) ((start + j) & mask);
            const float w = window[(size_t) j << wShift];
            timeBuf[(size_t) j] = { ringL[o] * w, ringR[o] * w };
        }
    }
    else if (step == 2)
        fft.perform (timeBuf.data(), freqBuf.data(), false);
    else if (step == 3)
        analyse();
    else
    {
        const int back = (step - 4) / kStepsPerFrame, part = (step - 4) % kStepsPerFrame;
        if (part == 0)
            fillSpectrum (back);
        else if (part == 1)
            fft.perform (freqBuf.data(), timeBuf.data(), true);
        else
        {
            overlapAdd (back);
            if (back == (bringIn ? kOverlap - 1 : 0))
            {
                step = 0;
                return;
            }
        }
    }
    ++step;
}

void SpectralEngine::analyse() noexcept
{
    const int half = N / 2;
    if (freezeNow && ! captured)
    {
        for (int c = 0; c < 2; ++c)
            std::copy_n (held[c].begin(), half + 1, frozen[c].begin());
        captured = true;
    }
    freezeAmt = freezeNow ? std::min (1.0f, freezeAmt + freezeStep) : std::max (0.0f, freezeAmt - freezeStep);
    if (! freezeNow && freezeAmt <= 0.0f)
        captured = false;

    // How far the last attack reaches into this frame.  The first hop is too
    // little to go by.
    const int64_t age = frameT - attackT;
    const bool young = attackT >= 0 && age >= H && age < N;
    bringIn = young && attackNew;
    if (bringIn)
    {
        attackNew = false;
        for (int c = 0; c < 2; ++c)
            std::copy_n (avg[c].begin(), half + 1, before[c].begin());
    }
    // (A short hit that has died away by now does not fill the rest.)
    const float share = young ? 1.0f + stillThere * (1.0f / energyUnder ((float) age / (float) N) - 1.0f) : 1.0f;

    const auto power = [] (float re, float im) { return 0.25f * (re * re + im * im); };
    for (int c = 0; c < 2; ++c)
    {
        float* __restrict a = avg[c].data();
        float* __restrict h = held[c].data();
        float* __restrict pl = play[c].data();
        float* __restrict fr = fresh[c].data();
        const float* __restrict b = before[c].data();
        const float* __restrict fz = frozen[c].data();
        for (int k = 0; k <= half; ++k)
        {
            const auto& x = freqBuf[(size_t) k];
            const auto& y = freqBuf[(size_t) ((N - k) & (N - 1))];
            const float p = c == 0 ? power (x.real() + y.real(), x.imag() - y.imag()) : power (x.imag() + y.imag(), x.real() - y.real());
            const float was = std::max (a[k], rel * h[k]);
            float now = p;
            if (young)
            {
                now = b[k] + std::min (8.0f * p, std::max (0.0f, p - 1.5f * b[k]) * share);
                // The estimates are played; what is held follows more slowly, or
                // every short hit would ring on at its full level.
                a[k] += avgCoef * ((bringIn ? p : now) - a[k]);
            }
            else
                a[k] += avgCoef * (p - a[k]);
            h[k] = std::max (a[k], rel * h[k]);
            const float live = young ? std::max (h[k], now) : h[k];
            pl[k] = live + freezeAmt * (fz[k] - live);
            fr[k] = bringIn ? (1.0f - freezeAmt) * std::max (0.0f, live - was) : 0.0f;
        }
    }
    findTones();
}

void SpectralEngine::findTones() noexcept
{
    const int half = N / 2;
    for (int k = 0; k <= half; ++k)
        mag[(size_t) k] = std::sqrt (play[0][(size_t) k] + play[1][(size_t) k]);
    std::swap (phase, oldPhase);
    std::swap (offset, oldOffset);
    for (int k = 0; k <= half; ++k)
    {
        const uint32_t r = rng.next();
        phase[(size_t) k] = (float) (r & 0xffffu) * (1.0f / 65536.0f);
        offset[(size_t) k] = spread * ((float) (r >> 16) * (1.0f / 65536.0f) - 0.5f);
        jitter[(size_t) k] = 1.0f;
        advance[(size_t) k] = 0.0f;
    }

    // The spectrum of a tone `d` bins beside bin k under a Hann window is
    // W(u) = sinc(u) / (1 - u^2), u = distance from the tone.
    const float drift = kDriftLive + freezeAmt * (kDriftFrozen - kDriftLive);
    for (int k = 2; k < half - 2; ++k)
    {
        const float* m = mag.data() + k;
        if (! (m[0] > m[-1] && m[0] >= m[1] && m[0] > m[-2] && m[0] > m[2]) || m[0] < 1.0e-7f)
            continue;
        const bool up = m[1] > m[-1];
        const float r = (up ? m[1] : m[-1]) / m[0];
        const float d = (up ? 1.0f : -1.0f) * std::max (0.0f, (2.0f * r - 1.0f) / (1.0f + r));
        // sin(pi u) of all five points is +-sin(pi d).
        const float sn = std::sin (kPi * d) / kPi;
        const auto shape = [&] (int i) {
            const float u = (float) i - d;
            if (std::abs (u) < 1.0e-3f)
                return 1.0f;
            if (std::abs (std::abs (u) - 1.0f) < 1.0e-3f)
                return 0.5f;
            return ((i & 1) != 0 ? sn : -sn) / (u * (1.0f - u * u));
        };
        const float top = m[0] / shape (0);
        float err = 0.0f, sum = 0.0f;
        for (int i = -2; i <= 2; ++i)
        {
            const float e = m[i] - top * std::abs (shape (i));
            err += e * e;
            sum += m[i] * m[i];
        }
        const float u = clamp01 ((err / sum - 0.01f) * 10.0f);
        if (u >= 1.0f)
            continue;

        const float step = ((float) k + d) / (float) kOverlap;
        float ph = oldPhase[(size_t) k] + step + drift * (rng.uni() - 0.5f);
        ph -= std::floor (ph);
        // (At most a quarter turn apart, or a steady tone could vanish in mono.)
        const float widest = std::min (0.25f, 0.5f * spread);
        const float off = std::clamp (oldOffset[(size_t) k] + 0.25f * drift * (rng.uni() - 0.5f), -widest, widest);
        for (int i = -2; i <= 2; ++i)
        {
            phase[(size_t) (k + i)] = ph;
            offset[(size_t) (k + i)] = off;
            jitter[(size_t) (k + i)] = u;
            advance[(size_t) (k + i)] = step;
        }
    }
}

// The spectrum of the current frame (framesBack 0), or of one that would have
// been played `framesBack` hops ago if the new sound had been there before.
void SpectralEngine::fillSpectrum (int framesBack) noexcept
{
    const int half = N / 2;
    const auto& tab = phaseTable();
    const auto& pL = framesBack == 0 ? play[0] : fresh[0];
    const auto& pR = framesBack == 0 ? play[1] : fresh[1];
    freqBuf[0] = freqBuf[(size_t) half] = {};
    for (int k = 1; k < half; ++k)
    {
        const auto uk = (size_t) k;
        const float u = jitter[uk];
        float ph = phase[uk] + ((k & 1) != 0 ? 0.5f : 0.0f), off = offset[uk], gain = 1.0f / 0.75f;
        if (u >= 1.0f)
        {
            if (framesBack > 0)
            {
                ph = rng.uni();
                off = spread * (rng.uni() - 0.5f);
            }
        }
        else
        {
            ph -= (float) framesBack * advance[uk];
            float together = 1.0f;
            if (u > 0.0f)
            {
                ph += u * (rng.uni() - 0.5f);
                const float s = std::sin (kPi * u) / (kPi * u);
                together = s * s;
            }
            gain = 1.0f / std::sqrt (kRandomPower + together * (kRunningPower - kRandomPower));
        }
        const float a = bandW[uk] * gain;
        const float l = a * std::sqrt (pL[uk]), r = a * std::sqrt (pR[uk]);
        const auto iL = (size_t) (2 * tableIndex (ph)), iR = (size_t) (2 * tableIndex (ph + off));
        const float lr = l * tab[iL], li = l * tab[iL + 1], rr = r * tab[iR], ri = r * tab[iR + 1];
        freqBuf[uk] = { lr - ri, li + rr };                  // L + jR
        freqBuf[(size_t) (N - k)] = { lr + ri, rr - li };    // conj (L) + j conj (R)
    }
}

// Second window, one hop after the frame.  Of a frame further back only what
// is still to come is added; it fades in quickly.
void SpectralEngine::overlapAdd (int framesBack) noexcept
{
    const int64_t base = frameT + H - (int64_t) framesBack * H;
    const int from = framesBack * H;
    const int fade = framesBack > 0 ? std::min (H / 2, (int) (0.015 * fs)) : 0;
    for (int j = from; j < N; ++j)
    {
        const auto o = (size_t) ((base + j) & mask);
        float w = window[(size_t) j << wShift];
        if (j - from < fade)
            w *= window[(size_t) ((int64_t) (j - from) * (N / 2) / fade) << wShift];
        olaL[o] += w * timeBuf[(size_t) j].real();
        olaR[o] += w * timeBuf[(size_t) j].imag();
    }
}
} // namespace colossus
