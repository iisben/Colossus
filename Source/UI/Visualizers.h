#pragma once

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "Shared/Meters.h"
#include "Theme.h"

namespace colossus::ui
{
// All visualisers read lock-free data (atomics / SPSC FIFOs written by the
// audio thread) in tick(), called by the editor's 30 Hz timer.

// Goniometer: M up, S across, L / R on the diagonals; auto-zoom; dots fade with age.
class Vectorscope final : public juce::Component
{
public:
    explicit Vectorscope (Meters& m) : meters (m) {}
    void tick();
    void paint (juce::Graphics&) override;

private:
    Meters& meters;
    static constexpr int kPoints = 1536;
    std::array<float, 4096> popL {}, popR {};
    std::array<juce::Point<float>, kPoints> pts {};
    int head = 0, count = 0;
    float zoom = 4.0f;
};

class CorrelationMeter final : public juce::Component
{
public:
    explicit CorrelationMeter (Meters& m) : meters (m) {}
    void tick();
    void paint (juce::Graphics&) override;

private:
    Meters& meters;
    float shown = 1.0f, low = 1.0f;
};

class LevelMeters final : public juce::Component
{
public:
    explicit LevelMeters (Meters& m) : meters (m) {}
    void tick();
    void paint (juce::Graphics&) override;

private:
    struct Bar
    {
        float peak = -100.0f, rms = -100.0f, hold = -100.0f;
        int holdTicks = 0, clipTicks = 0;
    };
    Meters& meters;
    Bar bars[4];
    float agDb = 0.0f, limDb = 0.0f;
};

class SpectrumView final : public juce::Component
{
public:
    SpectrumView (Meters& m, std::function<double()> sampleRate);
    void tick();
    void paint (juce::Graphics&) override;

private:
    static constexpr int kOrder = 12, kSize = 1 << kOrder, kBins = 220;
    static constexpr float kTopDb = -6.0f, kBottomDb = -90.0f;
    Meters& meters;
    std::function<double()> rate;
    juce::dsp::FFT fft { kOrder };
    std::vector<float> ring, work, window;
    int writePos = 0;
    std::array<float, 8192> popL {}, popR {};
    std::array<float, kBins> db {};
};
} // namespace colossus::ui
