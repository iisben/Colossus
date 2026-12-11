#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
ParamMap loudOnly()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 1 }, { "wd_on", 0 }, { "s_on", 0 }, { "d_on", 0 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 0 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 }, { "sf_on", 0 }, { "l_mix", 100 } };
}
int sec (double s, double fs) { return (int) (s * fs); }

// Loud and quiet sections of pink noise (30 dB apart).
Stereo loudQuiet (double fs)
{
    auto a = pinkNoise (fs, 1.5, 0.3f, 11);
    auto b = pinkNoise (fs, 1.5, 0.0095f, 12);
    return concat (concat (a, b), concat (a, b));
}
double sectionGapDb (const Stereo& out, double fs)
{
    return toDb (rms (out, sec (3.5, fs), sec (0.9, fs)) / rms (out, sec (2.0, fs), sec (0.9, fs)));
}
} // namespace

TEST_CASE ("LOUDNESS neutral settings are an all-pass and any mix is comb-free", "[loudness]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 2.0, 0.1f);
    auto m = loudOnly();
    auto full = renderWith (m, in, { fs, 256 });
    m["l_mix"] = 50.0f;
    auto half = renderWith (m, in, { fs, 256 });
    m["l_mix"] = 0.0f;
    auto none = renderWith (m, in, { fs, 256 });
    CHECK (std::abs (toDb (rms (full, sec (0.5, fs), sec (1.0, fs)) / rms (in, sec (0.5, fs), sec (1.0, fs)))) < 0.2);
    double e = 0.0, r = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = sec (0.5, fs); i < sec (1.5, fs); ++i)
        {
            const double d = half.getSample (ch, i) - none.getSample (ch, i);
            e += d * d;
            r += (double) none.getSample (ch, i) * none.getSample (ch, i);
        }
    CHECK (10.0 * std::log10 (e / r) < -60.0);
}

TEST_CASE ("OTT shrinks the gap between loud and quiet passages", "[loudness]")
{
    const double fs = 48000.0;
    auto in = loudQuiet (fs);
    auto m = loudOnly();
    m["l_ott_depth"] = 100.0f;
    auto out = renderWith (m, in, { fs, 256 });
    REQUIRE (allFinite (out));
    const double before = sectionGapDb (in, fs), after = sectionGapDb (out, fs);
    INFO ("gap " << before << " dB -> " << after << " dB");
    CHECK (after < before - 12.0);
}

TEST_CASE ("OTT upward compression does not pump up the noise floor", "[loudness]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 2.0, 3.0e-5f);   // ~ -90 dBFS
    auto m = loudOnly();
    m["l_ott_depth"] = 100.0f;
    auto out = renderWith (m, in, { fs, 256 });
    CHECK (toDb (rms (out, sec (1.0, fs), sec (1.0, fs))) < -75.0);
}

TEST_CASE ("New York compression lifts quiet passages more than loud ones", "[loudness]")
{
    const double fs = 48000.0;
    auto in = loudQuiet (fs);
    auto m = loudOnly();
    m["l_ny_amt"] = 100.0f;
    auto out = renderWith (m, in, { fs, 256 });
    const double before = sectionGapDb (in, fs), after = sectionGapDb (out, fs);
    INFO ("gap " << before << " dB -> " << after << " dB");
    CHECK (after < before - 5.0);
}

TEST_CASE ("Transient shaper changes attack and sustain", "[loudness]")
{
    const double fs = 48000.0;
    auto in = drumLoop (fs, 3.0);
    // Energy in the first 25 ms after each beat vs 60..250 ms after it (dB).
    auto attackToBody = [&] (const ParamMap& m) {
        ColossusAudioProcessor p;
        setParams (p, m);
        auto out = render (p, in, { fs, 256 });
        const int lat = p.getLatencySamples();
        double early = 0.0, late = 0.0;
        for (int beat = 1; beat < 5; ++beat)
        {
            const int on = sec (0.5 * beat, fs) + lat;
            early += std::pow (rms (out, on, sec (0.025, fs)), 2.0) * 0.025;
            late += std::pow (rms (out, on + sec (0.06, fs), sec (0.19, fs)), 2.0) * 0.19;
        }
        return 10.0 * std::log10 (early / late);
    };
    auto m = loudOnly();
    const double flat = attackToBody (m);
    m["l_ts_attack"] = 100.0f;
    const double punchy = attackToBody (m);
    m["l_ts_attack"] = -100.0f;
    const double soft = attackToBody (m);
    m["l_ts_attack"] = 0.0f;
    m["l_ts_sustain"] = 100.0f;
    const double sustained = attackToBody (m);
    INFO ("attack/body flat " << flat << " dB, +attack " << punchy << ", -attack " << soft << ", +sustain " << sustained);
    CHECK (punchy > flat + 3.0);
    CHECK (soft < flat - 3.0);
    CHECK (sustained < flat - 3.0);
}

TEST_CASE ("Smile lifts lows and highs against the mids", "[loudness]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 2.0, 0.1f);
    auto m = loudOnly();
    auto flat = renderWith (m, in, { fs, 256 });
    m["l_smile"] = 100.0f;
    auto smile = renderWith (m, in, { fs, 256 });
    auto band = [&] (const Stereo& b, double f) { return toneLevel (b, fs, f, sec (0.5, fs), sec (1.0, fs)); };
    const double lift = toDb ((band (smile, 60.0) / band (flat, 60.0)) * (band (smile, 12000.0) / band (flat, 12000.0)))
                        - 2.0 * toDb (band (smile, 1200.0) / band (flat, 1200.0));
    INFO ("smile contrast " << lift << " dB");
    CHECK (lift > 10.0);
}

TEST_CASE ("LOUDNESS at extremes stays finite and block-size invariant", "[loudness]")
{
    const double fs = 48000.0;
    auto in = mixSum (drumLoop (fs, 2.0), bassLine (fs, 2.0));
    auto m = loudOnly();
    for (auto k : { "l_ott_depth", "l_ny_amt", "l_ny_squash", "l_ts_attack", "l_ts_sustain", "l_smile" })
        m[k] = 100.0f;
    m["l_ott_lo"] = 12.0f;
    m["l_ott_hi"] = 12.0f;
    m["sf_on"] = 1;
    auto ref = renderWith (m, in, { fs, 512 });
    REQUIRE (allFinite (ref));
    CHECK (peak (ref) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
    for (int block : { 1, 33 })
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
