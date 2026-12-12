#pragma once

#include <algorithm>
#include "../Common/DSPCommon.h"

namespace colossus
{
// Early reflections of a shoebox room, from its mirror images (Allen & Berkley
// 1979) up to the fifth order.  Each ear has its own pattern: its own distance
// to every image, and more level from its own side.
//  * 44 reflections per ear.  They grow denser with time, as in a real room.
//  * The walls take the highs away: reflections run through one of three
//    filters, according to how many walls they have met.
//  * The later ones pass a short diffuser, as from walls that are not flat.
// The pattern is computed once; SIZE scales its times.  Reflections sit on
// whole samples, so the highs stay; a change of size fades from one pattern to
// the next.
class EarlyReflections
{
public:
    static constexpr int kTaps = 44;

    void prepare (double sampleRate, float maxScale)
    {
        fs = sampleRate;
        buildPattern();
        int size = 64;
        while (size < (int) (kMaxTime * maxScale * (float) fs) + 2 * kBlock + 8)
            size <<= 1;
        mask = size - 1;
        for (auto& l : line)
            l.assign ((size_t) (size + kBlock), 0.0f);
        constexpr float ms[2][2] = { { 1.37f, 3.13f }, { 1.61f, 2.71f } };
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < 2; ++k)
            {
                auto& d = diffuser[ch][k];
                d.length = std::max (1, (int) std::lround (ms[ch][k] * 0.001f * (float) fs));
                d.z.assign ((size_t) d.length, 0.0f);
            }
        reset();
    }
    void reset() noexcept
    {
        for (auto& l : line)
            std::fill (l.begin(), l.end(), 0.0f);
        for (auto& ch : diffuser)
            for (auto& d : ch)
            {
                std::fill (d.z.begin(), d.z.end(), 0.0f);
                d.pos = 0;
            }
        for (auto& ch : wall)
            for (auto& f : ch)
                f.reset();
        t = 0;
        place (scale);
        was = now;
    }
    // Once per control tick.
    void setScale (float s) noexcept
    {
        s = std::max (0.05f, s);
        if (s == scale)
            return;
        scale = s;
        place (s);
        if (t == 0)
            was = now;
    }
    void setAbsorption (float cutoffHz) noexcept
    {
        constexpr float share[3] = { 1.35f, 0.9f, 0.55f };
        for (auto& ch : wall)
            for (int g = 0; g < 3; ++g)
                ch[g].setCutoff (std::min (0.45f * (float) fs, share[g] * cutoffHz), fs);
    }

    // n is at most kTick.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        // Each ear hears mostly its own side of the source plus some of the other.
        float mix[2][dsp::kTick];
        for (int i = 0; i < n; ++i)
        {
            mix[0][i] = 0.8f * inL[i] + 0.2f * inR[i];
            mix[1][i] = 0.8f * inR[i] + 0.2f * inL[i];
        }
        float* out[2] = { outL, outR };
        for (int ch = 0; ch < 2; ++ch)
        {
            auto& l = line[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                const int p = (int) ((t + i) & mask);
                l[(size_t) p] = mix[ch][i];
                if (p < kBlock)
                    l[(size_t) (p + mask + 1)] = mix[ch][i];
            }
            float sum[3][dsp::kTick] {};
            for (int k = 0; k < kTaps; ++k)
            {
                const auto& tap = pattern[(size_t) ch][(size_t) k];
                const int dn = now[(size_t) ch][(size_t) k], dw = was[(size_t) ch][(size_t) k];
                float* __restrict y = sum[tap.group];
                const float* a = l.data() + (size_t) ((t - dn) & mask);
                if (dn == dw)
                    for (int i = 0; i < n; ++i)
                        y[i] += tap.gain * a[i];
                else
                {
                    const float* b = l.data() + (size_t) ((t - dw) & mask);
                    for (int i = 0; i < n; ++i)
                        y[i] += tap.gain * (b[i] + (float) (fade + i + 1) / (float) kBlock * (a[i] - b[i]));
                }
            }
            for (int i = 0; i < n; ++i)
            {
                float late = wall[ch][2].lp (sum[2][i]) + 0.5f * wall[ch][1].lp (sum[1][i]);
                const float mid = 0.5f * wall[ch][1].lp1();
                for (auto& d : diffuser[ch])
                {
                    const float z = d.z[(size_t) d.pos], v = late + 0.55f * z;
                    d.z[(size_t) d.pos] = v;
                    late = z - 0.55f * v;
                    if (++d.pos == d.length)
                        d.pos = 0;
                }
                out[ch][i] = wall[ch][0].lp (sum[0][i]) + mid + late;
            }
        }
        fade += n;
        if (fade >= kBlock)
            was = now;
        t += n;
    }

private:
    static constexpr int kBlock = dsp::kTick;
    static constexpr float kMaxTime = 0.125f;

    struct Tap { float time, gain; int group; };
    struct Diffuser { std::vector<float> z; int length = 1, pos = 0; };
    // One-pole low-pass that also keeps its last output.
    struct Wall
    {
        dsp::OnePole f;
        float y = 0.0f;
        void setCutoff (float hz, double rate) noexcept { f.setCutoff (hz, rate); }
        void reset() noexcept { f.reset(); y = 0.0f; }
        float lp (float x) noexcept { return y = f.lp (x); }
        float lp1() const noexcept { return y; }
    };

    void place (float s) noexcept
    {
        fade = 0;
        for (size_t ch = 0; ch < 2; ++ch)
            for (size_t k = 0; k < (size_t) kTaps; ++k)
                now[ch][k] = std::min (mask + 1 - 2 * kBlock, kBlock + (int) std::lround (pattern[ch][k].time * s * (float) fs));
    }

    void buildPattern()
    {
        // A room of 1 x 0.78 x 0.42, the source off its axis, two ears apart.
        constexpr float room[3] = { 1.0f, 0.78f, 0.42f }, src[3] = { 0.37f, 0.62f, 0.21f };
        constexpr float ears[2][3] = { { 0.46f, 0.24f, 0.18f }, { 0.54f, 0.24f, 0.18f } };
        for (size_t ear = 0; ear < 2; ++ear)
        {
            const float* e = ears[ear];
            float direct = 0.0f;
            for (int d = 0; d < 3; ++d)
                direct += (src[d] - e[d]) * (src[d] - e[d]);
            direct = std::sqrt (direct);
            std::vector<Tap> images;
            for (int ix = -5; ix <= 5; ++ix)
                for (int iy = -5; iy <= 5; ++iy)
                    for (int iz = -5; iz <= 5; ++iz)
                    {
                        const int idx[3] = { ix, iy, iz }, order = std::abs (ix) + std::abs (iy) + std::abs (iz);
                        if (order == 0 || order > 5)
                            continue;
                        float dist = 0.0f, side = 0.0f;
                        for (int d = 0; d < 3; ++d)
                        {
                            // Image k along an axis: even k -> k L + s, odd k -> (k + 1) L - s.
                            const int k = idx[d];
                            const float p = (k % 2 == 0) ? (float) k * room[d] + src[d] : (float) (k + 1) * room[d] - src[d];
                            dist += (p - e[d]) * (p - e[d]);
                            if (d == 0)
                                side = p - e[0];
                        }
                        dist = std::sqrt (dist);
                        const float cosx = side / std::max (1.0e-3f, dist);
                        const float gain = std::pow (0.84f, (float) order) * (0.6f + 0.4f * (ear == 0 ? -cosx : cosx)) / std::max (0.2f, dist);
                        images.push_back ({ dist - direct, gain, order <= 1 ? 0 : (order == 2 ? 1 : 2) });
                    }
            std::sort (images.begin(), images.end(), [] (const Tap& a, const Tap& b) { return a.time < b.time; });
            // The last one lands at 105 ms at scale 1.  Signs vary, so that the
            // lows do not pile up; first reflections keep theirs.
            const float last = images[(size_t) (kTaps - 1)].time;
            double energy = 0.0;
            uint32_t seed = 0x9e3779b9u + 0x61c88647u * (uint32_t) ear;
            for (int k = 0; k < kTaps; ++k)
            {
                auto tap = images[(size_t) k];
                seed = seed * 1664525u + 1013904223u;
                tap.time = 0.0035f + 0.1015f * tap.time / last;
                if (tap.group > 0 && (seed >> 16 & 1u) != 0u)
                    tap.gain = -tap.gain;
                energy += (double) (tap.gain * tap.gain);
                pattern[ear][(size_t) k] = tap;
            }
            for (auto& tap : pattern[ear])
                tap.gain *= (float) (1.18 / std::sqrt (energy));   // the filters take 1.4 dB
        }
    }

    double fs = 48000.0;
    int mask = 0, fade = 0;   // fade: samples since the pattern last moved
    int64_t t = 0;
    float scale = 1.0f;
    std::array<std::array<Tap, kTaps>, 2> pattern {};
    std::array<std::array<int, kTaps>, 2> now {}, was {};
    std::array<std::vector<float>, 2> line;
    Diffuser diffuser[2][2];
    Wall wall[2][3];
};
} // namespace colossus
