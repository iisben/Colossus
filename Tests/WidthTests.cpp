#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
ParamMap widthOnly()
{
    return { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 1 }, { "s_on", 0 }, { "tm_on", 0 },
             { "mo_on", 0 }, { "im_on", 0 }, { "m_size", 40 }, { "m_width", 0 }, { "m_depth", 0 },
             { "m_weight", 0 }, { "m_density", 0 }, { "m_air", 0 }, { "m_motion", 0 },
             { "sf_autogain", 0 }, { "sf_mono_safe", 0 }, { "sf_bass_mono", 0 } };
}

// Mid of the input after the same 5 Hz DC blocker SAFETY applies to the wet path.
double midNullDb (const Stereo& in, const Stereo& out, int latency, double fs)
{
    const double r = std::exp (-2.0 * kPi * 5.0 / fs);
    double x1 = 0, y1 = 0, err = 0, sig = 0;
    for (int i = 0; i < in.getNumSamples() - latency; ++i)
    {
        const double x = 0.5 * (in.getSample (0, i) + in.getSample (1, i));
        const double mi = x - x1 + r * y1;
        x1 = x;
        y1 = mi;
        if (i < 4000)
            continue;
        const double mo = 0.5 * (out.getSample (0, i + latency) + out.getSample (1, i + latency));
        err += (mo - mi) * (mo - mi);
        sig += mi * mi;
    }
    return 10.0 * std::log10 (err / sig + 1e-30);
}
} // namespace

TEST_CASE ("WIDTH never changes the mono fold-down (mono-safe modes)", "[width]")
{
    const double fs = 48000.0;
    auto in = bandLimitedNoise (fs, 2.0, 0.01f);
    for (int type : { 0, 1 })
    {
        auto m = widthOnly();
        m["wd_width"] = 200.0f;
        m["wd_decor"] = 100.0f;
        m["wd_decor_type"] = (float) type;
        m["wd_haas_amt"] = 100.0f;
        m["wd_haas"] = 18.0f;
        m["wd_haas_detune"] = 60.0f;
        m["wd_hi_width"] = 180.0f;
        ColossusAudioProcessor p;
        setParams (p, m);
        auto out = render (p, in, { fs, 256 });
        const double nullDb = midNullDb (in, out, p.getLatencySamples(), fs);
        INFO ("decorrelator " << type << " mid null " << nullDb << " dB");
        CHECK (nullDb < -55.0);
        CHECK (allFinite (out));
    }
}

TEST_CASE ("Decorrelators turn a mono source into wide stereo", "[width]")
{
    const double fs = 48000.0;
    auto in = pad (fs, 3.0);
    for (int ch = 0; ch < 1; ++ch)
        in.copyFrom (1, 0, in, 0, 0, in.getNumSamples()); // true mono
    for (int type : { 0, 1 })
    {
        auto m = widthOnly();
        m["wd_decor"] = 100.0f;
        m["wd_decor_type"] = (float) type;
        m["wd_width"] = 150.0f;
        auto out = renderWith (m, in, { fs, 256 });
        const double c = correlation (out, (int) (0.8 * fs), (int) (2.0 * fs));
        INFO ("type " << type << " correlation " << c);
        CHECK (c < 0.85);
        CHECK (c > 0.0);
    }
}

TEST_CASE ("Transient guard reduces decorrelation on attacks", "[width]")
{
    const double fs = 48000.0;
    auto in = drumLoop (fs, 3.0);
    auto base = widthOnly();
    base["wd_decor"] = 100.0f;
    base["wd_width"] = 100.0f;
    auto sideRms = [&] (float protect)
    {
        auto m = base;
        m["wd_protect"] = protect;
        auto out = renderWith (m, in, { fs, 256 });
        double acc = 0;
        for (int i = 0; i < out.getNumSamples(); ++i)
        {
            const double s = 0.5 * (out.getSample (0, i) - out.getSample (1, i));
            acc += s * s;
        }
        return acc;
    };
    const double unguarded = sideRms (0.0f), guarded = sideRms (100.0f);
    INFO ("side energy unguarded " << unguarded << " guarded " << guarded);
    CHECK (guarded < 0.8 * unguarded);
}

TEST_CASE ("Changing the decorrelator seed is click-free", "[width]")
{
    const double fs = 48000.0;
    auto in = sine (fs, 2.0, 440.0, 0.3f);
    auto m = widthOnly();
    m["wd_decor"] = 100.0f;
    ColossusAudioProcessor p;
    setParams (p, m);
    p.setPlayConfigDetails (2, 2, fs, 256);
    p.prepareToPlay (fs, 256);
    juce::MidiBuffer midi;
    Stereo out (in);
    float maxStep = 0.0f, prevL = 0.0f;
    for (int pos = 0, blk = 0; pos < in.getNumSamples(); pos += 256, ++blk)
    {
        if (blk % 20 == 10)
            setParam (p, "wd_decor_seed", (float) (1 + blk % 60));
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, std::min (256, in.getNumSamples() - pos));
        p.processBlock (view, midi);
    }
    int where = 0;
    prevL = out.getSample (0, (int) (0.2 * fs) - 1);
    for (int i = (int) (0.2 * fs); i < out.getNumSamples(); ++i)
    {
        if (std::abs (out.getSample (0, i) - prevL) > maxStep) { maxStep = std::abs (out.getSample (0, i) - prevL); where = i; }
        prevL = out.getSample (0, i);
    }
    INFO ("max step " << maxStep << " at sample " << where);
    // A 440 Hz sine at 0.3 has a max sample step of ~0.017; allow wide-stereo headroom but no clicks.
    CHECK (maxStep < 0.12f);
}
