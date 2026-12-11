// Core engine tests: latency, null, state round-trip, block-size invariance,
// sample rates, output ceiling, bypass, mono input.
#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
// Every module off and every macro at zero: the wet path is SAFETY only.
ParamMap allModulesOff()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 0 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 0 }, { "c_on", 0 }, { "d_on", 0 }, { "m_size", 40 }, { "m_width", 0 },
             { "m_depth", 0 }, { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 } };
}
} // namespace

TEST_CASE ("Latency is fixed, small and matches the measured dry path", "[core][latency]")
{
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ColossusAudioProcessor p;
        setParam (p, "mix", 0.0f);
        auto out = render (p, impulse (fs, 1.0), { fs, 128 });
        const int reported = p.getLatencySamples();
        const int measured = argMaxAbs (out, 0) - (int) (0.1 * fs);
        INFO ("fs " << fs << " reported " << reported << " measured " << measured);
        CHECK (reported == measured);
        CHECK (reported <= (int) (0.010 * fs));
        CHECK (reported > 0);
    }
}

TEST_CASE ("Latency does not change when modules or oversampling are toggled", "[core][latency]")
{
    ColossusAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    const int a = p.getLatencySamples();
    setParams (p, allModulesOff());
    setParam (p, "os_mode", 1);
    p.prepareToPlay (48000.0, 256);
    CHECK (p.getLatencySamples() == a);
    p.setNonRealtime (true);
    p.prepareToPlay (48000.0, 256);
    CHECK (p.getLatencySamples() == a);
}

TEST_CASE ("Dry path nulls against the delayed input at 0% mix", "[core][null]")
{
    const double fs = 48000.0;
    ColossusAudioProcessor p;
    setParam (p, "mix", 0.0f);
    auto in = bandLimitedNoise (fs, 2.0, 0.05f);
    auto out = render (p, in, { fs, 256 });
    const int L = p.getLatencySamples();
    double err = 0, sig = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 2000; i < in.getNumSamples() - L; ++i)
        {
            const double d = out.getSample (ch, i + L) - in.getSample (ch, i);
            err += d * d;
            sig += (double) in.getSample (ch, i) * in.getSample (ch, i);
        }
    const double nullDb = 10.0 * std::log10 (err / sig + 1e-30);
    INFO ("null residual " << nullDb << " dB");
    CHECK (nullDb < -60.0);
}

TEST_CASE ("Wet path with all modules off is latency aligned", "[core][latency]")
{
    const double fs = 48000.0;
    auto m = allModulesOff();
    m["mix"] = 100.0f;
    ColossusAudioProcessor p;
    setParams (p, m);
    auto out = render (p, impulse (fs, 1.0, 0.25f), { fs, 64 });
    CHECK (argMaxAbs (out, 0) - (int) (0.1 * fs) == p.getLatencySamples());
}

TEST_CASE ("State round-trip reproduces identical output", "[core][state]")
{
    const double fs = 48000.0;
    auto in = mixSum (pad (fs, 2.0), drumLoop (fs, 2.0));
    ColossusAudioProcessor a;
    setParams (a, { { "m_size", 77.0f }, { "s_decay", 4.2f }, { "sf_tilt", 2.5f }, { "mix", 80.0f }, { "os_mode", 1 } });
    juce::MemoryBlock state;
    a.getStateInformation (state);
    auto outA = render (a, in, { fs, 256 });

    ColossusAudioProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    auto outB = render (b, in, { fs, 256 });

    float maxDiff = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < in.getNumSamples(); ++i)
            maxDiff = std::max (maxDiff, std::abs (outA.getSample (ch, i) - outB.getSample (ch, i)));
    CHECK (maxDiff == 0.0f);
}

TEST_CASE ("Output is independent of host block size", "[core][blocks]")
{
    const double fs = 48000.0;
    auto in = mixSum (pad (fs, 2.0), drumLoop (fs, 2.0));
    auto ref = renderWith ({}, in, { fs, 512 });
    for (int bs : { 1, 7, 64, 333, 4096 })
    {
        auto out = renderWith ({}, in, { fs, bs });
        float maxDiff = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < in.getNumSamples(); ++i)
                maxDiff = std::max (maxDiff, std::abs (out.getSample (ch, i) - ref.getSample (ch, i)));
        INFO ("block " << bs << " max diff " << maxDiff);
        CHECK (maxDiff < 1.0e-4f);
    }
}

TEST_CASE ("All sample rates render finite, bounded audio", "[core][rates]")
{
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        auto in = mixSum (pad (fs, 1.5), drumLoop (fs, 1.5));
        ColossusAudioProcessor p;
        auto out = render (p, in, { fs, 480 });
        INFO ("fs " << fs);
        CHECK (allFinite (out));
        CHECK (peak (out) <= juce::Decibels::decibelsToGain (-0.3f) + 1e-6f);
    }
}

TEST_CASE ("Limiter holds the ceiling on very hot input", "[core][limiter]")
{
    const double fs = 48000.0;
    for (float ceil : { 0.0f, -0.3f, -6.0f })
    {
        auto in = sine (fs, 1.0, 997.0, 4.0f);   // +12 dBFS
        in.addFrom (0, 0, pinkNoise (fs, 1.0, 1.0f), 0, 0, in.getNumSamples());
        ColossusAudioProcessor p;
        setParams (p, { { "sf_ceiling", ceil }, { "sf_autogain", 0 } });
        auto out = render (p, in, { fs, 256 });
        INFO ("ceiling " << ceil);
        CHECK (allFinite (out));
        CHECK (peak (out) <= juce::Decibels::decibelsToGain (ceil) + 1e-6f);
    }
}

TEST_CASE ("Bypass passes the input delayed by the reported latency", "[core][bypass]")
{
    const double fs = 48000.0;
    ColossusAudioProcessor p;
    setParam (p, "bypass", 1.0f);
    auto in = pinkNoise (fs, 1.0, 0.1f);
    auto out = render (p, in, { fs, 100 });
    const int L = p.getLatencySamples();
    float maxDiff = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < in.getNumSamples() - L; ++i)
            maxDiff = std::max (maxDiff, std::abs (out.getSample (ch, i + L) - in.getSample (ch, i)));
    CHECK (maxDiff < 1.0e-6f);
}

TEST_CASE ("Mono input produces stereo output", "[core][mono]")
{
    const double fs = 48000.0;
    ColossusAudioProcessor p;
    RenderOptions o;
    o.monoInput = true;
    auto out = render (p, pad (fs, 1.5), o);
    CHECK (allFinite (out));
    CHECK (rms (out) > 1.0e-4);
}

TEST_CASE ("Report latency per sample rate", "[.info]")
{
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        ColossusAudioProcessor p;
        p.setPlayConfigDetails (2, 2, fs, 256);
        p.prepareToPlay (fs, 256);
        WARN ("fs " << fs << ": latency " << p.getLatencySamples() << " samples = " << 1000.0 * p.getLatencySamples() / fs << " ms");
    }
}
