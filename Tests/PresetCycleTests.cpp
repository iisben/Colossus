// A host plays on while the user steps through the presets (the prev / next
// arrows, or clicks in the browser).  Every preset must still pass audio
// afterwards: no preset, and no order of presets, may leave the plug-in silent.
#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"
#include "Presets/FactoryPresets.h"

using namespace testutil;

namespace
{
constexpr double kFs = 44100.0;

// FL Studio hands over blocks of changing size; mix a few.
constexpr int kBlocks[] = { 512, 480, 1024, 96, 512, 256, 1000, 64 };

struct Step { std::string name; double inDb, outDb; bool finite; };

std::vector<Step> cycle (ColossusAudioProcessor& p, const Stereo& loop, double holdSeconds,
                         const std::function<void (int)>& change, int steps)
{
    std::vector<Step> out;
    p.setPlayConfigDetails (2, 2, kFs, 1024);
    p.prepareToPlay (kFs, 1024);
    const int hold = (int) (holdSeconds * kFs);
    const int tail = (int) (0.5 * kFs);   // measured over the last half second of each hold
    juce::MidiBuffer midi;
    int src = 0, bi = 0;
    for (int s = 0; s < steps; ++s)
    {
        change (s);
        Stereo heard (2, tail), fed (2, tail);
        int done = 0;
        bool finite = true;
        while (done < hold)
        {
            const int n = std::min (kBlocks[bi++ % 8], hold - done);
            Stereo blk (2, n);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                    blk.setSample (c, i, loop.getSample (c, (src + i) % loop.getNumSamples()));
            src = (src + n) % loop.getNumSamples();
            Stereo in (blk);
            p.processBlock (blk, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const int at = done + i - (hold - tail);
                    if (! std::isfinite (blk.getSample (c, i))) finite = false;
                    if (at >= 0 && at < tail)
                    {
                        heard.setSample (c, at, blk.getSample (c, i));
                        fed.setSample (c, at, in.getSample (c, i));
                    }
                }
            done += n;
        }
        out.push_back ({ p.presets.currentName().toStdString(), toDb (rms (fed)), toDb (rms (heard)), finite });
    }
    p.releaseResources();
    return out;
}

void check (const std::vector<Step>& steps)
{
    for (const auto& s : steps)
    {
        INFO (s.name << ": in " << s.inDb << " dB, out " << s.outDb << " dB");
        CHECK (s.finite);
        CHECK (s.outDb > s.inDb - 24.0);   // never more than 24 dB below the input
    }
}
}

TEST_CASE ("Stepping through every preset while audio plays never goes silent", "[audit][presets][cycle]")
{
    const auto pad4 = pad (kFs, 4.0, 0.25f);
    const int count = (int) colossus::factoryPresets().size();

    SECTION ("next arrow, one preset every 1.5 s")
    {
        ColossusAudioProcessor p;
        check (cycle (p, pad4, 1.5, [&] (int) { p.presets.step (+1); }, count + 2));
    }
    SECTION ("previous arrow, fast: one preset every 0.3 s")
    {
        ColossusAudioProcessor p;
        auto steps = cycle (p, pad4, 0.3, [&] (int) { p.presets.step (-1); }, count + 2);
        for (auto& s : steps) CHECK (s.finite);
        // after the fast run, hold the last one and it must sound
        check (cycle (p, pad4, 2.0, [] (int) {}, 1));
    }
    SECTION ("browser clicks in a scrambled order, host state saved and restored in between")
    {
        ColossusAudioProcessor p;
        std::vector<int> order;
        for (int i = 0; i < count; ++i) order.push_back ((i * 37 + 11) % count);
        check (cycle (p, pad4, 1.0, [&] (int s) {
            p.presets.loadFactory (order[(size_t) (s % count)]);
            if (s % 5 == 4) { juce::MemoryBlock mb; p.getStateInformation (mb); p.setStateInformation (mb.getData(), (int) mb.getSize()); }
        }, count));
    }
}
