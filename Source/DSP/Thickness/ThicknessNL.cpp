#include "ThicknessNL.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kTubeBias = 0.3f;
const float kTubeOff = std::tanh (kTubeBias);
const float kTubeNorm = 1.0f / (1.0f - kTubeOff * kTubeOff);   // unit slope at 0
constexpr float kDistBias = 0.2f;
const float kDistOff = std::tanh (kDistBias);
} // namespace

void ThicknessNL::prepare (double rate, int, int factor)
{
    fs = rate;
    rampLen = kTick * std::max (1, factor);
    typeStep = 1.0f / std::max (1.0f, 0.02f * (float) fs);
    for (int c = 0; c < 2; ++c)
    {
        satDc[c].prepare (fs, 8.0f);
        distDc[c].prepare (fs, 8.0f);
        exEnv[c].set (0.0005f, 0.03f, fs);
        envIn[c].set (0.005f, 0.08f, fs);
        envDist[c].set (0.005f, 0.08f, fs);
    }
    dX1 = dX2 = dAirF = dTone = -1.0f;
    setParams (cur);
    reset();
}

void ThicknessNL::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        xo1[c].reset();
        xo2[c].reset();
        satDc[c].reset();
        distDc[c].reset();
        exHP1[c].reset();
        exHP2[c].reset();
        tone[c].reset();
        exEnv[c].reset();
        envIn[c].reset();
        envDist[c].reset();
    }
    for (int b = 0; b < 3; ++b)
    {
        g[b].reset (g[b].target);
        sc[b].reset (sc[b].target);
        scPrev[b].reset (scPrev[b].target);
        w[b].reset (w[b].target);
    }
    snapTypes = true;
    dX1 = dX2 = dAirF = dTone = -1.0f;
    air.reset (air.target);
    dist.reset (dist.target);
    drive.reset (drive.target);
}

void ThicknessNL::setParams (const ThicknessNLParams& p)
{
    cur = p;
    const float x1 = std::min (p.x1, 0.4f * p.x2);
    if (std::abs (x1 - dX1) > 0.1f)
    {
        for (auto& x : xo1)
            x.set (x1, fs);
        dX1 = x1;
    }
    if (std::abs (p.x2 - dX2) > 0.1f)
    {
        for (auto& x : xo2)
            x.set (p.x2, fs);
        dX2 = p.x2;
    }
    if (std::abs (p.airFreq - dAirF) > 0.5f)
    {
        for (int c = 0; c < 2; ++c)
        {
            exHP1[c].set (p.airFreq, 0.7071f, fs);
            exHP2[c].set (p.airFreq, 0.7071f, fs);
        }
        dAirF = p.airFreq;
    }
    if (std::abs (p.distTone - dTone) > 0.5f)
    {
        for (auto& t : tone)
            t.set (p.distTone, 0.7071f, fs);
        dTone = p.distTone;
    }
    bool anySat = false;
    for (int b = 0; b < 3; ++b)
    {
        const float gb = std::max (1.0f, p.satGain[b]);
        const int t = std::clamp (p.satType[b], 0, 2);
        if (snapTypes)
        {
            type[b] = prevType[b] = t;
            typeMix[b] = 1.0f;
        }
        else if (t != type[b] && typeMix[b] >= 1.0f)
        {
            // Curve change: crossfade from the curve in use (a change during
            // a fade waits for it to finish).  The outgoing path keeps the
            // scale it had; the incoming one starts at its own.
            prevType[b] = type[b];
            type[b] = t;
            typeMix[b] = 0.0f;
            scPrev[b].reset (sc[b].cur);
            sc[b].reset (scaleFor (t, gb));
        }
        g[b].set (gb, rampLen);
        sc[b].set (scaleFor (type[b], gb), rampLen);
        scPrev[b].set (scaleFor (prevType[b], gb), rampLen);
        w[b].set (p.satWeight[b], rampLen);
        anySat = anySat || p.satWeight[b] > 0.0f || w[b].cur > 0.0f;
    }
    snapTypes = false;
    air.set (p.air, rampLen);
    dist.set (p.distAmt, rampLen);
    drive.set (p.distDrive, rampLen);

    // Re-entering a section after a pause starts from clean filter state.
    const bool airNow = p.air > 0.0f || air.cur > 0.0f, distNow = p.distAmt > 0.0f || dist.cur > 0.0f;
    if (anySat && ! satOn)
        for (int c = 0; c < 2; ++c)
        {
            xo1[c].reset();
            xo2[c].reset();
            satDc[c].reset();
        }
    if (airNow && ! airOn)
        for (int c = 0; c < 2; ++c)
        {
            exHP1[c].reset();
            exHP2[c].reset();
            exEnv[c].reset();
        }
    if (distNow && ! distOn)
        for (int c = 0; c < 2; ++c)
        {
            distDc[c].reset();
            tone[c].reset();
            envIn[c].reset();
            envDist[c].reset();
        }
    satOn = anySat;
    airOn = airNow;
    distOn = distNow;
}

// Output scale: a band peaking at kSatRef keeps its peak level.
float ThicknessNL::scaleFor (int curve, float gain) noexcept
{
    const float ref = 0.5f * (std::abs (shape (curve, gain * kSatRef)) + std::abs (shape (curve, -gain * kSatRef)));
    return kSatRef / std::max (1.0e-3f, ref);
}

float ThicknessNL::shape (int curve, float u) noexcept
{
    switch (curve)
    {
        case 0: return fastTanh (u);
        case 1: return (fastTanh (u + kTubeBias) - kTubeOff) * kTubeNorm;
        default:
        {
            // Cubic soft knee into a hard ceiling at 1 (unit slope at 0).
            const float a = std::abs (u);
            const float y = a < 1.5f ? a - a * a * a / 6.75f : 1.0f;
            return u < 0.0f ? -y : y;
        }
    }
}

void ThicknessNL::process (float* L, float* R, int n) noexcept
{
    // Band b's scaled curve, mid-crossfade between the old and new curve.
    auto curve = [this] (int b, float u, float s, float sPrev) noexcept {
        const float y = s * shape (type[b], u);
        if (typeMix[b] >= 1.0f)
            return y;
        const float yp = sPrev * shape (prevType[b], u);
        return yp + typeMix[b] * (y - yp);
    };
    float* ch[2] = { L, R };
    for (int i = 0; i < n; ++i)
    {
        const float g0 = g[0].next(), g1 = g[1].next(), g2 = g[2].next();
        const float s0 = sc[0].next(), s1 = sc[1].next(), s2 = sc[2].next();
        const float p0 = scPrev[0].next(), p1 = scPrev[1].next(), p2 = scPrev[2].next();
        for (auto& m : typeMix)
            m = std::min (1.0f, m + typeStep);
        const float w0 = w[0].next(), w1 = w[1].next(), w2 = w[2].next();
        const float a = air.next(), d = dist.next(), dr = drive.next();
        for (int c = 0; c < 2; ++c)
        {
            float x = ch[c][i];
            if (satOn)
            {
                float lo, rest, mid, hi;
                xo1[c].process (x, lo, rest);
                xo2[c].process (rest, mid, hi);
                const float res = w0 * (curve (0, g0 * lo, s0, p0) - lo)
                                  + w1 * (curve (1, g1 * mid, s1, p1) - mid)
                                  + w2 * (curve (2, g2 * hi, s2, p2) - hi);
                x += satDc[c].process (res);
            }
            if (airOn)
            {
                const float h = exHP1[c].processHP (x);
                const float e = exEnv[c].process (h) + 1.0e-5f;
                const float r = std::clamp (h / e, -2.0f, 2.0f);
                const float gen = h * (0.6f * std::abs (r) + 0.4f * r * r);
                x += a * 0.8f * exHP2[c].processHP (gen);
            }
            if (distOn)
            {
                float y = fastTanh (dr * x + kDistBias) - kDistOff;
                y = tone[c].processLP (distDc[c].process (y));
                const float ei = envIn[c].process (x), ed = envDist[c].process (y);
                const float gm = std::min (4.0f, ei / (ed + 1.0e-6f));
                x += d * y * gm;
            }
            ch[c][i] = x;
        }
    }
}
} // namespace colossus
