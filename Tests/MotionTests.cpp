#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
ParamMap motionOnly()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 0 }, { "d_on", 0 }, { "tm_on", 0 },
             { "mo_on", 1 }, { "im_on", 0 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 }, { "sf_on", 0 },
             { "mo_mix", 100 }, { "mo_pan_depth", 0 }, { "mo_breathe", 0 }, { "mo_doppler", 0 }, { "mo_filt_type", 0 } };
}
int sec (double s, double fs) { return (int) (s * fs); }

// Windowed RMS (dB) of one channel, or of the mid / side when ch is 2 / 3.
std::vector<double> windowedDb (const Stereo& b, int ch, int win, int from = 0)
{
    std::vector<double> out;
    for (int s = from; s + win <= b.getNumSamples(); s += win)
    {
        double e = 0.0;
        for (int i = s; i < s + win; ++i)
        {
            const double l = b.getSample (0, i), r = b.getSample (1, i);
            const double v = ch == 0 ? l : ch == 1 ? r : ch == 2 ? 0.5 * (l + r) : 0.5 * (l - r);
            e += v * v;
        }
        out.push_back (10.0 * std::log10 (e / win + 1.0e-20));
    }
    return out;
}
double range (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()) - *std::min_element (v.begin(), v.end()); }

Stereo highPart (const Stereo& b, double fs, double fc)
{
    auto lp = lowPassed (b, fs, fc);
    Stereo h (b);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < h.getNumSamples(); ++i)
            h.setSample (ch, i, b.getSample (ch, i) - lp.getSample (ch, i));
    return h;
}
} // namespace

TEST_CASE ("Auto-pan swings a mono source between the speakers", "[motion]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 4.0, 0.1f);
    auto m = motionOnly();
    m["mo_pan_depth"] = 100;
    m["mo_pan_rate"] = 1.0f;
    auto out = renderWith (m, in, { fs, 256 });
    REQUIRE (allFinite (out));
    auto l = windowedDb (out, 0, sec (0.05, fs)), r = windowedDb (out, 1, sec (0.05, fs));
    double maxDiff = -100.0, minDiff = 100.0;
    for (size_t i = 0; i < l.size(); ++i)
    {
        maxDiff = std::max (maxDiff, l[i] - r[i]);
        minDiff = std::min (minDiff, l[i] - r[i]);
    }
    INFO ("L-R level swings " << minDiff << " .. " << maxDiff << " dB");
    CHECK (maxDiff > 10.0);
    CHECK (minDiff < -10.0);
}

TEST_CASE ("Rotary Doppler bends the pitch by tens of cents", "[motion]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 4.0, 1000.0, 0.25f);
    auto m = motionOnly();
    m["mo_pan_mode"] = 1;
    m["mo_pan_rate"] = 1.0f;
    m["mo_doppler"] = 100;
    auto out = renderWith (m, in, { fs, 256 });
    REQUIRE (allFinite (out));
    // Instantaneous frequency from interpolated upward zero crossings.
    double lastCross = -1.0, fMax = 0.0, fMin = 1.0e9;
    for (int i = sec (0.5, fs); i < out.getNumSamples(); ++i)
    {
        const float a = out.getSample (0, i - 1), b = out.getSample (0, i);
        if (a < 0.0f && b >= 0.0f)
        {
            const double t = (i - 1) + a / (a - b);
            if (lastCross > 0.0)
            {
                const double f = fs / (t - lastCross);
                fMax = std::max (fMax, f);
                fMin = std::min (fMin, f);
            }
            lastCross = t;
        }
    }
    const double cents = 1200.0 * std::log2 (fMax / fMin);
    INFO ("pitch swing " << cents << " cents (" << fMin << " .. " << fMax << " Hz)");
    CHECK (cents > 30.0);
    CHECK (cents < 100.0);
}

TEST_CASE ("Width breathing moves the side and leaves the mono sum alone", "[motion]")
{
    const double fs = 48000.0;
    auto in = pad (fs, 4.0);
    auto m = motionOnly();
    m["mo_breathe"] = 100;
    m["mo_breathe_rate"] = 1.0f;
    auto out = renderWith (m, in, { fs, 256 });
    m["mo_breathe"] = 0;
    auto still = renderWith (m, in, { fs, 256 });
    double e = 0.0, r = 0.0;
    for (int i = 0; i < out.getNumSamples(); ++i)
    {
        const double mo = out.getSample (0, i) + out.getSample (1, i), mi = still.getSample (0, i) + still.getSample (1, i);
        e += (mo - mi) * (mo - mi);
        r += mi * mi;
    }
    CHECK (10.0 * std::log10 (e / r + 1.0e-30) < -100.0);
    // Side level relative to the unmodulated side, per 100 ms.
    auto so = windowedDb (out, 3, sec (0.1, fs), sec (0.5, fs)), si = windowedDb (still, 3, sec (0.1, fs), sec (0.5, fs));
    std::vector<double> rel;
    for (size_t i = 0; i < so.size(); ++i)
        rel.push_back (so[i] - si[i]);
    INFO ("side gain range " << range (rel) << " dB");
    CHECK (range (rel) > 6.0);
}

TEST_CASE ("Motion filter types shape the spectrum and switch without clicks", "[motion]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 2.0, 0.1f);
    auto band = [&] (const Stereo& b, double f) { return toneLevel (b, fs, f, sec (0.5, fs), sec (1.2, fs)); };
    auto m = motionOnly();
    m["mo_filt_type"] = 1;
    m["mo_filt_cut"] = 500;
    auto lp = renderWith (m, in, { fs, 256 });
    m["mo_filt_type"] = 3;
    m["mo_filt_cut"] = 5000;
    auto hp = renderWith (m, in, { fs, 256 });
    m["mo_filt_type"] = 2;
    m["mo_filt_cut"] = 1000;
    auto bp = renderWith (m, in, { fs, 256 });
    CHECK (toDb (band (lp, 5000.0) / band (in, 5000.0)) < -20.0);
    CHECK (toDb (band (hp, 200.0) / band (in, 200.0)) < -20.0);
    CHECK (toDb (band (bp, 1000.0) / band (in, 1000.0)) > -3.0);
    CHECK (toDb (band (bp, 8000.0) / band (in, 8000.0)) < -12.0);

    auto tone = sine (fs, 3.0, 300.0, 0.25f);
    RenderOptions o { fs, 128 };
    o.onBlock = [&] (ColossusAudioProcessor& p, int startSample) {
        if (startSample == sec (1.0, fs))
            setParam (p, "mo_filt_type", 3.0f);
        if (startSample == sec (2.0, fs))
            setParam (p, "mo_filt_type", 0.0f);
    };
    auto m2 = motionOnly();
    m2["mo_filt_type"] = 1;
    m2["mo_filt_cut"] = 2000;
    ColossusAudioProcessor p;
    setParams (p, m2);
    auto out = render (p, tone, o);
    float step = 0.0f;
    for (int i = 1; i < out.getNumSamples(); ++i)
        step = std::max (step, std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
    const float sineStep = 0.25f * 2.0f * (float) std::sin (kPi * 300.0 / fs);
    INFO ("max step " << step << " vs sine " << sineStep);
    CHECK (step < 1.5f * sineStep);
}

TEST_CASE ("Mod matrix: LFO and envelope drive a destination, depth scales it", "[motion]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 4.0, 0.1f);
    auto m = motionOnly();
    m["mo_filt_type"] = 1;
    m["mo_filt_cut"] = 1000;
    m["mo_s1_src"] = 1;
    m["mo_s1_dst"] = 10;   // Filter Cutoff
    m["mo_s1_amt"] = 100;
    m["mo_l1_rate"] = 1.0f;
    m["mo_l1_shape"] = 0;
    m["mo_depth"] = 100;
    auto hfRange = [&] (const ParamMap& pm) {
        auto out = renderWith (pm, in, { fs, 256 });
        return range (windowedDb (highPart (out, fs, 3000.0), 0, sec (0.1, fs), sec (0.5, fs)));
    };
    const double full = hfRange (m);
    m["mo_depth"] = 0;
    const double none = hfRange (m);
    INFO ("HF range with depth 100: " << full << " dB, depth 0: " << none << " dB");
    CHECK (full > 20.0);
    CHECK (none < 3.0);

    // Envelope -> cutoff: loud passages open the filter.
    auto loud = pinkNoise (fs, 1.0, 0.3f, 3), quiet = pinkNoise (fs, 1.0, 0.003f, 4);
    auto seq = concat (concat (loud, quiet), concat (loud, quiet));
    auto me = motionOnly();
    me["mo_filt_type"] = 1;
    me["mo_filt_cut"] = 200;
    me["mo_s1_src"] = 3;
    me["mo_s1_dst"] = 10;
    me["mo_s1_amt"] = 100;
    me["mo_depth"] = 100;
    me["mo_env_rel"] = 50;
    auto out = renderWith (me, seq, { fs, 256 });
    auto hiOut = highPart (out, fs, 3000.0), hiIn = highPart (seq, fs, 3000.0);
    const double loudRel = toDb (rms (hiOut, sec (2.3, fs), sec (0.6, fs)) / rms (hiIn, sec (2.3, fs), sec (0.6, fs)));
    const double quietRel = toDb (rms (hiOut, sec (3.4, fs), sec (0.5, fs)) / rms (hiIn, sec (3.4, fs), sec (0.5, fs)));
    INFO ("HF pass-through loud " << loudRel << " dB, quiet " << quietRel << " dB");
    CHECK (loudRel > quietRel + 15.0);
}

TEST_CASE ("Tempo-synced LFO follows the host tempo grid", "[motion]")
{
    const double fs = 48000.0;
    auto in = pinkNoise (fs, 5.0, 0.1f);
    auto m = motionOnly();
    m["mo_filt_type"] = 1;
    m["mo_filt_cut"] = 1000;
    m["mo_s1_src"] = 1;
    m["mo_s1_dst"] = 10;
    m["mo_s1_amt"] = 100;
    m["mo_depth"] = 100;
    m["mo_l1_sync"] = 1;
    m["mo_l1_div"] = 6;   // 1/4 at 120 bpm -> 0.5 s
    auto out = renderWith (m, in, { fs, 256 });
    auto env = windowedDb (highPart (out, fs, 3000.0), 0, sec (0.01, fs), sec (0.5, fs));
    double mean = 0.0;
    for (auto v : env)
        mean += v / (double) env.size();
    int bestLag = 0;
    double best = -1.0e30;
    for (int lag = 20; lag <= 150; ++lag)
    {
        double acc = 0.0;
        for (size_t i = 0; i + (size_t) lag < env.size(); ++i)
            acc += (env[i] - mean) * (env[i + (size_t) lag] - mean);
        if (acc > best)
        {
            best = acc;
            bestLag = lag;
        }
    }
    INFO ("period " << bestLag * 10 << " ms");
    CHECK (std::abs (bestLag - 50) <= 2);
}

TEST_CASE ("MOTION at extremes is finite, bounded and block-size invariant", "[motion]")
{
    const double fs = 48000.0;
    auto in = mixSum (drumLoop (fs, 3.0), pad (fs, 3.0));
    ParamMap m = motionOnly();
    for (auto& [k, v] : ParamMap { { "s_on", 1 }, { "d_on", 1 }, { "tm_on", 1 }, { "wd_on", 1 }, { "sf_on", 1 },
                                   { "mo_pan_mode", 1 }, { "mo_pan_depth", 100 }, { "mo_pan_rate", 7 }, { "mo_doppler", 100 },
                                   { "mo_breathe", 100 }, { "mo_breathe_rate", 5 }, { "mo_filt_type", 2 }, { "mo_filt_res", 100 },
                                   { "mo_depth", 100 }, { "mo_l1_rate", 20 }, { "mo_l1_shape", 4 }, { "mo_l2_rate", 9 }, { "mo_l2_shape", 5 } })
        m[k] = v;
    const int dsts[8] = { 1, 2, 4, 5, 7, 10, 13, 17 };
    for (int s = 0; s < 8; ++s)
    {
        const auto n = std::to_string (s + 1);
        m["mo_s" + n + "_src"] = (float) (1 + s % 3);
        m["mo_s" + n + "_dst"] = (float) dsts[s];
        m["mo_s" + n + "_amt"] = s % 2 == 0 ? 100.0f : -100.0f;
    }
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
