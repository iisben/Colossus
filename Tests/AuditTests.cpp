// Regression tests for the release audit: non-finite protection, parameter
// sanitising, click-free decorrelator automation, session-level settings kept
// out of presets / undo, impulse recall on state load, and host-locked LFOs.

#include <chrono>
#include <limits>
#include <catch2/catch_approx.hpp>
#include "TestHelpers.h"
#include "DSP/Space/IRLibrary.h"
#include "Params/ParamLayout.h"
#include "DSP/Common/PitchShifter.h"
#include "Presets/FactoryPresets.h"

using namespace testutil;

namespace
{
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

TEST_CASE ("Worst-case block time around TIME reconfiguration and IR switches", "[.bench][audit]")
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
            juce::MemoryBlock states[5];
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
        }
    }
}
