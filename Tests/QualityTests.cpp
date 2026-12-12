// Sound-quality floors: what each effect has to reach, measured on signals
// where the right answer is known.  docs/QUALITY.md explains the measures.
#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"
#include <complex>
#include <numeric>
#include <juce_dsp/juce_dsp.h>

using namespace testutil;

namespace
{
constexpr double kFs = 48000.0;
int sec (double s, double fs) { return (int) std::lround (s * fs); }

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

namespace
{
// Peak between the samples (dB): 16 points per sample, from a 96-point sinc.
double truePeakDb (const Stereo& b, int start, int end)
{
    constexpr int half = 48, over = 16;
    std::vector<float> taps ((size_t) (over * 2 * half));
    for (int p = 0; p < over; ++p)
        for (int k = 0; k < 2 * half; ++k)
        {
            const double d = k - (half - 1) - (double) p / over, u = d / half;
            const double w = std::abs (u) >= 1.0 ? 0.0 : 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * u);
            taps[(size_t) (p * 2 * half + k)] = (float) (w * (std::abs (d) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * d) / (juce::MathConstants<double>::pi * d)));
        }
    double worst = 0.0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = std::max (start, half); i < end - half; ++i)
        {
            const float* x = b.getReadPointer (ch) + i - half + 1;
            if (std::max (std::abs (x[half - 1]), std::abs (x[half])) < 0.6 * worst)
                continue;
            for (int p = 0; p < over; ++p)
                worst = std::max (worst, (double) std::abs (std::inner_product (x, x + 2 * half, taps.begin() + p * 2 * half, 0.0f)));
        }
    return toDb (worst);
}

// Everything that is not the tone, against the tone (dB).
double residueDb (const Stereo& b, double fs, double freq, int start, int len)
{
    double cc = 0.0, ss = 0.0, cs = 0.0, xc = 0.0, xs = 0.0, xx = 0.0;
    for (int i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (i + 0.5) / len), a = 2.0 * juce::MathConstants<double>::pi * freq * i / fs;
        const double c = std::cos (a), s = std::sin (a), x = b.getSample (0, start + i);
        cc += w * c * c; ss += w * s * s; cs += w * c * s; xc += w * x * c; xs += w * x * s; xx += w * x * x;
    }
    const double det = cc * ss - cs * cs, p = (xc * ss - xs * cs) / det, q = (xs * cc - xc * cs) / det;
    const double tone = p * xc + q * xs;
    return 0.5 * toDb (std::max (1.0e-30, xx - tone) / tone);
}
} // namespace

TEST_CASE ("Limiter: the ceiling holds between the samples", "[quality][limiter]")
{
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (float clip : { 0.0f, 1.0f })
        {
            // A tone whose samples miss its peaks by 3 dB, noise up to the top, drums.
            auto tone = sine (fs, 1.0, 0.24998 * fs, 1.8f);
            auto noise = pinkNoise (fs, 1.0, 0.8f);
            auto drums = drumLoop (fs, 1.0);
            drums.applyGain (3.0f / peak (drums));
            int k = 0;
            for (auto* in : { &tone, &noise, &drums })
            {
                ColossusAudioProcessor p;
                setParams (p, with (kPlain, { { "sf_clip", clip }, { "sf_ceiling", -1.0f } }));
                const auto out = render (p, *in, { fs, 256 });
                const double tp = truePeakDb (out, 0, out.getNumSamples());
                INFO ("rate " << fs << ", soft clip " << clip << ", signal " << k++ << ": true peak " << tp << " dBTP");
                CHECK (tp <= (fs < 50000.0 ? -0.95 : -0.80));   // the higher rates: full-band noise up to 96 kHz
                CHECK (tp > -2.0);
            }
        }
}

TEST_CASE ("Limiter: low notes stay clean while it works", "[quality][limiter]")
{
    for (double f : { 41.0, 55.0, 110.0, 1000.0 })
        for (float clip : { 0.0f, 1.0f })
        {
            ColossusAudioProcessor p;
            setParams (p, with (kPlain, { { "sf_clip", clip } }));
            const auto out = render (p, sine (kFs, 3.0, f, 1.995f), { kFs, 256 });   // 6 dB over
            const double d = residueDb (out, kFs, f, sec (1.5, kFs), sec (1.2, kFs));
            INFO (f << " Hz, soft clip " << clip << ": residue " << d << " dB");
            CHECK (d < (clip > 0.5f ? -38.0 : -70.0));
        }
    // Below the ceiling nothing happens at all, with the soft clipper in or out.
    for (float clip : { 0.0f, 1.0f })
    {
        ColossusAudioProcessor p;
        setParams (p, with (kPlain, { { "sf_clip", clip } }));
        const auto out = render (p, sine (kFs, 2.0, 110.0, 0.7f), { kFs, 256 });
        CHECK (residueDb (out, kFs, 110.0, sec (0.5, kFs), sec (1.2, kFs)) < -100.0);
    }
}

namespace
{
ParamMap saturation (float drive, float curve)
{
    return with (kPlain, { { "t_on", 1.0f }, { "t_mix", 100.0f }, { "t_sat_drive", drive }, { "t_sat_lo", 100.0f }, { "t_sat_mid", 100.0f }, { "t_sat_hi", 100.0f },
                           { "t_sat_lo_type", curve }, { "t_sat_mid_type", curve }, { "t_sat_hi_type", curve } });
}
} // namespace

TEST_CASE ("Saturation: quiet sound keeps its tone, no hole where the bands meet", "[quality][saturation]")
{
    for (float curve : { 1.0f, 2.0f })   // no hysteresis, no emphasis: flat when quiet
        for (float x1 : { 60.0f, 220.0f, 900.0f })
        {
            const auto out = renderWith (with (saturation (100.0f, curve), { { "t_sat_x1", x1 } }), impulse (kFs, 1.0, 1.0e-4f), { kFs, 256 });
            const auto lv = [&] (double f) { return toDb (toneLevel (out, kFs, f, 0, out.getNumSamples())); };
            double lo = 1000.0, hi = -1000.0;
            for (double f = 40.0; f < 15000.0; f *= 1.1)
            {
                lo = std::min (lo, lv (f));
                hi = std::max (hi, lv (f));
            }
            INFO ("curve " << curve << ", low crossover " << x1 << ": " << hi - lo << " dB between the highest and the lowest point");
            CHECK (hi - lo < 1.0);
        }
}

TEST_CASE ("Saturation and exciter: little aliasing", "[quality][saturation]")
{
    // 7 kHz, loud and driven: everything below 18 kHz that is not a harmonic is
    // folded.  The harmonics in that range: 7 and 14 kHz.
    auto folded = [] (const ParamMap& m, float amp) {
        const int len = 1 << 15, start = sec (0.5, kFs);
        const double bin = kFs / len, f = std::round (7013.0 / bin) * bin;
        const auto out = renderWith (m, sine (kFs, 1.5, f, amp), { kFs, 256 });
        std::vector<float> w ((size_t) (2 * len), 0.0f);
        for (int i = 0; i < len; ++i)
        {
            const double p = 2.0 * juce::MathConstants<double>::pi * i / len;
            w[(size_t) i] = out.getSample (0, start + i) * (float) (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2.0 * p) - 0.01168 * std::cos (3.0 * p));
        }
        juce::dsp::FFT fft (15);
        fft.performFrequencyOnlyForwardTransform (w.data());
        double tone = 0.0, rest = 0.0;
        for (int b = (int) (20.0 / bin); b < (int) (18000.0 / bin); ++b)
        {
            const double d = std::abs (b * bin - std::round (b * bin / f) * f) / bin, e = (double) w[(size_t) b] * w[(size_t) b];
            (d < 6.0 && b * bin > 0.5 * f ? tone : rest) += e;
        }
        return 10.0 * std::log10 (rest / tone);
    };
    const double limits[4] { -62.0, -78.0, -70.0, -62.0 };   // tape, tube, hard, iron
    for (int curve = 0; curve < 4; ++curve)
        for (float amp : { 0.1f, 0.7f })
        {
            const double d = folded (saturation (60.0f, (float) curve), amp);
            INFO ("curve " << curve << ", level " << amp << ": " << d << " dB");
            CHECK (d < limits[curve]);
        }
    const double ex = folded (with (kPlain, { { "t_on", 1.0f }, { "t_mix", 100.0f }, { "t_air", 100.0f } }), 0.3f);
    INFO ("exciter " << ex << " dB");
    CHECK (ex < -70.0);
}

TEST_CASE ("Saturation: each model has its own harmonics", "[quality][saturation]")
{
    auto harmonics = [] (float curve, double f, float amp) {
        const auto out = renderWith (saturation (60.0f, curve), sine (kFs, 2.0, f, amp), { kFs, 256 });
        std::array<double, 4> h {};
        for (int k = 1; k <= 3; ++k)
            h[(size_t) k] = toDb (toneLevel (out, kFs, k * f, sec (0.8, kFs), sec (1.0, kFs)));
        return h;
    };
    const auto tapeLow = harmonics (0.0f, 100.0, 0.1f), tubeLow = harmonics (1.0f, 100.0, 0.1f), ironLow = harmonics (3.0f, 100.0, 0.1f), ironHigh = harmonics (3.0f, 2000.0, 0.1f);
    CHECK (tapeLow[2] - tapeLow[1] < -80.0);                          // odd harmonics only
    CHECK (tubeLow[2] > tubeLow[3]);                                  // the second leads
    CHECK (tubeLow[2] - tubeLow[1] > -30.0);
    CHECK (ironLow[3] - ironLow[1] > ironHigh[3] - ironHigh[1] + 6.0);   // the core saturates on lows
    CHECK (ironLow[3] - ironLow[1] > tapeLow[3] - tapeLow[1] + 2.0);
}

namespace
{
// Notes with five harmonics, each a phasor of its own.
Stereo bassNotes (std::initializer_list<double> notes, double seconds, int partials)
{
    auto b = makeBuffer (seconds, kFs);
    const float level[5] { 0.15f, 0.075f, 0.05f, 0.03f, 0.018f };
    for (double f : notes)
        for (int k = 1; k <= partials; ++k)
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float v = level[k - 1] * std::min (1.0f, (float) i / 200.0f) * (float) std::sin (2.0 * juce::MathConstants<double>::pi * f * k * i / kFs + 0.4 * k);
                b.addSample (0, i, v);
                b.addSample (1, i, v);
            }
    return b;
}

// Energy within 3 Hz of the wanted frequencies against all the rest in a range (dB).
double wantedDb (const Stereo& b, const std::vector<double>& wanted, double from, double to)
{
    const int order = 17, size = 1 << order, start = sec (1.5, kFs);
    REQUIRE (b.getNumSamples() >= start + size);
    std::vector<float> w ((size_t) (2 * size), 0.0f);
    for (int i = 0; i < size; ++i)
    {
        const double p = 2.0 * juce::MathConstants<double>::pi * i / size;
        w[(size_t) i] = b.getSample (0, start + i) * (float) (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2.0 * p) - 0.01168 * std::cos (3.0 * p));
    }
    juce::dsp::FFT fft (order);
    fft.performFrequencyOnlyForwardTransform (w.data());
    double in = 0.0, out = 0.0;
    for (int k = (int) (from * size / kFs); k < (int) (to * size / kFs); ++k)
    {
        const double f = k * kFs / size;
        const bool near = std::any_of (wanted.begin(), wanted.end(), [f] (double q) { return std::abs (f - q) < 3.0; });
        (near ? in : out) += (double) w[(size_t) k] * w[(size_t) k];
    }
    return 10.0 * std::log10 (in / std::max (1.0e-20, out));
}
} // namespace

TEST_CASE ("Bass enhancement: chords get their own harmonics and octaves", "[quality][bass]")
{
    const ParamMap base = with (kPlain, { { "m_size", 40.0f }, { "w_on", 1.0f }, { "w_mix", 100.0f }, { "w_pb_amt", 0.0f }, { "w_pb_freq", 150.0f }, { "w_sub_range", 150.0f } });
    for (const std::vector<double>& notes : { std::vector<double> { 41.2 }, { 55.0, 82.4 }, { 65.4, 77.8 }, { 65.4, 98.0, 130.8 }, { 49.0, 82.4 } })
        for (int partials : { 1, 5 })
        {
            Stereo in = makeBuffer (4.5, kFs);
            std::vector<double> harmonics, octaves;
            for (double f : notes)
            {
                const auto one = bassNotes ({ f }, 4.5, partials);
                in = mixSum (in, one);
                for (int k = 1; k <= partials; ++k)
                {
                    octaves.push_back (0.5 * k * f);
                    for (int h = 1; h <= 6; ++h)
                        harmonics.push_back (h * k * f);
                }
            }
            INFO (notes.size() << " note(s) from " << notes[0] << " Hz, " << partials << " partial(s)");
            const double h = wantedDb (added (base, { { "w_pb_amt", 100.0f } }, in), harmonics, 100.0, 1000.0);
            const double o = wantedDb (added (base, { { "w_sub_amt", 100.0f } }, in), octaves, 15.0, 150.0);
            const double s = wantedDb (added (base, { { "w_sine_amt", 100.0f }, { "w_sine_oct", 1.0f } }, in), { 0.5 * notes[0] }, 10.0, 200.0);
            INFO ("harmonics " << h << " dB, octave below " << o << " dB, sine " << s << " dB");
            CHECK (h > (partials == 1 ? 40.0 : 15.0));
            CHECK (o > (partials == 1 ? 40.0 : 20.0));
            CHECK (s > 20.0);
        }
}

TEST_CASE ("Bass enhancement: the sub sine stays with the bass note under drums", "[quality][bass]")
{
    const ParamMap base = with (kPlain, { { "m_size", 40.0f }, { "w_on", 1.0f }, { "w_mix", 100.0f }, { "w_pb_amt", 0.0f }, { "w_sub_range", 120.0f } });
    auto drums = drumLoop (kFs, 4.5);
    drums.applyGain (0.25f / peak (drums));
    const auto in = mixSum (bassNotes ({ 65.4, 98.0, 130.8 }, 4.5, 5), drums);
    const double s = wantedDb (added (base, { { "w_sine_amt", 100.0f }, { "w_sine_oct", 1.0f } }, in), { 32.7 }, 10.0, 200.0);
    INFO ("sine " << s << " dB");
    CHECK (s > 5.0);   // the kick sweeps through the note itself
}

namespace
{
const ParamMap kLoud = with (kPlain, { { "m_size", 40.0f }, { "l_on", 1.0f }, { "l_mix", 100.0f } });
} // namespace

TEST_CASE ("Compression leaves a held bass note clean", "[quality][dynamics]")
{
    for (double f : { 41.2, 55.0, 82.4, 110.0 })
    {
        const auto in = sine (kFs, 3.0, f, 0.35f);
        auto residue = [&] (const ParamMap& more) {
            return residueDb (renderWith (with (kLoud, more), in, { kFs, 256 }), kFs, f, sec (1.5, kFs), sec (1.0, kFs));
        };
        const double normal = residue ({ { "l_ott_depth", 100.0f } });
        const double fast = residue ({ { "l_ott_depth", 100.0f }, { "l_ott_time", 20.0f } });
        const double parallel = residue ({ { "l_ny_amt", 100.0f } });
        INFO (f << " Hz: OTT " << normal << " dB, OTT at time 20 % " << fast << " dB, parallel " << parallel << " dB");
        CHECK (normal < -55.0);
        CHECK (fast < -45.0);
        CHECK (parallel < -70.0);
    }
}

TEST_CASE ("Compression catches a sudden hit within 25 ms", "[quality][dynamics]")
{
    for (double f : { 60.0, 1000.0, 6000.0 })
    {
        auto in = sine (kFs, 3.0, f, 0.316f);
        in.applyGain (0, sec (1.5, kFs), 0.0178f);
        const auto out = renderWith (with (kLoud, { { "l_ott_depth", 100.0f } }), in, { kFs, 256 });
        ColossusAudioProcessor p;
        p.setRateAndBufferSizeDetails (kFs, 256);
        p.prepareToPlay (kFs, 256);
        const int at = sec (1.5, kFs) + p.getLatencySamples();
        const double settled = toDb (peak (out, at + sec (0.8, kFs), sec (0.3, kFs)));
        const double soon = toDb (peak (out, at + sec (0.030, kFs), sec (0.05, kFs)));
        INFO (f << " Hz: settled " << settled << " dB, 30 ms after the hit " << soon << " dB");
        CHECK (soon - settled < 1.0);
    }
}

TEST_CASE ("Mixing LOUDNESS with the plug-in's dry sound leaves no hole", "[quality][dynamics]")
{
    // The bands turn the phase by a full circle in all: at each crossover the
    // dry sound used to cancel the wet one.
    const auto in = impulse (kFs, 2.0, 0.3f, 0.5);
    for (float x1 : { 80.0f, 150.0f, 900.0f })
    {
        const auto out = renderWith (with (kLoud, { { "mix", 50.0f }, { "l_ott_x1", x1 }, { "l_ott_x2", 2500.0f } }), in, { kFs, 256 });
        for (double f : { 0.5 * x1, (double) x1, 2.0 * x1, 1500.0, 2500.0, 4000.0 })
        {
            const double level = toDb (toneLevel (out, kFs, f, sec (0.4, kFs), sec (1.4, kFs)) / toneLevel (in, kFs, f, sec (0.4, kFs), sec (1.4, kFs)));
            INFO ("crossover at " << x1 << " Hz: " << level << " dB at " << f << " Hz");
            CHECK (std::abs (level) < 0.5);
        }
    }
}

namespace
{
const ParamMap kTexture = with (kPlain, { { "m_size", 40.0f }, { "tm_on", 1.0f }, { "tm_mix", 100.0f }, { "tm_blur", 0.0f }, { "tm_grain_amt", 0.0f }, { "tm_res_amt", 0.0f } });
const ParamMap kBlur = with (kTexture, { { "tm_blur", 100.0f } });
const ParamMap kCloud = with (kTexture, { { "tm_grain_amt", 100.0f }, { "tm_grain_dens", 40.0f }, { "tm_grain_size", 120.0f }, { "tm_grain_rev", 0.0f }, { "tm_grain_pan", 0.0f } });

// How much the level (over 25 ms) moves: standard deviation in dB.
double flutterDb (const Stereo& b, double from, double to)
{
    std::vector<double> v;
    const int step = sec (0.025, kFs);
    for (int at = sec (from, kFs); at + step < sec (to, kFs); at += step)
        v.push_back (toDb (rmsCh (b, 0, at, step)));
    double mean = 0.0, sum = 0.0;
    for (double x : v)
        mean += x / (double) v.size();
    for (double x : v)
        sum += (x - mean) * (x - mean) / (double) v.size();
    return std::sqrt (sum);
}
double toneCh (const Stereo& b, int ch, double f, double from, double len)
{
    Stereo one (2, b.getNumSamples());
    for (int c = 0; c < 2; ++c)
        one.copyFrom (c, 0, b, ch, 0, b.getNumSamples());
    return toDb (toneLevel (one, kFs, f, sec (from, kFs), sec (len, kFs)));
}
// 440 Hz on the left, 660 Hz on the right.
Stereo leftAndRight (double seconds)
{
    auto a = sine (kFs, seconds, 440.0, 0.25f), b = sine (kFs, seconds, 660.0, 0.25f);
    a.clear (1, 0, a.getNumSamples());
    b.clear (0, 0, b.getNumSamples());
    return mixSum (a, b);
}
} // namespace

TEST_CASE ("Blur and freeze: held notes stand still, places are kept", "[quality][texture]")
{
    for (float mode : { 0.0f, 1.0f })
        for (float window : { 1.0f, 2.0f, 4.0f })
        {
            const auto p = with (kBlur, { { "tm_mode", mode }, { "tm_window", window } });
            INFO ("mode " << mode << ", window " << window);
            const auto in = sine (kFs, 8.0, 220.0, 0.25f);
            const auto tone = renderWith (p, in, { kFs, 256 });
            const double flutter = flutterDb (tone, 4.0, 7.5);
            INFO ("flutter " << flutter << " dB");
            CHECK (flutter < 1.0);
            CHECK (monoLossDb (tone, sec (4.0, kFs), sec (3.0, kFs)) < 3.5);

            const auto places = renderWith (p, leftAndRight (8.0), { kFs, 256 });
            CHECK (toneCh (places, 0, 440.0, 4.0, 3.0) - toneCh (places, 1, 440.0, 4.0, 3.0) > 30.0);
            CHECK (toneCh (places, 1, 660.0, 4.0, 3.0) - toneCh (places, 0, 660.0, 4.0, 3.0) > 30.0);

            // Freeze in the middle of the note, which then stops.
            RenderOptions o { kFs, 256 };
            o.onBlock = [] (ColossusAudioProcessor& proc, int start) {
                if (start >= sec (4.0, kFs) && start < sec (4.0, kFs) + 256)
                    setParam (proc, "tm_freeze", 1.0f);
            };
            auto gone = in;
            gone.clear (sec (4.6, kFs), gone.getNumSamples() - sec (4.6, kFs));
            ColossusAudioProcessor proc;
            setParams (proc, p);
            const auto frozen = render (proc, gone, o);
            const double still = flutterDb (frozen, 5.5, 7.5);
            INFO ("flutter frozen " << still << " dB");
            CHECK (still < 1.0);
            CHECK (std::abs (toDb (rmsCh (frozen, 0, sec (6.0, kFs), sec (1.0, kFs)) / rmsCh (tone, 0, sec (6.0, kFs), sec (1.0, kFs)))) < 1.5);
        }
}

TEST_CASE ("Blur: a new chord comes up at once, not over a whole window", "[quality][texture]")
{
    auto in = mixSum (sine (kFs, 6.0, 220.0, 0.15f), mixSum (sine (kFs, 6.0, 277.2, 0.12f), sine (kFs, 6.0, 329.6, 0.1f)));
    in.clear (0, sec (2.0, kFs));
    const double limit[] { 0.0, 0.0, 0.17, 0.0, 0.60 };
    for (int window : { 2, 4 })
    {
        const auto out = renderWith (with (kBlur, { { "tm_window", (float) window } }), in, { kFs, 256 });
        const double settled = toDb (rmsCh (out, 0, sec (4.5, kFs), sec (1.0, kFs)));
        const int step = sec (0.005, kFs);
        int at = sec (2.0, kFs);
        while (at + 2 * step < out.getNumSamples() && toDb (rmsCh (out, 0, at, 2 * step)) < settled - 4.0)
            at += step;
        const double after = at / kFs - 2.0;
        INFO ("window " << window << ": " << 1000.0 * after << " ms");
        CHECK (after < limit[window]);
    }
}

TEST_CASE ("Grains: no aliasing, places kept, held notes steady", "[quality][texture]")
{
    // 15 kHz a fifth up would be 22.5 kHz, 14 kHz an octave up is beyond the top.
    const double reference = toDb (rmsCh (renderWith (with (kCloud, { { "tm_grain_pitch", 12.0f } }), sine (kFs, 4.0, 5000.0, 0.25f), { kFs, 256 }), 0, sec (2.0, kFs), sec (1.5, kFs)));
    const double beyond = toDb (rmsCh (renderWith (with (kCloud, { { "tm_grain_pitch", 12.0f } }), sine (kFs, 4.0, 14000.0, 0.25f), { kFs, 256 }), 0, sec (2.0, kFs), sec (1.5, kFs)));
    INFO ("folded back: " << beyond - reference << " dB");
    CHECK (beyond - reference < -30.0);

    const auto places = renderWith (kCloud, leftAndRight (5.0), { kFs, 256 });
    CHECK (toneCh (places, 0, 440.0, 2.5, 2.0) - toneCh (places, 1, 440.0, 2.5, 2.0) > 30.0);
    CHECK (toneCh (places, 1, 660.0, 2.5, 2.0) - toneCh (places, 0, 660.0, 2.5, 2.0) > 30.0);

    const double flutter = flutterDb (renderWith (kCloud, sine (kFs, 8.0, 220.0, 0.25f), { kFs, 256 }), 3.0, 7.5);
    INFO ("flutter " << flutter << " dB");
    CHECK (flutter < 1.5);
}

TEST_CASE ("Grains: attacks stay crisp", "[quality][texture]")
{
    // Dying bursts of noise.  After each start in the cloud: the first 12 ms
    // against the first 60 ms.  (The bursts themselves: 2.6 dB.)
    const auto noise = pinkNoise (kFs, 6.0, 0.15f, 4);
    auto in = makeBuffer (6.0, kFs);
    for (int hit = 0; hit < 12; ++hit)
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < sec (0.2, kFs); ++i)
                in.setSample (ch, sec (0.5 * hit + 0.1, kFs) + i, noise.getSample (ch, sec (0.5 * hit, kFs) + i) * std::exp (-(float) i / 2400.0f));
    const auto out = renderWith (with (kCloud, { { "tm_grain_dens", 18.0f }, { "tm_grain_size", 250.0f } }), in, { kFs, 256 });
    const int s = sec (0.002, kFs);
    double sum = 0.0;
    int starts = 0;
    for (int at = sec (1.0, kFs); at + 40 * s < out.getNumSamples(); at += s)
    {
        const double now = rmsCh (out, 0, at + s, 2 * s);
        if (now < 0.01 || now < 4.0 * rmsCh (out, 0, at - s, s))
            continue;
        sum += toDb (rmsCh (out, 0, at + s, 6 * s) / rmsCh (out, 0, at + s, 30 * s));
        ++starts;
        at += 40 * s;
    }
    INFO (starts << " starts, on average " << sum / std::max (1, starts) << " dB over what follows");
    CHECK (starts >= 10);
    CHECK (sum / std::max (1, starts) > 1.8);
}

TEST_CASE ("Reverb: less High Decay never sounds brighter", "[quality][reverb]")
{
    const auto in = pinkNoise (kFs, 5.0, 0.05f, 9);
    for (float algo : { 0.0f, 1.0f })
    {
        double before = -200.0;
        for (float decay : { 0.2f, 0.5f, 1.0f })
        {
            const auto out = renderWith (with (kSpace, { { "s_algo", algo }, { "s_hi_mult", decay }, { "s_decay", 3.0f } }), in, { kFs, 256 });
            const auto lows = lowPassed (out, kFs, 4000.0);
            auto highs = out;
            for (int ch = 0; ch < 2; ++ch)
                highs.addFrom (ch, 0, lows, ch, 0, lows.getNumSamples(), -1.0f);
            const double tone = toDb (rmsCh (highs, 0, sec (2.0, kFs), sec (2.5, kFs)) / rmsCh (lows, 0, sec (2.0, kFs), sec (2.5, kFs)));
            INFO ("algorithm " << algo << ", High Decay " << decay << ": highs against lows " << tone << " dB (before " << before << ")");
            CHECK (tone > before - 0.4);
            before = tone;
        }
    }
}
