#pragma once

#include <array>
#include <atomic>
#include <vector>

namespace colossus
{
// Single-producer / single-consumer lock-free ring of stereo sample pairs.
// The audio thread pushes (dropping when full); the UI thread pops.
class StereoFifo
{
public:
    explicit StereoFifo (int capacityPow2 = 8192)
        : cap (capacityPow2), l ((size_t) capacityPow2, 0.0f), r ((size_t) capacityPow2, 0.0f) {}

    void push (float left, float right) noexcept
    {
        const int w = write.load (std::memory_order_relaxed);
        const int next = (w + 1) & (cap - 1);
        if (next == read.load (std::memory_order_acquire))
            return; // full: drop
        l[(size_t) w] = left;
        r[(size_t) w] = right;
        write.store (next, std::memory_order_release);
    }

    // Pops up to maxCount pairs; returns how many were read.
    int pop (float* left, float* right, int maxCount) noexcept
    {
        int rd = read.load (std::memory_order_relaxed);
        const int w = write.load (std::memory_order_acquire);
        int n = 0;
        while (rd != w && n < maxCount)
        {
            left[n] = l[(size_t) rd];
            right[n] = r[(size_t) rd];
            rd = (rd + 1) & (cap - 1);
            ++n;
        }
        read.store (rd, std::memory_order_release);
        return n;
    }

private:
    int cap;
    std::vector<float> l, r;
    std::atomic<int> write { 0 }, read { 0 };
};

// Everything the editor displays, written by the audio thread.
struct Meters
{
    std::array<std::atomic<float>, 2> inPeak {}, inRms {}, outPeak {}, outRms {};
    std::atomic<float> correlation { 1.0f };
    std::atomic<float> limiterGainDb { 0.0f };
    std::atomic<float> preLimiterPeak { 0.0f };   // max-hold of the signal entering the soft clip / limiter (tests)
    std::atomic<float> autoGainDb { 0.0f };
    std::atomic<float> impactFlash { 0.0f };
    StereoFifo scope { 8192 };     // decimated output pairs for the vectorscope
    StereoFifo spectrum { 16384 }; // output pairs for the spectrum analyser
};
} // namespace colossus
