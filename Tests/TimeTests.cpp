#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
ParamMap timeOnly()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 0 }, { "d_on", 0 }, { "tm_on", 1 },
             { "mo_on", 0 }, { "im_on", 0 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 }, { "sf_on", 0 },
             { "tm_mix", 100 }, { "tm_blur", 0 }, { "tm_grain_amt", 0 }, { "tm_res_amt", 0 } };
}
int sec (double s, double fs) { return (int) (s * fs); }
double levelDb (const Stereo& b, double fs, double from, double len) { return toDb (rms (b, sec (from, fs), sec (len, fs))); }
} // namespace

TEST_CASE ("TIME with every texture at zero and mix 0 is transparent", "[time]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 2.0, 0.1f);
    auto m = timeOnly();
    m["tm_on"] = 0;
    auto off = renderWith (m, in, { fs, 256 });
    m["tm_on"] = 1;
    m["tm_mix"] = 0;
    m["tm_blur"] = 60;
    auto on = renderWith (m, in, { fs, 256 });
    float md = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < on.getNumSamples(); ++i)
            md = std::max (md, std::abs (on.getSample (ch, i) - off.getSample (ch, i)));
    CHECK (md < 1.0e-5f);
}

TEST_CASE ("Spectral blur keeps a steady input's level and decorrelates it", "[time]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 6.0, 0.1f, 5);
    for (int mode : { 0, 1 })
        for (float smear : { 0.0f, 50.0f, 75.0f, 100.0f })
        {
            auto m = timeOnly();
            m["tm_blur"] = 100;
            m["tm_mode"] = (float) mode;
            m["tm_smear"] = smear;
            auto out = renderWith (m, in, { fs, 256 });
            auto tonal = renderWith (m, pad (fs, 6.0), { fs, 256 });
            const double padGain = levelDb (tonal, fs, 3.0, 2.5) - levelDb (pad (fs, 6.0), fs, 3.0, 2.5);
            INFO ("pad gain " << padGain << " dB");
            CHECK (std::abs (padGain) < 2.5);
            REQUIRE (allFinite (out));
            const double gain = levelDb (out, fs, 3.0, 2.5) - levelDb (in, fs, 3.0, 2.5);
            const double corr = correlation (out, sec (3.0, fs), sec (2.5, fs));
            INFO ("mode " << mode << " smear " << smear << ": gain " << gain << " dB, corr " << corr);
            CHECK (std::abs (gain) < 2.0);
            CHECK (corr > 0.05);
            CHECK (corr < 0.6);
        }
}

TEST_CASE ("Smear sustains a burst; zero smear lets it go", "[time]")
{
    const double fs = 48000.0;
    auto in = withSilence (pinkNoise (fs, 0.5, 0.1f, 6), fs, 5.0);
    for (float smear : { 0.0f, 100.0f })
    {
        auto m = timeOnly();
        m["tm_blur"] = 100;
        m["tm_smear"] = smear;
        auto out = renderWith (m, in, { fs, 256 });
        const double burst = levelDb (in, fs, 0.1, 0.3);
        const double late = levelDb (out, fs, 3.0, 0.5) - burst;
        INFO ("smear " << smear << ": level 2.5 s after the burst " << late << " dB");
        if (smear > 0.0f)
            CHECK (late > -25.0);
        else
            CHECK (late < -70.0);
    }
}

TEST_CASE ("Spectral freeze holds the texture, then releases without a jump", "[time]")
{
    const double fs = 48000.0;
    auto in = withSilence (pinkNoise (fs, 2.0, 0.1f, 7), fs, 8.0);
    auto m = timeOnly();
    m["tm_blur"] = 100;
    m["tm_smear"] = 0;
    RenderOptions o { fs, 250 };
    o.onBlock = [&] (ColossusAudioProcessor& p, int startSample) {
        if (startSample == sec (1.5, fs))
            setParam (p, "tm_freeze", 1.0f);
        if (startSample == sec (6.0, fs))
            setParam (p, "tm_freeze", 0.0f);
    };
    ColossusAudioProcessor p;
    setParams (p, m);
    auto out = render (p, in, o);
    REQUIRE (allFinite (out));
    const double held1 = levelDb (out, fs, 3.0, 1.0), held2 = levelDb (out, fs, 5.0, 0.9), body = levelDb (out, fs, 1.0, 0.4);
    INFO ("body " << body << " dB, frozen " << held1 << " / " << held2 << " dB, after release " << levelDb (out, fs, 8.0, 1.0));
    CHECK (std::abs (held1 - body) < 4.0);
    CHECK (std::abs (held2 - held1) < 1.5);
    CHECK (levelDb (out, fs, 8.0, 1.0) < body - 50.0);
    // No jump: the largest sample step stays in the range of the frozen texture's.
    float step = 0.0f, ref = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 1; i < out.getNumSamples(); ++i)
        {
            const float d = std::abs (out.getSample (ch, i) - out.getSample (ch, i - 1));
            (i > sec (5.8, fs) && i < sec (6.6, fs) ? step : ref) = std::max (i > sec (5.8, fs) && i < sec (6.6, fs) ? step : ref, d);
        }
    CHECK (step <= ref * 1.2f);
}

TEST_CASE ("Granular cloud follows pitch and stays bounded", "[time]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 4.0, 220.0, 0.25f);
    auto m = timeOnly();
    m["tm_grain_amt"] = 100;
    m["tm_grain_rev"] = 0;
    m["tm_grain_pitch"] = 12;
    auto up = renderWith (m, in, { fs, 256 });
    REQUIRE (allFinite (up));
    const double at440 = toneLevel (up, fs, 440.0, sec (2.0, fs), sec (1.5, fs));
    const double at220 = toneLevel (up, fs, 220.0, sec (2.0, fs), sec (1.5, fs));
    INFO ("+12 st: 440 Hz " << toDb (at440) << " dB, 220 Hz " << toDb (at220) << " dB");
    CHECK (at440 > 10.0 * at220);
    for (float dens : { 1.0f, 18.0f, 100.0f })
        for (float size : { 10.0f, 500.0f })
        {
            m["tm_grain_pitch"] = 0;
            m["tm_grain_rev"] = 50;
            m["tm_grain_prand"] = 12;
            m["tm_grain_dens"] = dens;
            m["tm_grain_size"] = size;
            auto out = renderWith (m, pinkNoise (fs, 3.0, 0.1f), { fs, 256 });
            const double g = levelDb (out, fs, 2.0, 0.9) - toDb (0.1);
            INFO ("density " << dens << " size " << size << ": level " << g << " dB");
            REQUIRE (allFinite (out));
            CHECK (g < 4.0);
            if (dens * size >= 1000.0f)
                CHECK (g > -8.0);
        }
}

TEST_CASE ("Resonator bank rings at the chord notes", "[time]")
{
    const double fs = 48000.0;
    auto in = withSilence (pinkNoise (fs, 2.0, 0.1f, 8), fs, 3.0);
    auto m = timeOnly();
    m["tm_res_amt"] = 100;
    m["tm_res_root"] = 45;      // A2 = 110 Hz
    m["tm_res_chord"] = 0;      // unison
    m["tm_res_decay"] = 2.0f;
    m["tm_res_bright"] = 40.0f;
    auto out = renderWith (m, in, { fs, 256 });
    REQUIRE (allFinite (out));
    const double on = toneLevel (out, fs, 110.0, sec (0.5, fs), sec (1.5, fs));
    const double between = toneLevel (out, fs, 165.0, sec (0.5, fs), sec (1.5, fs));
    INFO ("110 Hz " << toDb (on) << " dB vs 165 Hz " << toDb (between) << " dB");
    CHECK (on > 6.0 * between);
    // Decay: ~2 s RT60 -> after 1 s of silence about -30 dB.
    const double ring = levelDb (out, fs, 2.0, 0.1), later = levelDb (out, fs, 3.0, 0.1);
    INFO ("ring-down over 1 s: " << later - ring << " dB");
    CHECK (later - ring < -20.0);
    CHECK (later - ring > -45.0);
    // Chord: a minor chord also rings at the minor third.
    m["tm_res_chord"] = 3;
    auto chord = renderWith (m, in, { fs, 256 });
    const double third = toneLevel (chord, fs, 110.0 * std::pow (2.0, 3.0 / 12.0), sec (0.5, fs), sec (1.5, fs));
    const double off = toneLevel (chord, fs, 110.0 * std::pow (2.0, 1.5 / 12.0), sec (0.5, fs), sec (1.5, fs));
    CHECK (third > 3.0 * off);
}

TEST_CASE ("TIME at extremes is finite, bounded and block-size invariant", "[time]")
{
    const double fs = 48000.0;
    auto in = mixSum (drumLoop (fs, 3.0), pad (fs, 3.0));
    auto m = timeOnly();
    for (auto k : { "tm_blur", "tm_smear", "tm_grain_amt", "tm_grain_spray", "tm_grain_rev", "tm_grain_pan", "tm_res_amt", "tm_res_bright" })
        m[k] = 100.0f;
    m["tm_mode"] = 1;
    m["tm_window"] = 4;
    m["tm_grain_dens"] = 100;
    m["tm_grain_size"] = 500;
    m["tm_grain_pitch"] = 24;
    m["tm_grain_prand"] = 12;
    m["tm_res_decay"] = 10;
    m["sf_on"] = 1;
    auto ref = renderWith (m, in, { fs, 512 });
    REQUIRE (allFinite (ref));
    CHECK (peak (ref) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
    for (int block : { 1, 77 })
    {
        auto out = renderWith (m, in, { fs, block });
        float md = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < out.getNumSamples(); ++i)
                md = std::max (md, std::abs (out.getSample (ch, i) - ref.getSample (ch, i)));
        INFO ("block " << block << " max diff " << md);
        CHECK (md < 1.0e-4f);
    }
}

TEST_CASE ("TIME window and mode changes stay click-free", "[time]")
{
    const double fs = 48000.0;
    auto in = pad (fs, 6.0);
    auto m = timeOnly();
    m["tm_blur"] = 100;
    m["tm_mix"] = 50;
    RenderOptions o { fs, 128 };
    o.onBlock = [&] (ColossusAudioProcessor& p, int startSample) {
        if (startSample == sec (2.0, fs))
            setParam (p, "tm_window", 4.0f);
        if (startSample == sec (4.0, fs))
            setParam (p, "tm_mode", 1.0f);
    };
    ColossusAudioProcessor p;
    setParams (p, m);
    auto out = render (p, in, o);
    REQUIRE (allFinite (out));
    float step = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = sec (1.0, fs); i < out.getNumSamples(); ++i)
            step = std::max (step, std::abs (out.getSample (ch, i) - out.getSample (ch, i - 1)));
    float inStep = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 1; i < in.getNumSamples(); ++i)
            inStep = std::max (inStep, std::abs (in.getSample (ch, i) - in.getSample (ch, i - 1)));
    INFO ("max step " << step << " (input " << inStep << ")");
    CHECK (step < 2.0f * inStep + 0.01f);
}
