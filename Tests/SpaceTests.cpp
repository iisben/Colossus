#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
// SPACE only, 100 % wet, neutral tone, no SAFETY processing.
ParamMap spaceOnly()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 1 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 0 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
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

// ------------------------------------------------------------------ M5
namespace
{
int sec (double s, double fs) { return (int) (s * fs); }
} // namespace

TEST_CASE ("Plate decay follows the Decay parameter", "[space][plate]")
{
    const double fs = 48000.0;
    for (float t60 : { 1.0f, 3.0f })
    {
        auto m = spaceOnly();
        m["s_algo"] = 1;
        m["s_decay"] = t60;
        auto out = renderWith (m, impulse (fs, t60 * 1.6 + 0.6, 0.25f), { fs, 256 });
        const double measured = rt60 (out, fs, sec (0.16, fs));
        INFO ("plate set " << t60 << " s, measured " << measured << " s");
        CHECK (measured > 0.7 * t60);
        CHECK (measured < 1.35 * t60);
        CHECK (std::abs (correlation (out, sec (0.3, fs), sec (0.5, fs))) < 0.5);
    }
}

TEST_CASE ("Plate tail settles and matches the FDN level", "[space][plate]")
{
    const double fs = 48000.0;
    auto m = spaceOnly();
    m["s_algo"] = 1;
    m["s_decay"] = 2.5f;
    auto out = renderWith (m, impulse (fs, 6.0, 0.5f), { fs, 256 });
    CHECK (settleIndex (out, -90.0) < sec (0.1 + 2.0 * 2.5 + 0.1, fs));

    auto noise = pinkNoise (fs, 3.0, 0.1f);
    auto f = spaceOnly();
    f["s_decay"] = 2.8f;
    auto p = f;
    p["s_algo"] = 1;
    const double lf = rms (renderWith (f, noise, { fs, 256 }), sec (1.5, fs), sec (1.5, fs));
    const double lp = rms (renderWith (p, noise, { fs, 256 }), sec (1.5, fs), sec (1.5, fs));
    INFO ("FDN " << toDb (lf) << " dB, plate " << toDb (lp) << " dB");
    CHECK (std::abs (toDb (lp / lf)) < 2.0);
}

TEST_CASE ("Shimmer adds the shifted octave and stays bounded", "[space][shimmer]")
{
    const double fs = 48000.0;
    auto in = withSilence (sine (fs, 1.0, 220.0, 0.25f), fs, 5.0);
    for (int algo : { 0, 1 })
    {
        auto base = spaceOnly();
        base["s_algo"] = (float) algo;
        base["s_decay"] = 6.0f;
        auto dry = renderWith (base, in, { fs, 256 });
        const double ref440 = toneLevel (dry, fs, 440.0, sec (1.5, fs), sec (1.5, fs));
        for (int mode : { 0, 1, 2 })
        {
            auto m = base;
            m["s_shim_amt"] = 80.0f;
            m["s_shim_mode"] = (float) mode;
            auto out = renderWith (m, in, { fs, 256 });
            INFO ("algo " << algo << " mode " << mode);
            REQUIRE (allFinite (out));
            CHECK (peak (out) < 2.0f);
            const double up = toneLevel (out, fs, 440.0, sec (1.5, fs), sec (1.5, fs));
            CHECK (up > 4.0 * ref440);
            if (mode == 1)
                CHECK (toneLevel (out, fs, 110.0, sec (1.5, fs), sec (1.5, fs)) > 4.0 * toneLevel (dry, fs, 110.0, sec (1.5, fs), sec (1.5, fs)));
            CHECK (rms (out, sec (4.5, fs), sec (1.0, fs)) < rms (out, sec (1.2, fs), sec (1.0, fs)));
        }
    }
}

TEST_CASE ("Freeze sustains the tail and releases it", "[space][freeze]")
{
    const double fs = 48000.0;
    auto in = withSilence (pinkNoise (fs, 1.0, 0.1f), fs, 8.0);
    for (int algo : { 0, 1 })
    {
        auto m = spaceOnly();
        m["s_algo"] = (float) algo;
        m["s_decay"] = 1.5f;
        RenderOptions o { fs, 256 };
        o.onBlock = [fs] (ColossusAudioProcessor& p, int pos) {
            if (pos == sec (0.8, fs) / 256 * 256)
                setParam (p, "s_freeze", 1.0f);
            if (pos == sec (5.0, fs) / 256 * 256)
                setParam (p, "s_freeze", 0.0f);
        };
        auto out = renderWith (m, in, o);
        INFO ("algo " << algo);
        REQUIRE (allFinite (out));
        const double a = rms (out, sec (1.5, fs), sec (1.0, fs)), b = rms (out, sec (3.5, fs), sec (1.0, fs));
        INFO ("frozen level " << toDb (a) << " -> " << toDb (b) << " dB");
        CHECK (std::abs (toDb (b / a)) < 3.0);
        CHECK (peak (out, sec (4.9, fs), sec (0.4, fs)) < 1.5f * peak (out, sec (3.5, fs), sec (1.0, fs)));
        CHECK (toDb (rms (out, sec (8.0, fs), sec (1.0, fs)) / b) < -30.0);
    }
}

TEST_CASE ("Gate chops the tail after the hold time", "[space][gate]")
{
    const double fs = 48000.0;
    auto in = withSilence (pinkNoise (fs, 0.3, 0.2f), fs, 1.5);
    auto m = spaceOnly();
    m["s_decay"] = 4.0f;
    m["s_gate_thr"] = -30.0f;
    m["s_gate_hold"] = 200.0f;
    auto open = renderWith (m, in, { fs, 256 });
    m["s_gate"] = 1;
    auto gated = renderWith (m, in, { fs, 256 });
    const double body = rms (gated, sec (0.1, fs), sec (0.2, fs));
    const double tailG = rms (gated, sec (0.9, fs), sec (0.4, fs)), tailO = rms (open, sec (0.9, fs), sec (0.4, fs));
    INFO ("gated tail " << toDb (tailG / body) << " dB, open tail " << toDb (tailO / body) << " dB");
    CHECK (toDb (tailG / body) < -45.0);
    CHECK (toDb (tailO / body) > -20.0);
}

TEST_CASE ("Swell lets the tail rise after an onset", "[space][swell]")
{
    const double fs = 48000.0;
    juce::AudioBuffer<float> burst = pinkNoise (fs, 0.05, 0.2f);
    auto in = withSilence (concat (makeBuffer (0.2, fs), burst), fs, 4.5);
    auto m = spaceOnly();
    m["s_decay"] = 8.0f;
    auto flat = renderWith (m, in, { fs, 256 });
    m["s_swell"] = 100.0f;
    auto swell = renderWith (m, in, { fs, 256 });
    const double early = rms (swell, sec (0.22, fs), sec (0.2, fs)) / rms (flat, sec (0.22, fs), sec (0.2, fs));
    const double late = rms (swell, sec (3.9, fs), sec (0.4, fs)) / rms (flat, sec (3.9, fs), sec (0.4, fs));
    INFO ("early ratio " << early << ", late ratio " << late);
    CHECK (early < 0.2);
    CHECK (late > 0.7);
}

namespace
{
ParamMap delayOnly()
{
    auto m = spaceOnly();
    m["s_on"] = 0;
    m["d_on"] = 1;
    m["d_sync"] = 1;
    m["d_div"] = 7;   // 1/8 dotted = 375 ms at 120 BPM
    m["d_fb"] = 50.0f;
    m["d_level"] = 100.0f;
    m["d_to_verb"] = 0.0f;
    m["d_mod"] = 0.0f;
    m["d_locut"] = 20.0f;
    m["d_hicut"] = 20000.0f;
    return m;
}
} // namespace

TEST_CASE ("Delay repeats land on the tempo grid", "[space][delay]")
{
    const double fs = 48000.0;
    ColossusAudioProcessor p;
    auto m = delayOnly();
    m["d_mode"] = 1;   // ping-pong
    setParams (p, m);
    auto out = render (p, impulse (fs, 2.0, 0.5f, 0.1), { fs, 256 });
    const int lat = p.getLatencySamples();
    auto peakAt = [&] (int ch, double from, double to) {
        int best = sec (from, fs);
        for (int i = sec (from, fs); i < sec (to, fs); ++i)
            if (std::abs (out.getSample (ch, i)) > std::abs (out.getSample (ch, best)))
                best = i;
        return best;
    };
    const int l1 = peakAt (0, 0.3, 0.6), r1 = peakAt (1, 0.7, 1.0);
    CHECK (std::abs (l1 - (sec (0.1 + 0.375, fs) + lat)) < 48);
    CHECK (std::abs (r1 - (sec (0.1 + 0.75, fs) + lat)) < 48);
    const float aL = std::abs (out.getSample (0, l1)), aR = std::abs (out.getSample (1, r1));
    INFO ("first echo " << aL << ", second " << aR);
    CHECK (aR / aL > 0.3f);
    CHECK (aR / aL < 0.65f);
    CHECK (peak (out, sec (0.45, fs), sec (0.1, fs)) > 0.0f);
    CHECK (std::abs (out.getSample (1, l1)) < 0.1f * aL);

    // Stereo mode keeps a left-only input on the left.
    auto s = delayOnly();
    s["d_mode"] = 0;
    auto li = impulse (fs, 2.0, 0.5f, 0.1);
    li.clear (1, 0, li.getNumSamples());
    auto so = renderWith (s, li, { fs, 256 });
    CHECK (rms (so, 0, so.getNumSamples()) > 0.0);
    double rEnergy = 0.0;
    for (int i = 0; i < so.getNumSamples(); ++i)
        rEnergy += std::abs (so.getSample (1, i));
    CHECK (rEnergy < 1.0e-3);
}

TEST_CASE ("Delay feedback stays bounded at maximum", "[space][delay]")
{
    const double fs = 48000.0;
    auto in = withSilence (pinkNoise (fs, 1.0, 0.2f), fs, 11.0);
    for (int mode : { 0, 1, 2 })
    {
        auto m = delayOnly();
        m["d_mode"] = (float) mode;
        m["d_fb"] = 95.0f;
        m["d_mod"] = 60.0f;
        m["d_to_verb"] = 50.0f;
        m["s_on"] = 1;
        auto out = renderWith (m, in, { fs, 512 });
        INFO ("mode " << mode);
        REQUIRE (allFinite (out));
        CHECK (peak (out) < 2.0f);
        CHECK (rms (out, sec (10.0, fs), sec (2.0, fs)) < rms (out, sec (0.5, fs), sec (1.0, fs)));
    }
}

TEST_CASE ("Changing the delay mode and back brings no old echoes", "[space][delay]")
{
    // One second of noise, then silence.  The mode changes while the echoes
    // still run and changes back long after they have died away.
    const double fs = 48000.0;
    const auto in = withSilence (pinkNoise (fs, 1.0, 0.2f), fs, 6.0);
    const int away = sec (1.1, fs) / 256 * 256, back = sec (5.5, fs) / 256 * 256;
    for (int mode : { 0, 1, 2 })
        for (int other : { 0, 1, 2 })
        {
            if (other == mode)
                continue;
            INFO ("mode " << mode << ", then " << other << ", then " << mode);
            ColossusAudioProcessor p;
            auto m = delayOnly();
            m["d_mode"] = (float) mode;
            m["d_fb"] = 30.0f;
            setParams (p, m);
            RenderOptions o;
            o.onBlock = [&] (ColossusAudioProcessor& q, int pos) {
                if (pos == away || pos == back)
                    setParam (q, "d_mode", (float) (pos == away ? other : mode));
            };
            const auto out = render (p, in, o);
            CHECK (peak (out, away, sec (0.3, fs)) > 1.0e-2f);   // echoes were running at the change
            CHECK (peak (out, back) < 1.0e-4f);
        }
}

TEST_CASE ("Switching reverb algorithm mid-stream is smooth", "[space][plate]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 3.0, 0.1f);
    auto m = spaceOnly();
    RenderOptions o { fs, 256 };
    o.onBlock = [fs] (ColossusAudioProcessor& p, int pos) {
        if (pos == sec (1.5, fs) / 256 * 256)
            setParam (p, "s_algo", 1.0f);
    };
    auto out = renderWith (m, in, o);
    REQUIRE (allFinite (out));
    CHECK (peak (out, sec (1.45, fs), sec (0.3, fs)) < 1.5f * peak (out, sec (0.8, fs), sec (0.6, fs)));
    CHECK (rms (out, sec (2.2, fs), sec (0.6, fs)) > 0.3 * rms (out, sec (0.8, fs), sec (0.6, fs)));
}
