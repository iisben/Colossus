#pragma once

#include <atomic>
#include <memory>
#include <vector>
#include <juce_dsp/juce_dsp.h>

namespace colossus
{
// Uniformly partitioned overlap-save convolution (UPOLS, see Wefers,
// "Partitioned convolution algorithms for real-time auralization", 2015),
// stereo IR (L in -> IR L, R in -> IR R).
//
//  * Block size B = 512 / 1024 / 2048 samples (44.1-48 / 88.2-96 / 176.4-192
//    kHz): a fixed ~10.7 ms engine delay, which SPACE takes out of the
//    pre-delay (convolution is a wet-only reverb, never reported latency).
//  * Real-time care: the tail sum  sum_{p>=1} X_{j+1-p} H_p  for the next
//    output block only needs past input spectra, so it is accumulated a
//    slice per call while the current block fills (no burst every B
//    samples); summation order is fixed, so output does not depend on how
//    the host slices its buffers.
//  * Kernels (IR spectra) are built off the audio thread (resampled to the
//    processing rate, truncated to 12 s, energy-normalised so white noise
//    keeps its power) and handed over lock-free (atomic exchange).  A new
//    kernel first "warms" for one block: its tail sum is spread over that
//    block like the running one (no burst of up to ~1100 partitions in a
//    single callback), then it is cross-faded in over 50 ms.  Retired kernels
//    are deleted on the message thread (collectGarbage) — the audio thread
//    never frees memory in normal use.
class ConvolutionReverb
{
public:
    struct Kernel
    {
        int B = 0, P = 0;
        double fs = 0.0;
        float seconds = 0.0f;
        std::vector<float> re[2], im[2];   // P partitions x (B + 1) bins, per IR channel
    };

    static constexpr float kMaxSeconds = 12.0f;
    static int blockSizeFor (double fs) noexcept;
    static std::unique_ptr<Kernel> buildKernel (const juce::AudioBuffer<float>& ir, double irRate, double fs);

    ConvolutionReverb() = default;
    ~ConvolutionReverb();
    ConvolutionReverb (const ConvolutionReverb&) = delete;
    ConvolutionReverb& operator= (const ConvolutionReverb&) = delete;

    void prepare (double fs);                        // audio stopped; drops all kernels
    void reset() noexcept;                           // audio thread: clear history, take a waiting kernel at once
    void installNow (std::unique_ptr<Kernel> k);     // audio stopped (prepare time): k replaces every other kernel
    void submit (std::unique_ptr<Kernel> k);         // any non-audio thread
    void collectGarbage();                           // message thread
    // Writes (not adds) the convolved signal; n <= 32.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;

    int getLatency() const noexcept { return B; }
    float getSeconds() const noexcept { return seconds.load (std::memory_order_relaxed); }

private:
    struct Slot
    {
        Kernel* k = nullptr;
        std::vector<float> accRe[2], accIm[2], out[2];
        int tailDone = 1;
    };
    void runBlock() noexcept;
    Kernel* takePending() noexcept;
    void accumulate (Slot& s, int upTo) noexcept;
    void finishBlock (Slot& s) noexcept;
    void retire (Kernel* k) noexcept;
    bool canRetire() const noexcept;

    double fs = 48000.0;
    int B = 512, N = 1024, bins = 513, Pmax = 1;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> fdlRe[2], fdlIm[2];   // Pmax slots x bins (input spectra)
    int newest = 0;                          // FDL slot of the newest input block
    int stored = 0;                          // blocks stored since reset(): only these slots are read
    std::vector<float> inBuf[2], prevIn[2], work;
    int fill = 0;

    Slot cur, old, warm;   // warm: picked up, tail sum in progress, not audible yet
    float xf = 1.0f, xfStep = 0.0f;
    Kernel* parked[4] {};                    // waiting for the retired slot
    std::atomic<Kernel*> pending { nullptr }, retired { nullptr };
    std::atomic<float> seconds { 0.0f };
};
} // namespace colossus
