#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
// Shared transient / tonal analysis, computed once at the plug-in input and
// read (latency-aligned) by WIDTH, LOUDNESS, SPACE and IMPACT.
//
// Classic differential-envelope design (as in SPL-style transient designers):
// a fast and a slow peak follower; their ratio in dB says whether the signal
// is in an attack (fast > slow) or a decay (fast < slow).
//   transient  = clamp(ratioDb / 6, 0, 1)
//   sustain    = clamp(-ratioDb / 6, 0, 1)
// The tonal part of the signal is x * (1 - transient).
struct AnalysisFrame
{
    float transient = 0.0f;   // 0..1 attack-ness
    float sustain = 0.0f;     // 0..1 decay-ness
    float ratioDb = 0.0f;     // fast/slow envelope ratio
    float level = 0.0f;       // fast envelope (linear)
};

class TransientSplitter
{
public:
    void prepare (double fs)
    {
        fast.set (0.0003f, 0.015f, fs);
        slow.set (0.025f, 0.15f, fs);
        smoothA = dsp::onePoleCoeff (0.001f, fs);
        reset();
    }
    void reset() noexcept
    {
        fast.reset();
        slow.reset();
        tSm = sSm = 0.0f;
    }
    AnalysisFrame process (float l, float r) noexcept
    {
        const float x = std::max (std::abs (l), std::abs (r));
        const float f = fast.process (x);
        const float s = slow.process (x);
        AnalysisFrame a;
        a.level = f;
        a.ratioDb = (f > 1.0e-6f || s > 1.0e-6f) ? 20.0f * std::log10 ((f + 1.0e-6f) / (s + 1.0e-6f)) : 0.0f;
        const float t = dsp::clamp01 (a.ratioDb * (1.0f / 6.0f));
        const float su = dsp::clamp01 (-a.ratioDb * (1.0f / 6.0f));
        tSm = t + smoothA * (tSm - t);
        sSm = su + smoothA * (sSm - su);
        a.transient = tSm;
        a.sustain = sSm;
        return a;
    }

private:
    dsp::EnvFollower fast, slow;
    float smoothA = 0.0f, tSm = 0.0f, sSm = 0.0f;
};

// Ring of analysis frames so later stages can read them delayed by the
// latency of the stages before them (keeps analysis and audio aligned).
class AnalysisRing
{
public:
    void prepare (int maxLag)
    {
        int size = 1;
        while (size < maxLag + dsp::kTick + 4)
            size <<= 1;
        frames.assign ((size_t) size, AnalysisFrame {});
        mask = size - 1;
        w = 0;
        chunkStart = 0;
    }
    void reset() noexcept
    {
        std::fill (frames.begin(), frames.end(), AnalysisFrame {});
        w = chunkStart = 0;
    }
    void beginChunk() noexcept { chunkStart = w; }
    void write (const AnalysisFrame& f) noexcept
    {
        frames[(size_t) w] = f;
        w = (w + 1) & mask;
    }
    // Frame for sample i of the current chunk, `lag` samples in the past.
    const AnalysisFrame& at (int i, int lag) const noexcept { return frames[(size_t) ((chunkStart + i - lag) & mask)]; }

private:
    std::vector<AnalysisFrame> frames;
    int mask = 0, w = 0, chunkStart = 0;
};

// What a module sees: the ring plus the lag that aligns it with its audio.
struct AnalysisView
{
    const AnalysisRing* ring = nullptr;
    int lag = 0;
    const AnalysisFrame& operator[] (int i) const noexcept { return ring->at (i, lag); }
};
} // namespace colossus
