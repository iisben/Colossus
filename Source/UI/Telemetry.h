#pragma once

#include <array>
#include <vector>
#include <juce_dsp/juce_dsp.h>
#include "Shared/Meters.h"

namespace colossus::ui
{
// Everything the editor shows about the audio, analysed once per frame on the
// message thread from the lock-free data the audio thread writes (atomics and
// SPSC FIFOs).  The views only read these models, so several views can show
// the same data (a FIFO can only be popped by one consumer).

// Stereo field as a polar level display: the half-disc from hard out-of-phase
// left (-90 deg) through mono (0 deg, straight up) to out-of-phase right
// (+90 deg).  +/-45 deg is a hard-panned source.
struct FieldModel
{
    static constexpr int kRays = 61;   // 3 degrees per ray; kRays / 2 = mono

    void tick (Meters&);

    std::array<float, kRays> rays {};        // 0..1 ray lengths
    float correlation = 1.0f, lowest = 1.0f; // smoothed, and its slowly recovering minimum
    float energy = 0.0f;                     // 0..1 output loudness (-60..0 dBFS), smoothed
    float left = 0.0f, right = 0.0f;         // 0..1 per-channel loudness, smoothed
    float spread = 0.0f;                     // 0..1 energy-weighted mean angle (0 mono, 1 fully out of phase)

    static float angleOf (int ray) noexcept   // radians from vertical, negative = left
    {
        return ((float) ray / (float) (kRays - 1) - 0.5f) * juce::MathConstants<float>::pi;
    }

private:
    std::array<float, 4096> popL {}, popR {};
    std::array<float, kRays> power {}, shape {};
    float norm = 0.05f;
};

// Output spectrum on a log-frequency axis (20 Hz .. 20 kHz), tilted +4.5 dB / octave
// so a balanced mix reads roughly flat.
struct SpectrumModel
{
    static constexpr int kBins = 200;
    static constexpr float kTopDb = -6.0f, kBottomDb = -84.0f;

    SpectrumModel();
    void tick (Meters&, double sampleRate);

    std::array<float, kBins> db {}, hold {};   // live curve and its slowly falling peak-hold
    float low = 0.0f;                          // 0..1 energy below ~120 Hz (the ground shakes with it)

    static float norm (float dB) noexcept { return juce::jlimit (0.0f, 1.0f, (dB - kBottomDb) / (kTopDb - kBottomDb)); }
    static double frequencyOf (float position01) noexcept { return 20.0 * std::pow (1000.0, (double) position01); }
    static float positionOf (double hz) noexcept { return (float) (std::log (hz / 20.0) / std::log (1000.0)); }

private:
    static constexpr int kOrder = 12, kSize = 1 << kOrder;
    juce::dsp::FFT fft { kOrder };
    std::vector<float> ring, work, window;
    int writePos = 0;
    std::array<float, 8192> popL {}, popR {};
};

struct LevelModel
{
    struct Bar
    {
        float peak = -100.0f, rms = -100.0f, hold = -100.0f;   // dBFS
        int holdTicks = 0, clipTicks = 0;
    };

    void tick (Meters&);

    Bar in[2], out[2];
    float autoGainDb = 0.0f, limiterDb = 0.0f;
};

struct Telemetry
{
    void tick (Meters&, double sampleRate);

    FieldModel field;
    SpectrumModel spectrum;
    LevelModel levels;
    bool hit = false;       // an IMPACT hit was detected since the last frame
    float hitGlow = 0.0f;   // 1 at a hit, decaying

    // Stamps that change exactly when what a meter shows changes, so nothing repaints in silence.
    juce::uint32 scopeStamp = 0;   // stereo field, spectrum, hit glow
    juce::uint32 levelStamp = 0;   // level bars, auto-gain, limiter
};
} // namespace colossus::ui
