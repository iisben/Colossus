// Regression tests for the release audit and its follow-ups: non-finite
// protection and recovery, parameter sanitising, click-free decorrelator
// automation, session-level settings kept out of presets / undo, impulse
// recall on state load, host-locked LFOs, clean restarts of the modules, and
// settled starts of playback.

#include <atomic>
#include <chrono>
#include <limits>
#include <thread>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <catch2/catch_approx.hpp>
#include "TestHelpers.h"
#include "DSP/Space/IRLibrary.h"
#include "Params/ParamLayout.h"
#include "DSP/Common/PitchShifter.h"
#include "Presets/FactoryPresets.h"

using namespace testutil;

// The allocation counter of RealtimeTests.cpp.
namespace rt
{
extern thread_local bool armed;
extern std::atomic<long> count;
} // namespace rt

namespace colossus
{
// Leaves NaNs in the state of one stage of a running engine, as a bug in that
// stage would: the stage processes a chunk of NaNs behind the engine's back.
struct EngineTestAccess
{
    static constexpr const char* kStages[] = { "WEIGHT", "THICKNESS", "LOUDNESS", "WIDTH", "SPACE", "TIME", "MOTION",
                                               "SAFETY wet part", "SAFETY output part" };
    static constexpr int kNumStages = (int) std::size (kStages), kOutputStage = kNumStages - 1;

    static void poison (Engine& e, int stage) noexcept
    {
        std::array<float, dsp::kTick> l, r;
        l.fill (std::numeric_limits<float>::quiet_NaN());
        r = l;
        const AnalysisView view { &e.analysis, e.analysisLag };
        switch (stage)
        {
            case 0: e.weight.process (l.data(), r.data(), dsp::kTick); break;
            case 1: e.thickness.process (l.data(), r.data(), dsp::kTick); break;
            case 2: e.loudness.process (l.data(), r.data(), dsp::kTick, view); break;
            case 3: e.width.process (l.data(), r.data(), dsp::kTick, view); break;
            case 4: e.space.process (l.data(), r.data(), dsp::kTick, view); break;
            case 5: e.timeMod.process (l.data(), r.data(), dsp::kTick); break;
            case 6: e.motion.process (l.data(), r.data(), dsp::kTick); break;
            case 7: e.safety.processWet (l.data(), r.data(), dsp::kTick); break;
            default: e.safety.processOutput (l.data(), r.data(), dsp::kTick); break;
        }
    }
    static int cooldown (const Engine& e) noexcept { return e.nanCooldown; }
    static void resetDsp (Engine& e) noexcept { e.resetDsp(); }
};
} // namespace colossus

namespace
{
using Access = colossus::EngineTestAccess;

// An engine on its own, driven by the parameters of a processor.
struct EngineRig
{
    ColossusAudioProcessor host;   // holds the parameters
    colossus::Meters meters;
    colossus::ParamEngine params;
    colossus::Engine engine { params, meters };

    EngineRig (const ParamMap& m, double fs, int block)
    {
        setParams (host, m);
        params.attach (host.apvts);
        engine.prepare (fs, block, false);
        juce::AudioBuffer<float> ir;
        double irRate = 0.0;
        REQUIRE (colossus::IRLibrary::loadFactory (0, ir, irRate));
        engine.getConvolution().installNow (colossus::ConvolutionReverb::buildKernel (ir, irRate, fs));
    }

    // Renders in blocks; `before` runs ahead of each one, `after` behind it.
    Stereo render (const Stereo& in, int block, const std::function<void (int)>& before = {}, const std::function<void (int)>& after = {})
    {
        juce::ScopedNoDenormals noDenormals;
        Stereo out (in);
        for (int pos = 0; pos + block <= out.getNumSamples(); pos += block)
        {
            if (before)
                before (pos);
            engine.process (out.getWritePointer (0, pos), out.getWritePointer (1, pos), block, false, {});
            if (after)
                after (pos);
        }
        return out;
    }
};

// Every stage running, so each one has state to spoil.
const ParamMap kEverything { { "w_on", 1.0f }, { "w_sub_amt", 30.0f }, { "t_on", 1.0f }, { "t_dbl_amt", 40.0f }, { "t_oct_m1", 30.0f }, { "t_sat_drive", 40.0f },
                             { "l_on", 1.0f }, { "l_ott_depth", 40.0f }, { "l_ny_amt", 20.0f }, { "l_ts_attack", 30.0f }, { "wd_on", 1.0f }, { "wd_haas_amt", 20.0f },
                             { "s_on", 1.0f }, { "s_decay", 1.0f }, { "s_shim_amt", 30.0f }, { "c_on", 1.0f }, { "d_on", 1.0f }, { "tm_on", 1.0f }, { "tm_blur", 50.0f },
                             { "tm_grain_amt", 40.0f }, { "tm_res_amt", 30.0f }, { "mo_on", 1.0f }, { "mo_filt_type", 1.0f }, { "mo_pan_depth", 30.0f },
                             { "mo_breathe", 30.0f }, { "im_on", 1.0f } };

// Renders without calling prepareToPlay (the processor must already be
// prepared): models a host that keeps playing across a state change.
Stereo renderPrepared (ColossusAudioProcessor& p, const Stereo& input, int block = 256)
{
    Stereo out (input);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < out.getNumSamples(); pos += block)
    {
        const int len = std::min (block, out.getNumSamples() - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
        p.processBlock (view, midi);
    }
    return out;
}

void prepare (ColossusAudioProcessor& p, double fs = 48000.0, int block = 256)
{
    p.setPlayConfigDetails (2, 2, fs, block);
    p.prepareToPlay (fs, block);
}

// Largest second difference of the side channel: a click / discontinuity
// shows up as a spike, a smooth signal keeps it small.
double sideRoughness (const Stereo& b, int start)
{
    double worst = 0.0;
    float s1 = 0.0f, s2 = 0.0f;
    for (int i = start; i < b.getNumSamples(); ++i)
    {
        const float s = 0.5f * (b.getSample (0, i) - b.getSample (1, i));
        if (i >= start + 2)
            worst = std::max (worst, (double) std::abs (s - 2.0f * s1 + s2));
        s2 = s1;
        s1 = s;
    }
    return worst;
}

// Largest second difference of the mid channel.
double midRoughness (const Stereo& b, int start)
{
    double worst = 0.0;
    float m1 = 0.0f, m2 = 0.0f;
    for (int i = start; i < b.getNumSamples(); ++i)
    {
        const float m = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
        if (i >= start + 2)
            worst = std::max (worst, (double) std::abs (m - 2.0f * m1 + m2));
        m2 = m1;
        m1 = m;
    }
    return worst;
}

// Largest difference between two renders of one length, the second `delay`
// samples earlier.
float difference (const Stereo& a, const Stereo& b, int delay = 0)
{
    float worst = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = delay; i < a.getNumSamples(); ++i)
            worst = std::max (worst, std::abs (a.getSample (ch, i) - b.getSample (ch, i - delay)));
    return worst;
}

// Transport at a fixed tempo, advancing with every block it is asked about.
struct FakePlayHead final : juce::AudioPlayHead
{
    double bpm = 120.0, fs = 48000.0, ppqStart = 0.0;
    juce::int64 samples = 0;
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setIsPlaying (playing);
        info.setTimeInSamples (samples);
        info.setPpqPosition (ppqStart + (double) samples * bpm / (60.0 * fs));
        return info;
    }
};
} // namespace

TEST_CASE ("Non-finite and absurd host input never reaches the DSP or the output", "[audit][nan]")
{
    const double fs = 48000.0;
    const ParamMap heavy { { "s_decay", 12.0f }, { "s_mix", 60.0f }, { "s_shim_amt", 60.0f }, { "tm_on", 1.0f },
                           { "tm_blur", 70.0f }, { "c_on", 1.0f }, { "d_on", 1.0f }, { "t_on", 1.0f }, { "t_sat_drive", 60.0f } };
    const auto clean = pinkNoise (fs, 3.0, 0.1f);
    const int at = (int) (1.0 * fs);

    SECTION ("NaN / Inf samples become silence and the plug-in keeps working")
    {
        auto poisoned = clean;
        for (int i = 0; i < 300; ++i)
        {
            poisoned.setSample (0, at + i, std::numeric_limits<float>::quiet_NaN());
            poisoned.setSample (1, at + i * 2, std::numeric_limits<float>::infinity());
        }
        poisoned.setSample (0, at + 1000, -std::numeric_limits<float>::infinity());

        ColossusAudioProcessor p;
        setParams (p, heavy);
        const auto out = render (p, poisoned);
        REQUIRE (allFinite (out));
        CHECK (peak (out) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
        // The last second is as loud as a render that never saw the bad samples
        // (before the guard, one NaN turned the output into a permanent
        // full-scale DC level: the soft clipper maps NaN to +ceiling).
        const auto ref = renderWith (heavy, clean);
        const int lastSec = (int) (2.0 * fs);
        CHECK (std::abs (toDb (rms (out, lastSec)) - toDb (rms (ref, lastSec))) < 3.0);
        Stereo tail (2, out.getNumSamples() - lastSec);
        for (int ch = 0; ch < 2; ++ch)
            tail.copyFrom (ch, 0, out, ch, lastSec, tail.getNumSamples());
        CHECK (meanAbsDC (tail) < 1.0e-2);
    }

    SECTION ("absurd finite samples cannot overflow any state")
    {
        auto hot = clean;
        hot.setSample (1, at, 1.0e30f);
        hot.setSample (0, at + 1, -3.0e38f);
        hot.setSample (0, at + 2, 3.0e38f);
        ColossusAudioProcessor p;
        setParams (p, heavy);
        const auto out = render (p, hot);
        REQUIRE (allFinite (out));
        CHECK (peak (out) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
        CHECK (rms (out, (int) (2.5 * fs)) > 1.0e-3);
    }
}

TEST_CASE ("A NaN left in any stage is muted, cleared at once, and the sound comes back", "[audit][nan]")
{
    const double fs = 48000.0;
    const int block = 64, hit = (int) fs;   // planted after one second
    const auto in = pinkNoise (fs, 2.5, 0.1f);

    SECTION ("the output mutes for its latency and a short fade, once")
    {
        // Mix 0 %, soft clip off: the output is the dry path alone, so it can
        // be compared with an engine that never saw the NaN.
        auto m = kEverything;
        m["mix"] = 0.0f;
        m["sf_clip"] = 0.0f;
        const auto ref = EngineRig (m, fs, block).render (in, block);
        for (int stage = 0; stage < Access::kNumStages; ++stage)
        {
            INFO ("NaN in " << Access::kStages[stage]);
            EngineRig rig (m, fs, block);
            int caught = -1;
            const auto out = rig.render (in, block, [&] (int pos) { if (pos == hit) Access::poison (rig.engine, stage); },
                                         [&] (int pos) { if (caught < 0 && rig.engine.getNonFiniteEvents() > 0) caught = pos; });
            REQUIRE (allFinite (out));
            // One event: the first reset left nothing behind.  (A NaN in a
            // delay line is caught when it comes out of it.)
            CHECK (rig.engine.getNonFiniteEvents() == 1);
            REQUIRE (caught >= hit);
            CHECK (caught < hit + (int) (0.25 * fs));
            // The chunk of NaNs also moved the output stage's own delay line on.
            const int from = stage == Access::kOutputStage ? hit : caught, to = caught + block + rig.engine.getLatencySamples() + (int) (0.006 * fs);
            float worst = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < out.getNumSamples(); ++i)
                    if (i < from || i >= to)
                        worst = std::max (worst, std::abs (out.getSample (ch, i) - ref.getSample (ch, i)));
            CHECK (worst < 1.0e-6f);
            // It fades back in (5 ms) instead of jumping to full level.
            const int back = caught + block + rig.engine.getLatencySamples();
            float excess = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = caught + block; i < back + (int) (0.002 * fs); ++i)
                    excess = std::max (excess, std::abs (out.getSample (ch, i)) - 0.6f * std::abs (ref.getSample (ch, i)));
            CHECK (excess < 1.0e-6f);
        }
    }

    SECTION ("the wet sound returns at its level")
    {
        const auto ref = EngineRig (kEverything, fs, block).render (in, block);
        for (int stage = 0; stage < Access::kNumStages; ++stage)
        {
            INFO ("NaN in " << Access::kStages[stage]);
            EngineRig rig (kEverything, fs, block);
            const auto out = rig.render (in, block, [&] (int pos) { if (pos == hit) Access::poison (rig.engine, stage); });
            REQUIRE (allFinite (out));
            CHECK (peak (out) <= juce::Decibels::decibelsToGain (-0.3f) + 1.0e-4f);
            // (In front of the soft clipper a NaN becomes full scale, which is
            // finite: the half-band filters flush it out by themselves.)
            CHECK (rig.engine.getNonFiniteEvents() == (stage == Access::kOutputStage ? 0 : 1));
            const int last = (int) (2.0 * fs);
            CHECK (std::abs (toDb (rms (out, last)) - toDb (rms (ref, last))) < 2.0);
        }
    }
}

TEST_CASE ("A stage that keeps producing NaN stays muted without a reset storm; bypass is untouched", "[audit][nan]")
{
    const double fs = 48000.0;
    const int block = 64, from = 375 * block, to = from + 750 * block;   // one second of NaNs, from 0.5 s
    const auto in = pinkNoise (fs, 3.0, 0.1f);
    for (const bool bypassed : { false, true })
    {
        INFO ((bypassed ? "bypassed" : "active"));
        auto m = kEverything;
        m["bypass"] = bypassed ? 1.0f : 0.0f;
        EngineRig rig (m, fs, block);
        int resets = 0, cooldown = 0;
        long allocations = 0;
        const auto out = rig.render (in, block,
            [&] (int pos) {
                if (pos >= from && pos < to)
                    Access::poison (rig.engine, 7);
                rt::count = 0;
                rt::armed = true;
            },
            [&] (int) {
                rt::armed = false;
                allocations += rt::count.load();
                const int c = Access::cooldown (rig.engine);
                resets += c > cooldown ? 1 : 0;
                cooldown = c;
            });
        REQUIRE (allFinite (out));
        CHECK (allocations == 0);
        CHECK (resets >= 4);   // every 0.25 s
        CHECK (resets <= 5);
        if (bypassed)
        {
            const int latency = rig.engine.getLatencySamples();
            float worst = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = latency; i < out.getNumSamples(); ++i)
                    worst = std::max (worst, std::abs (out.getSample (ch, i) - in.getSample (ch, i - latency)));
            CHECK (worst < 1.0e-6f);
        }
        else
        {
            CHECK (peak (out, from, to - from) == 0.0f);
            CHECK (rms (out, (int) (2.5 * fs)) > 0.03);   // input: 0.1
        }
    }
}

TEST_CASE ("Non-finite or out-of-range parameter values are sanitised", "[audit][nan]")
{
    const double fs = 48000.0;
    ColossusAudioProcessor p;
    setParams (p, { { "tm_on", 1.0f }, { "mo_on", 1.0f }, { "t_on", 1.0f }, { "t_uni_amt", 50.0f } });
    prepare (p, fs);
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    // A buggy host / corrupt session writes straight into the parameter values.
    p.apvts.getRawParameterValue ("s_decay")->store (nan);
    p.apvts.getRawParameterValue ("s_size")->store (std::numeric_limits<float>::infinity());
    p.apvts.getRawParameterValue ("m_size")->store (nan);   // a macro: offsets every target
    p.apvts.getRawParameterValue ("tm_res_chord")->store (1.0e6f);
    p.apvts.getRawParameterValue ("t_uni_voices")->store (-1.0e9f);
    p.apvts.getRawParameterValue ("mo_s1_dst")->store (nan);
    const auto out = renderPrepared (p, pinkNoise (fs, 2.0, 0.1f));
    REQUIRE (allFinite (out));
    CHECK (peak (out) <= 1.0f);
    CHECK (rms (out, (int) fs) > 1.0e-3);
}

TEST_CASE ("Automating Velvet Length glides without clicks", "[audit][width]")
{
    const double fs = 48000.0;
    const ParamMap m { { "wd_on", 1.0f }, { "wd_decor", 100.0f }, { "wd_decor_type", 0.0f }, { "wd_width", 150.0f },
                       { "s_on", 0.0f }, { "w_on", 0.0f }, { "sf_on", 0.0f }, { "wd_haas_amt", 0.0f } };
    const auto in = sine (fs, 3.0, 110.0, 0.25f);

    const double still = sideRoughness (renderWith (m, in), (int) (0.2 * fs));

    RenderOptions o;
    o.block = 64;
    o.onBlock = [fs] (ColossusAudioProcessor& p, int pos) {
        // 10 -> 40 -> 10 ms, twice a second: the 250 ms smoothing keeps it gliding.
        const double t = pos / fs;
        const double tri = 1.0 - std::abs (2.0 * std::fmod (t * 2.0, 1.0) - 1.0);
        setParam (p, "wd_decor_len", (float) (10.0 + 30.0 * tri));
    };
    ColossusAudioProcessor p;
    setParams (p, m);
    const double moving = sideRoughness (render (p, in, o), (int) (0.2 * fs));
    INFO ("static " << still << "  automated " << moving);
    CHECK (moving < 2.0 * still + 1.0e-4);
}

TEST_CASE ("Switching a saturation curve crossfades instead of clicking", "[audit][thickness]")
{
    const double fs = 48000.0;
    // Moderate drive, where tape / tube / hard differ most (tube is asymmetric).
    const ParamMap m { { "t_on", 1.0f }, { "t_sat_drive", 45.0f }, { "t_sat_lo", 100.0f }, { "t_sat_mid", 100.0f },
                       { "t_sat_lo_type", 0.0f }, { "t_sat_mid_type", 0.0f },
                       { "s_on", 0.0f }, { "w_on", 0.0f }, { "wd_on", 0.0f }, { "sf_on", 0.0f } };
    const auto in = sine (fs, 2.0, 180.0, 0.4f);
    const int from = (int) (0.2 * fs);

    double still = 0.0;
    for (float curve : { 0.0f, 1.0f, 2.0f })
    {
        auto mm = m;
        mm["t_sat_lo_type"] = mm["t_sat_mid_type"] = curve;
        still = std::max (still, midRoughness (renderWith (mm, in), from));
    }
    RenderOptions o;
    o.block = 64;
    o.onBlock = [fs] (ColossusAudioProcessor& p, int pos) {
        // A new curve every 70 ms (tape -> tube -> hard -> tape ...), landing
        // at every phase of the sine over the run.
        const int k = (int) (pos / (0.07 * fs));
        setParam (p, "t_sat_lo_type", (float) (k % 3));
        setParam (p, "t_sat_mid_type", (float) ((k + 1) % 3));
    };
    ColossusAudioProcessor p;
    setParams (p, m);
    const double moving = midRoughness (render (p, in, o), from);
    INFO ("static " << still << "  switching " << moving);
    CHECK (moving < 1.5 * still);
}

TEST_CASE ("Switching shimmer between forward and reverse crossfades", "[audit][space]")
{
    // At the plug-in output the jump is buried in the reverb's own dense
    // high end, so the shifter is measured on its own, on a pure tone.
    const double fs = 48000.0;
    auto run = [fs] (int mode) {   // 0 forward, 1 reverse, 2 switching every 90 ms
        colossus::dsp::PitchShifter ps;
        ps.prepare (fs, 150.0f);
        ps.setSemitones (12.0f);
        ps.setReverse (mode == 1);
        ps.reset();
        const int every = (int) (0.09 * fs);
        double worst = 0.0;
        float y1 = 0.0f, y2 = 0.0f;
        for (int i = 0; i < (int) (2.0 * fs); ++i)
        {
            if (mode == 2 && i % every == 0)
                ps.setReverse ((i / every) % 2 == 1);
            const float y = ps.process (0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / fs));
            if (i > (int) (0.2 * fs))
                worst = std::max (worst, (double) std::abs (y - 2.0f * y1 + y2));
            y2 = y1;
            y1 = y;
        }
        return worst;
    };
    const double still = std::max (run (0), run (1)), moving = run (2);
    INFO ("static " << still << "  switching " << moving);
    CHECK (moving < 1.5 * still);
}

TEST_CASE ("Presets, A/B and undo never change Bypass or Oversampling", "[audit][presets]")
{
    ColossusAudioProcessor p;
    auto& pm = p.presets;
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("colossus_audit_presets");
    tmp.deleteRecursively();
    pm.setUserFolder (tmp);

    auto value = [&] (const char* k) { return p.apvts.getRawParameterValue (k)->load(); };
    setParams (p, { { "bypass", 1.0f }, { "os_mode", 1.0f } });

    pm.loadFactory (0);
    CHECK (value ("bypass") > 0.5f);
    CHECK (value ("os_mode") > 0.5f);
    pm.loadInit();
    CHECK (value ("bypass") > 0.5f);
    CHECK (value ("os_mode") > 0.5f);

    // A/B with different session settings in each slot: the sound changes, the session does not.
    pm.selectSlot (1);
    setParams (p, { { "m_size", 90.0f }, { "bypass", 0.0f }, { "os_mode", 0.0f } });
    pm.selectSlot (0);
    CHECK (std::abs (value ("m_size") - 40.0f) < 1.0e-3f);
    CHECK (value ("bypass") < 0.5f);
    CHECK (value ("os_mode") < 0.5f);

    // Toggling bypass is not an edit (no undo step, preset not "modified").
    pm.loadInit();
    CHECK (! pm.isModified());
    p.history.beginGesture();
    setParam (p, "bypass", 1.0f);
    p.history.endGesture();
    CHECK (! pm.isModified());
    p.history.undo();   // undoes the Init load, not the bypass
    CHECK (value ("bypass") > 0.5f);

    // User presets do not store the session settings.
    REQUIRE (pm.saveUser ("Audit"));
    const auto xml = juce::XmlDocument::parse (tmp.getChildFile ("Audit" + juce::String (colossus::PresetManager::kExtension)));
    REQUIRE (xml != nullptr);
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
    {
        CHECK (e->getStringAttribute ("id") != "bypass");
        CHECK (e->getStringAttribute ("id") != "os_mode");
    }
    tmp.deleteRecursively();
}

TEST_CASE ("Loading a session state switches the impulse before playback continues", "[audit][conv]")
{
    const double fs = 48000.0;
    juce::MemoryBlock canyon;
    {
        ColossusAudioProcessor a;
        setParams (a, { { "c_on", 1.0f }, { "c_ir", 3.0f } });
        a.getStateInformation (canyon);
    }
    const auto warm = makeBuffer (0.2, fs);
    const auto hit = impulse (fs, 2.5);

    // B: playing with the Cathedral, then the host recalls a session that uses Canyon.
    ColossusAudioProcessor b;
    setParams (b, { { "c_on", 1.0f }, { "c_ir", 0.0f } });
    prepare (b, fs);
    renderPrepared (b, warm);
    b.setStateInformation (canyon.getData(), (int) canyon.getSize());
    const auto outB = renderPrepared (b, hit);

    // C: Canyon from the start, same history length.
    ColossusAudioProcessor c;
    setParams (c, { { "c_on", 1.0f }, { "c_ir", 3.0f } });
    prepare (c, fs);
    renderPrepared (c, warm);
    const auto outC = renderPrepared (c, hit);

    REQUIRE (rms (outC) > 1.0e-4);
    double maxDiff = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < outB.getNumSamples(); ++i)
            maxDiff = std::max (maxDiff, (double) std::abs (outB.getSample (ch, i) - outC.getSample (ch, i)));
    CHECK (maxDiff < 1.0e-5);
}

TEST_CASE ("A session restored while playback is being prepared plays its own impulse", "[audit][conv][start]")
{
    // Two threads at once, as in some hosts.  The preparation finds a pipe in
    // place of the old impulse's file and waits in it until the restore is
    // through: it installs what it has last, but it was asked first.
    const double fs = 48000.0;
    juce::MemoryBlock canyon;
    ColossusAudioProcessor expected;
    setParams (expected, { { "c_on", 1.0f }, { "c_ir", 3.0f } });
    expected.getStateInformation (canyon);
    prepare (expected, fs);

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("colossus_test_pipe.wav");
    file.deleteFile();
    REQUIRE (mkfifo (file.getFullPathName().toRawUTF8(), 0600) == 0);
    ColossusAudioProcessor p;
    setParam (p, "c_on", 1.0f);
    p.setUserImpulse (file);
    std::thread preparation ([&] { prepare (p, fs); });
    int pipe = -1;
    for (int i = 0; i < 2000 && pipe < 0; ++i)   // cannot be opened before the preparation reads
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
        pipe = open (file.getFullPathName().toRawUTF8(), O_WRONLY | O_NONBLOCK);
    }
    p.setStateInformation (canyon.getData(), (int) canyon.getSize());
    file.deleteFile();
    const bool waited = pipe >= 0 && close (pipe) == 0;
    preparation.join();
    REQUIRE (waited);

    const auto hit = impulse (fs, 1.0);
    CHECK (difference (renderPrepared (p, hit), renderPrepared (expected, hit)) == 0.0f);
}

TEST_CASE ("Tempo-synced LFOs follow the host's song position", "[audit][motion]")
{
    const double fs = 48000.0;
    // LFO 1: sine, one cycle per beat, routed to Reverb Mix (+50 % at full depth).
    const ParamMap m { { "mo_on", 1.0f }, { "mo_depth", 100.0f }, { "mo_l1_sync", 1.0f }, { "mo_l1_div", 6.0f },
                       { "mo_l1_shape", 0.0f }, { "mo_s1_src", 1.0f }, { "mo_s1_dst", 3.0f }, { "mo_s1_amt", 50.0f },
                       { "s_mix", 25.0f } };
    auto run = [&] (double ppqStart, bool playing) {
        ColossusAudioProcessor p;
        setParams (p, m);
        FakePlayHead head;
        head.ppqStart = ppqStart;
        head.playing = playing;
        p.setPlayHead (&head);
        RenderOptions o;
        o.onBlock = [&head] (ColossusAudioProcessor&, int pos) { head.samples = pos; };
        render (p, makeBuffer (1.0, fs), o);   // two beats
        const float v = p.getParamEngine().uiNormalised (colossus::P::sMix);
        p.setPlayHead (nullptr);
        return v;
    };
    // Starting a quarter cycle into the beat, two beats later the LFO sits at
    // its peak (sin 90 deg): Reverb Mix 25 % + 50 %.  Free-running from phase
    // zero it would be back at zero.
    CHECK (std::abs (run (0.25, true) - 0.75f) < 0.02f);
    CHECK (std::abs (run (0.75, true) - 0.0f) < 0.02f);    // trough: 25 % - 50 % -> clamped at 0
    CHECK (std::abs (run (0.25, false) - 0.25f) < 0.05f);  // stopped: free-running from phase 0, back near zero
}

TEST_CASE ("Synced S&H and Drift repeat with the song: every loop pass and every bounce", "[audit][motion]")
{
    const double fs = 48000.0;
    const int block = 240;
    for (const float shape : { 5.0f, 6.0f })
    {
        INFO ((shape == 5.0f ? "S&H" : "Drift"));
        // LFO 1, one random value per beat, routed to Reverb Mix.
        const ParamMap m { { "mo_on", 1.0f }, { "mo_depth", 100.0f }, { "mo_l1_sync", 1.0f }, { "mo_l1_div", 6.0f }, { "mo_l1_shape", shape },
                           { "mo_s1_src", 1.0f }, { "mo_s1_dst", 3.0f }, { "mo_s1_amt", 50.0f }, { "s_mix", 50.0f } };
        // Effective Reverb Mix after every block; the song jumps back to
        // `start` whenever it reaches `end` (quarter notes, 120 BPM).
        auto follow = [&] (double start, double end, double beats) {
            ColossusAudioProcessor p;
            setParams (p, m);
            FakePlayHead head;
            std::vector<float> values;
            p.setPlayHead (&head);
            prepare (p, fs, block);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            const int loop = (int) std::lround ((end - start) * 0.5 * fs), total = (int) std::lround (beats * 0.5 * fs);
            head.ppqStart = start;
            for (int pos = 0; pos < total; pos += block)
            {
                head.samples = pos % loop;
                buf.clear();
                p.processBlock (buf, midi);
                values.push_back (p.getParamEngine().uiNormalised (colossus::P::sMix));
            }
            p.setPlayHead (nullptr);
            return values;
        };
        const int perBeat = (int) (0.5 * fs) / block, settle = perBeat / 5;   // the 4 ms slew after a start or a jump
        auto difference = [&] (const std::vector<float>& a, int aBeat, const std::vector<float>& b, int bBeat, int beats) {
            float worst = 0.0f;
            for (int i = settle; i < beats * perBeat; ++i)
                worst = std::max (worst, std::abs (a[(size_t) (aBeat * perBeat + i)] - b[(size_t) (bBeat * perBeat + i)]));
            return worst;
        };
        const auto song = follow (0.0, 64.0, 16.0);          // from the top
        const auto bounce = follow (8.0, 64.0, 4.0);         // only beats 8 to 12
        const auto looped = follow (8.0, 12.0, 12.0);        // the same four beats, three times
        CHECK (difference (song, 8, bounce, 0, 4) < 1.0e-3f);
        CHECK (difference (song, 8, looped, 0, 4) < 1.0e-3f);
        CHECK (difference (looped, 0, looped, 8, 4) < 1.0e-3f);
        // ... and it does move, differently in every beat.
        for (int beat = 1; beat < 15; ++beat)
            CHECK (difference (song, beat, song, beat + 1, 1) > 0.01f);
    }
}

TEST_CASE ("Note divisions last as long as their names say", "[audit][params]")
{
    auto quarterNotes = [] (const juce::String& name) {
        if (name.contains ("Bar"))
            return 4.0 * name.getIntValue();
        const double length = 4.0 * name.upToFirstOccurrenceOf ("/", false, false).getIntValue() / name.fromFirstOccurrenceOf ("/", false, false).getIntValue();
        return length * (name.endsWith ("T") ? 2.0 / 3.0 : name.endsWith ("D") ? 1.5 : 1.0);
    };
    const auto lfo = colossus::choiceNames (colossus::spec (colossus::P::moL1Div)), delay = colossus::choiceNames (colossus::spec (colossus::P::dDiv));
    REQUIRE (lfo.size() == 11);
    REQUIRE (delay.size() == 13);
    for (int i = 0; i < lfo.size(); ++i)
    {
        INFO ("LFO " << lfo[i]);
        CHECK (colossus::lfoDivisionBeats (i) == Catch::Approx (quarterNotes (lfo[i])).epsilon (1.0e-12));
    }
    for (int i = 0; i < delay.size(); ++i)
    {
        INFO ("delay " << delay[i]);
        CHECK (colossus::noteDivisionBeats (i) == Catch::Approx (quarterNotes (delay[i])).epsilon (1.0e-6));
    }
}

TEST_CASE ("No two parameters share a name: hosts list them all in one menu", "[audit][params]")
{
    juce::StringArray seen;
    for (int i = 0; i < colossus::kNumParams; ++i)
    {
        const juce::String name (colossus::spec ((colossus::P) i).name);
        INFO (name);
        CHECK_FALSE (seen.contains (name, true));
        seen.add (name);
    }
}

TEST_CASE ("Stopping and preparing again does not flash the impact light", "[audit][impact]")
{
    const double fs = 48000.0;
    ColossusAudioProcessor p;
    setParam (p, "im_on", 1.0f);
    render (p, drumLoop (fs, 2.0));
    REQUIRE (p.meters.impactFlash.load() == 1.0f);   // the kicks did
    p.meters.impactFlash.store (0.0f);               // the editor fades it out
    render (p, makeBuffer (0.5, fs));
    CHECK (p.meters.impactFlash.load() == 0.0f);
}

TEST_CASE ("TIME and the convolution start empty when switched back on", "[audit][time][conv]")
{
    // Their long buffers are only marked as empty, not cleared: nothing that
    // was recorded before the switch-off may come back.  13 s fill the 12 s
    // input history of the convolution and the 5 s grain buffer.
    const double fs = 48000.0;
    const auto in = withSilence (pad (fs, 13.0), fs, 5.0);
    struct Case
    {
        const char* key;
        ParamMap m;
    };
    const Case cases[] = {
        { "tm_on", { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 0.0f }, { "sf_on", 0.0f }, { "tm_on", 1.0f }, { "tm_mix", 100.0f },
                     { "tm_grain_amt", 100.0f }, { "tm_grain_dens", 40.0f }, { "tm_grain_spray", 100.0f } } },
        { "c_on", { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "sf_on", 0.0f }, { "s_mix", 100.0f }, { "s_decay", 0.3f }, { "c_on", 1.0f },
                    { "c_level", 100.0f }, { "c_ir", 4.0f } } },
        // The whole of SPACE off and on: the convolution stops with it.
        { "s_on", { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "sf_on", 0.0f }, { "s_on", 1.0f }, { "s_mix", 100.0f }, { "s_decay", 0.3f }, { "c_on", 1.0f },
                    { "c_level", 100.0f }, { "c_ir", 4.0f } } },
    };
    for (const auto& c : cases)
    {
        INFO (c.key);
        ColossusAudioProcessor p;
        setParams (p, c.m);
        const int off = (int) (12.8 * fs) / 256 * 256, on = (int) (14.5 * fs) / 256 * 256;
        RenderOptions o;
        o.onBlock = [&] (ColossusAudioProcessor& q, int pos) {
            if (pos == off || pos == on)
                setParam (q, c.key, pos == on ? 1.0f : 0.0f);
        };
        const auto out = render (p, in, o);
        CHECK (rms (out, (int) (8.0 * fs), (int) fs) > 1.0e-3);   // it was working
        CHECK (peak (out, on) < 1.0e-6f);
    }
}

TEST_CASE ("A control that returns in silence brings no old sound", "[audit][safety][thickness][space][width]")
{
    // Each control is moved away while music plays (early enough to finish its
    // 0.3 s glide) and back long after the music has ended.  Nothing may still
    // hold the old sound: no filter that stood still in between, and none that
    // closed completely (the plate's damping, case s_hi_mult).  Auto-gain
    // turns down here, so SAFETY's loudness shelves are in use.
    const double fs = 48000.0;
    const auto in = withSilence (mixSum (pinkNoise (fs, 2.0, 0.12f), pad (fs, 2.0, 0.2f)), fs, 3.5);
    const ParamMap base { { "w_on", 0.0f }, { "s_on", 0.0f }, { "wd_mid", 6.0f }, { "wd_side", 12.0f }, { "wd_decor", 0.0f } };
    struct Case
    {
        const char* key;
        float value, away;
        ParamMap m;
    };
    const Case cases[] = {
        { "sf_on", 1.0f, 0.0f, {} },
        { "sf_bass_mono", 1.0f, 0.0f, {} },
        { "sf_tilt", 6.0f, 0.0f, {} },
        { "sf_lcomp", 100.0f, 0.0f, {} },
        { "t_ens_amt", 100.0f, 0.0f, { { "t_on", 1.0f } } },
        { "s_distance", 60.0f, 0.0f, { { "s_on", 1.0f }, { "s_mix", 10.0f }, { "s_decay", 0.2f } } },
        { "d_on", 1.0f, 0.0f, { { "s_distance", 100.0f }, { "d_fb", 0.0f }, { "d_sync", 0.0f }, { "d_time", 100.0f } } },
        { "s_hi_mult", 1.0f, 0.1f, { { "s_on", 1.0f }, { "s_algo", 1.0f }, { "s_mix", 100.0f }, { "s_decay", 1.0f } } },
        { "wd_decor", 100.0f, 0.0f, {} },
        { "wd_haas_amt", 100.0f, 0.0f, {} },
        { "wd_haas_mode", 0.0f, 1.0f, { { "wd_haas_amt", 100.0f } } },
    };
    for (const auto& c : cases)
        for (double leave : { 1.2, 1.3, 1.4 })
        {
            INFO (c.key << " moved away at " << leave << " s");
            ColossusAudioProcessor p;
            setParams (p, base);
            setParams (p, c.m);
            setParam (p, c.key, c.value);
            const int away = (int) (leave * fs) / 256 * 256, back = (int) (4.5 * fs) / 256 * 256;
            RenderOptions o;
            o.onBlock = [&] (ColossusAudioProcessor& q, int pos) {
                if (pos == away || pos == back)
                    setParam (q, c.key, pos == away ? c.away : c.value);
            };
            const auto out = render (p, in, o);
            CHECK (rms (out, (int) (0.5 * fs), (int) (0.5 * fs)) > 1.0e-2);   // it was working
            CHECK (peak (out, back) < 1.0e-6f);
        }
}

TEST_CASE ("Switches and layers come and go without a step", "[audit][safety][thickness][time][space][impact]")
{
    // A steady low tone: its largest second difference is below 1e-4, and a
    // step shows up in it directly.  Most of these clicked once.
    const double fs = 48000.0;
    struct Case
    {
        const char* key;
        float from, to;
        float left, right;   // level of the tone
        ParamMap m;
    };
    const ParamMap dry { { "sf_on", 0.0f }, { "s_mix", 0.0f }, { "d_level", 0.0f }, { "d_to_verb", 0.0f } };
    auto also = [] (ParamMap m, const ParamMap& extra) { for (auto& [k, v] : extra) m[k] = v; return m; };
    const Case cases[] = {
        // Bass Mono works on the side signal, Mono Safe only while the side is
        // louder than the middle, Soft Clip on loud sound, and Auto Gain takes
        // Loudness Comp with it when it has turned the sound down.
        { "sf_bass_mono", 1.0f, 0.0f, 0.3f, 0.15f, {} },
        { "sf_bass_mono", 0.0f, 1.0f, 0.3f, 0.15f, {} },
        { "sf_mono_safe", 1.0f, 0.0f, 0.15f, -0.12f, { { "sf_bass_mono", 0.0f }, { "sf_autogain", 0.0f } } },
        { "sf_mono_safe", 0.0f, 1.0f, 0.15f, -0.12f, { { "sf_bass_mono", 0.0f }, { "sf_autogain", 0.0f } } },
        { "sf_clip", 1.0f, 0.0f, 0.9f, 0.9f, {} },
        { "sf_clip", 0.0f, 1.0f, 0.9f, 0.9f, {} },
        { "sf_autogain", 1.0f, 0.0f, 0.08f, 0.08f, { { "wd_on", 1.0f }, { "wd_mid", 6.0f }, { "sf_lcomp", 100.0f } } },
        // THICKNESS: a layer comes in with an empty delay line.
        { "t_dbl_amt", 0.0f, 60.0f, 0.3f, 0.15f, { { "t_on", 1.0f } } },
        { "t_ens_amt", 0.0f, 60.0f, 0.3f, 0.15f, { { "t_on", 1.0f } } },
        { "t_uni_amt", 0.0f, 60.0f, 0.3f, 0.15f, { { "t_on", 1.0f } } },
        { "t_uni_voices", 2.0f, 7.0f, 0.3f, 0.15f, { { "t_on", 1.0f }, { "t_uni_amt", 60.0f } } },
        { "t_oct_p1", 0.0f, 60.0f, 0.3f, 0.15f, { { "t_on", 1.0f } } },
        { "t_fifth", 0.0f, 60.0f, 0.3f, 0.15f, { { "t_on", 1.0f } } },
        { "t_on", 0.0f, 1.0f, 0.3f, 0.15f, { { "t_dbl_amt", 40.0f }, { "t_ens_amt", 40.0f }, { "t_uni_amt", 40.0f }, { "t_oct_p1", 40.0f }, { "t_fifth", 40.0f } } },
        // TIME: grains that read across the start of the recording.
        { "tm_on", 0.0f, 1.0f, 0.3f, 0.15f, { { "tm_blur", 0.0f }, { "tm_grain_amt", 50.0f }, { "tm_mix", 60.0f } } },
        // Braam raises settings of SPACE (THICKNESS is out of the mix here).
        { "im_braam", 0.0f, 1.0f, 0.3f, 0.15f, { { "im_on", 1.0f }, { "s_on", 1.0f }, { "t_mix", 0.0f } } },
        // SPACE: Distance's filter in the direct sound, with no echoes or reverb in the mix.
        { "s_on", 0.0f, 1.0f, 0.5f, 0.5f, also (dry, { { "d_on", 1.0f }, { "s_distance", 100.0f } }) },
        { "s_distance", 0.0f, 100.0f, 0.5f, 0.5f, also (dry, { { "s_on", 1.0f } }) },
    };
    for (const auto& c : cases)
    {
        auto in = sine (fs, 3.0, 60.0, 1.0f);
        in.applyGain (0, 0, in.getNumSamples(), c.left);
        in.applyGain (1, 0, in.getNumSamples(), c.right);
        for (int shift : { 0, 1, 2 })
        {
            INFO (c.key << " " << c.from << " -> " << c.to << ", block " << shift);
            ColossusAudioProcessor p;
            setParams (p, { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 0.0f } });
            setParams (p, c.m);
            setParam (p, c.key, c.from);
            const int at = (int) (2.0 * fs) / 256 * 256 + shift * 256;
            RenderOptions o;
            o.onBlock = [&] (ColossusAudioProcessor& q, int pos) {
                if (pos == at)
                    setParam (q, c.key, c.to);
            };
            const auto out = render (p, in, o);
            float bend = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = (int) (1.5 * fs); i < out.getNumSamples(); ++i)
                    bend = std::max (bend, std::abs (out.getSample (ch, i) - 2.0f * out.getSample (ch, i - 1) + out.getSample (ch, i - 2)));
            CHECK (bend < 1.0e-3f);
        }
    }
}

TEST_CASE ("A hit at the start of playback reaches the layers in full", "[audit][thickness][time]")
{
    // Layers that come in during playback fade their input in over 10 ms.  At
    // the start that would take the attack off the first hit in every copy: it
    // would leave 5 % of this burst's energy (14 % in the unison).
    const double fs = 48000.0;
    for (const char* key : { "t_dbl_amt", "t_ens_amt", "t_uni_amt", "t_oct_p1", "t_fifth", "tm_grain_amt" })
    {
        // Energy that the layer adds to a 4 ms burst `at` samples into playback.
        auto added = [&] (int at) {
            Stereo in (2, (int) (1.5 * fs)), wet[2];
            in.clear();
            for (int i = 0; i < 192; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    in.setSample (ch, at + i, 0.5f * std::sin (6.2831853f * 1000.0f * (float) i / (float) fs));
            for (int k = 0; k < 2; ++k)
            {
                ColossusAudioProcessor p;
                setParams (p, { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 0.0f }, { "sf_on", 0.0f }, { "t_on", 1.0f }, { "tm_on", 1.0f },
                                { "tm_blur", 0.0f }, { "tm_grain_dens", 100.0f } });
                setParam (p, key, k == 0 ? 0.0f : 100.0f);
                wet[k] = render (p, in);
            }
            double e = 0.0;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < in.getNumSamples(); ++i)
                    e += std::pow ((double) wet[1].getSample (ch, i) - (double) wet[0].getSample (ch, i), 2.0);
            return e;
        };
        INFO (key);
        CHECK (added (0) > 0.2 * added (4800));
    }
}

TEST_CASE ("A start of playback depends on the settings alone", "[audit][start]")
{
    // A fresh instance with the settings made first, as the reference.  The
    // other instance comes from the settings before, gets the new ones only
    // after prepareToPlay, as from some hosts, and then starts once more.
    // Nothing may be left over from before, not even in the last bit.  (The
    // tempo is not the 120 BPM that the plug-in assumes until it plays.)
    const double fs = 48000.0;
    const auto in = drumLoop (fs, 0.2);
    std::vector<std::pair<juce::String, juce::MemoryBlock>> states;
    ColossusAudioProcessor maker;
    for (int i = 0; i < (int) colossus::factoryPresets().size(); ++i)
    {
        maker.presets.loadFactory (i);
        states.push_back ({ colossus::factoryPresets()[(size_t) i].name, {} });
        maker.getStateInformation (states.back().second);
    }
    // What no factory preset uses.
    const std::pair<const char*, ParamMap> more[] = {
        { "8 lines, Householder", { { "s_lines", 0.0f }, { "s_matrix", 0.0f }, { "s_mix", 60.0f }, { "s_size", 5.0f } } },
        { "16 lines, Hadamard, frozen", { { "s_freeze", 1.0f }, { "s_mix", 60.0f } } },
        { "Plate, synced pre-delay", { { "s_algo", 1.0f }, { "s_pd_sync", 1.0f }, { "s_pd_div", 0.0f }, { "s_mix", 60.0f } } },
        { "Gate, swell, ducking", { { "s_gate", 1.0f }, { "s_swell", 40.0f }, { "s_duck", 60.0f }, { "s_mix", 60.0f } } },
        { "Delay, synced", { { "d_on", 1.0f }, { "d_mode", 2.0f }, { "d_sync", 1.0f }, { "d_div", 0.0f }, { "d_level", 100.0f } } },
        { "TIME, small window, MultiRes", { { "tm_on", 1.0f }, { "tm_window", 0.0f }, { "tm_mode", 1.0f }, { "tm_blur", 100.0f }, { "tm_mix", 70.0f } } },
        { "TIME, frozen", { { "tm_on", 1.0f }, { "tm_freeze", 1.0f }, { "tm_mix", 70.0f } } },
        { "Classic Haas, all-pass decorrelation", { { "wd_haas_amt", 60.0f }, { "wd_haas_mode", 1.0f }, { "wd_mono_in", 1.0f }, { "wd_decor", 80.0f }, { "wd_decor_type", 1.0f } } },
        { "Trims and Mix", { { "in_trim", -12.0f }, { "out_gain", 9.0f }, { "mix", 40.0f } } },
        { "Bypass", { { "bypass", 1.0f } } },
    };
    for (const auto& [name, m] : more)
    {
        ColossusAudioProcessor p;
        setParams (p, m);
        states.push_back ({ name, {} });
        p.getStateInformation (states.back().second);
    }

    FakePlayHead playHead;
    playHead.bpm = 97.0;
    ColossusAudioProcessor used;
    used.setPlayHead (&playHead);
    for (const auto& [name, state] : states)
    {
        INFO (name);
        ColossusAudioProcessor fresh;
        fresh.setPlayHead (&playHead);
        fresh.setStateInformation (state.getData(), (int) state.getSize());
        prepare (fresh, fs);
        const auto first = renderPrepared (fresh, in);

        prepare (used, fs);
        used.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (difference (renderPrepared (used, in), first) == 0.0f);
        prepare (used, fs);
        CHECK (difference (renderPrepared (used, in), first) == 0.0f);
    }
}

TEST_CASE ("A start keeps no filter design from almost the same settings", "[audit][start]")
{
    // A filter is only redesigned when its setting has moved far enough.  So
    // this one prepares with every control a hair away from where it plays.
    const double fs = 48000.0;
    const auto in = mixSum (drumLoop (fs, 0.3), pad (fs, 0.3));
    const ParamMap settings { { "w_on", 1.0f }, { "w_pb_amt", 50.0f }, { "w_sub_amt", 50.0f }, { "w_shelf", 4.0f }, { "w_contour", 60.0f },
                              { "t_on", 1.0f }, { "t_sat_drive", 40.0f }, { "t_sat_x1", 300.0f }, { "t_sat_x2", 4000.0f }, { "t_air", 40.0f },
                              { "t_air_freq", 6000.0f }, { "t_air_shelf", 4.0f }, { "t_dist_amt", 40.0f }, { "l_on", 1.0f }, { "l_ott_depth", 40.0f }, { "l_smile", 40.0f },
                              { "wd_on", 1.0f }, { "wd_lo_width", 50.0f }, { "wd_decor", 50.0f }, { "s_on", 1.0f }, { "s_distance", 40.0f },
                              { "d_on", 1.0f }, { "d_sync", 0.0f }, { "d_time", 30.0f }, { "d_fb", 60.0f }, { "d_level", 100.0f } };
    ColossusAudioProcessor fresh;
    setParams (fresh, settings);
    juce::MemoryBlock state;
    fresh.getStateInformation (state);
    fresh.setStateInformation (state.getData(), (int) state.getSize());
    prepare (fresh, fs);
    const auto expected = renderPrepared (fresh, in);
    for (float hair : { 5.0e-6f, 1.0e-4f })
    {
        ColossusAudioProcessor p;
        setParams (p, settings);
        for (int i = 0; i < colossus::kNumParams; ++i)
            if (colossus::kParamSpecs[i].kind == colossus::Kind::Float)
                if (auto* param = p.apvts.getParameter (colossus::kParamSpecs[i].key))
                    param->setValueNotifyingHost (param->getValue() + (param->getValue() < 0.5f ? hair : -hair));
        prepare (p, fs);
        p.setStateInformation (state.getData(), (int) state.getSize());
        INFO ("moved by " << hair << " of the range");
        CHECK (difference (renderPrepared (p, in), expected) == 0.0f);
    }
}

TEST_CASE ("The first sample of a start is processed like any later one", "[audit][start]")
{
    // A hit on the first sample against the same hit after a silence.  Modules
    // used to fade in and settings to glide over the first 20 to 250 ms, with
    // the unprocessed sound in their place.  (No modulation here: that would
    // be somewhere else by the time of the second hit.)
    const double fs = 48000.0;
    const ParamMap off { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 0.0f }, { "sf_on", 0.0f }, { "s_mod_depth", 0.0f }, { "d_mod", 0.0f } };
    const std::pair<const char*, ParamMap> cases[] = {
        { "WEIGHT", { { "w_on", 1.0f }, { "w_pb_amt", 80.0f }, { "w_sub_amt", 60.0f }, { "w_shelf", 9.0f }, { "w_contour", 80.0f } } },
        { "THICKNESS", { { "t_on", 1.0f }, { "t_sat_drive", 70.0f }, { "t_sat_lo", 80.0f }, { "t_sat_mid", 80.0f }, { "t_sat_hi", 80.0f }, { "t_air", 60.0f }, { "t_dist_amt", 50.0f } } },
        { "LOUDNESS", { { "l_on", 1.0f }, { "l_ott_depth", 80.0f }, { "l_ny_amt", 60.0f }, { "l_ts_attack", 60.0f }, { "l_smile", 60.0f } } },
        { "WIDTH", { { "wd_on", 1.0f }, { "wd_width", 170.0f }, { "wd_decor", 70.0f }, { "wd_haas_amt", 60.0f }, { "wd_haas", 25.0f }, { "wd_haas_detune", 0.0f }, { "wd_mid", -6.0f } } },
        { "reverb, 8 lines", { { "s_on", 1.0f }, { "s_mix", 100.0f }, { "s_lines", 0.0f }, { "s_matrix", 0.0f }, { "s_size", 5.0f }, { "s_predelay", 0.0f } } },
        { "reverb, plate", { { "s_on", 1.0f }, { "s_mix", 100.0f }, { "s_algo", 1.0f }, { "s_predelay", 30.0f }, { "s_mod_rate", 0.625f } } },
        { "convolution", { { "s_on", 1.0f }, { "s_mix", 100.0f }, { "c_on", 1.0f }, { "c_ir", 3.0f }, { "c_level", 100.0f } } },
        { "delay", { { "d_on", 1.0f }, { "d_sync", 0.0f }, { "d_time", 40.0f }, { "d_fb", 60.0f }, { "d_level", 100.0f }, { "d_to_verb", 0.0f } } },
        { "TIME, resonators", { { "tm_on", 1.0f }, { "tm_blur", 0.0f }, { "tm_res_amt", 100.0f }, { "tm_mix", 80.0f } } },
        { "MOTION, filter", { { "mo_on", 1.0f }, { "mo_filt_type", 1.0f }, { "mo_filt_cut", 400.0f }, { "mo_pan_depth", 0.0f }, { "mo_breathe", 0.0f } } },
        { "SAFETY", { { "sf_on", 1.0f }, { "sf_autogain", 0.0f }, { "sf_bass_mono", 1.0f }, { "sf_bass_freq", 300.0f }, { "sf_tilt", 6.0f }, { "sf_ceiling", -9.0f } } },
        { "trims and Mix", { { "in_trim", -12.0f }, { "out_gain", 9.0f }, { "mix", 40.0f }, { "wd_on", 1.0f }, { "wd_mid", -12.0f } } },
        { "clipper and limiter", { { "in_trim", 24.0f }, { "sf_ceiling", -6.0f } } },
        { "bypass", { { "bypass", 1.0f }, { "wd_on", 1.0f }, { "wd_mid", -12.0f } } },
    };
    const auto burst = pinkNoise (fs, 0.1, 0.2f);
    const int len = (int) (0.25 * fs);
    for (const auto& [name, m] : cases)
    {
        // What comes out from the hit on, 0.25 s of it.
        auto hit = [&, &settings = m] (int at, bool late) {
            ColossusAudioProcessor p;
            setParams (p, off);
            if (late)
                prepare (p, fs);
            setParams (p, settings);
            juce::MemoryBlock state;
            p.getStateInformation (state);
            if (late)   // as a host does it: this loads the impulse
                p.setStateInformation (state.getData(), (int) state.getSize());
            else
                prepare (p, fs);
            Stereo in (2, at + len), out (2, len);
            in.clear();
            for (int ch = 0; ch < 2; ++ch)
                in.copyFrom (ch, at, burst, ch, 0, burst.getNumSamples());
            const auto all = renderPrepared (p, in);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, 0, all, ch, at, len);
            return out;
        };
        INFO (name);
        const auto expected = hit ((int) fs, false);
        REQUIRE (peak (expected) > 0.01f);
        CHECK (difference (hit (0, false), expected) < 0.01f * peak (expected));
        CHECK (difference (hit (0, true), expected) < 0.01f * peak (expected));   // settings made after prepareToPlay
    }
}

TEST_CASE ("When the host stops the sound without preparing again, nothing is left of it", "[audit][start]")
{
    // VST3 setProcessing (false) and Audio Unit Reset: JUCE calls reset().
    const double fs = 48000.0;
    Stereo silence (2, (int) (0.5 * fs));
    silence.clear();
    ParamMap frozen { kEverything };
    frozen["s_freeze"] = frozen["tm_freeze"] = 1.0f;
    frozen["d_fb"] = 95.0f;
    for (const ParamMap& m : { kEverything, frozen })
    {
        ColossusAudioProcessor p;
        setParams (p, m);
        prepare (p, fs);
        renderPrepared (p, drumLoop (fs, 1.0));
        REQUIRE (peak (renderPrepared (p, silence)) > 0.01f);
        p.reset();
        CHECK (peak (renderPrepared (p, silence)) < 1.0e-6f);
    }

    // A bounce after it is like the bounce of a fresh instance, to the last
    // bit, with the preset and the tempo changed in between.
    const auto in = drumLoop (fs, 0.2);
    FakePlayHead before, after;
    before.bpm = 133.0;
    after.bpm = 97.0;
    const auto& presets = colossus::factoryPresets();
    ColossusAudioProcessor source;
    for (int i = 0; i < (int) presets.size(); i += 2)
    {
        INFO (presets[(size_t) i].name);
        juce::MemoryBlock state;
        source.presets.loadFactory (i);
        source.getStateInformation (state);
        ColossusAudioProcessor used, fresh;
        used.setNonRealtime (true);
        fresh.setNonRealtime (true);
        fresh.setPlayHead (&after);
        fresh.setStateInformation (state.getData(), (int) state.getSize());
        prepare (fresh, fs);

        used.setPlayHead (&before);
        used.presets.loadFactory ((i * 31 + 17) % (int) presets.size());
        prepare (used, fs);
        renderPrepared (used, in);
        used.reset();
        used.setPlayHead (&after);
        used.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (difference (renderPrepared (used, in), renderPrepared (fresh, in)) == 0.0f);
    }

    // Stopped on a hit, with IMPACT holding the reverb's level and decay, and
    // with grains and a drifting delay, which draw random numbers.
    ParamMap hit { kEverything };
    hit["d_sync"] = 0.0f;
    hit["d_time"] = 20.0f;
    hit["d_mod"] = hit["d_level"] = 100.0f;
    hit["tm_blur"] = 0.0f;
    hit["tm_grain_amt"] = hit["tm_grain_dens"] = 100.0f;
    hit["im_tail"] = hit["im_contrast"] = 100.0f;
    hit["s_mix"] = 50.0f;
    hit["s_predelay"] = 0.0f;
    ColossusAudioProcessor p;
    p.setNonRealtime (true);
    setParams (p, hit);
    prepare (p, fs);
    const auto first = renderPrepared (p, in);
    renderPrepared (p, makeBuffer (0.1, fs));
    renderPrepared (p, drumLoop (fs, 0.05));
    p.reset();
    CHECK (difference (renderPrepared (p, in), first) == 0.0f);
}

TEST_CASE ("Auto Gain keeps its level over a stop, but a bounce does not depend on it", "[audit][start][safety]")
{
    // Some hosts send a reset at every press of Play.
    const double fs = 48000.0;
    const auto music = pinkNoise (fs, 4.0, 0.05f);
    const ParamMap loud { { "w_on", 0.0f }, { "s_on", 0.0f }, { "wd_on", 1.0f }, { "wd_mid", 12.0f }, { "wd_side", 12.0f } };
    enum Before { nothing, playing, stopped };
    auto start = [&] (Before before, bool offline = false, bool switchedOff = false) {
        ColossusAudioProcessor p;
        p.setNonRealtime (offline);
        setParams (p, loud);
        prepare (p, fs);
        if (before != nothing)
            renderPrepared (p, music);
        if (before == stopped)
            p.reset();
        if (switchedOff)
            setParam (p, "sf_autogain", 0.0f);
        return renderPrepared (p, music);
    };
    auto opening = [&] (Before before) { return toDb (rms (start (before), (int) (0.05 * fs), (int) (0.25 * fs))); };
    INFO ("the same music on the first start " << opening (nothing) << " dB, going on " << opening (playing) << " dB, after a stop " << opening (stopped) << " dB");
    CHECK (opening (nothing) > opening (playing) + 3.0);
    CHECK (std::abs (opening (stopped) - opening (playing)) < 0.5);
    // From the first sample on: the gain between the two starts does not glide.
    const auto first = start (nothing), again = start (stopped);
    const int latency = ColossusAudioProcessor().getLatencySamples();
    auto gain = [&] (int at) { return toDb (rms (again, latency + at, 16) / rms (first, latency + at, 16)); };
    INFO ("gain at the first samples " << gain (0) << " dB, 2 ms later " << gain (96) << " dB");
    CHECK (std::abs (gain (0) - gain (96)) < 0.1);
    CHECK (difference (start (stopped, true), start (nothing, true)) == 0.0f);
    CHECK (difference (start (stopped, false, true), start (nothing, false, true)) == 0.0f);   // at 0 dB at once
}

TEST_CASE ("The length of the tail is known before anything plays", "[audit][start]")
{
    // A host may ask for it between prepareToPlay and the first block.
    const double fs = 48000.0;
    for (const ParamMap& m : { ParamMap {}, ParamMap { { "s_decay", 0.5f }, { "c_on", 1.0f }, { "c_ir", 4.0f } }, ParamMap { { "s_freeze", 1.0f } },
                               ParamMap { { "s_on", 0.0f }, { "d_on", 1.0f }, { "d_fb", 80.0f } }, ParamMap { { "s_on", 0.0f } } })
    {
        ColossusAudioProcessor p;
        setParams (p, m);
        prepare (p, fs);
        const double tail = p.getTailLengthSeconds();
        renderPrepared (p, makeBuffer (0.1, fs));
        CHECK (tail == Catch::Approx (p.getTailLengthSeconds()));
    }
}

TEST_CASE ("Bypassed from the first block on, the input comes out untouched", "[audit][start]")
{
    const double fs = 48000.0;
    const auto in = pinkNoise (fs, 0.3, 0.2f);
    for (bool byHost : { true, false })
    {
        ColossusAudioProcessor p;
        prepare (p, fs);
        if (! byHost)
            setParam (p, "bypass", 1.0f);
        Stereo out (in);
        juce::MidiBuffer midi;
        for (int pos = 0; pos < out.getNumSamples(); pos += 256)
        {
            juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, std::min (256, out.getNumSamples() - pos));
            if (byHost)
                p.processBlockBypassed (view, midi);
            else
                p.processBlock (view, midi);
        }
        INFO ((byHost ? "by the host" : "by the parameter"));
        CHECK (difference (out, in, p.getLatencySamples()) < 1.0e-6f);
    }
}

TEST_CASE ("Unison voices added during playback have their own delay", "[audit][thickness]")
{
    // Each voice follows the dry sound by 3 ms or more.  Added voices used to
    // start right on top of it and drift away over some seconds.
    const double fs = 48000.0;
    const int at = (int) (0.5 * fs) / 256 * 256, hit = at + (int) (0.2 * fs);
    Stereo in (2, hit + 9600);
    in.clear();
    in.setSample (0, hit, 0.5f);
    in.setSample (1, hit, 0.5f);
    ColossusAudioProcessor p;
    setParams (p, { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 0.0f }, { "sf_on", 0.0f }, { "t_on", 1.0f }, { "t_uni_amt", 100.0f }, { "t_uni_voices", 2.0f } });
    RenderOptions o;
    o.onBlock = [&] (ColossusAudioProcessor& q, int pos) {
        if (pos == at)
            setParam (q, "t_uni_voices", 8.0f);
    };
    const auto out = render (p, in, o);
    const int dry = hit + p.getLatencySamples(), ms = (int) (0.001 * fs);
    CHECK (peak (out, dry + ms / 2, 2 * ms) < 0.01f * peak (out, dry + 3 * ms, 57 * ms));
}

TEST_CASE ("User impulses in FLAC load through Core Audio (the file chooser offers them)", "[audit][conv]")
{
    const juce::File afconvert ("/usr/bin/afconvert");
    if (! afconvert.existsAsFile())
        SKIP ("afconvert not available");
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("colossus_audit_flac");
    dir.deleteRecursively();
    REQUIRE (dir.createDirectory());
    const auto wav = dir.getChildFile ("ir.wav"), flacFile = dir.getChildFile ("ir.flac");
    {
        // A short decaying noise burst as a 24-bit stereo WAV.
        juce::AudioBuffer<float> ir (2, 24000);
        juce::Random rng (5);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < ir.getNumSamples(); ++i)
                ir.setSample (ch, i, (rng.nextFloat() * 2.0f - 1.0f) * std::exp (-(float) i / 4000.0f) * 0.5f);
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::OutputStream> stream = wav.createOutputStream();
        REQUIRE (stream != nullptr);
        auto w = fmt.createWriterFor (stream, juce::AudioFormatWriterOptions {}.withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24));
        REQUIRE (w != nullptr);
        REQUIRE (w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples()));
    }
    juce::ChildProcess conv;
    REQUIRE (conv.start (juce::StringArray { afconvert.getFullPathName(), "-f", "flac", "-d", "flac", wav.getFullPathName(), flacFile.getFullPathName() }));
    conv.waitForProcessToFinish (20000);
    REQUIRE (flacFile.existsAsFile());

    juce::AudioBuffer<float> loaded;
    double rate = 0.0;
    CHECK (colossus::IRLibrary::loadFile (flacFile, loaded, rate));
    CHECK (rate == 48000.0);
    CHECK (loaded.getNumChannels() == 2);
    CHECK (loaded.getNumSamples() >= 24000);
    CHECK (loaded.getMagnitude (0, 0, 2000) > 0.1f);
    dir.deleteRecursively();
}

TEST_CASE ("Preset name, user impulse and editor scale survive a session save and load", "[audit][state]")
{
    juce::MemoryBlock saved;
    {
        ColossusAudioProcessor p;
        p.presets.loadFactory (3);
        p.setUserImpulse (juce::File ("/Users/someone/IRs/Hall.wav"));
        p.props.setUiScale (0.85);
        p.getStateInformation (saved);
    }
    // The stored format is the same as before: properties on the root element.
    auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    REQUIRE (xml != nullptr);
    CHECK (xml->getStringAttribute ("presetName") == juce::String (colossus::factoryPresets()[3].name));
    CHECK (xml->getStringAttribute ("userIR") == "/Users/someone/IRs/Hall.wav");
    CHECK (xml->getDoubleAttribute ("uiScale") == Catch::Approx (0.85).epsilon (1.0e-9));

    ColossusAudioProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (q.presets.currentName() == juce::String (colossus::factoryPresets()[3].name));
    CHECK (q.props.userIR() == "/Users/someone/IRs/Hall.wav");
    CHECK (q.props.uiScale() == Catch::Approx (0.85).epsilon (1.0e-9));
    CHECK (q.apvts.getRawParameterValue ("c_ir")->load() == (float) colossus::IRLibrary::kUserIndex);

    // A session from before the editor stored a scale, or a corrupt one.
    xml->removeAttribute ("uiScale");
    xml->setAttribute ("presetName", "Old Session");
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    q.props.setUiScale (1.2);
    q.setStateInformation (old.getData(), (int) old.getSize());
    CHECK (q.props.uiScale() == 0.0);
    CHECK (q.presets.currentName() == "Old Session");
}

TEST_CASE ("The host hears about every change to the preset, and a crash keeps it", "[audit][state]")
{
    // Counts what a host would see: parameter edits and "the state changed" notices.
    struct HostSpy final : juce::AudioProcessorListener
    {
        int stateNotices = 0, paramEdits = 0;
        void reset() { stateNotices = paramEdits = 0; }
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { ++paramEdits; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override
        {
            if (d.nonParameterStateChanged)
                ++stateNotices;
        }
    };
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("colossus_dirty_test");
    tmp.deleteRecursively();

    ColossusAudioProcessor p;
    p.presets.setUserFolder (tmp);
    HostSpy host;
    p.addListener (&host);

    // Loading a preset: the knobs move and the name changes, both reach the host.
    p.presets.loadFactory (5);
    CHECK (host.paramEdits > 0);
    CHECK (host.stateNotices > 0);

    // Saving the sound under a new name changes no knob: only the notice says so.
    host.reset();
    REQUIRE (p.presets.saveUser ("Crash Test"));
    CHECK (host.paramEdits == 0);
    CHECK (host.stateNotices > 0);

    // Another impulse file while "User" is already selected: no knob moves either.
    p.setUserImpulse (juce::File ("/Users/someone/IRs/A.wav"));
    host.reset();
    p.setUserImpulse (juce::File ("/Users/someone/IRs/B.wav"));
    CHECK (host.stateNotices > 0);

    // Undo goes back to the old name: the host hears that too.
    host.reset();
    p.history.undo();
    CHECK (host.stateNotices > 0);
    p.history.redo();

    // Nothing to report: the same name again, or the editor window resized.
    host.reset();
    p.props.setPresetName (p.props.presetName());
    p.props.setUiScale (1.3);
    CHECK (host.stateNotices == 0);

    // The host autosaves; then the computer crashes and the project is reopened
    // from that autosave.  The new instance comes back exactly as it was.
    juce::MemoryBlock autosave;
    p.getStateInformation (autosave);
    p.removeListener (&host);

    ColossusAudioProcessor reopened;
    HostSpy host2;
    reopened.addListener (&host2);
    reopened.setStateInformation (autosave.getData(), (int) autosave.getSize());
    CHECK (host2.stateNotices == 0);   // restoring a project does not mark it changed
    reopened.removeListener (&host2);
    CHECK (reopened.presets.currentName() == "Crash Test");
    CHECK (reopened.props.userIR() == "/Users/someone/IRs/B.wav");
    const auto& a = p.getParameters();
    const auto& b = reopened.getParameters();
    REQUIRE (a.size() == b.size());
    for (int i = 0; i < a.size(); ++i)
        CHECK (std::abs (a[i]->getValue() - b[i]->getValue()) < 1.0e-6f);
    tmp.deleteRecursively();
}

TEST_CASE ("A user impulse that cannot be loaded says so", "[audit][conv]")
{
    ColossusAudioProcessor p;
    setParams (p, { { "c_on", 1.0f } });
    p.setUserImpulse (juce::File ("/nonexistent/colossus/Hall.wav"));   // also selects "User"
    prepare (p);
    CHECK (p.getUserImpulseName() == "Hall (not found)");
}

TEST_CASE ("Note names typed into the root note are understood", "[audit][params]")
{
    const auto& s = colossus::spec (colossus::P::tmResRoot);
    CHECK (colossus::parseValue (s, "C1") == 36.0f);
    CHECK (colossus::parseValue (s, "f#2") == 54.0f);
    CHECK (colossus::parseValue (s, "Bb1") == 46.0f);
    CHECK (colossus::parseValue (s, "48") == 48.0f);
    for (int n = 24; n <= 72; ++n)
        CHECK (colossus::parseValue (s, colossus::formatValue (s, (float) n)) == (float) n);
}

TEST_CASE ("Worst-case block time around switches, TIME reconfiguration and recovery", "[.bench][audit]")
{
    for (double fs : { 48000.0, 192000.0 })
    {
        const int block = fs > 96000.0 ? 256 : 64;
        auto worstBlockMs = [&] (ColossusAudioProcessor& p, const Stereo& in, std::function<void (int)> atBlock) {
            Stereo out (in);
            juce::MidiBuffer midi;
            double worst = 0.0;
            int k = 0;
            for (int pos = 0; pos < out.getNumSamples(); pos += block, ++k)
            {
                atBlock (k);
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, block);
                const auto t0 = std::chrono::steady_clock::now();
                p.processBlock (view, midi);
                worst = std::max (worst, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
            }
            return worst;
        };
        const auto in = pinkNoise (fs, 4.0, 0.1f);
        const double blockMs = 1000.0 * block / fs;

        {
            ColossusAudioProcessor p;
            setParams (p, { { "tm_on", 1.0f }, { "tm_mode", 1.0f }, { "tm_window", 4.0f }, { "tm_blur", 80.0f } });
            prepare (p, fs, block);
            const double steady = worstBlockMs (p, in, [] (int) {});
            const int every = (int) (0.5 * fs / block);
            const double switching = worstBlockMs (p, in, [&] (int k) {
                if (k % every == 0)
                    setParam (p, "tm_window", (float) ((k / every) % 5));
            });
            WARN ("TIME MultiRes @" << fs << " Hz, " << block << "-sample blocks (" << blockMs << " ms): worst steady "
                                    << steady << " ms, worst with window changes " << switching << " ms");
            const double toggling = worstBlockMs (p, in, [&] (int k) {
                if (k % every == 0)
                    setParam (p, "tm_on", (k / every) % 2 == 0 ? 0.0f : 1.0f);
            });
            WARN ("TIME MultiRes @" << fs << " Hz: worst with TIME switched on / off " << toggling << " ms");
        }
        {
            ColossusAudioProcessor p;
            setParams (p, { { "c_on", 1.0f }, { "c_ir", 4.0f } });
            prepare (p, fs, block);
            juce::MemoryBlock states[5];   // the user's own (number 5) is not among them
            for (int i = 0; i < 5; ++i)
            {
                ColossusAudioProcessor s;
                setParams (s, { { "c_on", 1.0f }, { "c_ir", (float) i } });
                s.getStateInformation (states[i]);
            }
            const double steady = worstBlockMs (p, in, [] (int) {});
            const int every = (int) (0.3 * fs / block);
            const double switching = worstBlockMs (p, in, [&] (int k) {
                if (k % every == 0 && k > 0)
                {
                    auto& st = states[(k / every) % 5];
                    p.setStateInformation (st.getData(), (int) st.getSize());   // builds on this thread, then hands over
                }
            });
            WARN ("Convolution @" << fs << " Hz: worst steady " << steady << " ms, worst with IR switches " << switching
                                  << " ms (block " << blockMs << " ms; the kernel build itself is not timed: it runs before the block)");
            const double toggling = worstBlockMs (p, in, [&] (int k) {
                if (k % every == 0)
                    setParam (p, "c_on", (k / every) % 2 == 0 ? 0.0f : 1.0f);
            });
            WARN ("Convolution @" << fs << " Hz: worst with it switched on / off " << toggling << " ms");
        }
        {
            EngineRig rig (kEverything, fs, block);
            rig.render (pinkNoise (fs, 1.0, 0.1f), block);
            double worst = 0.0;
            for (int i = 0; i < 20; ++i)
            {
                const auto t0 = std::chrono::steady_clock::now();
                Access::resetDsp (rig.engine);
                worst = std::max (worst, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
            }
            WARN ("Clearing the whole state after a NaN @" << fs << " Hz: worst " << worst << " ms (block " << blockMs << " ms)");
        }
    }
}
