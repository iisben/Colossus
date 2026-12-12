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

// Hann analysis x Hann synthesis at 75 % overlap with random phases: output
// variance = sigma^2 * mean(w^2) * sum_overlap(w^2) = 0.375 * 1.5 -> 0.75 rms.
constexpr float kNorm = 1.0f / 0.75f;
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
    for (auto* v : { &ringL, &ringR, &olaL, &olaR, &work, &workR })
        v->assign ((size_t) (2 * maxN), 0.0f);
    // Hann window for the largest order; smaller orders decimate it exactly
    // (w_o[j] = w_max[j << (maxOrder - o)]), so changing the window size never
    // recomputes a table on the audio thread.
    window.assign ((size_t) maxN, 0.0f);
    for (int i = 0; i < maxN; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPiD * (double) i / (double) maxN));
    avg.assign ((size_t) (maxN / 2 + 1), 0.0f);
    held.assign ((size_t) (maxN / 2 + 1), 0.0f);
    frozen.assign ((size_t) (maxN / 2 + 1), 0.0f);
    bandW.assign ((size_t) (maxN / 2 + 1), 1.0f);
    (void) phaseTable();
    rng.seed (0x7f4a7c15u);
    setOrder (std::min (13, maxOrder));
    reset();
}

void SpectralEngine::setOrder (int newOrder) noexcept
{
    order = std::clamp (newOrder, kMinOrder, maxOrder);
    N = 1 << order;
    H = N / 4;
    mask = 2 * N - 1;
    wShift = maxOrder - order;
    stepGap = std::max (1, H / 8);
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
    for (auto* v : { &avg, &held, &frozen })
        std::fill_n (v->begin(), bins, 0.0f);
    t = frameT = 0;
    step = 0;
    freezeAmt = 0.0f;
    captured = false;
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

    std::fill_n (bandW.begin(), half + 1, kNorm);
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
        ++t;
        if (t - frameT >= H)
        {
            frameT = t;
            step = 1;
        }
    }
    // Step s of the current frame runs (s - 1) gaps (+ this engine's stagger)
    // after the frame boundary.
    if (step > 0 && t - frameT >= (int64_t) (step - 1) * stepGap + stepOffset)
        runStep();
}

void SpectralEngine::runStep() noexcept
{
    auto& fft = *ffts[(size_t) order];
    const int half = N / 2;
    const int64_t start = frameT - N;
    switch (step)
    {
        case 1:   // left: gather the frame, window, forward FFT
        case 2:   // right
        {
            auto& ring = step == 1 ? ringL : ringR;
            auto& buf = step == 1 ? work : workR;
            for (int j = 0; j < N; ++j)
                buf[(size_t) j] = ring[(size_t) ((start + j) & mask)] * window[(size_t) j << wShift];
            std::fill (buf.begin() + N, buf.begin() + 2 * N, 0.0f);
            fft.performRealOnlyForwardTransform (buf.data(), true);
            ++step;
            break;
        }
        case 3:   // smear (sustain), freeze, random phases
        {
            if (freezeTarget && ! captured)
            {
                std::copy (held.begin(), held.begin() + half + 1, frozen.begin());
                captured = true;
            }
            freezeAmt = freezeTarget ? std::min (1.0f, freezeAmt + freezeStep) : std::max (0.0f, freezeAmt - freezeStep);
            if (! freezeTarget && freezeAmt <= 0.0f)
                captured = false;

            const auto& tab = phaseTable();
            const int spreadRange = (int) (spread * (float) kPhases);
            for (int k = 0; k <= half; ++k)
            {
                const auto uk = (size_t) k;
                const float p = 0.5f * (work[2 * uk] * work[2 * uk] + work[2 * uk + 1] * work[2 * uk + 1]
                                        + workR[2 * uk] * workR[2 * uk] + workR[2 * uk + 1] * workR[2 * uk + 1]);
                avg[uk] += avgCoef * (p - avg[uk]);
                held[uk] = std::max (avg[uk], rel * held[uk]);
                const float pw = held[uk] + freezeAmt * (frozen[uk] - held[uk]);
                const float a = std::sqrt (pw) * bandW[uk] * levelCorr;
                const int idx = (int) (rng.next() & (kPhases - 1));
                const int dR = spreadRange > 0 ? (int) (rng.next() % (uint32_t) (spreadRange + 1)) - spreadRange / 2 : 0;
                const int idxR = (idx + dR) & (kPhases - 1);
                work[2 * uk] = a * tab[(size_t) (2 * idx)];
                work[2 * uk + 1] = a * tab[(size_t) (2 * idx + 1)];
                workR[2 * uk] = a * tab[(size_t) (2 * idxR)];
                workR[2 * uk + 1] = a * tab[(size_t) (2 * idxR + 1)];
            }
            // DC and Nyquist must stay real.
            work[1] = workR[1] = 0.0f;
            work[(size_t) (2 * half + 1)] = workR[(size_t) (2 * half + 1)] = 0.0f;
            step = 4;
            break;
        }
        case 4:
            fft.performRealOnlyInverseTransform (work.data());
            step = 5;
            break;
        case 5:
            fft.performRealOnlyInverseTransform (workR.data());
            step = 6;
            break;
        case 6:   // synthesis window + overlap-add, one hop after the frame
        {
            const int64_t base = frameT + H;
            for (int j = 0; j < N; ++j)
            {
                const auto o = (size_t) ((base + j) & mask);
                const float w = window[(size_t) j << wShift];
                olaL[o] += w * work[(size_t) j];
                olaR[o] += w * workR[(size_t) j];
            }
            step = 0;
            break;
        }
        default:
            step = 0;
            break;
    }
}
} // namespace colossus
