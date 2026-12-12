#include "ConvolutionReverb.h"
#include <utility>

namespace colossus
{
int ConvolutionReverb::blockSizeFor (double rate) noexcept
{
    return rate <= 50000.0 ? 512 : rate <= 100000.0 ? 1024 : 2048;
}

std::unique_ptr<ConvolutionReverb::Kernel> ConvolutionReverb::buildKernel (const juce::AudioBuffer<float>& ir, double irRate, double rate)
{
    auto k = std::make_unique<Kernel>();
    k->B = blockSizeFor (rate);
    k->fs = rate;
    const int B = k->B, N = 2 * B, bins = B + 1;
    if (ir.getNumChannels() < 1 || ir.getNumSamples() < 1 || irRate <= 0.0)
        return k;

    // Resample each channel to the processing rate (4-point Lagrange) and cap the length.
    const double ratio = irRate / rate;
    const int maxLen = (int) (kMaxSeconds * rate);
    int len = std::min (maxLen, (int) std::ceil (ir.getNumSamples() / ratio));
    std::vector<float> x[2];
    for (int c = 0; c < 2; ++c)
    {
        const int src = std::min (c, ir.getNumChannels() - 1);
        x[c].assign ((size_t) len, 0.0f);
        if (std::abs (ratio - 1.0) < 1.0e-9)
            std::copy (ir.getReadPointer (src), ir.getReadPointer (src) + len, x[c].begin());
        else
        {
            std::vector<float> padded ((size_t) ir.getNumSamples() + 16, 0.0f);
            std::copy (ir.getReadPointer (src), ir.getReadPointer (src) + ir.getNumSamples(), padded.begin());
            juce::LagrangeInterpolator interp;
            interp.process (ratio, padded.data(), x[c].data(), len);
        }
    }
    // Trim trailing silence (saves partitions), fade a truncated tail.
    int last = 0;
    for (int c = 0; c < 2; ++c)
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
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < fade; ++i)
                x[c][(size_t) (len - fade + i)] *= 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) fade);
    }
    // Energy normalisation (same gain for both channels keeps the IR's balance).
    double e = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < len; ++i)
            e += (double) x[c][(size_t) i] * x[c][(size_t) i];
    const float g = e > 1.0e-20 ? (float) (1.0 / std::sqrt (0.5 * e)) : 0.0f;

    // Partition spectra.
    k->P = (len + B - 1) / B;
    k->seconds = (float) len / (float) rate;
    juce::dsp::FFT fft (juce::roundToInt (std::log2 ((double) N)));
    std::vector<float> w ((size_t) (2 * N));
    for (int c = 0; c < 2; ++c)
    {
        k->re[c].assign ((size_t) (k->P * bins), 0.0f);
        k->im[c].assign ((size_t) (k->P * bins), 0.0f);
        for (int p = 0; p < k->P; ++p)
        {
            std::fill (w.begin(), w.end(), 0.0f);
            for (int i = 0; i < B && p * B + i < len; ++i)
                w[(size_t) i] = g * x[c][(size_t) (p * B + i)];
            fft.performRealOnlyForwardTransform (w.data(), true);
            for (int b = 0; b < bins; ++b)
            {
                k->re[c][(size_t) (p * bins + b)] = w[(size_t) (2 * b)];
                k->im[c][(size_t) (p * bins + b)] = w[(size_t) (2 * b + 1)];
            }
        }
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
    Pmax = (int) std::ceil (kMaxSeconds * fs / B) + 1;
    fft = std::make_unique<juce::dsp::FFT> (juce::roundToInt (std::log2 ((double) N)));
    for (int c = 0; c < 2; ++c)
    {
        fdlRe[c].assign ((size_t) (Pmax * bins), 0.0f);
        fdlIm[c].assign ((size_t) (Pmax * bins), 0.0f);
        inBuf[c].assign ((size_t) B, 0.0f);
        prevIn[c].assign ((size_t) B, 0.0f);
        for (auto* s : { &cur, &old, &warm })
        {
            s->accRe[c].assign ((size_t) bins, 0.0f);
            s->accIm[c].assign ((size_t) bins, 0.0f);
            s->out[c].assign ((size_t) B, 0.0f);
        }
    }
    work.assign ((size_t) (2 * N), 0.0f);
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
        for (auto* s : { &cur, &old, &warm })
        {
            std::fill (s->accRe[c].begin(), s->accRe[c].end(), 0.0f);
            std::fill (s->accIm[c].begin(), s->accIm[c].end(), 0.0f);
            std::fill (s->out[c].begin(), s->out[c].end(), 0.0f);
        }
    }
    cur.tailDone = old.tailDone = warm.tailDone = 1;
    newest = 0;
    stored = 0;
    fill = 0;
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
        for (int c = 0; c < 2; ++c)
        {
            const float* xr = fdlRe[c].data() + slot * bins;
            const float* xi = fdlIm[c].data() + slot * bins;
            const float* hr = s.k->re[c].data() + p * bins;
            const float* hi = s.k->im[c].data() + p * bins;
            float* ar = s.accRe[c].data();
            float* ai = s.accIm[c].data();
            for (int b = 0; b < bins; ++b)
            {
                ar[b] += xr[b] * hr[b] - xi[b] * hi[b];
                ai[b] += xr[b] * hi[b] + xi[b] * hr[b];
            }
        }
    }
    s.tailDone = std::max (s.tailDone, upTo);
}

void ConvolutionReverb::finishBlock (Slot& s) noexcept
{
    if (s.k == nullptr || s.k->P == 0)
    {
        for (int c = 0; c < 2; ++c)
            std::fill (s.out[c].begin(), s.out[c].end(), 0.0f);
        return;
    }
    for (int c = 0; c < 2; ++c)
    {
        const float* xr = fdlRe[c].data() + newest * bins;
        const float* xi = fdlIm[c].data() + newest * bins;
        const float* hr = s.k->re[c].data();
        const float* hi = s.k->im[c].data();
        for (int b = 0; b < bins; ++b)
        {
            work[(size_t) (2 * b)] = s.accRe[c][(size_t) b] + xr[b] * hr[b] - xi[b] * hi[b];
            work[(size_t) (2 * b + 1)] = s.accIm[c][(size_t) b] + xr[b] * hi[b] + xi[b] * hr[b];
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

    // 3. A warmed kernel becomes current; the previous one fades out.  (A
    //    kernel is only picked up once the last fade has finished, so the
    //    fallback - restarting the warm-up - is defensive.)
    if (warm.k != nullptr)
    {
        if (old.k == nullptr && xf >= 1.0f)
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
            for (int c = 0; c < 2; ++c)
            {
                std::fill (warm.accRe[c].begin(), warm.accRe[c].end(), 0.0f);
                std::fill (warm.accIm[c].begin(), warm.accIm[c].end(), 0.0f);
            }
        }
}

void ConvolutionReverb::process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        inBuf[0][(size_t) fill] = inL[i];
        inBuf[1][(size_t) fill] = inR[i];
        float l = cur.out[0][(size_t) fill], r = cur.out[1][(size_t) fill];
        if (xf < 1.0f)
        {
            const float a = xf;
            l = old.out[0][(size_t) fill] + a * (l - old.out[0][(size_t) fill]);
            r = old.out[1][(size_t) fill] + a * (r - old.out[1][(size_t) fill]);
            xf = std::min (1.0f, xf + xfStep);
        }
        outL[i] = l;
        outR[i] = r;
        if (++fill == B)
        {
            fill = 0;
            runBlock();
        }
    }
    // Spread the next block's tail sum over the block (proportional to progress).
    if (cur.k != nullptr && cur.k->P > 1)
        accumulate (cur, 1 + (int) (((int64_t) (cur.k->P - 1) * fill + B - 1) / B));
    if (old.k != nullptr && xf < 1.0f && old.k->P > 1)
        accumulate (old, 1 + (int) (((int64_t) (old.k->P - 1) * fill + B - 1) / B));
    if (warm.k != nullptr && warm.k->P > 1)
        accumulate (warm, 1 + (int) (((int64_t) (warm.k->P - 1) * fill + B - 1) / B));
}
} // namespace colossus
