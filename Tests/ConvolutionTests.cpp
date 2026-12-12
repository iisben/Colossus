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
    const int B = c.getLatency();
    auto ref = runConv (c, in, 32);
    // Direct form for a window of outputs.
    double err = 0.0, sig = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int n = sec (0.45, fs); n < sec (0.5, fs); ++n)
        {
            double y = 0.0;
            const int t = n - B;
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
            runConv (c, pinkNoise (fs, blocks * c.getLatency() / fs, 0.2f, 10), 32);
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
    for (int i = 0; i < colossus::IRLibrary::kNumFactory; ++i)
    {
        juce::AudioBuffer<float> ir;
        double rate = 0.0;
        INFO (colossus::IRLibrary::factoryName (i));
        REQUIRE (colossus::IRLibrary::loadFactory (i, ir, rate));
        CHECK (rate == 48000.0);
        CHECK (ir.getNumChannels() == 2);
        CHECK (ir.getNumSamples() > sec (4.0, rate));
    }
}

TEST_CASE ("SPACE convolution: each factory space rings, decays and keeps latency", "[conv]")
{
    const double fs = 48000.0;
    auto in = impulse (fs, 8.0, 0.5f, 0.1);
    const double expectRt[5] = { 4.4, 4.8, 3.8, 3.3, 7.9 };   // broadband EDC of the generated IRs
    int lat0 = -1;
    for (int irIdx = 0; irIdx < 5; ++irIdx)
    {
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
        CHECK (std::abs (correlation (out, sec (0.3, fs), sec (1.0, fs))) < 0.5);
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
