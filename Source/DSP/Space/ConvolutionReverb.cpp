#include "ConvolutionReverb.h"
#include <utility>

namespace colossus
{
int ConvolutionReverb::blockSizeFor (double rate) noexcept
{
    return rate <= 50000.0 ? 512 : rate <= 100000.0 ? 1024 : 2048;
}

namespace
{
// Path -> input and output channel.
constexpr int kIn[4] = { 0, 1, 0, 1 }, kOut[4] = { 0, 1, 1, 0 };

// Band-limited resampling for IRs: 48-point Kaiser-windowed sinc, cut off below
// the lower of the two Nyquist frequencies.
std::vector<float> resample (const float* x, int n, double ratio, int len)
{
    std::vector<float> y ((size_t) len, 0.0f);
    if (std::abs (ratio - 1.0) < 1.0e-9)
    {
        std::copy (x, x + std::min (n, len), y.begin());
        return y;
    }
    constexpr int kHalf = 24, kSteps = 512;
    const double cut = std::min (1.0, 1.0 / ratio) * 0.97, reach = kHalf / std::min (1.0, 1.0 / ratio);
    auto bessel = [] (double v) {
        double s = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k)
        {
            term *= (0.5 * v / k) * (0.5 * v / k);
            s += term;
        }
        return s;
    };
    const double pi = juce::MathConstants<double>::pi, beta = 9.0;
    std::vector<float> table ((size_t) (std::ceil (reach) * kSteps) + 2);
    for (size_t i = 0; i < table.size(); ++i)
    {
        const double d = (double) i / kSteps, u = d / reach;
        const double w = u >= 1.0 ? 0.0 : bessel (beta * std::sqrt (1.0 - u * u)) / bessel (beta);
        table[i] = (float) (w * (i == 0 ? cut : std::sin (pi * cut * d) / (pi * d)));
    }
    for (int i = 0; i < len; ++i)
    {
        const double at = i * ratio;
        const int from = std::max (0, (int) std::ceil (at - reach)), to = std::min (n - 1, (int) std::floor (at + reach));
        double s = 0.0;
        for (int k = from; k <= to; ++k)
        {
            const double d = std::abs (at - k) * kSteps;
            const auto q = (size_t) d;
            const float f = (float) (d - (double) q);
            s += (double) (x[k] * (table[q] + f * (table[q + 1] - table[q])));
        }
        y[(size_t) i] = (float) s;
    }
    return y;
}
} // namespace

std::unique_ptr<ConvolutionReverb::Kernel> ConvolutionReverb::buildKernel (const juce::AudioBuffer<float>& ir, double irRate, double rate, float gain)
{
    auto k = std::make_unique<Kernel>();
    k->B = blockSizeFor (rate);
    k->fs = rate;
    const int B = k->B, N = 2 * B;
    if (ir.getNumChannels() < 1 || ir.getNumSamples() < 1 || irRate <= 0.0)
        return k;

    // Resample each path to the processing rate and cap the length.
    const bool trueStereo = ir.getNumChannels() >= 4;
    const int paths = k->paths = trueStereo ? 4 : 2;
    const int channelOf[4] = { 0, trueStereo ? 3 : std::min (1, ir.getNumChannels() - 1), 1, 2 };   // files: L-L, L-R, R-L, R-R
    const double ratio = irRate / rate;
    const int maxLen = (int) (kMaxSeconds * rate);
    int len = std::min (maxLen, (int) std::ceil (ir.getNumSamples() / ratio));
    std::vector<float> x[4];
    for (int c = 0; c < paths; ++c)
        x[c] = resample (ir.getReadPointer (channelOf[c]), ir.getNumSamples(), ratio, len);

    // Trim trailing silence (saves partitions), fade a truncated tail.
    int last = 0;
    for (int c = 0; c < paths; ++c)
        for (int i = len - 1; i > last; --i)
            if (std::abs (x[c][(size_t) i]) > 1.0e-5f)
            {
                last = i;
                break;
            }
    len = last + 1;
    if ((double) ir.getNumSamples() / ratio > (double) maxLen)
    {
        const int fade = std::min (len, (int) (0.1 * rate));
        for (int c = 0; c < paths; ++c)
            for (int i = 0; i < fade; ++i)
                x[c][(size_t) (len - fade + i)] *= 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) fade);
    }
    // Energy normalisation (the same gain for all paths keeps the IR's balance):
    // unit power at both inputs gives unit power at the outputs, on average, times `gain`.
    double e = 0.0;
    for (int c = 0; c < paths; ++c)
        for (int i = 0; i < len; ++i)
            e += (double) x[c][(size_t) i] * x[c][(size_t) i];
    const float g = e > 1.0e-20 ? gain * (float) (1.0 / std::sqrt (0.5 * e)) : 0.0f;

    // The head, then partition spectra: short ones up to 16 B, long ones behind.
    const int longB = kLong * B, longFrom = 2 * longB;
    k->P = std::max (0, (std::min (len, longFrom) - 1) / B);
    k->longP = std::max (0, (len - longFrom + longB - 1) / longB);
    k->seconds = (float) len / (float) rate;
    const SharedFftPtr pool;
    const auto& fft = *pool->get (juce::roundToInt (std::log2 ((double) N)));
    const auto& longFft = *pool->get (juce::roundToInt (std::log2 ((double) (2 * longB))));
    std::vector<float> w ((size_t) (4 * longB));
    auto spectra = [&] (const std::vector<float>& y, const juce::dsp::FFT& f, int size, int from, int count, std::vector<float>& re, std::vector<float>& im) {
        const auto nb = (size_t) size + 1;
        re.assign ((size_t) count * nb, 0.0f);
        im.assign ((size_t) count * nb, 0.0f);
        for (int p = 0; p < count; ++p)
        {
            std::fill (w.begin(), w.end(), 0.0f);
            for (int i = 0; i < size && from + p * size + i < len; ++i)
                w[(size_t) i] = g * y[(size_t) (from + p * size + i)];
            f.performRealOnlyForwardTransform (w.data(), true);
            for (size_t b = 0; b < nb; ++b)
            {
                re[(size_t) p * nb + b] = w[2 * b];
                im[(size_t) p * nb + b] = w[2 * b + 1];
            }
        }
    };
    for (int c = 0; c < paths; ++c)
    {
        k->head[c].assign ((size_t) B, 0.0f);
        for (int i = 0; i < std::min (B, len); ++i)
            k->head[c][(size_t) i] = g * x[c][(size_t) i];
        spectra (x[c], fft, B, B, k->P, k->re[c], k->im[c]);
        spectra (x[c], longFft, longB, longFrom, k->longP, k->longRe[c], k->longIm[c]);
    }
    return k;
}

ConvolutionReverb::~ConvolutionReverb()
{
    delete cur.k;
    delete old.k;
    delete warm.k;
    for (auto*& k : parked)
        delete std::exchange (k, nullptr);
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
}

void ConvolutionReverb::prepare (double rate)
{
    fs = rate;
    B = blockSizeFor (fs);
    N = 2 * B;
    bins = B + 1;
    Pmax = 2 * kLong + 1;
    fft = fftPool->get (juce::roundToInt (std::log2 ((double) N)));
    longB = kLong * B;
    longBins = longB + 1;
    longPmax = (int) std::ceil (kMaxSeconds * fs / longB) + 1;
    longFft = fftPool->get (juce::roundToInt (std::log2 (2.0 * longB)));
    for (int c = 0; c < 2; ++c)
    {
        fdlRe[c].assign ((size_t) (Pmax * bins), 0.0f);
        fdlIm[c].assign ((size_t) (Pmax * bins), 0.0f);
        inBuf[c].assign ((size_t) B, 0.0f);
        prevIn[c].assign ((size_t) B, 0.0f);
        recent[c].assign ((size_t) (B + 32), 0.0f);
        longFdlRe[c].assign ((size_t) longPmax * (size_t) longBins, 0.0f);
        longFdlIm[c].assign ((size_t) longPmax * (size_t) longBins, 0.0f);
        longIn[c].assign ((size_t) longB, 0.0f);
        longPrev[c].assign ((size_t) longB, 0.0f);
        for (auto* s : { &cur, &old, &warm })
        {
            s->accRe[c].assign ((size_t) bins, 0.0f);
            s->accIm[c].assign ((size_t) bins, 0.0f);
            s->out[c].assign ((size_t) B, 0.0f);
            s->longAccRe[c].assign ((size_t) longBins, 0.0f);
            s->longAccIm[c].assign ((size_t) longBins, 0.0f);
            s->longOut[c].assign ((size_t) longB, 0.0f);
        }
    }
    work.assign ((size_t) (4 * longB), 0.0f);
    // Audio is stopped: every kernel can go.
    delete cur.k;
    delete old.k;
    delete warm.k;
    cur.k = old.k = warm.k = nullptr;
    for (auto*& k : parked)
        delete std::exchange (k, nullptr);
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
    seconds = 0.0f;
    reset();
}

// Runs on the audio thread when the convolution is switched on.  The
// frequency-domain delay line is not cleared (37 MB at 192 kHz): `stored`
// keeps its old blocks from being read.
void ConvolutionReverb::reset() noexcept
{
    for (int c = 0; c < 2; ++c)
    {
        std::fill (inBuf[c].begin(), inBuf[c].end(), 0.0f);
        std::fill (prevIn[c].begin(), prevIn[c].end(), 0.0f);
        std::fill (recent[c].begin(), recent[c].end(), 0.0f);
        std::fill (longIn[c].begin(), longIn[c].end(), 0.0f);
        std::fill (longPrev[c].begin(), longPrev[c].end(), 0.0f);
        for (auto* s : { &cur, &old, &warm })
        {
            std::fill (s->accRe[c].begin(), s->accRe[c].end(), 0.0f);
            std::fill (s->accIm[c].begin(), s->accIm[c].end(), 0.0f);
            std::fill (s->out[c].begin(), s->out[c].end(), 0.0f);
        }
    }
    cur.tailDone = old.tailDone = warm.tailDone = 1;
    newest = longNewest = 0;
    stored = longStored = 0;
    sinceReset = quiet = 0;
    fill = longFill = 0;
    for (auto* s : { &cur, &old, &warm })
        clearLong (*s);
    // It starts from silence: a change of kernel under way is finished, and a
    // waiting kernel comes in at once.
    xf = 1.0f;
    auto use = [this] (Kernel* k) {
        if (k == nullptr)
            return;
        retire (std::exchange (cur.k, k));
        seconds = k->seconds;
    };
    retire (std::exchange (old.k, nullptr));
    use (std::exchange (warm.k, nullptr));
    use (takePending());
}

void ConvolutionReverb::installNow (std::unique_ptr<Kernel> k)
{
    delete cur.k;
    delete old.k;
    delete warm.k;
    old.k = warm.k = nullptr;
    delete pending.exchange (nullptr);
    cur.k = (k != nullptr && k->B == B && std::abs (k->fs - fs) < 0.5) ? k.release() : nullptr;
    seconds = cur.k != nullptr ? cur.k->seconds : 0.0f;
    reset();
}

void ConvolutionReverb::submit (std::unique_ptr<Kernel> k)
{
    delete pending.exchange (k.release());
}

void ConvolutionReverb::collectGarbage()
{
    delete retired.exchange (nullptr);
}

bool ConvolutionReverb::canRetire() const noexcept
{
    if (retired.load() == nullptr)
        return true;
    for (auto* slot : parked)
        if (slot == nullptr)
            return true;
    return false;
}

void ConvolutionReverb::retire (Kernel* k) noexcept
{
    if (k == nullptr)
        return;
    Kernel* expected = nullptr;
    if (retired.compare_exchange_strong (expected, k))
        return;
    for (auto*& slot : parked)
        if (slot == nullptr)
        {
            slot = k;
            return;
        }
    // Unreachable: kernels are only picked up with a free slot (runBlock,
    // step 6).  Never leak.
    jassertfalse;
    delete k;
}

// The kernel that was submitted last, if any.  Only with a free retire slot:
// one change is in flight at a time, and the slot it will need (for itself or
// for the kernel it replaces) stays free until then, so the audio thread never
// has to free one.
ConvolutionReverb::Kernel* ConvolutionReverb::takePending() noexcept
{
    if (old.k != nullptr || warm.k != nullptr || ! canRetire())
        return nullptr;
    Kernel* k = pending.exchange (nullptr);
    if (k != nullptr && (k->B != B || std::abs (k->fs - fs) >= 0.5))
    {
        retire (k);   // built for another sample rate
        return nullptr;
    }
    return k;
}

void ConvolutionReverb::accumulate (Slot& s, int upTo) noexcept
{
    if (s.k == nullptr)
        return;
    const int P = s.k->P;
    upTo = std::min (upTo, P);
    // Partition p of the next output pairs with the input block p - 1 back;
    // before the last reset there was silence, which adds nothing.
    const int end = std::min (upTo, stored + 1);
    for (int p = s.tailDone; p < end; ++p)
    {
        const int slot = ((newest - (p - 1)) % Pmax + Pmax) % Pmax;
        for (int c = 0; c < s.k->paths; ++c)
        {
            const float* __restrict xr = fdlRe[kIn[c]].data() + slot * bins;
            const float* __restrict xi = fdlIm[kIn[c]].data() + slot * bins;
            const float* __restrict hr = s.k->re[c].data() + p * bins;
            const float* __restrict hi = s.k->im[c].data() + p * bins;
            float* __restrict ar = s.accRe[kOut[c]].data();
            float* __restrict ai = s.accIm[kOut[c]].data();
            for (int b = 0; b < bins; ++b)
            {
                ar[b] += xr[b] * hr[b] - xi[b] * hi[b];
                ai[b] += xr[b] * hi[b] + xi[b] * hr[b];
            }
        }
    }
    s.tailDone = std::max (s.tailDone, upTo);
}

void ConvolutionReverb::clearLong (Slot& s) noexcept
{
    for (int c = 0; c < 2; ++c)
        for (auto* v : { &s.longAccRe[c], &s.longAccIm[c], &s.longOut[c] })
            std::fill (v->begin(), v->end(), 0.0f);
    s.longDone = s.longFrom = 0;
    s.fed = false;
    s.ready = false;
}

// The sum for the long block after the next one, a part of it per call.
void ConvolutionReverb::accumulateLong (Slot& s, int upTo) noexcept
{
    if (s.k == nullptr || ! s.fed)
        return;
    upTo = std::min (upTo, s.k->longP);
    const int end = std::min (upTo, longStored);
    const auto nb = (size_t) longBins;
    for (int p = s.longDone; p < end; ++p)
    {
        const auto slot = (size_t) ((longNewest - p + longPmax) % longPmax);
        for (int c = 0; c < s.k->paths; ++c)
        {
            const float* __restrict xr = longFdlRe[kIn[c]].data() + slot * nb;
            const float* __restrict xi = longFdlIm[kIn[c]].data() + slot * nb;
            const float* __restrict hr = s.k->longRe[c].data() + (size_t) p * nb;
            const float* __restrict hi = s.k->longIm[c].data() + (size_t) p * nb;
            float* __restrict ar = s.longAccRe[kOut[c]].data();
            float* __restrict ai = s.longAccIm[kOut[c]].data();
            for (size_t b = 0; b < nb; ++b)
            {
                ar[b] += xr[b] * hr[b] - xi[b] * hi[b];
                ai[b] += xr[b] * hi[b] + xi[b] * hr[b];
            }
        }
    }
    s.longDone = std::max (s.longDone, upTo);
}

// A long input block is complete: the sums made during it become the output of
// the next one, and new sums start with its spectrum.
void ConvolutionReverb::runLongBlock() noexcept
{
    for (auto* s : { &cur, &old, &warm })
    {
        if (s->k == nullptr)
            continue;
        if (s->fed && s->k->longP > 0)
        {
            accumulateLong (*s, s->k->longP);
            for (int c = 0; c < 2; ++c)
            {
                for (size_t b = 0; b < (size_t) longBins; ++b)
                {
                    work[2 * b] = s->longAccRe[c][b];
                    work[2 * b + 1] = s->longAccIm[c][b];
                }
                std::fill (work.begin() + 2 * longBins, work.end(), 0.0f);
                longFft->performRealOnlyInverseTransform (work.data());
                std::copy (work.begin() + longB, work.begin() + 2 * longB, s->longOut[c].begin());
                std::fill (s->longAccRe[c].begin(), s->longAccRe[c].end(), 0.0f);
                std::fill (s->longAccIm[c].begin(), s->longAccIm[c].end(), 0.0f);
            }
        }
        s->ready = s->ready || s->fed;
        s->fed = true;
        s->longDone = 0;
        s->longFrom = 0;
    }
    longNewest = (longNewest + 1) % longPmax;
    longStored = std::min (longStored + 1, longPmax);
    for (int c = 0; c < 2; ++c)
    {
        std::copy (longPrev[c].begin(), longPrev[c].end(), work.begin());
        std::copy (longIn[c].begin(), longIn[c].end(), work.begin() + longB);
        std::fill (work.begin() + 2 * longB, work.end(), 0.0f);
        longFft->performRealOnlyForwardTransform (work.data(), true);
        float* xr = longFdlRe[c].data() + (size_t) longNewest * (size_t) longBins;
        float* xi = longFdlIm[c].data() + (size_t) longNewest * (size_t) longBins;
        for (size_t b = 0; b < (size_t) longBins; ++b)
        {
            xr[b] = work[2 * b];
            xi[b] = work[2 * b + 1];
        }
        std::swap (longPrev[c], longIn[c]);
    }
}

void ConvolutionReverb::finishBlock (Slot& s) noexcept
{
    if (s.k == nullptr || s.k->P == 0)
    {
        for (int c = 0; c < 2; ++c)
            std::fill (s.out[c].begin(), s.out[c].end(), 0.0f);
        return;
    }
    for (int c = 0; c < s.k->paths; ++c)
    {
        const float* __restrict xr = fdlRe[kIn[c]].data() + newest * bins;
        const float* __restrict xi = fdlIm[kIn[c]].data() + newest * bins;
        const float* __restrict hr = s.k->re[c].data();
        const float* __restrict hi = s.k->im[c].data();
        float* __restrict ar = s.accRe[kOut[c]].data();
        float* __restrict ai = s.accIm[kOut[c]].data();
        for (int b = 0; b < bins; ++b)
        {
            ar[b] += xr[b] * hr[b] - xi[b] * hi[b];
            ai[b] += xr[b] * hi[b] + xi[b] * hr[b];
        }
    }
    for (int c = 0; c < 2; ++c)
    {
        for (int b = 0; b < bins; ++b)
        {
            work[(size_t) (2 * b)] = s.accRe[c][(size_t) b];
            work[(size_t) (2 * b + 1)] = s.accIm[c][(size_t) b];
        }
        std::fill (work.begin() + 2 * bins, work.end(), 0.0f);
        fft->performRealOnlyInverseTransform (work.data());
        std::copy (work.begin() + B, work.begin() + N, s.out[c].begin());
        std::fill (s.accRe[c].begin(), s.accRe[c].end(), 0.0f);
        std::fill (s.accIm[c].begin(), s.accIm[c].end(), 0.0f);
    }
    s.tailDone = 1;
}

void ConvolutionReverb::runBlock() noexcept
{
    // 1. Hand parked kernels to the message thread; retire a finished cross-fade.
    for (auto*& k : parked)
        if (k != nullptr)
        {
            Kernel* expected = nullptr;
            if (retired.compare_exchange_strong (expected, k))
                k = nullptr;
        }
    if (xf >= 1.0f && old.k != nullptr)
        retire (std::exchange (old.k, nullptr));

    // 2. Complete the tail sums (they pair with the blocks already stored).
    //    A warming kernel's sum was spread over the block that just ended.
    if (cur.k != nullptr)
        accumulate (cur, cur.k->P);
    if (old.k != nullptr)
        accumulate (old, old.k->P);
    if (warm.k != nullptr)
        accumulate (warm, warm.k->P);

    // 3. A warmed kernel becomes current; the previous one fades out.  It has
    //    to wait until its long blocks hold the sound of the past as well (some
    //    130 ms at most; not at all if there was none); meanwhile its short
    //    sums start again every block.
    if (warm.k != nullptr)
    {
        if (old.k == nullptr && xf >= 1.0f && (warm.ready || warm.k->longP == 0 || quiet >= std::min (sinceReset, (int64_t) (kMaxSeconds * fs))))
        {
            std::swap (old, cur);
            std::swap (cur, warm);   // warm is now the (empty) former old slot
            xf = 0.0f;
            xfStep = 1.0f / std::max ((float) B, 0.05f * (float) fs);
            seconds = cur.k->seconds;
        }
        else
        {
            for (int c = 0; c < 2; ++c)
            {
                std::fill (warm.accRe[c].begin(), warm.accRe[c].end(), 0.0f);
                std::fill (warm.accIm[c].begin(), warm.accIm[c].end(), 0.0f);
            }
            warm.tailDone = 1;
        }
    }

    // 4. Newest input block -> spectrum into the frequency-domain delay line.
    newest = (newest + 1) % Pmax;
    stored = std::min (stored + 1, Pmax);
    for (int c = 0; c < 2; ++c)
    {
        std::copy (prevIn[c].begin(), prevIn[c].end(), work.begin());
        std::copy (inBuf[c].begin(), inBuf[c].end(), work.begin() + B);
        std::fill (work.begin() + N, work.end(), 0.0f);
        fft->performRealOnlyForwardTransform (work.data(), true);
        float* xr = fdlRe[c].data() + newest * bins;
        float* xi = fdlIm[c].data() + newest * bins;
        for (int b = 0; b < bins; ++b)
        {
            xr[b] = work[(size_t) (2 * b)];
            xi[b] = work[(size_t) (2 * b + 1)];
        }
        std::swap (prevIn[c], inBuf[c]);
    }

    // 5. Head partition + inverse FFT -> the next B output samples.
    finishBlock (cur);
    if (old.k != nullptr)
        finishBlock (old);

    // 6. Pick up a new kernel: it warms during the next block (its tail sum
    //    for the next output block only needs the history stored so far).
    if (xf >= 1.0f)
        if (Kernel* k = takePending())
        {
            warm.k = k;
            warm.tailDone = 1;
            clearLong (warm);
            // Enough of the long block left to make its sum: no need to wait for the next.
            if (2 * longFill <= longB)
            {
                warm.fed = true;
                warm.longFrom = longFill;
            }
            for (int c = 0; c < 2; ++c)
            {
                std::fill (warm.accRe[c].begin(), warm.accRe[c].end(), 0.0f);
                std::fill (warm.accIm[c].begin(), warm.accIm[c].end(), 0.0f);
            }
        }
}

// The first B samples of the IR in direct form, one coefficient at a time over
// the whole call: fast, and the same sums whatever the length of the call.
void ConvolutionReverb::addHead (const Kernel& k, const float* const* in, float* const* out, int n) const noexcept
{
    for (int c = 0; c < k.paths && ! k.head[c].empty(); ++c)
    {
        const float* __restrict x = in[kIn[c]];
        const float* __restrict h = k.head[c].data();
        float* __restrict y = out[kOut[c]];
        int m = 0;
        for (; m + 4 <= B; m += 4)
        {
            const float h0 = h[m], h1 = h[m + 1], h2 = h[m + 2], h3 = h[m + 3];
            for (int i = 0; i < n; ++i)
                y[i] += h0 * x[i - m] + h1 * x[i - m - 1] + h2 * x[i - m - 2] + h3 * x[i - m - 3];
        }
    }
}

void ConvolutionReverb::process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    for (int i = 0; i < n; ++i)
        quiet = std::abs (inL[i]) + std::abs (inR[i]) > 1.0e-7f ? 0 : quiet + 1;
    sinceReset += n;

    // The head works on the last B samples and this call.
    float yCur[2][32] {}, yOld[2][32] {};
    const float* now[2] = { recent[0].data() + B, recent[1].data() + B };
    std::copy (inL, inL + n, recent[0].begin() + B);
    std::copy (inR, inR + n, recent[1].begin() + B);
    if (cur.k != nullptr)
    {
        float* const y[2] = { yCur[0], yCur[1] };
        addHead (*cur.k, now, y, n);
    }
    if (old.k != nullptr && xf < 1.0f)
    {
        float* const y[2] = { yOld[0], yOld[1] };
        addHead (*old.k, now, y, n);
    }
    // A block that ends inside this call may bring in a new kernel for the rest.
    const Kernel* const headOf = cur.k;
    for (int i = 0; i < n; ++i)
    {
        inBuf[0][(size_t) fill] = inL[i];
        inBuf[1][(size_t) fill] = inR[i];
        longIn[0][(size_t) longFill] = inL[i];
        longIn[1][(size_t) longFill] = inR[i];
        const auto f = (size_t) fill, lf = (size_t) longFill;
        float l = cur.out[0][f] + cur.longOut[0][lf] + yCur[0][i], r = cur.out[1][f] + cur.longOut[1][lf] + yCur[1][i];
        if (xf < 1.0f)
        {
            const float a = xf;
            const float l0 = old.out[0][f] + old.longOut[0][lf] + yOld[0][i], r0 = old.out[1][f] + old.longOut[1][lf] + yOld[1][i];
            l = l0 + a * (l - l0);
            r = r0 + a * (r - r0);
            xf = std::min (1.0f, xf + xfStep);
        }
        outL[i] = l;
        outR[i] = r;
        if (++longFill == longB)
        {
            longFill = 0;
            runLongBlock();
        }
        if (++fill == B)
        {
            fill = 0;
            runBlock();
            if (cur.k != headOf && i + 1 < n)
            {
                for (auto* y : { yCur[0], yCur[1], yOld[0], yOld[1] })
                    std::fill (y, y + n, 0.0f);
                float* const a[2] = { yCur[0], yCur[1] };
                float* const b[2] = { yOld[0], yOld[1] };
                if (cur.k != nullptr)
                    addHead (*cur.k, now, a, n);
                if (old.k != nullptr)
                    addHead (*old.k, now, b, n);
            }
        }
    }
    for (auto& r : recent)
        std::copy (r.begin() + n, r.begin() + n + B, r.begin());

    // Spread the next block's tail sum over the block (proportional to progress).
    if (cur.k != nullptr && cur.k->P > 1)
        accumulate (cur, 1 + (int) (((int64_t) (cur.k->P - 1) * fill + B - 1) / B));
    if (old.k != nullptr && xf < 1.0f && old.k->P > 1)
        accumulate (old, 1 + (int) (((int64_t) (old.k->P - 1) * fill + B - 1) / B));
    if (warm.k != nullptr && warm.k->P > 1)
        accumulate (warm, 1 + (int) (((int64_t) (warm.k->P - 1) * fill + B - 1) / B));
    for (auto* s : { &cur, &old, &warm })
        if (s->k != nullptr && s->k->longP > 0)
            accumulateLong (*s, (int) (((int64_t) s->k->longP * (longFill - s->longFrom) + longB - 1) / (longB - s->longFrom)));
}
} // namespace colossus
