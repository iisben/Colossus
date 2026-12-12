#pragma once

// Offline-render helpers shared by every test: signal generators, a renderer
// that drives the real ColossusAudioProcessor, and objective measurements.

#include <cmath>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Params/ParamDefs.h"

namespace testutil
{
using Stereo = juce::AudioBuffer<float>;
constexpr double kPi = 3.14159265358979323846;

// ------------------------------------------------------------------ signals
inline Stereo makeBuffer (double seconds, double fs)
{
    Stereo b (2, (int) std::lround (seconds * fs));
    b.clear();
    return b;
}

inline Stereo impulse (double fs, double total = 4.0, float amp = 0.5f, double at = 0.1)
{
    auto b = makeBuffer (total, fs);
    const int i = (int) (at * fs);
    b.setSample (0, i, amp);
    b.setSample (1, i, amp);
    return b;
}

inline Stereo sineSweep (double fs, double seconds = 3.0, float amp = 0.5f, double f0 = 20.0, double f1 = 20000.0)
{
    auto b = makeBuffer (seconds, fs);
    const double k = std::log (f1 / f0);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / fs;
        const double ph = 2.0 * kPi * f0 * seconds / k * (std::exp (t / seconds * k) - 1.0);
        const float v = amp * (float) std::sin (ph);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

inline Stereo sine (double fs, double seconds, double freq, float amp)
{
    auto b = makeBuffer (seconds, fs);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float v = amp * (float) std::sin (2.0 * kPi * freq * i / fs);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

// Pink-ish noise (Voss-McCartney style filter), decorrelated L/R.
inline Stereo pinkNoise (double fs, double seconds = 2.0, float rms = 0.12f, unsigned seed = 1)
{
    auto b = makeBuffer (seconds, fs);
    std::mt19937 rng (seed);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    for (int ch = 0; ch < 2; ++ch)
    {
        float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        double acc = 0;
        auto* d = b.getWritePointer (ch);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float w = nd (rng);
            b0 = 0.99886f * b0 + w * 0.0555179f;
            b1 = 0.99332f * b1 + w * 0.0750759f;
            b2 = 0.96900f * b2 + w * 0.1538520f;
            b3 = 0.86650f * b3 + w * 0.3104856f;
            b4 = 0.55000f * b4 + w * 0.5329522f;
            b5 = -0.7616f * b5 - w * 0.0168980f;
            d[i] = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f;
            b6 = w * 0.115926f;
            acc += d[i] * d[i];
        }
        const float g = rms / (float) std::sqrt (acc / b.getNumSamples() + 1e-12);
        juce::FloatVectorOperations::multiply (d, g, b.getNumSamples());
    }
    return b;
}

// Band-limited noise (white noise low-passed at ~fc) for null tests.
inline Stereo bandLimitedNoise (double fs, double seconds, float rms, double fc = 12000.0)
{
    auto b = makeBuffer (seconds, fs);
    std::mt19937 rng (7);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    juce::dsp::IIR::Coefficients<float>::Ptr c = juce::dsp::IIR::Coefficients<float>::makeLowPass (fs, fc, 0.707);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::dsp::IIR::Filter<float> f1, f2, f3;
        f1.coefficients = c; f2.coefficients = c; f3.coefficients = c;
        double acc = 0;
        auto* d = b.getWritePointer (ch);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            d[i] = f3.processSample (f2.processSample (f1.processSample (nd (rng))));
            acc += d[i] * d[i];
        }
        const float g = rms / (float) std::sqrt (acc / b.getNumSamples() + 1e-12);
        juce::FloatVectorOperations::multiply (d, g, b.getNumSamples());
    }
    return b;
}

// Synthesised drum loop (kick / snare / hats) at 120 BPM.
inline Stereo drumLoop (double fs, double seconds = 4.0)
{
    auto b = makeBuffer (seconds, fs);
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> ud (-1.0f, 1.0f);
    const double beat = 0.5;
    const int n = b.getNumSamples();
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        const double tb = std::fmod (t, beat);
        const int beatIdx = (int) (t / beat);
        float v = 0.0f;
        // kick on every beat
        {
            const double f = 45.0 + 75.0 * std::exp (-tb * 30.0);
            const double ph = 2.0 * kPi * (45.0 * tb + 75.0 / 30.0 * (1.0 - std::exp (-tb * 30.0)));
            (void) f;
            v += 0.8f * (float) (std::sin (ph) * std::exp (-tb * 7.0));
        }
        // snare on beats 2 and 4
        if (beatIdx % 2 == 1)
            v += (float) ((0.35 * ud (rng) + 0.3 * std::sin (2.0 * kPi * 190.0 * tb)) * std::exp (-tb * 18.0));
        // hats on eighths
        const double te = std::fmod (t, beat * 0.5);
        v += 0.12f * ud (rng) * (float) std::exp (-te * 90.0);
        b.setSample (0, i, 0.7f * v);
        b.setSample (1, i, 0.7f * v);
    }
    return b;
}

// Dark minor pad: detuned saws (A minor), slow attack, gentle low-pass, stereo.
inline Stereo pad (double fs, double seconds = 4.0, float level = 0.25f)
{
    auto b = makeBuffer (seconds, fs);
    const double freqs[] = { 110.0, 130.81, 164.81, 220.0 };
    const double detune[2] = { 0.998, 1.0025 };
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = b.getWritePointer (ch);
        double lp = 0.0;
        std::vector<double> ph (4, 0.13 * ch);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            double s = 0.0;
            for (int k = 0; k < 4; ++k)
            {
                ph[(size_t) k] += freqs[k] * detune[ch] / fs;
                ph[(size_t) k] -= std::floor (ph[(size_t) k]);
                s += 2.0 * ph[(size_t) k] - 1.0;
            }
            lp += 0.08 * (s - lp);
            const double t = i / fs;
            const double env = std::min (1.0, t / 0.6) * std::min (1.0, (seconds - t) / 0.4);
            d[i] = (float) (level * 0.5 * lp * env);
        }
    }
    return b;
}

// Vowel-like voice: glottal pulse train through three formant resonators.
inline Stereo voice (double fs, double seconds = 3.0, float level = 0.3f)
{
    auto b = makeBuffer (seconds, fs);
    juce::dsp::IIR::Filter<float> f1, f2, f3;
    f1.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (fs, 700.0, 6.0);
    f2.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (fs, 1220.0, 8.0);
    f3.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (fs, 2600.0, 10.0);
    double ph = 0.0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / fs;
        const double f0 = 165.0 * (1.0 + 0.01 * std::sin (2.0 * kPi * 5.0 * t));
        ph += f0 / fs;
        float src = 0.0f;
        if (ph >= 1.0) { ph -= 1.0; src = 1.0f; }
        const float v = f1.processSample (src) + 0.6f * f2.processSample (src) + 0.3f * f3.processSample (src);
        const double env = std::min (1.0, t / 0.05) * (std::fmod (t, 1.0) < 0.8 ? 1.0 : 0.0);
        b.setSample (0, i, (float) (level * 3.0 * v * env));
        b.setSample (1, i, (float) (level * 3.0 * v * env));
    }
    return b;
}

// Bass line: saw-ish sub bass with notes.
inline Stereo bassLine (double fs, double seconds = 4.0, float level = 0.4f)
{
    auto b = makeBuffer (seconds, fs);
    const double notes[] = { 55.0, 55.0, 65.41, 49.0 };
    double ph = 0.0, lp = 0.0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / fs;
        const double f = notes[(int) (t / 1.0) % 4];
        ph += f / fs;
        ph -= std::floor (ph);
        const double saw = 2.0 * ph - 1.0;
        lp += 0.02 * (saw - lp);
        const double env = std::min (1.0, std::fmod (t, 1.0) / 0.01) * std::exp (-std::fmod (t, 1.0) * 1.5);
        const float v = (float) (level * 1.6 * lp * env);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

inline Stereo concat (const Stereo& a, const Stereo& bb)
{
    Stereo out (2, a.getNumSamples() + bb.getNumSamples());
    for (int ch = 0; ch < 2; ++ch)
    {
        out.copyFrom (ch, 0, a, ch, 0, a.getNumSamples());
        out.copyFrom (ch, a.getNumSamples(), bb, ch, 0, bb.getNumSamples());
    }
    return out;
}

inline Stereo withSilence (const Stereo& a, double fs, double tailSeconds)
{
    return concat (a, makeBuffer (tailSeconds, fs));
}

inline Stereo mixSum (const Stereo& a, const Stereo& bb)
{
    Stereo out (a);
    for (int ch = 0; ch < 2; ++ch)
        out.addFrom (ch, 0, bb, ch, 0, std::min (a.getNumSamples(), bb.getNumSamples()));
    return out;
}

// ---------------------------------------------------------------- rendering
using ParamMap = std::map<std::string, float>;

inline void setParam (ColossusAudioProcessor& p, const std::string& key, float plainValue)
{
    auto* param = p.apvts.getParameter (key);
    if (param == nullptr)
    {
        FAIL ("unknown parameter " << key);
        return;
    }
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

inline void setParams (ColossusAudioProcessor& p, const ParamMap& m)
{
    for (const auto& [k, v] : m)
        setParam (p, k, v);
}

struct RenderOptions
{
    double fs = 48000.0;
    int block = 256;
    bool monoInput = false;
    // Called before every block with the block's first sample (automation).
    std::function<void (ColossusAudioProcessor&, int)> onBlock {};
};

// Prepares a processor (after parameters are set, so smoothers start settled)
// and renders the input in host-sized blocks.
inline Stereo render (ColossusAudioProcessor& p, const Stereo& input, const RenderOptions& o = {})
{
    p.setPlayConfigDetails (o.monoInput ? 1 : 2, 2, o.fs, o.block);
    p.prepareToPlay (o.fs, o.block);
    Stereo out (input);
    juce::MidiBuffer midi;
    const int n = input.getNumSamples();
    for (int pos = 0; pos < n; pos += o.block)
    {
        const int len = std::min (o.block, n - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
        if (o.monoInput)
            view.clear (1, 0, len);
        if (o.onBlock)
            o.onBlock (p, pos);
        p.processBlock (view, midi);
    }
    return out;
}

inline Stereo renderWith (const ParamMap& m, const Stereo& input, const RenderOptions& o = {})
{
    ColossusAudioProcessor p;
    setParams (p, m);
    return render (p, input, o);
}

// ------------------------------------------------------------- measurement
inline bool allFinite (const Stereo& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;
    return true;
}

inline float peak (const Stereo& b, int start = 0, int len = -1)
{
    if (len < 0) len = b.getNumSamples() - start;
    float p = 0.0f;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        p = std::max (p, b.getMagnitude (ch, start, len));
    return p;
}

inline double rms (const Stereo& b, int start = 0, int len = -1)
{
    if (len < 0) len = b.getNumSamples() - start;
    if (len <= 0) return 0.0;
    double acc = 0.0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = start; i < start + len; ++i)
            acc += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return std::sqrt (acc / (len * b.getNumChannels()));
}

// Hann-weighted mean: a low note cut off in mid-cycle at the ends is not DC.
inline double meanAbsDC (const Stereo& b, int start = 0)
{
    double worst = 0.0;
    const int len = b.getNumSamples() - start;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        double acc = 0.0;
        for (int i = start; i < b.getNumSamples(); ++i)
            acc += b.getSample (ch, i) * (1.0 - std::cos (2.0 * juce::MathConstants<double>::pi * (i - start + 0.5) / len));
        worst = std::max (worst, std::abs (acc / len));
    }
    return worst;
}

inline double toDb (double v) { return v > 1e-12 ? 20.0 * std::log10 (v) : -240.0; }

inline double correlation (const Stereo& b, int start = 0, int len = -1)
{
    if (len < 0) len = b.getNumSamples() - start;
    double lr = 0, ll = 0, rr = 0;
    for (int i = start; i < start + len; ++i)
    {
        const double l = b.getSample (0, i), r = b.getSample (1, i);
        lr += l * r; ll += l * l; rr += r * r;
    }
    return (ll > 0 && rr > 0) ? lr / std::sqrt (ll * rr) : 1.0;
}

// Level loss (dB, positive = quieter) when folding the stereo signal to mono
// ((L+R)/2 compared with the mean stereo channel power).
inline double monoLossDb (const Stereo& b, int start = 0, int len = -1)
{
    if (len < 0) len = b.getNumSamples() - start;
    double st = 0, mo = 0;
    for (int i = start; i < start + len; ++i)
    {
        const double l = b.getSample (0, i), r = b.getSample (1, i);
        st += 0.5 * (l * l + r * r);
        const double m = 0.5 * (l + r);
        mo += m * m;
    }
    return 10.0 * std::log10 ((st + 1e-20) / (mo + 1e-20));
}

// K-weighted loudness (LUFS-ish, ungated) over a range.
inline double loudness (const Stereo& b, double fs, int start = 0, int len = -1)
{
    if (len < 0) len = b.getNumSamples() - start;
    double acc = 0;
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::dsp::IIR::Filter<float> pre, rlb;
        pre.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (fs, 1681.97, 0.7071752, juce::Decibels::decibelsToGain (4.0f));
        rlb.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (fs, 38.135, 0.500327);
        for (int i = 0; i < start + len; ++i)
        {
            const float y = rlb.processSample (pre.processSample (b.getSample (ch, i)));
            if (i >= start)
                acc += (double) y * y;
        }
    }
    return -0.691 + 10.0 * std::log10 (acc / len + 1e-20);
}

// Low-passes a copy (for "bass correlation" checks).
inline Stereo lowPassed (const Stereo& b, double fs, double fc)
{
    Stereo out (b);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::dsp::IIR::Filter<float> f1, f2;
        f1.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (fs, fc, 0.707);
        f2.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (fs, fc, 0.707);
        auto* d = out.getWritePointer (ch);
        for (int i = 0; i < out.getNumSamples(); ++i)
            d[i] = f2.processSample (f1.processSample (d[i]));
    }
    return out;
}

// RT60 from a (stereo) impulse response via Schroeder backward integration,
// using the -5..-25 dB range (T20) extrapolated to 60 dB.
inline double rt60 (const Stereo& ir, double fs, int start = 0)
{
    const int n = ir.getNumSamples() - start;
    std::vector<double> e ((size_t) n);
    double acc = 0;
    for (int i = n - 1; i >= 0; --i)
    {
        const double l = ir.getSample (0, start + i), r = ir.getSample (1, start + i);
        acc += l * l + r * r;
        e[(size_t) i] = acc;
    }
    if (acc <= 0) return 0.0;
    const double e0 = e[0];
    int i5 = -1, i25 = -1;
    for (int i = 0; i < n; ++i)
    {
        const double db = 10.0 * std::log10 (e[(size_t) i] / e0 + 1e-30);
        if (i5 < 0 && db <= -5.0) i5 = i;
        if (i25 < 0 && db <= -25.0) { i25 = i; break; }
    }
    if (i5 < 0 || i25 < 0) return (double) n / fs * 3.0; // did not decay enough
    return 3.0 * (i25 - i5) / fs;
}

// First index after which the signal stays below `db` dBFS.
// Goertzel magnitude of one frequency (both channels), normalised by length.
inline double toneLevel (const Stereo& b, double fs, double freq, int start, int len)
{
    const double coeff = 2.0 * std::cos (2.0 * juce::MathConstants<double>::pi * freq / fs);
    double total = 0.0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        double s1 = 0.0, s2 = 0.0;
        const float* x = b.getReadPointer (ch);
        for (int i = start; i < start + len; ++i)
        {
            const double s0 = x[i] + coeff * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        total += s1 * s1 + s2 * s2 - coeff * s1 * s2;
    }
    return std::sqrt (std::max (0.0, total)) / len;
}

inline int settleIndex (const Stereo& b, double db)
{
    const float thr = (float) std::pow (10.0, db / 20.0);
    for (int i = b.getNumSamples() - 1; i >= 0; --i)
        if (std::abs (b.getSample (0, i)) > thr || std::abs (b.getSample (1, i)) > thr)
            return i + 1;
    return 0;
}

inline int argMaxAbs (const Stereo& b, int ch)
{
    int best = 0;
    float bv = -1.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
        if (std::abs (b.getSample (ch, i)) > bv) { bv = std::abs (b.getSample (ch, i)); best = i; }
    return best;
}
} // namespace testutil
