// Sound-quality floors: what each effect has to reach, measured on signals
// where the right answer is known.  docs/QUALITY.md explains the measures.
#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"
#include <complex>
#include <juce_dsp/juce_dsp.h>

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

namespace
{
// The reverb alone, all wet.
const ParamMap kSpace { { "m_size", 40.0f }, { "m_width", 0.0f }, { "m_depth", 0.0f }, { "m_weight", 0.0f }, { "m_density", 0.0f }, { "m_air", 0.0f }, { "m_motion", 0.0f },
                        { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 1.0f }, { "s_mix", 100.0f }, { "s_predelay", 0.0f }, { "s_er_level", 0.0f }, { "s_damp", 0.0f },
                        { "sf_autogain", 0.0f }, { "sf_lcomp", 0.0f }, { "sf_bass_mono", 0.0f }, { "sf_mono_safe", 0.0f }, { "sf_clip", 0.0f } };

Stereo impulseResponse (const ParamMap& p, double seconds)
{
    auto in = makeBuffer (seconds, kFs);
    for (int ch = 0; ch < 2; ++ch)
        in.setSample (ch, 100, 0.05f);
    return renderWith (with (kSpace, p), in, { kFs, 256 });
}

double rmsCh (const Stereo& b, int ch, int start, int len)
{
    double acc = 0.0;
    for (int i = start; i < start + len; ++i)
        acc += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return std::sqrt (acc / len);
}

// How far a piece of a tail is from dense noise: the spread (standard deviation
// in dB) of its spectrum, 200 Hz to 5 kHz, against its own local average, with
// the decay taken out.  Ideal, endless resonances: 5.6 dB.  Ringing raises it.
double colour (const Stereo& b, int ch, double from, double seconds)
{
    const int start = (int) (from * kFs), len = (int) (seconds * kFs), hop = 960;
    std::vector<double> y;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int n = 0;
    for (int at = 0; at + hop <= len; at += hop, ++n)
    {
        const double l = std::log (rmsCh (b, ch, start + at, hop) + 1.0e-12), x = at + hop / 2;
        sx += x; sy += l; sxx += x * x; sxy += x * l;
    }
    const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx), mean = (sy - slope * sx) / n;
    constexpr int order = 16, size = 1 << order;
    std::vector<float> spec ((size_t) (2 * size), 0.0f);
    for (int i = 0; i < std::min (len, size); ++i)
        spec[(size_t) i] = (float) (b.getSample (ch, start + i) * std::exp (-(mean + slope * i)) * (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / len)));
    juce::dsp::FFT fft (order);
    fft.performFrequencyOnlyForwardTransform (spec.data());
    const double bin = kFs / size;
    const int half = (int) (150.0 / bin);
    double s = 0, s2 = 0, sum = 0;
    int count = 0;
    for (int k = (int) (200.0 / bin) - half; k <= (int) (200.0 / bin) + half; ++k)
        sum += (double) spec[(size_t) k] * spec[(size_t) k];
    for (int k = (int) (200.0 / bin); k < (int) (5000.0 / bin); ++k)
    {
        const double p = (double) spec[(size_t) k] * spec[(size_t) k], d = 10.0 * std::log10 (p / (sum / (2 * half + 1)) + 1.0e-12);
        if (d > -25.0)
        {
            s += d; s2 += d * d; ++count;
        }
        const double in = spec[(size_t) (k + half + 1)], out = spec[(size_t) (k - half)];
        sum += in * in - out * out;
    }
    return std::sqrt (s2 / count - (s / count) * (s / count));
}

// Normalised echo density (Abel & Huang 2006): 1 = as dense as noise.
double echoDensity (const Stereo& b, int ch, int at, int win)
{
    const double limit = rmsCh (b, ch, at, win);
    int above = 0;
    for (int i = at; i < at + win; ++i)
        above += std::abs ((double) b.getSample (ch, i)) > limit ? 1 : 0;
    return above / (0.3173 * win);
}
} // namespace

TEST_CASE ("Reverb tails do not ring, whatever the room size", "[quality][reverb]")
{
    struct { const char* name; ParamMap p; double seconds, limit; } cases[] = {
        { "hall", { { "s_decay", 3.0f }, { "s_lo_mult", 1.0f }, { "s_hi_mult", 1.0f } }, 1.0, 5.95 },
        { "large hall", { { "s_decay", 8.0f }, { "s_size", 90.0f }, { "s_lo_mult", 1.0f }, { "s_hi_mult", 1.0f } }, 1.0, 5.95 },
        { "small room", { { "s_decay", 1.2f }, { "s_size", 10.0f }, { "s_lo_mult", 1.0f }, { "s_hi_mult", 1.0f } }, 0.9, 6.5 },
        { "8 lines", { { "s_decay", 3.0f }, { "s_lines", 0.0f }, { "s_lo_mult", 1.0f }, { "s_hi_mult", 1.0f } }, 1.0, 6.5 },
        { "plate", { { "s_algo", 1.0f }, { "s_decay", 3.0f }, { "s_lo_mult", 1.0f }, { "s_hi_mult", 1.0f } }, 1.0, 5.95 },
        { "small plate", { { "s_algo", 1.0f }, { "s_decay", 1.2f }, { "s_size", 10.0f }, { "s_lo_mult", 1.0f }, { "s_hi_mult", 1.0f } }, 0.9, 6.5 } };
    for (const auto& c : cases)
    {
        const auto ir = impulseResponse (c.p, 3.0);
        const double v = 0.25 * (colour (ir, 0, 0.2, c.seconds) + colour (ir, 1, 0.2, c.seconds) + colour (ir, 0, 0.6, c.seconds) + colour (ir, 1, 0.6, c.seconds));
        INFO (c.name << ": " << v << " dB (dense noise: 5.6)");
        CHECK (v < c.limit);
    }
}

TEST_CASE ("Plate is dense from the start, hall soon after", "[quality][reverb]")
{
    const auto plate = impulseResponse ({ { "s_algo", 1.0f }, { "s_decay", 3.0f } }, 1.0), hall = impulseResponse ({ { "s_decay", 3.0f } }, 1.0);
    int onset = 0;
    while (std::abs (plate.getSample (0, onset)) < 0.02f * peak (plate))
        ++onset;
    const int win = (int) (0.02 * kFs);
    const double p = echoDensity (plate, 0, onset + (int) (0.015 * kFs), win), h = echoDensity (hall, 0, onset + (int) (0.09 * kFs), win);
    INFO ("plate at 25 ms: " << p << ", hall at 100 ms: " << h);
    CHECK (p > 0.85);
    CHECK (h > 0.85);
}

TEST_CASE ("All bands fade as the decay settings say", "[quality][reverb]")
{
    for (float algo : { 0.0f, 1.0f })
        for (float rt : { 1.0f, 3.0f, 12.0f })
        {
            const auto ir = impulseResponse ({ { "s_algo", algo }, { "s_decay", rt }, { "s_lo_mult", 1.0f }, { "s_hi_mult", 1.0f } }, 0.6 * rt + 0.5);
            for (double f : { 125.0, 500.0, 2000.0, 8000.0 })
            {
                auto band = ir;
                for (int pass = 0; pass < 2; ++pass)
                {
                    juce::dsp::IIR::Filter<float> l, r;
                    l.coefficients = r.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (kFs, (float) f, 1.4f);
                    for (int i = 0; i < band.getNumSamples(); ++i)
                    {
                        band.setSample (0, i, l.processSample (band.getSample (0, i)));
                        band.setSample (1, i, r.processSample (band.getSample (1, i)));
                    }
                }
                // Slope of the level between 0.15 and 0.55 decays.
                const int win = (int) (0.1 * rt * kFs), a = (int) ((0.1 + 0.1 * rt) * kFs), z = (int) ((0.1 + 0.5 * rt) * kFs);
                const double t60 = 60.0 * (z - a) / kFs / (toDb (rms (band, a, win)) - toDb (rms (band, z, win)));
                INFO ((algo > 0.5f ? "plate " : "hall ") << rt << " s at " << f << " Hz: " << t60 << " s");
                CHECK (std::abs (t60 / rt - 1.0) < (f < 200.0 ? 0.22 : 0.15));   // few resonances down there
            }
        }
}

TEST_CASE ("Freeze holds the sound: no loss, no drift of the highs", "[quality][reverb]")
{
    const int on = (int) (2.0 * kFs), from = (int) (3.0 * kFs);
    RenderOptions o { kFs, 256 };
    o.onBlock = [on] (ColossusAudioProcessor& p, int pos) {
        if (pos <= on && pos + 256 > on)
            setParam (p, "s_freeze", 1.0f);
    };
    const auto all = renderWith (with (kSpace, { { "s_decay", 6.0f } }), withSilence (bandLimitedNoise (kFs, 2.0, 0.05f, 18000.0), kFs, 31.0), o);
    Stereo held (2, all.getNumSamples() - from);
    for (int ch = 0; ch < 2; ++ch)
        held.copyFrom (ch, 0, all, ch, from, held.getNumSamples());
    auto highs = held;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = highs.getNumSamples(); --i > 0;)
            highs.setSample (ch, i, highs.getSample (ch, i) - highs.getSample (ch, i - 1));
    const int win = 2 * (int) kFs, last = held.getNumSamples() - win;
    INFO ("after 28 s: " << toDb (rms (held, last, win)) - toDb (rms (held, 0, win)) << " dB, highs " << toDb (rms (highs, last, win)) - toDb (rms (highs, 100, win)) << " dB");
    CHECK (std::abs (toDb (rms (held, last, win)) - toDb (rms (held, 0, win))) < 0.5);
    CHECK (std::abs (toDb (rms (highs, last, win)) - toDb (rms (highs, 100, win))) < 0.5);
}
