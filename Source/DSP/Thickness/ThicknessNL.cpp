#include "ThicknessNL.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kTubeBias = 0.25f, kTubeShift = 0.5f;   // at rest; added when driven hard
constexpr float kDistBias = 0.3f;
constexpr float kTapeLoop = 0.18f, kIronLoop = 0.4f;    // share of the hysteresis

// The curve x / sqrt (1 + x^2).  Its antiderivative is sqrt (1 + x^2), and the
// average over the step from x0 to x1 comes out as (x0 + x1) / (root0 + root1):
// no division by a small difference.
inline float rootOf (float x) noexcept { return std::sqrt (1.0f + x * x); }
inline float curveAt (float x) noexcept { return x / rootOf (x); }

// Cubic soft knee into a hard ceiling at 1 (unit slope at 0), and its antiderivative.
inline float hardAt (float u) noexcept
{
    const float a = std::abs (u), y = a < 1.5f ? a - a * a * a / 6.75f : 1.0f;
    return u < 0.0f ? -y : y;
}
inline double hardPrim (double u) noexcept
{
    const double a = std::abs (u);
    return a < 1.5 ? a * a * (0.5 - a * a / 27.0) : a - 0.5625;
}
} // namespace

// ---------------------------------------------------------------------------
// LinearSplit
// ---------------------------------------------------------------------------
void LinearSplit::prepare (double rate, int delay)
{
    fs = rate;
    D = std::max (3, delay);
    int size = 1;
    while (size < 2 * D + 8)
        size <<= 1;
    mask = size - 1;
    in.assign ((size_t) size, 0.0f);
    for (auto& l : lp)
    {
        for (auto& r : l.ring)
            r.assign ((size_t) size, 0.0f);
        l.fc = -1.0f;
    }
    reset();
}

void LinearSplit::reset() noexcept
{
    std::fill (in.begin(), in.end(), 0.0f);
    for (auto& l : lp)
    {
        for (auto& r : l.ring)
            std::fill (r.begin(), r.end(), 0.0f);
        l.sum[0] = l.sum[1] = l.sum[2] = 0.0;
        l.state = 0.0f;
        l.fc = -1.0f;   // designed again for the exact frequency
    }
    pos = 0;
}

void LinearSplit::set (int which, float fc) noexcept
{
    auto& l = lp[which];
    if (std::abs (fc - l.fc) < 1.0e-4f * fc)
        return;
    l.fc = fc;
    // Three boxes are down 6 dB at 0.3677 fs / length.
    const double longest = 2.0 * ((double) D / 3.0) - 1.0;
    const double length = std::clamp (0.3677 * fs / (double) fc, 1.0, longest);
    const int m = 2 * (int) std::floor ((length - 1.0) / 2.0) + 1;
    l.edge = (float) (0.5 * (length - m));
    l.norm = (float) (1.0 / length);
    const double x = kPiD * fc * length / fs, box = std::pow (std::sin (x) / x, 3.0), rest = 0.5 / std::max (0.5, box);
    l.pole = rest > 0.999 ? 0.0f : (float) std::exp (-2.0 * kPiD * fc / (fs * std::sqrt (1.0 / (rest * rest) - 1.0)));
    if (m != l.m)
    {
        l.m = m;
        l.pad = D - 3 * (m + 1) / 2;
        for (int b = 0; b < 3; ++b)
        {
            l.sum[b] = 0.0;
            for (int i = 0; i < m; ++i)
                l.sum[b] += (double) l.ring[b][(size_t) ((pos - 1 - i) & mask)];
        }
    }
}

float LinearSplit::process (float x, float* out) noexcept
{
    const auto now = (size_t) pos;
    in[now] = x;
    for (int k = 0; k < 2; ++k)
    {
        auto& l = lp[k];
        float v = x;
        for (int b = 0; b < 3; ++b)
        {
            auto& r = l.ring[b];
            const float last = r[(size_t) ((pos - 1 - l.m) & mask)];
            r[now] = v;
            const float y = l.norm * ((float) l.sum[b] + l.edge * (v + last));
            // The window moves on: in comes v, out goes the oldest whole sample.
            l.sum[b] += (double) v - (double) r[(size_t) ((pos - l.m) & mask)];
            v = y;
        }
        l.ring[3][now] = v;
        v = l.ring[3][(size_t) ((pos - l.pad) & mask)];
        l.state = v + l.pole * (l.state - v);
        out[k] = l.state;
    }
    const float y = in[(size_t) ((pos - D) & mask)];
    pos = (pos + 1) & mask;
    return y;
}

// ---------------------------------------------------------------------------
// ThicknessNL
// ---------------------------------------------------------------------------
void ThicknessNL::Emphasis::set (double fLow, double fHigh, double rate) noexcept
{
    // (1 + s / wz) / (1 + s / wp), bilinear.
    const double tz = std::tan (kPiD * std::min (0.45, fLow / rate)), tp = std::tan (kPiD * std::min (0.45, fHigh / rate));
    const double zz = 1.0 / tz, pp = 1.0 / tp, n = 1.0 / (1.0 + pp);
    b0 = (float) ((1.0 + zz) * n);
    b1 = (float) ((1.0 - zz) * n);
    a1 = (float) ((1.0 - pp) * n);
}

void ThicknessNL::prepare (double rate, int, int factor)
{
    fs = rate;
    const int f = std::max (1, factor);
    rampLen = kTick * f;
    typeStep = 1.0f / std::max (1.0f, 0.02f * (float) fs);
    satFadeStep = 1.0f / std::max (1.0f, 0.01f * (float) fs);
    chargeA = 1.0f - onePoleCoeff (0.025f, fs);
    lagA = 1.0f - std::exp (-kTwoPi * 1200.0f / (float) fs);
    distLowA = 1.0f - std::exp (-kTwoPi * 90.0f / (float) fs);
    distTopA = 1.0f - std::exp (-kTwoPi * 8000.0f / (float) fs);
    tapeEmph.set (3180.0, 9540.0, fs);
    ironEmph.set (420.0, 120.0, fs);
    for (int c = 0; c < 2; ++c)
    {
        split[c].prepare (fs, baseLatency (fs / f) * f);
        satDc[c].prepare (fs, 8.0f);
        distDc[c].prepare (fs, 8.0f);
        distOut[c].prepare (fs, 8.0f);
        distMid[c].prepare (fs, 30.0f);
        exEnv[c].set (0.0005f, 0.03f, fs);
        envIn[c].set (0.005f, 0.08f, fs);
        envDist[c].set (0.005f, 0.08f, fs);
    }
    dAirF = dTone = -1.0f;
    setParams (cur);
    reset();
}

void ThicknessNL::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        split[c].reset();
        for (int b = 0; b < 3; ++b)
        {
            lastBand[c][b] = 0.0f;
            for (auto& s : sat[c][b])
                s = {};
            sat[c][b][1] = tubeAtRest();
        }
        satDc[c].reset();
        distDc[c].reset();
        distMid[c].reset();
        distOut[c].reset();
        distLow[c] = distTop[c] = 0.0f;
        distA[c] = { kDistBias, rootOf (kDistBias) };
        distB[c] = {};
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
    satWait = 0;
    satFade = 1.0f;
    dAirF = dTone = -1.0f;
    air.reset (air.target);
    dist.reset (dist.target);
    drive.reset (drive.target);
}

void ThicknessNL::setParams (const ThicknessNLParams& p)
{
    cur = p;
    for (auto& s : split)
    {
        s.set (0, std::min (p.x1, 0.4f * p.x2));
        s.set (1, p.x2);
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
        const int t = std::clamp (p.satType[b], 0, kModels - 1);
        if (snapTypes)
        {
            type[b] = prevType[b] = t;
            typeMix[b] = 1.0f;
        }
        else if (t != type[b] && typeMix[b] >= 1.0f)
        {
            // Change of model: crossfade from the one in use (a change during
            // a fade waits for it to finish).  The outgoing path keeps the
            // scale it had; the incoming one starts at its own.
            prevType[b] = type[b];
            type[b] = t;
            typeMix[b] = 0.0f;
            scPrev[b].reset (sc[b].cur);
            sc[b].reset (scaleFor (t, gb));
            for (int c = 0; c < 2; ++c)
                sat[c][b][t] = t == 1 ? tubeAtRest() : ModelState {};
        }
        g[b].set (gb, rampLen);
        sc[b].set (scaleFor (type[b], gb), rampLen);
        scPrev[b].set (scaleFor (prevType[b], gb), rampLen);
        w[b].set (p.satWeight[b], rampLen);
        anySat = anySat || p.satWeight[b] > 0.0f || w[b].cur > 0.0f;
    }
    air.set (p.air, rampLen);
    dist.set (p.distAmt, rampLen);
    drive.set (p.distDrive, rampLen);

    // Re-entering a section after a pause starts from clean filter state.
    const bool airNow = p.air > 0.0f || air.cur > 0.0f, distNow = p.distAmt > 0.0f || dist.cur > 0.0f;
    if (anySat && ! satOn)
    {
        for (int c = 0; c < 2; ++c)
        {
            satDc[c].reset();
            for (int b = 0; b < 3; ++b)
            {
                lastBand[c][b] = 0.0f;
                for (auto& s : sat[c][b])
                    s = {};
                sat[c][b][1] = tubeAtRest();
            }
        }
        // The band filters have to fill first, unless everything starts from silence.
        satWait = snapTypes ? 0 : 2 * baseLatency (fs);
        satFade = snapTypes ? 1.0f : 0.0f;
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
            distMid[c].reset();
        distOut[c].reset();
            distLow[c] = distTop[c] = 0.0f;
            distA[c] = { kDistBias, rootOf (kDistBias) };
            distB[c] = {};
            tone[c].reset();
            envIn[c].reset();
            envDist[c].reset();
        }
    snapTypes = false;
    satOn = anySat;
    airOn = airNow;
    distOn = distNow;
}

// Output scale: a band peaking at kSatRef keeps its peak level.
float ThicknessNL::scaleFor (int which, float gain) noexcept
{
    const float u = gain * kSatRef;
    // Iron: the middle between its lows, driven fully, and its highs, driven at 2/7.
    const float ref = which == 2 ? hardAt (u) : (which == 3 ? 0.5f * (curveAt (u) + 3.5f * curveAt (u / 3.5f)) : curveAt (u));
    return kSatRef / std::max (1.0e-3f, ref);
}

ThicknessNL::ModelState ThicknessNL::tubeAtRest() noexcept
{
    ModelState s;
    s.u = kTubeBias;
    s.root = rootOf (kTubeBias);
    return s;
}

// One sample through a model.  The answer belongs half a sample before x.
float ThicknessNL::model (int which, ModelState& s, float x, float gain) const noexcept
{
    if (which == 2)
    {
        const float u = gain * x;
        const double prim = hardPrim ((double) u), du = (double) u - (double) s.u;
        const float y = std::abs (du) > 1.0e-4 ? (float) ((prim - s.prim) / du) : hardAt (0.5f * (u + s.u));
        s.prim = prim;
        s.u = u;
        return y;
    }
    if (which == 1)
    {
        // The louder, the further the bias moves: grid current charges the capacitor.
        const float v = gain * x;
        s.charge += chargeA * (std::max (0.0f, curveAt (v)) - s.charge);
        const float bias = kTubeBias + kTubeShift * s.charge, u = v + bias, root = rootOf (u);
        const float rest = rootOf (bias), y = (u + s.u) / (root + s.root) - bias / rest;
        s.u = u;
        s.root = root;
        return y * rest * rest * rest;   // unit slope at rest
    }
    const Emphasis& e = which == 0 ? tapeEmph : ironEmph;
    const float in = e.b0 * x + e.b1 * s.xPre - e.a1 * s.yPre;
    s.xPre = x;
    s.yPre = in;
    const float u = gain * in, root = rootOf (u);
    const float y = (u + s.u) / (root + s.root);
    // Hysteresis: the magnetisation follows the curve only as far as the field moves.
    const float move = 2.5f * std::abs (u - s.u);
    s.mag = (s.mag + move * y) / (1.0f + move);
    s.u = u;
    s.root = root;
    const float loop = which == 0 ? kTapeLoop : kIronLoop;
    // (The field turns round with a corner; the low-pass keeps that from aliasing.)
    s.lag += lagA * (loop * (s.mag - y) - s.lag);
    const float m = y + s.lag;
    const float out = (m + e.a1 * s.xPost - e.b1 * s.yPost) / e.b0;
    s.xPost = m;
    s.yPost = out;
    return out;
}

void ThicknessNL::process (float* L, float* R, int n) noexcept
{
    float* ch[2] = { L, R };
    const float distRest = curveAt (kDistBias);
    for (int i = 0; i < n; ++i)
    {
        float gb[3], sb[3], pb[3], wb[3];
        for (int b = 0; b < 3; ++b)
        {
            gb[b] = g[b].next();
            sb[b] = sc[b].next();
            pb[b] = scPrev[b].next();
            wb[b] = w[b].next();
            typeMix[b] = std::min (1.0f, typeMix[b] + typeStep);
        }
        if (satWait > 0)
            --satWait;
        else
            satFade = std::min (1.0f, satFade + satFadeStep);
        const float a = air.next(), d = dist.next(), dr = drive.next();
        for (int c = 0; c < 2; ++c)
        {
            float low[2];
            float x = split[c].process (ch[c][i], low);
            if (satOn)
            {
                const float band[3] = { low[0], low[1] - low[0], x - low[1] };
                float res = 0.0f;
                for (int b = 0; b < 3; ++b)
                {
                    const float middle = 0.5f * (band[b] + lastBand[c][b]);
                    lastBand[c][b] = band[b];
                    if (wb[b] <= 0.0f)
                        continue;
                    float y = sb[b] * model (type[b], sat[c][b][type[b]], band[b], gb[b]);
                    if (typeMix[b] < 1.0f)
                    {
                        const float old = pb[b] * model (prevType[b], sat[c][b][prevType[b]], band[b], gb[b]);
                        y = old + typeMix[b] * (y - old);
                    }
                    res += wb[b] * (y - middle);
                }
                x += satFade * satDc[c].process (res);
            }
            if (airOn)
            {
                const float h = exHP1[c].processHP (x);
                const float e = exEnv[c].process (h) + 1.0e-5f;
                const float r = std::clamp (h / e, -1.25f, 1.25f), r2 = r * r;
                const float gen = 0.5f * h + e * (0.35f * (2.0f * r2 - 1.0f) + 0.25f * r * (4.0f * r2 - 3.0f));
                x += a * 0.8f * exHP2[c].processHP (gen);
            }
            if (distOn)
            {
                // The lows reach the first stage at half level, or they would gate everything else.
                distLow[c] += distLowA * (x - distLow[c]);
                const float u = dr * (x - 0.5f * distLow[c]) + kDistBias, root = rootOf (u);
                const float y1 = (u + distA[c].u) / (root + distA[c].root) - distRest;
                distA[c] = { u, root };
                distTop[c] += distTopA * (distMid[c].process (y1) - distTop[c]);
                const float v = 2.5f * distTop[c], root2 = rootOf (v);
                const float y2 = (v + distB[c].u) / (root2 + distB[c].root);
                distB[c] = { v, root2 };
                const float y = tone[c].processLP (distDc[c].process (y2));
                const float ei = envIn[c].process (x), ed = envDist[c].process (y);
                x += d * distOut[c].process (y * std::min (4.0f, ei / (ed + 1.0e-6f)));   // the moving gain makes a little DC again
            }
            ch[c][i] = x;
        }
    }
}
} // namespace colossus
