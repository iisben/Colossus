#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
// WEIGHT only, nothing else, no SAFETY.
ParamMap weightOnly()
{
    return { { "w_on", 1 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 0 }, { "d_on", 0 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 0 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 }, { "sf_on", 0 },
             { "w_pb_amt", 0 }, { "w_sub_amt", 0 }, { "w_sine_amt", 0 }, { "w_contour", 0 }, { "w_shelf", 0 } };
}
int sec (double s, double fs) { return (int) (s * fs); }
} // namespace

TEST_CASE ("Psychoacoustic bass adds harmonics of the fundamental", "[weight]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 2.0, 50.0, 0.3f);
    const double in100 = toneLevel (in, fs, 100.0, sec (0.5, fs), sec (1.0, fs));
    for (int type : { 0, 1, 2, 3 })
    {
        auto m = weightOnly();
        m["w_pb_amt"] = 100.0f;
        m["w_pb_type"] = (float) type;
        m["w_pb_freq"] = 100.0f;
        auto out = renderWith (m, in, { fs, 256 });
        INFO ("type " << type);
        REQUIRE (allFinite (out));
        const double h2 = toneLevel (out, fs, 100.0, sec (0.5, fs), sec (1.0, fs));
        const double h3 = toneLevel (out, fs, 150.0, sec (0.5, fs), sec (1.0, fs));
        const double f1 = toneLevel (out, fs, 50.0, sec (0.5, fs), sec (1.0, fs));
        INFO ("2nd " << toDb (h2 / f1) << " dB, 3rd " << toDb (h3 / f1) << " dB re fundamental");
        CHECK (h2 + h3 > 30.0 * in100);
        CHECK (toDb ((h2 + h3) / f1) > -20.0);
        CHECK (meanAbsDC (out) < 1.0e-3);
    }
}

TEST_CASE ("Sub-harmonic synth adds an octave below", "[weight]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 2.0, 90.0, 0.3f);
    auto m = weightOnly();
    m["w_sub_amt"] = 100.0f;
    m["w_sub_range"] = 120.0f;
    auto out = renderWith (m, in, { fs, 256 });
    REQUIRE (allFinite (out));
    const double sub = toneLevel (out, fs, 45.0, sec (0.5, fs), sec (1.0, fs));
    const double fund = toneLevel (out, fs, 90.0, sec (0.5, fs), sec (1.0, fs));
    INFO ("sub " << toDb (sub / fund) << " dB re fundamental");
    CHECK (toDb (sub / fund) > -9.0);
    Stereo cycles (2, sec (1.0, fs));   // 45 whole ones
    for (int ch = 0; ch < 2; ++ch)
        cycles.copyFrom (ch, 0, out, ch, sec (0.5, fs), cycles.getNumSamples());
    CHECK (meanAbsDC (cycles) < 1.0e-3);
}

TEST_CASE ("Sub sine locks to the fundamental or an octave below", "[weight]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 2.0, 70.0, 0.25f);
    const double fundIn = toneLevel (in, fs, 70.0, sec (0.8, fs), sec (1.0, fs));
    auto m = weightOnly();
    m["w_sine_amt"] = 100.0f;
    m["w_sub_range"] = 120.0f;
    auto out = renderWith (m, in, { fs, 256 });
    const double fundOut = toneLevel (out, fs, 70.0, sec (0.8, fs), sec (1.0, fs));
    INFO ("fundamental gain " << toDb (fundOut / fundIn) << " dB");
    CHECK (toDb (fundOut / fundIn) > 3.0);   // in phase: reinforces

    m["w_sine_oct"] = 1;
    auto oct = renderWith (m, in, { fs, 256 });
    const double sub = toneLevel (oct, fs, 35.0, sec (0.8, fs), sec (1.0, fs));
    INFO ("octave-below " << toDb (sub / fundIn) << " dB re input");
    CHECK (toDb (sub / fundIn) > -6.0);
}

TEST_CASE ("Loudness contour lifts quiet input more than loud input", "[weight]")
{
    const double fs = 48000.0;
    auto m = weightOnly();
    m["w_contour"] = 100.0f;
    auto lowShare = [&] (float rmsLevel) {
        auto in = pinkNoise (fs, 3.0, rmsLevel, 3);
        auto out = renderWith (m, in, { fs, 256 });
        auto lo = lowPassed (out, fs, 80.0), loIn = lowPassed (in, fs, 80.0);
        return toDb (rms (lo, sec (1.5, fs), sec (1.5, fs)) / rms (loIn, sec (1.5, fs), sec (1.5, fs)));
    };
    const double quiet = lowShare (0.004f), loud = lowShare (0.25f);
    INFO ("quiet low lift " << quiet << " dB, loud " << loud << " dB");
    CHECK (quiet - loud > 4.0);
    CHECK (std::abs (loud) < 1.0);
}

TEST_CASE ("WEIGHT at extremes stays finite and DC-free on real material", "[weight]")
{
    const double fs = 48000.0;
    auto in = mixSum (drumLoop (fs, 3.0), bassLine (fs, 3.0));
    for (int type : { 0, 1, 2, 3 })
    {
        auto m = weightOnly();
        m["w_pb_amt"] = 100.0f;
        m["w_pb_type"] = (float) type;
        m["w_pb_char"] = 100.0f;
        m["w_sub_amt"] = 100.0f;
        m["w_sine_amt"] = 100.0f;
        m["w_contour"] = 100.0f;
        m["w_shelf"] = 12.0f;
        m["sf_on"] = 1;
        auto out = renderWith (m, in, { fs, 333 });
        INFO ("type " << type);
        REQUIRE (allFinite (out));
        CHECK (peak (out) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
        CHECK (meanAbsDC (out) < 2.0e-3);
    }
}
