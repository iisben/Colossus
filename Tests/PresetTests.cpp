#include <catch2/catch_test_macros.hpp>
#include <thread>
#include "TestHelpers.h"
#include "Presets/FactoryPresets.h"

using namespace testutil;

namespace
{
constexpr double kFs = 48000.0;

struct Job
{
    std::string name;
    int factory = -1;     // factory preset index, or
    float size = -1.0f;   // default preset at this SIZE
};

struct Signal
{
    const char* name;
    Stereo audio;
    bool tailCheck;       // checks the -90 dBFS tail deadline
};

void configure (ColossusAudioProcessor& p, const Job& j)
{
    if (j.factory >= 0)
        p.presets.loadFactory (j.factory);
    else
        setParams (p, { { "m_size", j.size } });
}

std::string fmt (double v, int dp = 1) { return juce::String (v, dp).toStdString(); }

// Section 8: peak <= ceiling, finite, no DC, bounded energy, tail below
// -90 dBFS within 2x the decay time (reported tail = 2 x decay + 1 s; capped
// at 30 s; skipped for Freeze and decays > 20 s), silence in -> silence out.
std::vector<std::string> runJob (ColossusAudioProcessor& p, const Job& j, const std::vector<Signal>& signals)
{
    std::vector<std::string> fails;
    auto fail = [&] (const char* sig, const std::string& what) { fails.push_back (j.name + " | " + sig + " | " + what); };
    const float ceiling = juce::Decibels::decibelsToGain (p.apvts.getRawParameterValue ("sf_ceiling")->load()) + 1.0e-4f;
    const bool frozen = p.apvts.getRawParameterValue ("s_freeze")->load() > 0.5f || p.apvts.getRawParameterValue ("tm_freeze")->load() > 0.5f;

    // the reported tail for this preset
    double tail = 0.0;
    {
        auto probe = render (p, makeBuffer (0.1, kFs), { kFs, 256 });
        tail = p.getTailLengthSeconds();
    }
    const double decay = std::max (0.0, (tail - 1.0) / 2.0);
    const bool deadline = ! frozen && decay <= 20.0;
    const double checkAt = std::clamp (2.0 * decay, 0.5, 30.0);   // 0.5 s floor: no-reverb presets still have short tails

    for (const auto& s : signals)
    {
        const double inLen = s.audio.getNumSamples() / kFs;
        const double tailLen = s.tailCheck && deadline ? checkAt + 0.3 : 2.0;
        auto out = render (p, withSilence (s.audio, kFs, tailLen), { kFs, 256 });
        if (! allFinite (out))
        {
            fail (s.name, "NaN/Inf in output");
            continue;
        }
        const float pk = peak (out);
        if (pk > ceiling)
            fail (s.name, "peak " + fmt (toDb (pk), 2) + " dBFS above the ceiling");
        const double dc = meanAbsDC (out);
        if (dc > 2.0e-3)
            fail (s.name, "DC offset " + fmt (dc, 5));
        if (std::string (s.name) == "silence")
        {
            if (pk > 3.2e-5f)
                fail (s.name, "silence in -> " + fmt (toDb (pk)) + " dBFS out");
            continue;
        }
        if (! frozen)
        {
            const int n = out.getNumSamples(), w = (int) (0.5 * kFs);
            if (peak (out, n - w, w) > 0.9f * pk && pk > 1.0e-3f)
                fail (s.name, "runaway: the last 0.5 s is the loudest part (" + fmt (toDb (pk)) + " dBFS)");
        }
        if (s.tailCheck && deadline)
        {
            const int at = (int) ((inLen + checkAt) * kFs);
            const float late = peak (out, at, (int) (0.05 * kFs));
            if (late > 3.2e-5f)
                fail (s.name, "tail " + fmt (toDb (late)) + " dBFS at 2x decay (" + fmt (checkAt) + " s after the input)");
        }
    }
    return fails;
}
} // namespace

TEST_CASE ("Factory presets: >= 40, every category, valid keys and values", "[presets]")
{
    const auto& fp = colossus::factoryPresets();
    CHECK (fp.size() >= 40);
    for (const char* cat : colossus::kPresetCategories)
    {
        int n = 0;
        for (auto& p : fp)
            n += juce::String (p.category) == cat ? 1 : 0;
        INFO (cat);
        CHECK (n >= 3);
    }
    ColossusAudioProcessor proc;
    std::set<std::string> names;
    for (auto& p : fp)
    {
        CHECK (names.insert (p.name).second);
        for (auto& [key, value] : p.values)
        {
            auto* param = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (key));
            INFO (p.name << ": " << key);
            REQUIRE (param != nullptr);
            const auto& r = param->getNormalisableRange();
            CHECK (value >= r.start);
            CHECK (value <= r.end);
        }
    }
}

TEST_CASE ("Every preset + default at SIZE 0..100 passes the safety battery", "[presets][safety]")
{
    std::vector<Job> jobs;
    const auto& fp = colossus::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i)
        jobs.push_back ({ fp[(size_t) i].name, i, -1.0f });
    for (float s : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
        jobs.push_back ({ "Default @ SIZE " + std::to_string ((int) s), -1, s });

    const std::vector<Signal> signals = {
        { "impulse", impulse (kFs, 4.0, 0.5f, 0.1), true },
        { "sweep", sineSweep (kFs, 3.0, 0.5f), false },
        { "noise", pinkNoise (kFs, 3.0, 0.15f, 11), false },
        { "drums+pad", mixSum (drumLoop (kFs, 4.0), pad (kFs, 4.0)), true },
        { "silence", makeBuffer (2.0, kFs), false },
    };

    const unsigned hc = std::max (1u, std::thread::hardware_concurrency());
    const size_t workers = std::clamp<size_t> (hc > 2 ? hc - 2 : 1, 1, 8);
    std::vector<std::string> failures;
    for (size_t b = 0; b < jobs.size(); b += workers)
    {
        const size_t n = std::min (workers, jobs.size() - b);
        std::vector<std::unique_ptr<ColossusAudioProcessor>> procs;
        for (size_t i = 0; i < n; ++i)
        {
            procs.push_back (std::make_unique<ColossusAudioProcessor>());
            configure (*procs.back(), jobs[b + i]);
        }
        std::vector<std::vector<std::string>> results (n);
        std::vector<std::thread> threads;
        for (size_t i = 0; i < n; ++i)
            threads.emplace_back ([&, i] { results[i] = runJob (*procs[i], jobs[b + i], signals); });
        for (auto& t : threads)
            t.join();
        for (auto& r : results)
            failures.insert (failures.end(), r.begin(), r.end());
    }
    for (auto& f : failures)
        FAIL_CHECK (f);
    CHECK (failures.empty());
}

TEST_CASE ("Preset effective values (info)", "[.presetinfo]")
{
    const auto& fp = colossus::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i)
    {
        ColossusAudioProcessor p;
        p.presets.loadFactory (i);
        render (p, pad (kFs, 0.3), { kFs, 256 });
        const auto& pe = p.getParamEngine();
        using colossus::P;
        WARN (fp[(size_t) i].name << ": decay " << pe.get (P::sDecay) << " s, mix " << pe.get (P::sMix) << ", size " << pe.get (P::sSize)
                                  << ", shimmer " << pe.get (P::sShimAmt) << ", width " << pe.get (P::wdWidth) << ", decor " << pe.get (P::wdDecor)
                                  << ", pre " << pe.get (P::sPredelay) << ", tail " << p.getTailLengthSeconds() << " s");
    }
}
