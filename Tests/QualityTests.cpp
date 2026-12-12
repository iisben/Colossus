// Sound-quality floors: what each effect has to reach, measured on signals
// where the right answer is known.  docs/QUALITY.md explains the measures.
#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"
#include <complex>

using namespace testutil;

namespace
{
constexpr double kFs = 48000.0;

// Everything off that would hide or colour the effect under test.
const ParamMap kPlain { { "m_size", 0.0f }, { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 0.0f }, { "sf_autogain", 0.0f }, { "sf_lcomp", 0.0f },
                        { "sf_bass_mono", 0.0f }, { "sf_mono_safe", 0.0f }, { "sf_clip", 0.0f } };

ParamMap with (ParamMap m, const ParamMap& more)
{
    for (const auto& [k, v] : more)
        m[k] = v;
    return m;
}

// What a layer adds: the render with it less the render without it.
Stereo added (const ParamMap& base, const ParamMap& layer, const Stereo& in, double fs = kFs)
{
    auto a = renderWith (with (base, layer), in, { fs, 256 });
    const auto b = renderWith (base, in, { fs, 256 });
    for (int ch = 0; ch < 2; ++ch)
        a.addFrom (ch, 0, b, ch, 0, a.getNumSamples(), -1.0f);
    return a;
}

// Level of one partial over time (dB): demodulated, then averaged over 250 ms.
std::vector<double> partialLevel (const Stereo& b, double fs, double freq, int start, int len)
{
    const int win = (int) (0.25 * fs);
    std::vector<double> out;
    for (int at = start; at + win <= start + len; at += win / 4)
    {
        std::complex<double> s = 0.0;
        for (int i = 0; i < win; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (i + 0.5) / win);
            s += w * (double) b.getSample (0, at + i) * std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * freq * (at + i) / fs);
        }
        out.push_back (toDb (4.0 * std::abs (s) / win));
    }
    return out;
}

double spread (const std::vector<double>& v)
{
    return *std::max_element (v.begin(), v.end()) - *std::min_element (v.begin(), v.end());
}
} // namespace

TEST_CASE ("Octave layers: chords keep steady, in-tune partials", "[quality][pitch]")
{
    // C major over two octaves, sines well apart: every one must come out
    // shifted, steady, and with nothing else near its level.
    const double notes[] = { 130.81, 196.0, 329.63, 523.25 };
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Stereo in = makeBuffer (3.0, fs);
        for (double f : notes)
            in = mixSum (in, sine (fs, 3.0, f, 0.06f));
        for (auto [key, ratio] : { std::pair { "t_oct_m2", 0.25 }, { "t_oct_m1", 0.5 }, { "t_oct_p1", 2.0 }, { "t_fifth", std::pow (2.0, 7.0 / 12.0) } })
        {
            const auto out = added (with (kPlain, { { "t_on", 1.0f }, { "t_formant", 0.0f } }), { { key, 100.0f } }, in, fs);
            const int start = (int) fs, len = (int) (1.5 * fs);
            double power = 0.0;
            for (double f : notes)
            {
                const auto level = partialLevel (out, fs, f * ratio, start, len);
                INFO (key << " at " << fs << " Hz: " << f << " Hz moved to " << f * ratio << ", " << level.front() << " dB, moving by " << spread (level) << " dB");
                CHECK (spread (level) < 0.6);
                power += 0.5 * std::pow (10.0, level.front() / 10.0);
            }
            const double total = rms (out, start, len);
            INFO (key << " at " << fs << " Hz: everything else " << 10.0 * std::log10 (std::max (1.0e-12, total * total / power - 1.0)) << " dB");
            CHECK (total * total / power - 1.0 < 0.05);
        }
    }
}

TEST_CASE ("Octave layers: no hit is lost, and it stays in one place", "[quality][pitch]")
{
    for (const char* key : { "t_oct_m2", "t_oct_m1", "t_oct_p1", "t_fifth" })
        for (double at : { 0.5, 0.502, 0.504, 0.5077 })   // anywhere within a frame
        {
            auto in = makeBuffer (1.0, kFs);
            for (int ch = 0; ch < 2; ++ch)
                in.setSample (ch, (int) (at * kFs), 0.25f);
            const auto out = added (with (kPlain, { { "t_on", 1.0f } }), { { key, 100.0f } }, in);
            const int from = (int) (at * kFs), centre = from + (int) (0.0415 * kFs);
            const double near = rms (out, centre - (int) (0.012 * kFs), (int) (0.024 * kFs)), all = rms (out);
            const double share = near * near * 0.024 / (all * all * 1.0);
            INFO (key << ", click at " << at << " s: " << toDb (peak (out)) << " dB peak, " << 100.0 * share << " % of the energy within 12 ms of its place");
            CHECK (peak (out) > 0.002f);
            CHECK (share > 0.75);
        }
}

TEST_CASE ("Doubler and unison voices are flat and do not comb", "[quality][pitch]")
{
    for (double f : { 100.0, 1000.0, 5000.0, 10000.0, 15000.0 })
    {
        const auto in = sine (kFs, 4.0, f, 0.1f);
        const auto out = added (with (kPlain, { { "t_on", 1.0f } }), { { "t_dbl_amt", 100.0f } }, in);
        double low = 1.0e9, high = -1.0e9;
        for (int at = (int) kFs; at < (int) (3.8 * kFs); at += 960)
        {
            const double l = toDb (rms (out, at, 960));
            low = std::min (low, l);
            high = std::max (high, l);
        }
        INFO (f << " Hz: " << low << " to " << high << " dB, expected " << toDb (0.07 / std::sqrt (2.0)));
        CHECK (high - low < 0.3);
        CHECK (std::abs (0.5 * (high + low) - toDb (0.07 / std::sqrt (2.0))) < 0.3);
    }
}
