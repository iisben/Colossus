#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"
#include "DSP/Space/ConvolutionReverb.h"
#include "DSP/Space/IRLibrary.h"

using namespace testutil;
using colossus::ConvolutionReverb;

namespace
{
int sec (double s, double fs) { return (int) (s * fs); }

// Runs a ConvolutionReverb over `in` in host-sized calls (<= 32 per call).
Stereo runConv (ConvolutionReverb& c, const Stereo& in, int call)
{
    Stereo out (2, in.getNumSamples());
    for (int pos = 0; pos < in.getNumSamples();)
    {
        const int n = std::min ({ call, 32, in.getNumSamples() - pos });
        c.process (in.getReadPointer (0, pos), in.getReadPointer (1, pos), out.getWritePointer (0, pos), out.getWritePointer (1, pos), n);
        pos += n;
    }
    return out;
}

juce::AudioBuffer<float> randomIr (double fs, double seconds, unsigned seed)
{
    juce::AudioBuffer<float> ir (2, sec (seconds, fs));
    std::mt19937 rng (seed);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < ir.getNumSamples(); ++i)
            ir.setSample (ch, i, nd (rng) * std::exp (-3.0f * (float) i / (float) ir.getNumSamples()));
    return ir;
}
} // namespace

TEST_CASE ("Partitioned convolution equals direct convolution, any call size", "[conv]")
{
    const double fs = 48000.0;
    auto ir = randomIr (fs, 0.4, 3);
    auto in = pinkNoise (fs, 0.6, 0.2f, 4);
    double e = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < ir.getNumSamples(); ++i)
            e += (double) ir.getSample (ch, i) * ir.getSample (ch, i);
    const double g = 1.0 / std::sqrt (0.5 * e);

    ConvolutionReverb c;
    c.prepare (fs);
    c.installNow (ConvolutionReverb::buildKernel (ir, fs, fs));
    auto ref = runConv (c, in, 32);
    // Direct form for a window of outputs.
    double err = 0.0, sig = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int n = sec (0.45, fs); n < sec (0.5, fs); ++n)
        {
            double y = 0.0;
            const int t = n;
            for (int m = 0; m < ir.getNumSamples() && m <= t; ++m)
                y += (double) ir.getSample (ch, m) * in.getSample (ch, t - m);
            y *= g;
            err += (y - ref.getSample (ch, n)) * (y - ref.getSample (ch, n));
            sig += y * y;
        }
    INFO ("error " << 10.0 * std::log10 (err / sig) << " dB");
    CHECK (10.0 * std::log10 (err / sig) < -80.0);

    for (int call : { 1, 7, 29 })
    {
        c.reset();
        auto out = runConv (c, in, call);
        float md = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < out.getNumSamples(); ++i)
                md = std::max (md, std::abs (out.getSample (ch, i) - ref.getSample (ch, i)));
        INFO ("call " << call << " max diff " << md);
        CHECK (md == 0.0f);
    }
}

TEST_CASE ("Convolution kernel swap cross-fades and retires the old kernel", "[conv]")
{
    const double fs = 48000.0;
    ConvolutionReverb c;
    c.prepare (fs);
    c.installNow (ConvolutionReverb::buildKernel (randomIr (fs, 1.0, 5), fs, fs));
    auto in = sine (fs, 3.0, 200.0, 0.3f);
    Stereo out (2, in.getNumSamples());
    for (int pos = 0; pos < in.getNumSamples(); pos += 32)
    {
        if (pos == sec (1.5, fs) - (sec (1.5, fs) % 32))
            c.submit (ConvolutionReverb::buildKernel (randomIr (fs, 2.0, 6), fs, fs));
        c.process (in.getReadPointer (0, pos), in.getReadPointer (1, pos), out.getWritePointer (0, pos), out.getWritePointer (1, pos), 32);
    }
    c.collectGarbage();
    REQUIRE (allFinite (out));
    float stepBefore = 0.0f, stepAround = 0.0f;
    for (int i = sec (1.0, fs); i < sec (2.2, fs); ++i)
    {
        const float d = std::abs (out.getSample (0, i) - out.getSample (0, i - 1));
        (i < sec (1.45, fs) ? stepBefore : stepAround) = std::max (i < sec (1.45, fs) ? stepBefore : stepAround, d);
    }
    INFO ("max step before " << stepBefore << ", around the swap " << stepAround);
    CHECK (stepAround < 2.0f * stepBefore);
    CHECK (std::abs (c.getSeconds() - 2.0f) < 0.05f);
}

TEST_CASE ("A new kernel counts from the first sample of a start", "[conv]")
{
    const double fs = 48000.0;
    const auto older = randomIr (fs, 0.5, 7), newer = randomIr (fs, 0.8, 8);
    const auto in = pinkNoise (fs, 0.3, 0.2f, 9);
    ConvolutionReverb c;
    c.prepare (fs);
    c.installNow (ConvolutionReverb::buildKernel (newer, fs, fs));
    const auto expected = runConv (c, in, 32);
    auto same = [&] {
        const auto out = runConv (c, in, 32);
        float md = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < out.getNumSamples(); ++i)
                md = std::max (md, std::abs (out.getSample (ch, i) - expected.getSample (ch, i)));
        return md == 0.0f;
    };
    // Handed over while nothing plays: in place after the reset, no cross-fade.
    c.installNow (ConvolutionReverb::buildKernel (older, fs, fs));
    c.submit (ConvolutionReverb::buildKernel (newer, fs, fs));
    c.reset();
    CHECK (std::abs (c.getSeconds() - 0.8f) < 0.01f);
    CHECK (same());
    // The same in the middle of a change: the old one still warming or fading
    // in, with and without the new one waiting behind it.
    for (double blocks : { 1.2, 2.2 })
        for (bool behind : { false, true })
        {
            INFO (blocks << " blocks after the change" << (behind ? ", one more waiting" : ""));
            c.collectGarbage();
            c.installNow (ConvolutionReverb::buildKernel (older, fs, fs));
            c.submit (ConvolutionReverb::buildKernel (behind ? older : newer, fs, fs));
            runConv (c, pinkNoise (fs, blocks * c.getBlockSize() / fs, 0.2f, 10), 32);
            if (behind)
                c.submit (ConvolutionReverb::buildKernel (newer, fs, fs));
            c.reset();
            CHECK (same());
        }
    // The one installed last wins over an older one that still waits.
    c.submit (ConvolutionReverb::buildKernel (older, fs, fs));
    c.installNow (ConvolutionReverb::buildKernel (newer, fs, fs));
    CHECK (same());
}

TEST_CASE ("Factory impulse responses are embedded and decode", "[conv]")
{
    for (int i = 0; i < colossus::IRLibrary::kNumChoices; ++i)
    {
        if (! colossus::IRLibrary::isFactory (i))
            continue;
        juce::AudioBuffer<float> ir;
        double rate = 0.0;
        INFO (colossus::IRLibrary::factoryName (i));
        REQUIRE (colossus::IRLibrary::loadFactory (i, ir, rate));
        CHECK (rate == 48000.0);
        CHECK (ir.getNumChannels() == 4);
        CHECK (ir.getNumSamples() > sec (colossus::IRLibrary::isRecorded (i) ? 1.5 : 4.0, rate));
    }
    // Sessions store the number: what existed keeps its place, and the list and the library agree.
    ColossusAudioProcessor p;
    auto* list = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("c_ir"));
    REQUIRE (list != nullptr);
    REQUIRE (list->choices.size() == colossus::IRLibrary::kNumChoices);
    CHECK (list->choices[4] == "Void");
    CHECK (colossus::IRLibrary::kUserIndex == 5);
    for (int i = 0; i < list->choices.size(); ++i)
        CHECK (list->choices[i] == colossus::IRLibrary::factoryName (i));
}

TEST_CASE ("Recorded spaces: no noise under the tail, balanced, and safe in mono", "[conv][quality]")
{
    for (int i = 0; i < colossus::IRLibrary::kNumChoices; ++i)
    {
        if (! colossus::IRLibrary::isRecorded (i))
            continue;
        juce::AudioBuffer<float> ir;
        double fs = 0.0;
        REQUIRE (colossus::IRLibrary::loadFactory (i, ir, fs));
        const int n = ir.getNumSamples();
        auto level = [&] (int from, int count, double hz) {   // above hz, all paths, dB
            double e = 0.0;
            for (int c = 0; c < 4; ++c)
            {
                double low = 0.0;
                const double a = std::exp (-juce::MathConstants<double>::twoPi * hz / fs);
                for (int k = std::max (0, from - 2000); k < from + count; ++k)
                {
                    const double x = ir.getSample (c, k);
                    low = x + a * (low - x);
                    if (k >= from)
                        e += (x - low) * (x - low);
                }
            }
            return 10.0 * std::log10 (e / count + 1e-20);
        };
        // Recording noise would stop the highs from falling.
        const int w = sec (0.1, fs);
        const double start = level (sec (0.01, fs), w, 6000.0), late = level (4 * n / 5, w, 6000.0);
        // Both inputs, both outputs.
        double e[4], lr = 0.0, l2 = 0.0, r2 = 0.0;
        for (int c = 0; c < 4; ++c)
        {
            e[c] = 0.0;
            for (int k = 0; k < n; ++k)
                e[c] += (double) ir.getSample (c, k) * ir.getSample (c, k);
        }
        for (int k = 0; k < n; ++k)   // a mono sound: the sides must not cancel
        {
            const double l = (double) ir.getSample (0, k) + ir.getSample (2, k), r = (double) ir.getSample (1, k) + ir.getSample (3, k);
            lr += l * r;
            l2 += l * l;
            r2 += r * r;
        }
        const double outputs = 10.0 * std::log10 ((e[0] + e[2]) / (e[1] + e[3])), inputs = 10.0 * std::log10 ((e[0] + e[1]) / (e[2] + e[3]));
        INFO (colossus::IRLibrary::factoryName (i) << ": highs " << start << " dB, near the end " << late << "; left/right " << outputs << ", inputs " << inputs
                                                   << " dB; correlation " << lr / std::sqrt (l2 * r2));
        CHECK (late < start - 55.0);
        CHECK (std::abs (outputs) < 0.3);
        CHECK (std::abs (inputs) < 0.5);
        CHECK (lr / std::sqrt (l2 * r2) > 0.0);
        CHECK (e[0] > e[1]);
        CHECK (e[3] > e[2]);
    }
}

TEST_CASE ("SPACE convolution: each factory space rings, decays and keeps latency", "[conv]")
{
    const double fs = 48000.0;
    auto in = impulse (fs, 8.0, 0.5f, 0.1);
    const double expectRt[colossus::IRLibrary::kNumChoices] = { 5.1, 6.7, 3.3, 3.1, 8.1, 0.0, 2.7, 1.2, 1.4, 3.4 };   // broadband EDC of the IRs
    int lat0 = -1;
    for (int irIdx = 0; irIdx < colossus::IRLibrary::kNumChoices; ++irIdx)
    {
        if (! colossus::IRLibrary::isFactory (irIdx))
            continue;
        ParamMap m { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 1 }, { "d_on", 0 },
                     { "sf_on", 0 }, { "s_mix", 100 }, { "s_er_level", 0 }, { "c_on", 1 }, { "c_level", 100 },
                     { "c_ir", (float) irIdx }, { "s_decay", 0.2f } };
        ColossusAudioProcessor p;
        setParams (p, m);
        auto out = render (p, in, { fs, 256 });
        if (lat0 < 0)
            lat0 = p.getLatencySamples();
        CHECK (p.getLatencySamples() == lat0);
        REQUIRE (allFinite (out));
        // Schroeder decay of the output after the impulse.
        std::vector<double> e ((size_t) out.getNumSamples(), 0.0);
        double acc = 0.0;
        for (int i = out.getNumSamples() - 1; i >= 0; --i)
        {
            acc += (double) out.getSample (0, i) * out.getSample (0, i) + (double) out.getSample (1, i) * out.getSample (1, i);
            e[(size_t) i] = acc;
        }
        const int start = sec (0.1, fs);
        auto when = [&] (double db) {
            for (int i = start; i < out.getNumSamples(); ++i)
                if (10.0 * std::log10 (e[(size_t) i] / e[(size_t) start] + 1e-30) < db)
                    return (double) (i - start) / fs;
            return 99.0;
        };
        const double rt = 2.0 * (when (-35.0) - when (-5.0));
        INFO (colossus::IRLibrary::factoryName (irIdx) << ": RT60 " << rt << " s, corr " << correlation (out, sec (0.3, fs), sec (1.0, fs)));
        CHECK (rt > 0.75 * expectRt[irIdx]);
        CHECK (rt < 1.3 * expectRt[irIdx]);
        // (Of the shelter only the lows are left by then, and they are the same on both sides of a narrow tunnel.)
        CHECK (std::abs (correlation (out, sec (0.3, fs), sec (1.0, fs))) < (irIdx == 9 ? 0.8 : 0.5));
    }
    ParamMap off { { "s_on", 1 }, { "c_on", 0 } };
    ColossusAudioProcessor p;
    setParams (p, off);
    render (p, in, { fs, 256 });
    CHECK (p.getLatencySamples() == lat0);
}

TEST_CASE ("SPACE convolution at 96 kHz and with a user impulse file", "[conv]")
{
    {
        const double fs = 96000.0;
        ParamMap m { { "s_on", 1 }, { "sf_on", 0 }, { "s_mix", 100 }, { "c_on", 1 }, { "c_level", 100 }, { "c_ir", 4 } };
        auto out = renderWith (m, impulse (fs, 3.0, 0.5f, 0.1), { fs, 512 });
        REQUIRE (allFinite (out));
        CHECK (rms (out, sec (1.0, fs), sec (0.5, fs)) > 1.0e-4);
    }
    // User IR: a single tap 2000 samples in (left), 3000 (right).
    const double fs = 48000.0;
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("colossus_test_ir.wav");
    {
        juce::AudioBuffer<float> ir (2, 4000);
        ir.clear();
        ir.setSample (0, 2000, 0.5f);
        ir.setSample (1, 3000, 0.5f);
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (file);
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions {}.withSampleRate (fs).withNumChannels (2).withBitsPerSample (24));
        REQUIRE (w != nullptr);
        w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
    }
    ParamMap m { { "w_on", 0 }, { "t_on", 0 }, { "l_on", 0 }, { "wd_on", 0 }, { "s_on", 1 }, { "d_on", 0 }, { "sf_on", 0 },
                 { "s_mix", 100 }, { "s_er_level", 0 }, { "c_on", 1 }, { "c_level", 100 }, { "s_predelay", 20 }, { "s_distance", 0 }, { "s_decay", 0.1f }, { "m_size", 40 } };
    ColossusAudioProcessor p;
    setParams (p, m);
    p.setUserImpulse (file);
    CHECK (p.getUserImpulseName() == "colossus_test_ir");
    auto in = impulse (fs, 1.0, 0.5f, 0.1);
    auto out = render (p, in, { fs, 256 });
    const int base = sec (0.1, fs) + p.getLatencySamples() + sec (0.02, fs);
    const int pkL = argMaxAbs (out, 0), pkR = argMaxAbs (out, 1);
    INFO ("peaks at " << pkL - base << " / " << pkR - base << " samples after the pre-delayed impulse");
    CHECK (std::abs (pkL - (base + 2000)) <= 2);
    CHECK (std::abs (pkR - (base + 3000)) <= 2);
    file.deleteFile();
}

TEST_CASE ("True stereo: four paths, each to its own side, no delay", "[conv][quality]")
{
    // One tap per path: L-L at 0, L-R at 700, R-L at 1500, R-R at 40.
    const double fs = 48000.0;
    juce::AudioBuffer<float> ir (4, 3000);
    ir.clear();
    const int at[4] = { 0, 700, 1500, 40 };
    for (int c = 0; c < 4; ++c)
        ir.setSample (c, at[c], 0.5f);
    ConvolutionReverb conv;
    conv.prepare (fs);
    conv.installNow (ConvolutionReverb::buildKernel (ir, fs, fs));
    for (int side = 0; side < 2; ++side)
    {
        conv.reset();
        auto in = makeBuffer (0.1, fs);
        in.setSample (side, 100, 1.0f);
        const auto out = runConv (conv, in, 32);
        for (int ch = 0; ch < 2; ++ch)
        {
            INFO ("input " << side << ", output " << ch);
            CHECK (argMaxAbs (out, ch) == 100 + at[2 * side + ch]);
        }
    }
}

TEST_CASE ("Impulses keep their highs when they are resampled", "[conv][quality]")
{
    // A 44.1 kHz file in a 48 kHz session and the other way round: the spectrum
    // of a click stays flat up to 18 kHz and nothing appears above its end.
    for (auto [from, to] : { std::pair { 44100.0, 48000.0 }, { 48000.0, 44100.0 }, { 48000.0, 96000.0 }, { 96000.0, 48000.0 } })
    {
        juce::AudioBuffer<float> ir (2, 4096);
        ir.clear();
        ir.setSample (0, 400, 1.0f);
        ir.setSample (1, 400, 1.0f);
        const auto k = ConvolutionReverb::buildKernel (ir, from, to);
        std::vector<float> w (1 << 14, 0.0f);
        const int size = 1 << 13;
        std::copy (k->head[0].begin(), k->head[0].end(), w.begin());
        juce::dsp::FFT fft (13);
        std::vector<float> spec (2 * (size_t) size, 0.0f);
        std::copy (w.begin(), w.begin() + size, spec.begin());
        fft.performFrequencyOnlyForwardTransform (spec.data());
        auto level = [&] (double f) { return toDb (spec[(size_t) (f / to * size)]); };
        INFO (from << " -> " << to << ": 10 kHz " << level (10000.0) - level (1000.0) << " dB, 18 kHz " << level (18000.0) - level (1000.0) << " dB");
        CHECK (std::abs (level (10000.0) - level (1000.0)) < 0.1);
        CHECK (std::abs (level (18000.0) - level (1000.0)) < 0.5);
        if (to > 1.5 * from)
            CHECK (level (0.5 * from + 3000.0) - level (1000.0) < -60.0);
    }
}
