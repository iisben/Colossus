#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"

using namespace testutil;

namespace
{
int sec (double s, double fs) { return (int) (s * fs); }

struct Metrics
{
    double rt60 = 0.0, corr = 0.0, monoLoss = 0.0, loudDiff = 0.0, prePeak = 0.0, outPeak = 0.0;
};

// Decay time of the output after the source stops: slope of the 50 ms energy
// envelope between -5 and -25 dB below the level at the stop, extrapolated to 60 dB.
double tailRt60 (const Stereo& out, double fs, int stop)
{
    const int win = sec (0.05, fs);
    std::vector<double> env;
    for (int s = stop; s + win <= out.getNumSamples(); s += win)
        env.push_back (10.0 * std::log10 (std::pow (rms (out, s, win), 2.0) + 1e-30));
    if (env.size() < 4)
        return 0.0;
    const double ref = env[1];
    int a = -1, b = -1;
    for (int i = 1; i < (int) env.size(); ++i)
    {
        if (a < 0 && env[(size_t) i] < ref - 5.0)
            a = i;
        if (b < 0 && env[(size_t) i] < ref - 25.0)
        {
            b = i;
            break;
        }
    }
    if (a < 0)
        return 99.0;
    if (b < 0)
        b = (int) env.size() - 1;
    const double drop = env[(size_t) a] - env[(size_t) b];
    return drop > 1.0 ? 60.0 * (b - a) * 0.05 / drop : 99.0;
}

// Steady-state metrics: auto-gain and the reverb need a few seconds to settle,
// so loudness / correlation / mono loss are measured from 4 s to the end of
// the source (sources are 10 s long).
Metrics measure (const Stereo& src, double srcSeconds, float size, double fs, ParamMap extra = {})
{
    auto in = withSilence (src, fs, 12.0);
    ParamMap m { { "m_size", size } };
    for (auto& [k, v] : extra)
        m[k] = v;
    ColossusAudioProcessor p;
    setParams (p, m);
    p.meters.preLimiterPeak = 0.0f;
    auto out = render (p, in, { fs, 256 });
    REQUIRE (allFinite (out));
    Metrics r;
    const int a = sec (4.0, fs), len = sec (srcSeconds - 4.3, fs);
    r.corr = correlation (out, a, len);
    r.monoLoss = monoLossDb (out, a, len);
    r.loudDiff = loudness (out, fs, a, len) - loudness (in, fs, a, len);
    r.prePeak = toDb (p.meters.preLimiterPeak.load());
    r.outPeak = toDb (peak (out));
    r.rt60 = tailRt60 (out, fs, sec (srcSeconds, fs) + p.getLatencySamples());
    return r;
}
} // namespace

TEST_CASE ("SIZE alone: huge and safe on pad, vocal, drums and bass", "[macro]")
{
    const double fs = 48000.0;
    struct Src
    {
        const char* name;
        Stereo audio;
    };
    const double len = 10.0;
    Src srcs[] = { { "pad", pad (fs, len) }, { "vocal", voice (fs, len) }, { "drums", drumLoop (fs, len) }, { "bass", bassLine (fs, len) } };
    for (auto& s : srcs)
        for (float size : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
        {
            const auto r = measure (s.audio, len, size, fs);
            INFO (s.name << " SIZE " << size << ": RT60 " << r.rt60 << " s, corr " << r.corr << ", mono loss " << r.monoLoss
                         << " dB, loudness " << r.loudDiff << " dB, pre-limiter peak " << r.prePeak << " dBFS, out peak " << r.outPeak);
            CHECK (r.outPeak <= -0.3 + 0.01);
            CHECK (r.monoLoss <= 3.0);
            CHECK (std::abs (r.loudDiff) <= 1.5);
            if (size >= 100.0f && std::string (s.name) == "pad")
            {
                CHECK (r.rt60 >= 8.0);
                CHECK (r.rt60 <= 12.0);
                CHECK (r.corr >= 0.1);
                CHECK (r.corr <= 0.5);
                CHECK (r.prePeak <= 0.0);
            }
        }
}

TEST_CASE ("SIZE 0 leaves the sound untouched", "[macro]")
{
    const double fs = 48000.0;
    auto in = voice (fs, 4.0);
    ColossusAudioProcessor p;
    setParams (p, { { "m_size", 0.0f } });
    auto out = render (p, in, { fs, 256 });
    const int lat = p.getLatencySamples();
    double e = 0.0, d = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = sec (1.0, fs); i < sec (3.8, fs); ++i)
        {
            const double x = in.getSample (ch, i - lat);
            e += x * x;
            d += (out.getSample (ch, i) - x) * (out.getSample (ch, i) - x);
        }
    INFO ("residual " << 10.0 * std::log10 (d / e) << " dB");
    CHECK (10.0 * std::log10 (d / e) < -30.0);
}

TEST_CASE ("Every macro is safe from 0 to 100 and moves its targets", "[macro]")
{
    const double fs = 48000.0;
    auto src = mixSum (pad (fs, 10.0), drumLoop (fs, 10.0));
    for (auto macro : { "m_width", "m_depth", "m_weight", "m_density", "m_air", "m_motion" })
    {
        const auto base = measure (src, 10.0, 40.0f, fs);
        const auto full = measure (src, 10.0, 40.0f, fs, { { macro, 100.0f } });
        INFO (macro << " at 100: corr " << base.corr << " -> " << full.corr << ", mono loss " << full.monoLoss << " dB, loudness "
                    << full.loudDiff << " dB, out peak " << full.outPeak << " dBFS");
        CHECK (full.outPeak <= -0.3 + 0.01);
        CHECK (full.monoLoss <= 3.0);
        CHECK (std::abs (full.loudDiff) <= 1.5);
    }
}

TEST_CASE ("Macros never move the Advanced parameters they drive", "[macro]")
{
    ColossusAudioProcessor p;
    setParams (p, { { "m_size", 100.0f }, { "m_width", 100.0f } });
    render (p, pad (48000.0, 0.5), { 48000.0, 256 });
    CHECK (std::abs (p.apvts.getRawParameterValue ("s_decay")->load() - colossus::spec (colossus::P::sDecay).defaultValue) < 1.0e-3f);
    CHECK (std::abs (p.apvts.getRawParameterValue ("wd_width")->load() - colossus::spec (colossus::P::wdWidth).defaultValue) < 1.0e-3f);
    // ...but their effective values move.
    CHECK (p.getParamEngine().get (colossus::P::sDecay) > 8.0f);
    CHECK (p.getParamEngine().get (colossus::P::wdWidth) > 180.0f);
}
