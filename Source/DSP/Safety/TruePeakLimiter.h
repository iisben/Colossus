#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
// Last stage: a linked stereo limiter for the peaks between the samples.
//
//  * Detector: the signal is interpolated 8 times (4 from 88 kHz on)
//    with a 24-point windowed sinc; the largest of those points counts.
//  * Gain: the smallest gain needed is held for a while, so it stands still
//    within a cycle of a low note, then smoothed by two box averages that fit
//    into the look-ahead.  The gain is down before the peak arrives and has no
//    corners, so it adds next to no products of its own.
//  * Release: fast after a single peak.  Reduction that goes on charges a slow
//    memory; the fast release then only goes back up to that, which keeps the
//    level from moving with every kick.
class TruePeakLimiter
{
public:
    void prepare (double fs, int maxBlock);
    void reset() noexcept;
    void setCeiling (float gain) noexcept { threshold = gain * 0.984f; }   // 0.14 dB for what lies between the points
    void process (float* L, float* R, int n) noexcept;
    int getLatency() const noexcept { return latency; }
    float takeMinGain() noexcept { const float g = minGain; minGain = 1.0f; return g; }

private:
    struct Box
    {
        std::vector<float> ring;
        double sum = 0.0;
        int pos = 0;
        void prepare (int length) { ring.assign ((size_t) std::max (1, length), 1.0f); reset(); }
        void reset() noexcept
        {
            std::fill (ring.begin(), ring.end(), 1.0f);
            sum = (double) ring.size();
            pos = 0;
        }
        float push (float v) noexcept
        {
            sum += (double) v - (double) ring[(size_t) pos];
            ring[(size_t) pos] = v;
            if (++pos == (int) ring.size())
                pos = 0;
            return (float) (sum / (double) ring.size());
        }
    };

    static constexpr int kTaps = 24, kHalf = kTaps / 2;
    static constexpr float kLookahead = 0.004f, kHold = 0.007f;

    int phases = 8, latency = 1;
    std::vector<float> taps;            // (phases - 1) x kTaps
    std::vector<float> hist[2], acc, peak;
    dsp::SlidingMin holdMin;
    Box boxA, boxB;
    dsp::DelayLine dl, dr;
    float threshold = 1.0f, rel = 1.0f, slow = 1.0f, minGain = 1.0f;
    float relFast = 0.0f, slowDown = 0.0f, slowUp = 0.0f;
};
} // namespace colossus
