#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
ParamMap impactOnly()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 0 }, { "d_on", 0 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 1 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 }, { "sf_on", 0 },
             { "im_drop", 100 }, { "im_tail", 0 }, { "im_contrast", 0 }, { "im_braam", 0 } };
}
int sec (double s, double fs) { return (int) (s * fs); }

// Short broadband hits at the given times.
Stereo hits (double fs, double total, std::initializer_list<double> at, float amp = 0.8f)
{
    auto b = makeBuffer (total, fs);
    std::mt19937 rng (9);
    std::uniform_real_distribution<float> ud (-1.0f, 1.0f);
    for (double t : at)
        for (int i = 0; i < sec (0.006, fs); ++i)
        {
            const float v = amp * ud (rng) * std::exp (-(float) i / (float) sec (0.0015, fs));
            b.setSample (0, sec (t, fs) + i, v);
            b.setSample (1, sec (t, fs) + i, v);
        }
    return b;
}

double zcFreq (const Stereo& b, double fs, int from, int len)
{
    int n = 0;
    double first = -1.0, last = -1.0;
    for (int i = from + 1; i < from + len; ++i)
    {
        const float a = b.getSample (0, i - 1), c = b.getSample (0, i);
        if (a < 0.0f && c >= 0.0f)
        {
            const double t = (i - 1) + a / (a - c);
            if (first < 0.0)
                first = t;
            last = t;
            ++n;
        }
    }
    return n > 1 ? fs * (n - 1) / (last - first) : 0.0;
}
} // namespace

TEST_CASE ("IMPACT sub drop fires on a hit, aligned, sweeping down", "[impact]")
{
    const double fs = 48000.0;
    auto in = hits (fs, 2.0, { 0.5 });
    auto m = impactOnly();
    ColossusAudioProcessor p;
    setParams (p, m);
    auto out = render (p, in, { fs, 256 });
    REQUIRE (allFinite (out));
    const int hit = sec (0.5, fs) + p.getLatencySamples();
    auto sub = lowPassed (out, fs, 200.0);
    const double before = rms (sub, hit - sec (0.2, fs), sec (0.19, fs));
    const double body = rms (sub, hit + sec (0.01, fs), sec (0.2, fs));
    INFO ("sub before " << toDb (before) << " dB, after " << toDb (body) << " dB");
    CHECK (toDb (body) > -30.0);
    CHECK (toDb (before) < -90.0);
    // The drop starts with the hit (within 5 ms), never before it.
    int onset = -1;
    for (int i = hit - sec (0.05, fs); i < hit + sec (0.05, fs); ++i)
        if (std::abs (sub.getSample (0, i)) > 0.01f)
        {
            onset = i;
            break;
        }
    INFO ("onset " << (onset - hit) << " samples after the hit");
    CHECK (onset >= hit);
    CHECK (onset - hit < sec (0.005, fs));
    const double early = zcFreq (out, fs, hit + sec (0.005, fs), sec (0.06, fs));
    const double late = zcFreq (out, fs, hit + sec (0.35, fs), sec (0.2, fs));
    INFO ("pitch early " << early << " Hz, late " << late << " Hz");
    CHECK (early > 1.8 * late);
    CHECK (late > 25.0);
    CHECK (late < 50.0);
}

TEST_CASE ("IMPACT ignores a steady, slowly rising sound", "[impact]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 2.0, 220.0, 0.3f);
    for (int i = 0; i < sec (0.3, fs); ++i)
        for (int ch = 0; ch < 2; ++ch)
            in.setSample (ch, i, in.getSample (ch, i) * (float) i / (float) sec (0.3, fs));
    auto m = impactOnly();
    auto on = renderWith (m, in, { fs, 256 });
    m["im_on"] = 0;
    auto off = renderWith (m, in, { fs, 256 });
    float md = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < on.getNumSamples(); ++i)
            md = std::max (md, std::abs (on.getSample (ch, i) - off.getSample (ch, i)));
    CHECK (md < 1.0e-6f);
}

TEST_CASE ("IMPACT tail boost lifts the reverb after hits", "[impact]")
{
    const double fs = 48000.0;
    auto in = hits (fs, 4.0, { 0.5, 2.0 });
    auto m = impactOnly();
    m["im_drop"] = 0;
    m["s_on"] = 1;
    m["s_mix"] = 100;
    auto tailLevel = [&] (float tail) {
        m["im_tail"] = tail;
        auto out = renderWith (m, in, { fs, 256 });
        return toDb (rms (out, sec (2.3, fs), sec (1.2, fs)));
    };
    const double flat = tailLevel (0.0f), boosted = tailLevel (100.0f);
    INFO ("reverb after the hit: " << flat << " dB -> " << boosted << " dB");
    CHECK (boosted > flat + 1.5);
}

TEST_CASE ("IMPACT contrast ducks the old reverb at a new hit", "[impact]")
{
    const double fs = 48000.0;
    auto in = hits (fs, 3.0, { 0.3, 1.8 });
    auto m = impactOnly();
    m["im_drop"] = 0;
    m["s_on"] = 1;
    m["s_mix"] = 100;
    m["s_decay"] = 6.0f;
    m["s_predelay"] = 60.0f;
    m["s_er_level"] = 0.0f;
    auto window = [&] (float contrast) {
        m["im_contrast"] = contrast;
        ColossusAudioProcessor p;
        setParams (p, m);
        auto out = render (p, in, { fs, 256 });
        const int hit = sec (1.8, fs) + p.getLatencySamples();
        return toDb (rms (out, hit + sec (0.003, fs), sec (0.015, fs)));
    };
    const double plain = window (0.0f), ducked = window (100.0f);
    INFO ("old tail right after the new hit: " << plain << " dB -> " << ducked << " dB");
    CHECK (ducked < plain - 6.0);
}

TEST_CASE ("Braam adds an octave-down layer and a long dark tail", "[impact]")
{
    const double fs = 48000.0;
    auto in = withSilence (sine (fs, 1.0, 110.0, 0.3f), fs, 4.0);
    auto m = impactOnly();
    m["im_drop"] = 0;
    m["im_braam"] = 1;
    auto out = renderWith (m, in, { fs, 256 });
    REQUIRE (allFinite (out));
    const double fund = toneLevel (out, fs, 110.0, sec (0.3, fs), sec (0.6, fs));
    const double sub = toneLevel (out, fs, 55.0, sec (0.3, fs), sec (0.6, fs));
    const double tail = rms (out, sec (2.0, fs), sec (1.0, fs)) / rms (out, sec (0.3, fs), sec (0.6, fs));
    INFO ("55 Hz " << toDb (sub / fund) << " dB re 110 Hz; tail " << toDb (tail) << " dB re body");
    CHECK (toDb (sub / fund) > -20.0);
    CHECK (toDb (tail) > -40.0);
    m["im_braam"] = 0;
    auto plain = renderWith (m, in, { fs, 256 });
    CHECK (toDb (rms (plain, sec (2.0, fs), sec (1.0, fs))) < -90.0);
}

TEST_CASE ("IMPACT at extremes is finite, bounded and block-size invariant", "[impact]")
{
    const double fs = 48000.0;
    auto in = mixSum (drumLoop (fs, 3.0), bassLine (fs, 3.0));
    auto m = impactOnly();
    for (auto& [k, v] : ParamMap { { "s_on", 1 }, { "d_on", 1 }, { "sf_on", 1 }, { "im_sens", 100 }, { "im_braam", 1 },
                                   { "im_drop", 100 }, { "im_drop_len", 2000 }, { "im_drop_start", 400 }, { "im_drop_end", 20 },
                                   { "im_tail", 100 }, { "im_contrast", 100 }, { "im_contrast_time", 5 } })
        m[k] = v;
    auto ref = renderWith (m, in, { fs, 512 });
    REQUIRE (allFinite (ref));
    CHECK (peak (ref) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
    CHECK (std::abs (meanAbsDC (ref)) < 2.0e-3);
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
