// CPU benchmark harness (hidden; run with scripts/bench.sh).  48 kHz / 128
// samples, one thread; % of one core = processing time / audio time.
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include "TestHelpers.h"
#include "Presets/FactoryPresets.h"

using namespace testutil;

namespace
{
double cpuPercent (ColossusAudioProcessor& p, const Stereo& src, double fs = 48000.0, int block = 128)
{
    p.setPlayConfigDetails (2, 2, fs, block);
    p.prepareToPlay (fs, block);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, block);
    const int n = src.getNumSamples();
    auto run = [&] (double seconds) {
        const int blocks = (int) (seconds * fs / block);
        for (int k = 0, pos = 0; k < blocks; ++k, pos = (pos + block) % (n - block))
        {
            for (int ch = 0; ch < 2; ++ch)
                buf.copyFrom (ch, 0, src, ch, pos, block);
            p.processBlock (buf, midi);
        }
        return blocks * block / fs;
    };
    // Warm-up: until the convolution's 12 s input history is full it sums
    // fewer partitions, which would understate the load of a long session.
    run (12.5);
    const auto t0 = std::chrono::steady_clock::now();
    const double audio = run (8.0);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return 100.0 * secs / audio;
}
} // namespace

TEST_CASE ("CPU benchmark at 48 kHz / 128", "[.bench]")
{
    const double fs = 48000.0;
    const auto src = mixSum (drumLoop (fs, 8.0), pad (fs, 8.0));
    std::vector<std::pair<std::string, double>> rows;
    {
        ColossusAudioProcessor p;
        rows.push_back ({ "Default (Init)", cpuPercent (p, src) });
    }
    const auto& fp = colossus::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i)
    {
        ColossusAudioProcessor p;
        p.presets.loadFactory (i);
        rows.push_back ({ fp[(size_t) i].name, cpuPercent (p, src) });
    }
    {
        ColossusAudioProcessor p;
        setParams (p, { { "m_size", 100 }, { "m_density", 100 }, { "m_air", 100 }, { "m_motion", 100 }, { "m_weight", 100 }, { "m_width", 100 },
                        { "t_on", 1 }, { "l_on", 1 }, { "tm_on", 1 }, { "mo_on", 1 }, { "im_on", 1 }, { "d_on", 1 }, { "c_on", 1 }, { "c_ir", 4 },
                        { "tm_mode", 1 }, { "tm_window", 4 }, { "tm_grain_amt", 100 }, { "tm_grain_dens", 100 }, { "tm_res_amt", 100 },
                        { "tm_res_chord", 8 }, { "t_uni_amt", 100 }, { "t_uni_voices", 8 }, { "t_oct_m2", 50 }, { "t_oct_m1", 50 },
                        { "t_oct_p1", 50 }, { "t_fifth", 50 }, { "s_shim_amt", 60 }, { "s_shim_mode", 1 }, { "os_mode", 1 } });
        rows.push_back ({ "STRESS: every module at maximum, 4x OS", cpuPercent (p, src) });
    }
    std::string report = "\nCPU at 48 kHz / 128 samples (% of one core)\n";
    double worst = 0.0;
    std::string worstName;
    for (auto& [name, pct] : rows)
    {
        report += juce::String (pct, 1).paddedLeft (' ', 6).toStdString() + " %  " + name + "\n";
        if (name.rfind ("STRESS", 0) != 0 && pct > worst)
        {
            worst = pct;
            worstName = name;
        }
    }
    report += "worst factory preset: " + worstName + " (" + juce::String (worst, 1).toStdString() + " %)\n";
    WARN (report);
    CHECK (rows.front().second < 15.0);
}
