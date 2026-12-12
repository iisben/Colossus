#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"
#include "DSP/Common/DSPCommon.h"

using namespace testutil;

namespace
{
// THICKNESS only (all layers at zero), no SAFETY.
ParamMap thickOnly()
{
    return { { "w_on", 0 }, { "t_on", 1 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 0 }, { "d_on", 0 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 0 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 }, { "sf_on", 0 }, { "t_mix", 100 } };
}
int sec (double s, double fs) { return (int) (s * fs); }

// Output delayed back by the plug-in latency, minus the input.
double nullDb (const Stereo& in, const Stereo& out, int lat, int start, int len)
{
    double e = 0.0, r = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = start; i < start + len; ++i)
        {
            const double d = out.getSample (ch, i + lat) - in.getSample (ch, i);
            e += d * d;
            r += (double) in.getSample (ch, i) * in.getSample (ch, i);
        }
    return 10.0 * std::log10 ((e + 1e-30) / (r + 1e-30));
}
} // namespace

TEST_CASE ("THICKNESS on with all layers at zero is transparent and latency stays fixed", "[thickness]")
{
    const double fs = 48000.0;
    auto in = bandLimitedNoise (fs, 2.0, 0.1f, 12000.0);
    ColossusAudioProcessor off, on;
    auto mOff = thickOnly();
    mOff["t_on"] = 0;
    setParams (off, mOff);
    setParams (on, thickOnly());
    auto a = render (off, in, { fs, 256 });
    auto b = render (on, in, { fs, 256 });
    REQUIRE (off.getLatencySamples() == on.getLatencySamples());
    const int lat = on.getLatencySamples();
    const double nOff = nullDb (in, a, lat, sec (0.5, fs), sec (1.0, fs));
    const double nOn = nullDb (in, b, lat, sec (0.5, fs), sec (1.0, fs));
    INFO ("null off " << nOff << " dB, on " << nOn << " dB, latency " << lat);
    CHECK (nOff < -60.0);
    CHECK (nOn < -50.0);
}

TEST_CASE ("Doubler, ensemble and unison widen a mono source and stay mono-compatible", "[thickness]")
{
    const double fs = 48000.0;
    auto in = pad (fs, 3.0);
    in.copyFrom (1, 0, in, 0, 0, in.getNumSamples());   // true mono source
    for (auto key : { "t_dbl_amt", "t_ens_amt", "t_uni_amt" })
    {
        auto m = thickOnly();
        m[key] = 100.0f;
        auto out = renderWith (m, in, { fs, 256 });
        INFO (key);
        REQUIRE (allFinite (out));
        const double c = correlation (out, sec (1.0, fs), sec (1.5, fs));
        const double loss = monoLossDb (out, sec (1.0, fs), sec (1.5, fs));
        INFO ("correlation " << c << ", mono loss " << loss << " dB");
        CHECK (c < 0.97);
        CHECK (c > 0.0);
        CHECK (loss < 3.0);
    }
}

TEST_CASE ("Ensemble modes and unison voice counts are all safe", "[thickness]")
{
    const double fs = 48000.0;
    auto in = mixSum (pad (fs, 2.0), drumLoop (fs, 2.0));
    for (int mode = 0; mode < 4; ++mode)
    {
        auto m = thickOnly();
        m["t_ens_amt"] = 100.0f;
        m["t_ens_mode"] = (float) mode;
        m["t_ens_depth"] = 100.0f;
        m["t_uni_amt"] = 100.0f;
        m["t_uni_voices"] = (float) (2 + 2 * mode);
        m["t_uni_detune"] = 50.0f;
        auto out = renderWith (m, in, { fs, 128 });
        INFO ("mode " << mode);
        REQUIRE (allFinite (out));
        CHECK (peak (out) < 4.0f);
    }
}

TEST_CASE ("Octave layers add the shifted pitches", "[thickness]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 2.0, 220.0, 0.25f);
    struct Case { const char* key; double hz; };
    for (auto c : { Case { "t_oct_m1", 110.0 }, Case { "t_oct_m2", 55.0 }, Case { "t_oct_p1", 440.0 }, Case { "t_fifth", 329.63 } })
    {
        auto m = thickOnly();
        m[c.key] = 100.0f;
        auto out = renderWith (m, in, { fs, 256 });
        const double layer = toneLevel (out, fs, c.hz, sec (0.5, fs), sec (1.2, fs));
        const double ref = toneLevel (in, fs, c.hz, sec (0.5, fs), sec (1.2, fs));
        const double fund = toneLevel (out, fs, 220.0, sec (0.5, fs), sec (1.2, fs));
        INFO (c.key << ": layer " << toDb (layer / fund) << " dB re fundamental");
        CHECK (layer > 20.0 * ref);
        CHECK (toDb (layer / fund) > -20.0);
    }
}

TEST_CASE ("Multiband saturation adds harmonics; zero drive adds none", "[thickness]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 1.5, 200.0, 0.5f);
    for (int type : { 0, 1, 2 })
    {
        auto m = thickOnly();
        m["t_sat_drive"] = 100.0f;
        m["t_sat_lo"] = 100.0f;
        m["t_sat_lo_type"] = (float) type;
        auto out = renderWith (m, in, { fs, 256 });
        REQUIRE (allFinite (out));
        const double f = toneLevel (out, fs, 200.0, sec (0.5, fs), sec (0.8, fs));
        const double h2 = toneLevel (out, fs, 400.0, sec (0.5, fs), sec (0.8, fs));
        const double h3 = toneLevel (out, fs, 600.0, sec (0.5, fs), sec (0.8, fs));
        INFO ("type " << type << ": h2 " << toDb (h2 / f) << " dB, h3 " << toDb (h3 / f) << " dB");
        CHECK (toDb ((h2 + h3) / f) > -30.0);
        if (type == 1)
            CHECK (toDb (h2 / f) > -40.0);   // tube: even harmonics
        CHECK (meanAbsDC (out, sec (0.5, fs)) < 1.0e-5);   // once the DC blocker has taken the onset
    }
    auto m = thickOnly();
    m["t_sat_lo"] = 100.0f;   // amount without drive
    auto out = renderWith (m, in, { fs, 256 });
    const double f = toneLevel (out, fs, 200.0, sec (0.5, fs), sec (0.8, fs));
    CHECK (toDb (toneLevel (out, fs, 600.0, sec (0.5, fs), sec (0.8, fs)) / f) < -80.0);
}

TEST_CASE ("Exciter adds air above the band, distortion stays level-matched", "[thickness]")
{
    const double fs = 48000.0;
    auto in = bandLimitedNoise (fs, 2.0, 0.1f, 6000.0);
    auto m = thickOnly();
    auto plain = renderWith (m, in, { fs, 256 });
    m["t_air"] = 100.0f;
    auto air = renderWith (m, in, { fs, 256 });
    auto hiOf = [&] (const Stereo& b) {
        // 6th-order high-pass at 10 kHz, then RMS.
        Stereo h (b);
        for (int ch = 0; ch < 2; ++ch)
        {
            colossus::dsp::Biquad f[3];
            for (auto& q : f)
                q.highPass (fs, 10000.0);
            float* x = h.getWritePointer (ch);
            for (int i = 0; i < h.getNumSamples(); ++i)
                x[i] = f[2].process (f[1].process (f[0].process (x[i])));
        }
        return rms (h, sec (0.5, fs), sec (1.0, fs));
    };
    INFO ("air lift above 9 kHz " << toDb (hiOf (air) / hiOf (plain)) << " dB");
    CHECK (toDb (hiOf (air) / hiOf (plain)) > 6.0);

    auto d = thickOnly();
    d["t_dist_amt"] = 100.0f;
    d["t_dist_drive"] = 100.0f;
    auto drum = drumLoop (fs, 2.0);
    drum.applyGain (0.25f);   // below the limiter
    auto dist = renderWith (d, drum, { fs, 256 });
    REQUIRE (allFinite (dist));
    const double gain = toDb (rms (dist) / rms (drum));
    INFO ("distortion level change " << gain << " dB");
    CHECK (gain < 7.0);
    CHECK (meanAbsDC (dist) < 1.0e-3);
}

TEST_CASE ("Everything in THICKNESS at maximum stays bounded under SAFETY", "[thickness]")
{
    const double fs = 44100.0;
    auto in = mixSum (mixSum (drumLoop (fs, 2.5), pad (fs, 2.5)), bassLine (fs, 2.5));
    auto m = thickOnly();
    for (auto k : { "t_dbl_amt", "t_ens_amt", "t_uni_amt", "t_oct_m2", "t_oct_m1", "t_oct_p1", "t_fifth", "t_sat_drive",
                    "t_sat_lo", "t_sat_mid", "t_sat_hi", "t_air", "t_dist_amt", "t_dist_drive", "t_ens_depth", "t_uni_detune" })
        m[k] = 100.0f;
    m["t_air_shelf"] = 9.0f;
    m["sf_on"] = 1;
    for (int block : { 1, 77, 512 })
    {
        auto out = renderWith (m, in, { fs, block });
        INFO ("block " << block);
        REQUIRE (allFinite (out));
        CHECK (peak (out) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
        CHECK (meanAbsDC (out) < 4.0e-3);   // sub-octave content of a 2.5 s clip, not offset
    }
}
