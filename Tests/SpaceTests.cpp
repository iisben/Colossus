#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
// SPACE only, 100 % wet, neutral tone, no SAFETY processing.
ParamMap spaceOnly()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 1 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 0 }, { "m_size", 0 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 },
             { "sf_on", 0 }, { "s_mix", 100 }, { "s_predelay", 0 }, { "s_distance", 0 }, { "s_er_level", 0 },
             { "s_lo_mult", 1 }, { "s_hi_mult", 1 }, { "s_damp", 0 }, { "s_locut", 20 }, { "s_hicut", 20000 } };
}
} // namespace

TEST_CASE ("FDN decay time follows the Decay parameter", "[space]")
{
    const double fs = 48000.0;
    for (float t60 : { 1.0f, 3.0f, 8.0f })
    {
        auto m = spaceOnly();
        m["s_decay"] = t60;
        auto out = renderWith (m, impulse (fs, t60 * 1.6 + 0.6, 0.25f), { fs, 256 });
        const double measured = rt60 (out, fs, (int) (0.13 * fs));
        INFO ("set " << t60 << " s, measured " << measured << " s");
        CHECK (measured > 0.75 * t60);
        CHECK (measured < 1.3 * t60);
    }
}

TEST_CASE ("Low / high decay multipliers shape the tail", "[space]")
{
    const double fs = 48000.0;
    auto base = spaceOnly();
    base["s_decay"] = 3.0f;
    base["s_lo_mult"] = 2.0f;
    base["s_hi_mult"] = 0.3f;
    auto out = renderWith (base, impulse (fs, 5.0, 0.25f), { fs, 256 });
    auto lows = lowPassed (out, fs, 150.0);
    // High band: the residual above ~7 kHz (well above the 4 kHz high crossover).
    Stereo highs (out);
    auto lp = lowPassed (out, fs, 7000.0);
    for (int ch = 0; ch < 2; ++ch)
        highs.addFrom (ch, 0, lp, ch, 0, out.getNumSamples(), -1.0f);
    const double tLo = rt60 (lows, fs, (int) (0.15 * fs)), tHi = rt60 (highs, fs, (int) (0.15 * fs));
    INFO ("low-band RT60 " << tLo << " high-band RT60 " << tHi);
    CHECK (tLo > 4.0);
    CHECK (tHi < 1.8);
}

TEST_CASE ("Reverb tail falls below -90 dBFS within twice the decay", "[space]")
{
    const double fs = 48000.0;
    for (float t60 : { 0.5f, 2.5f, 6.0f })
    {
        auto m = spaceOnly();
        m["s_decay"] = t60;
        m["s_er_level"] = 50.0f;
        m["s_predelay"] = 30.0f;
        auto in = withSilence (pad (fs, 1.5, 0.5f), fs, 2.0 * t60 + 0.5);
        auto out = renderWith (m, in, { fs, 512 });
        const int settle = settleIndex (out, -90.0);
        const double after = (settle - 1.5 * fs) / fs;
        INFO ("T60 " << t60 << " settled " << after << " s after input stopped");
        CHECK (allFinite (out));
        CHECK (after <= 2.0 * t60 + 0.1);
    }
}

TEST_CASE ("Long decays stay bounded", "[space]")
{
    const double fs = 48000.0;
    auto m = spaceOnly();
    m["s_decay"] = 60.0f;
    m["s_size"] = 100.0f;
    m["s_lo_mult"] = 4.0f;
    m["s_hi_mult"] = 2.0f;
    auto in = withSilence (pinkNoise (fs, 2.0, 0.2f), fs, 10.0);
    auto out = renderWith (m, in, { fs, 512 });
    CHECK (allFinite (out));
    const double early = rms (out, (int) (2.5 * fs), (int) fs), late = rms (out, (int) (10.5 * fs), (int) fs);
    INFO ("tail rms early " << toDb (early) << " late " << toDb (late));
    CHECK (late <= early * 1.05);
}

TEST_CASE ("Pre-delay holds back the wet signal (free and synced)", "[space]")
{
    const double fs = 48000.0;
    for (int synced : { 0, 1 })
    {
        auto m = spaceOnly();
        m["s_predelay"] = 200.0f;
        m["s_pd_sync"] = (float) synced;
        m["s_pd_div"] = 6.0f; // 1/8 at the default 120 BPM = 250 ms
        ColossusAudioProcessor p;
        setParams (p, m);
        auto out = render (p, impulse (fs, 1.5, 0.25f), { fs, 256 });
        const int start = (int) (0.1 * fs) + p.getLatencySamples();
        const double before = rms (out, start + 48, (int) (0.18 * fs));
        const double after = rms (out, start + (int) (0.30 * fs), (int) (0.3 * fs));
        INFO ("synced " << synced << " before " << toDb (before) << " after " << toDb (after));
        CHECK (toDb (before) < -100.0);
        CHECK (toDb (after) > -80.0);
    }
}

TEST_CASE ("Reverb output is decorrelated", "[space]")
{
    const double fs = 48000.0;
    auto m = spaceOnly();
    m["s_decay"] = 3.0f;
    auto in = pinkNoise (fs, 3.0, 0.1f);
    in.copyFrom (1, 0, in, 0, 0, in.getNumSamples());
    auto out = renderWith (m, in, { fs, 256 });
    const double c = correlation (out, (int) fs, (int) (1.5 * fs));
    INFO ("wet correlation " << c);
    CHECK (std::abs (c) < 0.5);
}

TEST_CASE ("Ducking lowers the wet signal while the input plays", "[space]")
{
    const double fs = 48000.0;
    auto m = spaceOnly();
    m["s_decay"] = 4.0f;
    auto in = pad (fs, 3.0, 0.4f);
    auto plain = renderWith (m, in, { fs, 256 });
    m["s_duck"] = 100.0f;
    auto ducked = renderWith (m, in, { fs, 256 });
    const double a = rms (plain, (int) (1.5 * fs), (int) fs), b = rms (ducked, (int) (1.5 * fs), (int) fs);
    INFO ("wet during input: plain " << toDb (a) << " ducked " << toDb (b));
    CHECK (b < a * 0.5);
}

TEST_CASE ("Switching FDN lines and matrix is safe", "[space]")
{
    const double fs = 48000.0;
    auto m = spaceOnly();
    ColossusAudioProcessor p;
    setParams (p, m);
    p.setPlayConfigDetails (2, 2, fs, 256);
    p.prepareToPlay (fs, 256);
    auto in = pad (fs, 3.0, 0.4f);
    juce::MidiBuffer midi;
    for (int pos = 0, blk = 0; pos < in.getNumSamples(); pos += 256, ++blk)
    {
        if (blk % 40 == 20)
        {
            setParam (p, "s_lines", (float) ((blk / 40) % 2));
            setParam (p, "s_matrix", (float) ((blk / 80) % 2));
        }
        juce::AudioBuffer<float> view (in.getArrayOfWritePointers(), 2, pos, std::min (256, in.getNumSamples() - pos));
        p.processBlock (view, midi);
    }
    CHECK (allFinite (in));
    CHECK (peak (in) < 1.0f);
}
