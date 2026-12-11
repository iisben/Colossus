#pragma once

#include <memory>
#include <juce_dsp/juce_dsp.h>
#include "DSPCommon.h"

namespace colossus::dsp
{
// Runs a processing kernel at 1x / 2x / 4x with linear-phase FIR half-band
// oversampling (JUCE equiripple, integer latency).
//
// Latency is FIXED per sample rate: lower factors are padded with a plain delay
// so that every factor has the latency of the highest allowed one.  Switching
// factor at run time warms the new path up in parallel and crossfades, so the
// switch is click-free and the reported latency never changes.
//
// Kernel must provide: prepare(double rate, int maxBlock, int factor), reset(),
// process(float* L, float* R, int n) at the oversampled rate.
// prepare() receives (oversampled rate, max oversampled block, factor 1/2/4).
template <typename Kernel>
class OversampledStage
{
public:
    // maxFactorLog2: 0 = no oversampling, 1 = 2x, 2 = 4x.
    void prepare (double fs, int maxBlock, int maxFactorLog2)
    {
        maxLog2 = juce::jlimit (0, 2, maxFactorLog2);
        maxLatency = 0;
        for (int s = 0; s <= maxLog2; ++s)
        {
            auto& sl = slots[(size_t) s];
            if (s > 0)
            {
                // JUCE's own integer-latency option adds a Thiran (dispersive)
                // fractional delay; instead round the latency up with an exact
                // integer delay inside the oversampled domain (2 cascaded
                // half-band stages leave exactly half a base sample).
                sl.os = std::make_unique<juce::dsp::Oversampling<float>> (
                    2, (size_t) s, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
                sl.os->initProcessing ((size_t) maxBlock);
                const double lat = (double) sl.os->getLatencyInSamples();
                sl.latency = (int) std::ceil (lat - 1.0e-6);
                sl.osDelay = (int) std::lround (((double) sl.latency - lat) * (double) (1 << s));
                sl.osL.prepare (std::max (1, sl.osDelay) + 4);
                sl.osR.prepare (std::max (1, sl.osDelay) + 4);
            }
            else
            {
                sl.os.reset();
                sl.latency = 0;
            }
            sl.kernel.prepare (fs * (double) (1 << s), maxBlock << s, 1 << s);
            maxLatency = std::max (maxLatency, sl.latency);
        }
        for (int s = 0; s <= maxLog2; ++s)
        {
            auto& sl = slots[(size_t) s];
            sl.pad = maxLatency - sl.latency;
            sl.padL.prepare (std::max (1, sl.pad));
            sl.padR.prepare (std::max (1, sl.pad));
        }
        tmpA[0].assign ((size_t) maxBlock, 0.0f);
        tmpA[1].assign ((size_t) maxBlock, 0.0f);
        tmpB[0].assign ((size_t) maxBlock, 0.0f);
        tmpB[1].assign ((size_t) maxBlock, 0.0f);
        xfadeLength = std::max (64, (int) (0.01 * fs));
        active = target = maxLog2;
        switching = false;
        reset();
    }

    void reset()
    {
        for (int s = 0; s <= maxLog2; ++s)
            resetSlot (s);
        switching = false;
        active = target;
    }

    int getLatency() const noexcept { return maxLatency; }
    int getMaxFactorLog2() const noexcept { return maxLog2; }
    int getActiveFactorLog2() const noexcept { return active; }

    void setTargetFactorLog2 (int f) noexcept { target = juce::jlimit (0, maxLog2, f); }

    template <typename Fn>
    void forEachKernel (Fn&& fn)
    {
        for (int s = 0; s <= maxLog2; ++s)
            fn (slots[(size_t) s].kernel);
    }

    void process (float* L, float* R, int n)
    {
        if (! switching && target != active)
        {
            next = target;
            resetSlot (next);
            switching = true;
            warm = 2 * maxLatency + 64;
            xpos = 0;
        }

        if (! switching)
        {
            runSlot (active, L, R, n);
            return;
        }

        std::copy (L, L + n, tmpA[0].data());
        std::copy (R, R + n, tmpA[1].data());
        std::copy (L, L + n, tmpB[0].data());
        std::copy (R, R + n, tmpB[1].data());
        runSlot (active, tmpA[0].data(), tmpA[1].data(), n);
        runSlot (next, tmpB[0].data(), tmpB[1].data(), n);
        for (int i = 0; i < n; ++i)
        {
            float t = 0.0f;
            if (warm > 0)
                --warm;
            else
                t = std::min (1.0f, (float) (xpos++) / (float) xfadeLength);
            L[i] = tmpA[0][(size_t) i] + t * (tmpB[0][(size_t) i] - tmpA[0][(size_t) i]);
            R[i] = tmpA[1][(size_t) i] + t * (tmpB[1][(size_t) i] - tmpA[1][(size_t) i]);
        }
        if (warm <= 0 && xpos >= xfadeLength)
        {
            active = next;
            switching = false;
        }
    }

private:
    struct Slot
    {
        std::unique_ptr<juce::dsp::Oversampling<float>> os;
        Kernel kernel;
        DelayLine padL, padR, osL, osR;
        int latency = 0, pad = 0, osDelay = 0;
    };

    void resetSlot (int s)
    {
        auto& sl = slots[(size_t) s];
        if (sl.os)
            sl.os->reset();
        sl.kernel.reset();
        sl.padL.reset();
        sl.padR.reset();
        sl.osL.reset();
        sl.osR.reset();
    }

    void runSlot (int s, float* L, float* R, int n)
    {
        auto& sl = slots[(size_t) s];
        if (sl.os == nullptr)
        {
            sl.kernel.process (L, R, n);
        }
        else
        {
            float* chans[2] = { L, R };
            juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
            auto up = sl.os->processSamplesUp (block);
            float* uL = up.getChannelPointer (0);
            float* uR = up.getChannelPointer (1);
            const int un = (int) up.getNumSamples();
            if (sl.osDelay > 0)
                for (int i = 0; i < un; ++i)
                {
                    sl.osL.push (uL[i]);
                    sl.osR.push (uR[i]);
                    uL[i] = sl.osL.read (sl.osDelay);
                    uR[i] = sl.osR.read (sl.osDelay);
                }
            sl.kernel.process (uL, uR, un);
            sl.os->processSamplesDown (block);
        }
        if (sl.pad > 0)
        {
            for (int i = 0; i < n; ++i)
            {
                sl.padL.push (L[i]);
                sl.padR.push (R[i]);
                L[i] = sl.padL.read (sl.pad);
                R[i] = sl.padR.read (sl.pad);
            }
        }
    }

    std::array<Slot, 3> slots;
    std::array<std::vector<float>, 2> tmpA, tmpB;
    int maxLog2 = 0, maxLatency = 0, active = 0, target = 0, next = 0;
    bool switching = false;
    int warm = 0, xpos = 0, xfadeLength = 480;
};

// Highest oversampling factor allowed at a sample rate (spec: cap at 2x from
// 88.2 kHz, none from 176.4 kHz).
inline int maxOversamplingLog2 (double fs) noexcept
{
    if (fs >= 176400.0) return 0;
    if (fs >= 88200.0) return 1;
    return 2;
}
} // namespace colossus::dsp
