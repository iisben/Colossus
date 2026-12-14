// Click search (hidden, prints): parameters moved while a steady 60 Hz tone
// plays, in three kinds of tone (wide, side-heavy, hot).  A steady tone's
// largest second difference is below 1e-4 (-80 dB); a step shows up in it
// directly, so the number says how loud the click is.
//   COLOSSUS_CLICK=s_algo,d_mode ColossusTests "[.clicksearch]"   keys starting with these
//   COLOSSUS_CLICK=all ColossusTests "[.clicksearch]"             every parameter (minutes; shard it)
//   COLOSSUS_CLICK_SHARD=0/4 ...                                   this shard of the moves
//   COLOSSUS_CLICK_EXTRA=sf_on=0,s_mix=80 ...                      settings on top of the module's
// One line per move: worst second difference around the move (dB), in the
// steady state (dB), key, from, to, tone, and where the worst was (ms after
// the move).  Lists try every neighbouring pair (every pair for short lists),
// switches both ways, knobs the ends, the middle and the default.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>
#include "TestHelpers.h"

using namespace testutil;
using colossus::Kind;

namespace
{
double bend (const Stereo& b, int from, int to, int* where = nullptr)
{
    double m = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = std::max (2, from); i < to; ++i)
        {
            const double v = std::abs (b.getSample (c, i) - 2.0f * b.getSample (c, i - 1) + b.getSample (c, i - 2));
            if (v > m)
            {
                m = v;
                if (where != nullptr)
                    *where = i;
            }
        }
    return m;
}

// Settings that put the parameter's module to use.
ParamMap base (const std::string& key)
{
    ParamMap m { { "w_on", 0.0f }, { "wd_on", 0.0f }, { "s_on", 0.0f } };
    auto is = [&] (const char* pre) { return key.rfind (pre, 0) == 0; };
    if (is ("w_")) { m["w_on"] = 1; m["w_pb_amt"] = 50; m["w_sub_amt"] = 30; m["w_sine_amt"] = 30; m["w_contour"] = 30; }
    if (is ("t_")) { m["t_on"] = 1; m["t_ens_amt"] = 40; m["t_sat_drive"] = 40; m["t_dbl_amt"] = 40; m["t_uni_amt"] = 40; m["t_oct_m1"] = 20; m["t_oct_p1"] = 20; m["t_fifth"] = 20; m["t_air"] = 20; m["t_dist_amt"] = 15; }
    if (is ("l_")) { m["l_on"] = 1; m["l_ott_depth"] = 50; m["l_ny_amt"] = 30; m["l_ts_attack"] = 30; m["l_smile"] = 30; }
    if (is ("wd_")) { m["wd_on"] = 1; m["wd_decor"] = 60; m["wd_haas_amt"] = 60; m["wd_haas_detune"] = 20; m["wd_side"] = 3; }
    if (is ("s_") || is ("c_")) { m["s_on"] = 1; m["s_mix"] = 50; m["s_decay"] = 1.0f; m["s_shim_amt"] = 30; m["s_er_level"] = 50; m["s_distance"] = 30; }
    if (is ("c_")) { m["c_on"] = 1; m["c_level"] = 80; }
    if (is ("d_")) { m["d_on"] = 1; m["d_level"] = 80; m["d_fb"] = 40; m["d_sync"] = 0; m["d_time"] = 200; m["s_on"] = 1; m["s_mix"] = 20; }
    if (is ("tm_")) { m["tm_on"] = 1; m["tm_mix"] = 60; m["tm_blur"] = 50; m["tm_res_amt"] = 40; m["tm_grain_amt"] = 40; }
    if (is ("mo_")) { m["mo_on"] = 1; m["mo_filt_type"] = 1; m["mo_filt_cut"] = 400; m["mo_pan_depth"] = 60; m["mo_doppler"] = 30; m["mo_breathe"] = 20; }
    if (is ("im_")) { m["im_on"] = 1; m["s_on"] = 1; m["t_on"] = 1; }
    if (is ("sf_")) { m["wd_on"] = 1; m["wd_mid"] = 4; m["wd_side"] = 4; m["sf_tilt"] = 2; }
    if (is ("m_")) { m["w_on"] = 1; m["wd_on"] = 1; m["s_on"] = 1; }
    return m;
}

double db (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-9)); }
} // namespace

TEST_CASE ("Click search (info)", "[.clicksearch]")
{
    const char* env = std::getenv ("COLOSSUS_CLICK");
    std::vector<std::string> wanted;
    if (env != nullptr && std::string (env) != "all")
        for (juce::StringArray parts = juce::StringArray::fromTokens (env, ",", ""); const auto& s : parts)
            if (s.trim().isNotEmpty())
                wanted.push_back (s.trim().toStdString());
    if (env == nullptr)
    {
        WARN ("Set COLOSSUS_CLICK to a list of parameter key prefixes (or 'all').");
        return;
    }
    int shard = 0, shards = 1;
    if (const char* sh = std::getenv ("COLOSSUS_CLICK_SHARD"))
        if (std::sscanf (sh, "%d/%d", &shard, &shards) != 2 || shards < 1 || shard < 0 || shard >= shards)
            shard = 0, shards = 1;
    ParamMap extra;
    if (const char* ex = std::getenv ("COLOSSUS_CLICK_EXTRA"))
        for (juce::StringArray parts = juce::StringArray::fromTokens (ex, ",", ""); const auto& s : parts)
            if (s.contains ("="))
                extra[s.upToFirstOccurrenceOf ("=", false, false).trim().toStdString()] = s.fromFirstOccurrenceOf ("=", false, false).getFloatValue();

    const double fs = 48000.0;
    struct Tone { const char* name; float l, r; };
    const Tone tones[] = { { "wide", 0.3f, 0.15f }, { "side", 0.3f, -0.24f }, { "hot", 0.96f, 0.8f } };
    int job = 0;
    for (int k = 0; k < colossus::kNumParams; ++k)
    {
        const auto& s = colossus::spec ((colossus::P) k);
        const std::string key = s.key;
        if (key.rfind ("mo_s", 0) == 0 && key.size() > 6)   // the mod matrix's routing
            continue;
        if (! wanted.empty() && std::none_of (wanted.begin(), wanted.end(), [&] (const std::string& w) { return key.rfind (w, 0) == 0; }))
            continue;
        std::set<std::pair<float, float>> moves;
        const float lo = s.minValue, hi = s.maxValue, df = s.defaultValue;
        const float md = s.kind == Kind::Float ? 0.5f * (lo + hi) : std::round (0.5f * (lo + hi));
        if (s.kind == Kind::Bool)
            moves = { { 0.0f, 1.0f }, { 1.0f, 0.0f } };
        else if (s.kind == Kind::Choice)
        {
            for (int a = 0; a <= (int) hi; ++a)
                for (int b = 0; b <= (int) hi; ++b)
                    if (a != b && (hi <= 4.0f || std::abs (a - b) == 1))
                        moves.insert ({ (float) a, (float) b });
        }
        else
            for (float a : { lo, df, md, hi })
                for (float b : { lo, df, md, hi })
                    if (a != b)
                        moves.insert ({ a, b });

        for (const auto& [a, b] : moves)
            for (const auto& t : tones)
            {
                if (job++ % shards != shard)
                    continue;
                Stereo in = sine (fs, 3.6, 60.0, 1.0f);
                in.applyGain (0, 0, in.getNumSamples(), t.l);
                in.applyGain (1, 0, in.getNumSamples(), t.r);
                double worst = 0.0, steady = 0.0;
                int at0 = 0;
                for (int shift : { 0, 2 })
                {
                    ColossusAudioProcessor p;
                    setParams (p, base (key));
                    setParams (p, extra);
                    setParam (p, key, a);
                    const int at = (int) (2.2 * fs) / 256 * 256 + shift * 256;
                    RenderOptions o;
                    o.onBlock = [&] (ColossusAudioProcessor& q, int pos) { if (pos == at) setParam (q, key, b); };
                    const auto out = render (p, in, o);
                    steady = std::max ({ steady, bend (out, (int) (1.4 * fs), at), bend (out, at + (int) (0.8 * fs), out.getNumSamples()) });
                    int w = at;
                    const double v = bend (out, at, at + (int) (0.8 * fs), &w);
                    if (v > worst)
                    {
                        worst = v;
                        at0 = w - at;
                    }
                }
                std::printf ("%7.1f dB | steady %7.1f dB | %-14s %6g -> %-6g | %-4s | at %4d ms\n", db (worst), db (steady), s.key, a, b, t.name, at0 / 48);
                std::fflush (stdout);
            }
    }
    SUCCEED();
}

// The lists and switches the search found (December 2026), with the fixes:
// restarted engines let their input in instead of starting on a sound at once
// (late reverb, Haas lines, decorrelators, spectral engines, a reverb or delay
// coming on), the delay crossfades what it writes as well as what it reads, the
// resonator glides its loop coefficients, and equal-power blends use sine and
// cosine instead of square roots.  Worst second difference of a 60 Hz tone at
// 0.3 / 0.15 before -> after: delay mode -42 -> -88 dB, TIME's window -26 -> -78,
// resonator chord -35 -> -83, WIDTH on -18 -> -68, algorithm -41 -> -87, lines
// and matrix -37 -> -67, reverb on -34 -> -70, delay on -37 -> -71.  The loud
// tone (0.96 / 0.8) is not checked here: on it the limiter rides the gain, and
// its own work sits around -47 dB.
TEST_CASE ("Lists and switches change without a step", "[audit][space][time][width]")
{
    const double fs = 48000.0;
    struct Case
    {
        const char* key;
        float from, to;
        float limit;      // largest second difference allowed around the move
        ParamMap extra;   // on top of the module's settings
    };
    // TIME: the grains and the resonator are a rough texture of their own, so
    // each case hears only the part that changes.
    const ParamMap blurOnly { { "tm_grain_amt", 0.0f }, { "tm_res_amt", 0.0f } };
    const ParamMap resOnly { { "tm_blur", 0.0f }, { "tm_grain_amt", 0.0f } };
    const Case cases[] = {
        { "s_algo", 0.0f, 1.0f, 1.0e-3f, {} },
        { "s_algo", 1.0f, 0.0f, 1.0e-3f, {} },
        { "s_lines", 1.0f, 0.0f, 2.0e-3f, {} },
        { "s_lines", 0.0f, 1.0f, 2.0e-3f, {} },
        { "s_matrix", 1.0f, 0.0f, 2.0e-3f, {} },
        { "s_matrix", 0.0f, 1.0f, 2.0e-3f, {} },
        { "s_on", 0.0f, 1.0f, 1.0e-3f, {} },
        { "s_on", 1.0f, 0.0f, 1.0e-3f, {} },
        { "c_on", 1.0f, 0.0f, 1.0e-3f, {} },
        { "c_on", 0.0f, 1.0f, 1.0e-3f, {} },
        { "d_mode", 0.0f, 1.0f, 1.0e-3f, {} },
        { "d_mode", 1.0f, 2.0f, 1.0e-3f, {} },
        { "d_mode", 2.0f, 0.0f, 1.0e-3f, {} },
        { "d_mode", 1.0f, 0.0f, 1.0e-3f, {} },
        { "d_mode", 2.0f, 1.0f, 1.0e-3f, {} },
        { "d_mode", 0.0f, 2.0f, 1.0e-3f, {} },
        { "d_on", 0.0f, 1.0f, 1.0e-3f, {} },
        { "d_on", 1.0f, 0.0f, 1.0e-3f, {} },
        { "tm_window", 2.0f, 0.0f, 1.0e-3f, blurOnly },
        { "tm_window", 0.0f, 4.0f, 1.0e-3f, blurOnly },
        { "tm_window", 4.0f, 2.0f, 1.0e-3f, blurOnly },
        { "tm_mode", 0.0f, 1.0f, 1.0e-3f, blurOnly },
        { "tm_mode", 1.0f, 0.0f, 1.0e-3f, blurOnly },
        { "tm_res_chord", 1.0f, 0.0f, 1.0e-3f, resOnly },
        { "tm_res_chord", 3.0f, 8.0f, 1.0e-3f, resOnly },
        { "tm_res_chord", 0.0f, 2.0f, 1.0e-3f, resOnly },
        { "wd_decor_type", 1.0f, 0.0f, 1.0e-3f, {} },
        { "wd_decor_type", 0.0f, 1.0f, 1.0e-3f, {} },
        { "wd_on", 0.0f, 1.0f, 1.0e-3f, {} },
        { "wd_on", 1.0f, 0.0f, 1.0e-3f, {} },
    };
    struct Tone { const char* name; float l, r; };
    const Tone tones[] = { { "wide", 0.3f, 0.15f }, { "side-heavy", 0.3f, -0.24f } };
    for (const auto& c : cases)
        for (const auto& t : tones)
        {
            Stereo in = sine (fs, 3.4, 60.0, 1.0f);
            in.applyGain (0, 0, in.getNumSamples(), t.l);
            in.applyGain (1, 0, in.getNumSamples(), t.r);
            for (int shift : { 0, 2 })
            {
                INFO (c.key << " " << c.from << " -> " << c.to << ", " << t.name << " tone, block " << shift);
                ColossusAudioProcessor p;
                setParams (p, base (c.key));
                setParams (p, c.extra);
                setParam (p, c.key, c.from);
                const int at = (int) (2.0 * fs) / 256 * 256 + shift * 256;
                RenderOptions o;
                o.onBlock = [&] (ColossusAudioProcessor& q, int pos) { if (pos == at) setParam (q, c.key, c.to); };
                const auto out = render (p, in, o);
                REQUIRE (allFinite (out));
                const double before = bend (out, (int) (1.5 * fs), at);
                const double around = bend (out, at, at + (int) (0.8 * fs));
                INFO ("steady " << db (before) << " dB, around the move " << db (around) << " dB");
                CHECK (around < c.limit);
            }
        }
}
