#pragma once

#include <algorithm>
#include "../Common/DSPCommon.h"

namespace colossus
{
// Early reflections: a tapped delay line whose tap pattern comes from an
// image-source model of a shoebox room (first- and second-order images, 1/r
// spreading, wall absorption, cardioid "ears" for left/right).  The pattern is
// computed once for a unit room and its times are scaled by the room size, so
// ER spacing grows with SIZE.
class EarlyReflections
{
public:
    static constexpr int kTaps = 18;

    void prepare (double sampleRate, float maxScale)
    {
        fs = sampleRate;
        buildPattern();
        line[0].prepare ((int) (maxTime * maxScale * (float) fs) + 8);
        line[1].prepare ((int) (maxTime * maxScale * (float) fs) + 8);
        lp[0].setCutoff (9000.0f, fs);
        lp[1].setCutoff (9000.0f, fs);
        reset();
    }
    void reset() noexcept
    {
        line[0].reset();
        line[1].reset();
        lp[0].reset();
        lp[1].reset();
        scale.reset (scale.target > 0.0f ? scale.target : 1.0f);
    }
    void setScale (float s) noexcept { scale.set (std::max (0.05f, s), dsp::kTick); }
    void setAbsorption (float cutoffHz) noexcept
    {
        lp[0].setCutoff (cutoffHz, fs);
        lp[1].setCutoff (cutoffHz, fs);
    }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            line[0].push (inL[i]);
            line[1].push (inR[i]);
            const float sc = scale.next() * (float) fs;
            float l = 0.0f, r = 0.0f;
            for (int k = 0; k < kTaps; ++k)
            {
                const auto uk = (size_t) k;
                // Each ear hears mostly its own side of the source plus some crossfeed.
                const float tl = 1.0f + tapT[0][uk] * sc, tr = 1.0f + tapT[1][uk] * sc;
                l += tapG[0][uk] * (0.8f * line[0].readLinear (tl) + 0.2f * line[1].readLinear (tl));
                r += tapG[1][uk] * (0.8f * line[1].readLinear (tr) + 0.2f * line[0].readLinear (tr));
            }
            outL[i] = lp[0].lp (l);
            outR[i] = lp[1].lp (r);
        }
    }

private:
    void buildPattern()
    {
        // Unit room (metres-ish), source and two ears.
        const float room[3] = { 1.0f, 0.78f, 0.42f };
        const float src[3] = { 0.37f, 0.62f, 0.21f };
        const float earL[3] = { 0.47f, 0.24f, 0.18f }, earR[3] = { 0.53f, 0.24f, 0.18f };
        struct Img { float t, g; };
        for (int ear = 0; ear < 2; ++ear)
        {
            const float* e = ear == 0 ? earL : earR;
            std::vector<Img> imgs;
            float direct = 0.0f;
            for (int d = 0; d < 3; ++d)
                direct += (src[d] - e[d]) * (src[d] - e[d]);
            direct = std::sqrt (direct);
            for (int ix = -2; ix <= 2; ++ix)
                for (int iy = -2; iy <= 2; ++iy)
                    for (int iz = -1; iz <= 1; ++iz)
                    {
                        const int order = std::abs (ix) + std::abs (iy) + std::abs (iz);
                        if (order == 0 || order > 2)
                            continue;
                        const int idx[3] = { ix, iy, iz };
                        float p[3], dist2 = 0.0f;
                        for (int d = 0; d < 3; ++d)
                        {
                            const int k = idx[d];
                            // Image coordinate for reflection index k along axis d:
                            // even k -> k*L + s, odd k -> (k+1)*L - s.
                            p[d] = (k % 2 == 0) ? (float) k * room[d] + src[d] : (float) (k + 1) * room[d] - src[d];
                            dist2 += (p[d] - e[d]) * (p[d] - e[d]);
                        }
                        const float dist = std::sqrt (dist2);
                        // Cardioid ear: reflections from the ear's side are louder.
                        const float cosx = (p[0] - e[0]) / std::max (1.0e-3f, dist);
                        const float earGain = 0.55f + 0.45f * (ear == 0 ? -cosx : cosx);
                        const float absorb = std::pow (0.78f, (float) order);
                        imgs.push_back ({ dist - direct, absorb * earGain / std::max (0.2f, dist) });
                    }
            std::sort (imgs.begin(), imgs.end(), [] (const Img& a, const Img& b) { return a.t < b.t; });
            // Unit room: map path difference so the 18th tap lands near 80 ms at scale 1.
            const float tLast = imgs[(size_t) (kTaps - 1)].t;
            double energy = 0.0;
            for (int k = 0; k < kTaps; ++k)
            {
                tapT[ear][(size_t) k] = 0.004f + 0.076f * imgs[(size_t) k].t / tLast;
                tapG[ear][(size_t) k] = imgs[(size_t) k].g * ((k % 2 == 0) ? 1.0f : -1.0f);
                energy += (double) tapG[ear][(size_t) k] * tapG[ear][(size_t) k];
            }
            const float norm = (float) (1.0 / std::sqrt (energy));
            for (int k = 0; k < kTaps; ++k)
                tapG[ear][(size_t) k] *= norm;
        }
        maxTime = 0.085f;
    }

    double fs = 48000.0;
    float maxTime = 0.085f;
    std::array<std::array<float, kTaps>, 2> tapT {}, tapG {};
    dsp::DelayLine line[2];
    dsp::OnePole lp[2];
    dsp::Ramp scale;
};
} // namespace colossus
