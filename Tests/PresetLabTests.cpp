// Preset lab: renders factory presets on material that fits their category
// and prints objective numbers a sound designer checks by ear (hidden tag,
// run on demand):
//
//   ColossusTests "[.presetlab]"                     every factory preset
//   COLOSSUS_LAB=Abyss,Tide ColossusTests "[.presetlab]"  names containing "Abyss" or "Tide"
//   COLOSSUS_LAB=#48 ColossusTests "[.presetlab]"    factory index 48 onwards
//   COLOSSUS_LAB_SRC=Drums ...                         every preset on the Drums
//                                                      material (robustness)
//
// Columns: loudness change (auto-gain residual), peak into the soft clip /
// limiter and the deepest limiter gain reduction, mono fold-down loss, stereo
// correlation (all / below 120 Hz), side-to-mid ratio, tonal change per band
// relative to the overall change (sub <60, low 60-150, low-mid 150-400, mid
// 400-1k, upper-mid 1-3k, presence 3-7k, air 7-16k), RT60 from an impulse,
// time for the musical tail to fall 60 dB, direct-to-reverb ratio, movement
// (spread of the 50 ms loudness, output minus input: pulses, wobbles) and CPU (%
// of one core at 48 kHz / 128; indicative only, presets render in parallel:
// scripts/bench.sh is the measurement).

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "TestHelpers.h"
#include "Presets/FactoryPresets.h"

using namespace testutil;

namespace
{
constexpr double kFs = 48000.0;
constexpr int kBlock = 128;

// Plucked strings (Karplus-Strong): an E minor add9 arpeggio over a power
// chord strum, lightly driven, as a stand-in for a guitar part.
Stereo guitar (double fs, double seconds)
{
    auto b = makeBuffer (seconds, fs);
    struct Pluck
    {
        double at, freq, amp;
    };
    std::vector<Pluck> plucks;
    const double arp[] = { 82.41, 123.47, 196.0, 293.66, 369.99, 293.66, 196.0, 123.47 };
    for (int k = 0; k < (int) (seconds / 0.25); ++k)
        plucks.push_back ({ k * 0.25, arp[k % 8], 0.5 });
    for (double t = 0.0; t < seconds - 0.5; t += 2.0)
        for (double f : { 82.41, 123.47, 164.81 })
            plucks.push_back ({ t + 0.004 * (f / 82.41), f, 0.45 });
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> ud (-1.0, 1.0);
    std::vector<double> mix ((size_t) b.getNumSamples(), 0.0);
    for (const auto& p : plucks)
    {
        const int len = (int) (fs / p.freq);
        std::vector<double> line ((size_t) len);
        for (auto& v : line)
            v = ud (rng) * p.amp;
        const int start = (int) (p.at * fs);
        double prev = 0.0;
        for (int i = start, k = 0; i < b.getNumSamples() && i < start + (int) (2.5 * fs); ++i, ++k)
        {
            const size_t idx = (size_t) (k % len);
            const double y = line[idx];
            line[idx] = 0.996 * 0.5 * (y + prev);
            prev = y;
            mix[(size_t) i] += y;
        }
    }
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float v = (float) (0.3 * std::tanh (1.8 * mix[(size_t) i]));
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

// Two trailer hits: a pitched-down drum (120 -> 40 Hz) with a noise crack and
// a low brass-like stab under it, two seconds apart.
Stereo hits (double fs, double seconds)
{
    auto b = makeBuffer (seconds, fs);
    std::mt19937 rng (9);
    std::uniform_real_distribution<float> ud (-1.0f, 1.0f);
    for (double at : { 0.1, 2.1 })
    {
        double ph = 0.0, saw = 0.0, lp = 0.0;
        const int start = (int) (at * fs);
        for (int i = start; i < std::min (b.getNumSamples(), start + (int) (1.6 * fs)); ++i)
        {
            const double t = (i - start) / fs;
            const double f = 40.0 + 80.0 * std::exp (-t * 12.0);
            ph += f / fs;
            const double drum = std::sin (2.0 * kPi * ph) * std::exp (-t * 3.5);
            const double crack = ud (rng) * std::exp (-t * 25.0);
            saw += 55.0 / fs;
            saw -= std::floor (saw);
            lp += 0.05 * ((2.0 * saw - 1.0) - lp);
            const double stab = lp * std::min (1.0, t / 0.03) * std::exp (-t * 1.6);
            const float v = (float) (0.55 * drum + 0.25 * crack + 0.35 * stab);
            b.setSample (0, i, b.getSample (0, i) + v);
            b.setSample (1, i, b.getSample (1, i) + v);
        }
    }
    return b;
}

Stereo scaled (Stereo b, float g)
{
    b.applyGain (g);
    return b;
}

Stereo sourceFor (const juce::String& cat)
{
    if (cat == "Pads")
        return pad (kFs, 5.0);
    if (cat == "Vocals")
        return voice (kFs, 4.0);
    if (cat == "Drums")
        return drumLoop (kFs, 4.0);
    if (cat == "Bass")
        return bassLine (kFs, 4.0);
    if (cat == "Guitars")
        return guitar (kFs, 4.0);
    if (cat == "Cinematic Hits")
        return hits (kFs, 4.0);
    if (cat == "Ambient/Drones")
        return pad (kFs, 6.0);
    if (cat == "Witch House")
        return mixSum (pad (kFs, 4.0), scaled (drumLoop (kFs, 4.0), 0.5f));
    if (cat == "Trailer")
        return mixSum (hits (kFs, 4.0), scaled (pad (kFs, 4.0), 0.6f));
    // Utility: a small mix.
    return mixSum (mixSum (scaled (drumLoop (kFs, 4.0), 0.6f), scaled (bassLine (kFs, 4.0), 0.6f)),
                   mixSum (scaled (pad (kFs, 4.0), 0.5f), scaled (voice (kFs, 4.0), 0.5f)));
}

// Average power spectrum (Hann, 4096, 50 % overlap) of both channels over [start, start + len).
std::vector<double> spectrum (const Stereo& b, int start, int len)
{
    constexpr int order = 12, n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf (2 * n);
    std::vector<double> acc (n / 2 + 1, 0.0);
    for (int ch = 0; ch < 2; ++ch)
        for (int pos = start; pos + n <= start + len; pos += n / 2)
        {
            for (int i = 0; i < n; ++i)
                buf[(size_t) i] = b.getSample (ch, pos + i) * (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / n));
            std::fill (buf.begin() + n, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int k = 0; k <= n / 2; ++k)
                acc[(size_t) k] += (double) buf[(size_t) k] * buf[(size_t) k];
        }
    return acc;
}

constexpr double kBands[] = { 20, 60, 150, 400, 1000, 3000, 7000, 16000 };
constexpr int kNumBands = 7;

std::array<double, kNumBands> bandDb (const std::vector<double>& spec)
{
    std::array<double, kNumBands> out {};
    const double binHz = kFs / 4096.0;
    for (int b = 0; b < kNumBands; ++b)
    {
        double e = 1.0e-20;
        for (int k = (int) std::ceil (kBands[b] / binHz); k < (int) (kBands[b + 1] / binHz) && k < (int) spec.size(); ++k)
            e += spec[(size_t) k];
        out[(size_t) b] = 10.0 * std::log10 (e);
    }
    return out;
}

double totalDb (const std::vector<double>& spec)
{
    double e = 1.0e-20;
    for (double v : spec)
        e += v;
    return 10.0 * std::log10 (e);
}

// Standard deviation of the 50 ms RMS level (dB) over [start, start + len).
double levelSpreadDb (const Stereo& b, int start, int len)
{
    const int w = (int) (0.05 * kFs);
    std::vector<double> v;
    for (int pos = start; pos + w <= start + len; pos += w)
        v.push_back (toDb (rms (b, pos, w) + 1.0e-9));
    if (v.size() < 2)
        return 0.0;
    double mean = 0.0, var = 0.0;
    for (double x : v)
        mean += x;
    mean /= (double) v.size();
    for (double x : v)
        var += (x - mean) * (x - mean);
    return std::sqrt (var / (double) (v.size() - 1));
}

double sideToMidDb (const Stereo& b, int start, int len)
{
    double m = 1.0e-20, s = 1.0e-20;
    for (int i = start; i < start + len; ++i)
    {
        const double l = b.getSample (0, i), r = b.getSample (1, i);
        m += 0.25 * (l + r) * (l + r);
        s += 0.25 * (l - r) * (l - r);
    }
    return 10.0 * std::log10 (s / m);
}

std::string analyse (int index, const juce::String& sourceOverride)
{
    const auto& fp = colossus::factoryPresets()[(size_t) index];
    const auto in = sourceFor (sourceOverride.isNotEmpty() ? sourceOverride : juce::String (fp.category));
    const int inLen = in.getNumSamples();

    // Musical render, with the limiter meters sampled per block.
    ColossusAudioProcessor p;
    p.presets.loadFactory (index);
    float worstGr = 0.0f, prePeak = 0.0f;
    RenderOptions o;
    o.fs = kFs;
    o.block = kBlock;
    o.onBlock = [&] (ColossusAudioProcessor& proc, int) {
        worstGr = std::min (worstGr, proc.meters.limiterGainDb.load());
        prePeak = std::max (prePeak, proc.meters.preLimiterPeak.exchange (0.0f));
    };
    const auto src = withSilence (in, kFs, 14.0);
    const auto t0 = std::chrono::steady_clock::now();
    const auto out = render (p, src, o);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double cpu = 100.0 * secs / (src.getNumSamples() / kFs);

    const double dLu = loudness (out, kFs, 0, inLen) - loudness (in, kFs, 0, inLen);
    const double mono = monoLossDb (out, 0, inLen + (int) (2.0 * kFs));
    const double corr = correlation (out, 0, inLen + (int) (2.0 * kFs));
    const double lowCorr = correlation (lowPassed (out, kFs, 100.0), 0, inLen);
    const double sm = sideToMidDb (out, 0, inLen);
    const int from = (int) (0.5 * kFs);
    const double mov = levelSpreadDb (out, from, inLen - from) - levelSpreadDb (in, from, inLen - from);

    const auto sIn = spectrum (in, 0, inLen), sOut = spectrum (out, 0, inLen);
    const auto bIn = bandDb (sIn), bOut = bandDb (sOut);
    const double dTot = totalDb (sOut) - totalDb (sIn);

    // Musical tail: time after the input ends until the output stays 60 dB below its peak.
    const float pk = peak (out);
    const int settled = settleIndex (out, toDb (pk) - 60.0);
    const double tail60 = std::max (0.0, (settled - inLen) / kFs);

    // Impulse: RT60 and direct-to-reverb ratio (direct = 10 ms around the arrival).
    ColossusAudioProcessor q;
    q.presets.loadFactory (index);
    const auto ir = render (q, impulse (kFs, 12.0, 0.5f, 0.1), { kFs, kBlock });
    const int arrival = argMaxAbs (ir, 0);
    const double rt = rt60 (ir, kFs, arrival);
    double eD = 1.0e-20, eR = 1.0e-20;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = std::max (0, arrival - 240); i < ir.getNumSamples(); ++i)
        {
            const double v = (double) ir.getSample (ch, i) * ir.getSample (ch, i);
            (i < arrival + 240 ? eD : eR) += v;
        }
    const double drr = 10.0 * std::log10 (eD / eR);

    char line[512];
    std::snprintf (line, sizeof line, "%-22.22s %-9.9s %+5.1f %+6.1f %6.1f %5.1f %5.2f %5.2f %+6.1f |", fp.name,
                   juce::String (fp.category).substring (0, 9).toRawUTF8(), dLu, toDb (prePeak), worstGr, mono, corr, lowCorr, sm);
    std::string s (line);
    for (int b = 0; b < kNumBands; ++b)
    {
        std::snprintf (line, sizeof line, " %+5.1f", bOut[(size_t) b] - bIn[(size_t) b] - dTot);
        s += line;
    }
    std::snprintf (line, sizeof line, " | %5.1f %5.1f %+6.1f %+5.1f %5.1f", rt, tail60, drr, mov, cpu);
    return s + line;
}
} // namespace

TEST_CASE ("Preset lab (info)", "[.presetlab]")
{
    const auto& fp = colossus::factoryPresets();
    const char* env = std::getenv ("COLOSSUS_LAB");
    const char* srcEnv = std::getenv ("COLOSSUS_LAB_SRC");
    const juce::String filter (env != nullptr ? env : ""), source (srcEnv != nullptr ? srcEnv : "");
    int from = 0;
    if (filter.startsWith ("#"))
        from = filter.substring (1).getIntValue();

    std::vector<int> picks;
    for (int i = from; i < (int) fp.size(); ++i)
    {
        bool match = filter.isEmpty() || filter.startsWith ("#");
        for (const auto& f : juce::StringArray::fromTokens (filter, ",", ""))
            match = match || (f.isNotEmpty() && juce::String (fp[(size_t) i].name).containsIgnoreCase (f.trim()));
        if (match)
            picks.push_back (i);
    }

    std::vector<std::string> rows (picks.size());
    std::vector<std::thread> threads;
    std::atomic<size_t> next { 0 };
    const unsigned hc = std::max (2u, std::thread::hardware_concurrency());
    for (unsigned w = 0; w < std::min<unsigned> (hc - 1, 8u); ++w)
        threads.emplace_back ([&] {
            for (size_t k; (k = next++) < picks.size();)
                rows[k] = analyse (picks[k], source);
        });
    for (auto& t : threads)
        t.join();

    std::printf ("%-22s %-9s %5s %6s %6s %5s %5s %5s %6s | %5s %5s %5s %5s %5s %5s %5s | %5s %5s %6s %5s %5s\n", "preset", "category",
                 "dLU", "prePk", "GR", "mono", "corr", "loCor", "S/M", "sub", "low", "lomid", "mid", "upmid", "pres", "air", "RT60",
                 "tail", "DRR", "mov", "cpu%");
    for (const auto& r : rows)
        std::printf ("%s\n", r.c_str());
    SUCCEED();
}
