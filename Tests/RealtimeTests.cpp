// Realtime safety: no heap allocation on the audio thread.  Global operator
// new / delete are replaced for the whole test binary and count allocations
// made by the armed (rendering) thread.  (Plain malloc is not counted: the
// macOS malloc_logger hook lives in read-only memory on current systems.)
#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <cstdlib>
#include <new>
#include "TestHelpers.h"
#include "Presets/FactoryPresets.h"

namespace rt
{
thread_local bool armed = false;
std::atomic<long> count { 0 };
inline void note() noexcept
{
    if (armed)
        count.fetch_add (1, std::memory_order_relaxed);
}
} // namespace rt

void* operator new (std::size_t n)
{
    rt::note();
    if (void* p = std::malloc (n > 0 ? n : 1))
        return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return ::operator new (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept
{
    rt::note();
    return std::malloc (n > 0 ? n : 1);
}
void* operator new[] (std::size_t n, const std::nothrow_t& t) noexcept { return ::operator new (n, t); }
void* operator new (std::size_t n, std::align_val_t a)
{
    rt::note();
    void* p = nullptr;
    if (posix_memalign (&p, std::max ((std::size_t) a, sizeof (void*)), n > 0 ? n : 1) == 0)
        return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n, std::align_val_t a) { return ::operator new (n, a); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }


using namespace testutil;

namespace
{
// `late`: a state that arrives between prepareToPlay and the first block.
long audioThreadAllocations (ColossusAudioProcessor& p, double fs, int block, const ParamMap& automation = {}, const juce::MemoryBlock& late = {})
{
    const auto src = mixSum (drumLoop (fs, 3.0), pad (fs, 3.0));
    p.setPlayConfigDetails (2, 2, fs, block);
    p.prepareToPlay (fs, block);
    if (! late.isEmpty())
        p.setStateInformation (late.getData(), (int) late.getSize());
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, block);
    long total = 0;
    for (int pos = 0, k = 0; pos + block <= src.getNumSamples(); pos += block, ++k)
    {
        for (int ch = 0; ch < 2; ++ch)
            buf.copyFrom (ch, 0, src, ch, pos, block);
        if (k == 200)
            for (auto& [key, v] : automation)   // host automation arrives between blocks
                setParam (p, key, v);
        rt::count = 0;
        rt::armed = true;   // the first block too: it settles the start
        if (k == 300)
            p.reset();      // the host stops or jumps
        p.processBlock (buf, midi);
        rt::armed = false;
        total += rt::count.load();
    }
    return total;
}
} // namespace

TEST_CASE ("No heap allocation on the audio thread (every preset, automation, 44.1/96 kHz)", "[realtime]")
{
    // sanity: the counter works
    rt::count = 0;
    rt::armed = true;
    {
        auto* v = new std::vector<float> (100);
        delete v;
    }
    rt::armed = false;
    CHECK (rt::count.load() >= 1);

    std::vector<std::string> failures;
    const auto& fp = colossus::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i)
    {
        ColossusAudioProcessor source, p;
        juce::MemoryBlock preset;
        source.presets.loadFactory (i);
        source.getStateInformation (preset);
        const long n = audioThreadAllocations (p, 48000.0, 128, { { "m_size", 95.0f }, { "s_decay", 20.0f }, { "c_ir", 2.0f } }, preset);
        if (n != 0)
            failures.push_back (std::string (fp[(size_t) i].name) + ": " + std::to_string (n) + " allocations on the audio thread");
    }
    for (double fs : { 44100.0, 96000.0 })
    {
        ColossusAudioProcessor p;
        setParams (p, { { "m_size", 80.0f }, { "t_on", 1 }, { "l_on", 1 }, { "tm_on", 1 }, { "mo_on", 1 }, { "im_on", 1 }, { "d_on", 1 }, { "c_on", 1 } });
        const long n = audioThreadAllocations (p, fs, 77, { { "tm_window", 4.0f }, { "s_algo", 1.0f }, { "s_freeze", 1.0f } });
        if (n != 0)
            failures.push_back ("all modules @ " + std::to_string ((int) fs) + " Hz: " + std::to_string (n) + " allocations");
    }
    for (auto& f : failures)
        FAIL_CHECK (f);
    CHECK (failures.empty());
}

TEST_CASE ("Mono compatibility: bass below the mono crossover is mono, SIZE 100 fold-down loss <= 3 dB", "[realtime][mono]")
{
    const double fs = 48000.0;
    auto in = withSilence (mixSum (pad (fs, 6.0), bassLine (fs, 6.0)), fs, 1.0);
    ColossusAudioProcessor p;
    setParams (p, { { "m_size", 100.0f } });
    auto out = render (p, in, { fs, 256 });
    const auto low = lowPassed (out, fs, 70.0);
    const double cLow = correlation (low, (int) (2.0 * fs), (int) (3.5 * fs));
    const double loss = monoLossDb (out, (int) (2.0 * fs), (int) (3.5 * fs));
    INFO ("bass correlation " << cLow << ", fold-down loss " << loss << " dB");
    CHECK (cLow > 0.97);
    CHECK (loss <= 3.0);
}
