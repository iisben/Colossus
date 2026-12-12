#include "LoudnessModule.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kDownThr = -28.0f, kUpThr = -40.0f, kMaxUp = 18.0f, kFloor = -75.0f;
constexpr float kKnee = 8.0f;
constexpr double kWindow[3] = { 0.010, 0.0035, 0.0012 };   // each of the two averages
constexpr double kBaseAtt[3] = { 0.006, 0.005, 0.003 };
constexpr double kBaseRel[3] = { 0.20, 0.15, 0.10 };

// How far x is above 0, with a rounded corner.
float above (float x) noexcept
{
    if (x <= -0.5f * kKnee)
        return 0.0f;
    return x >= 0.5f * kKnee ? x : (x + 0.5f * kKnee) * (x + 0.5f * kKnee) / (2.0f * kKnee);
}
} // namespace

void LoudnessModule::prepare (double sampleRate)
{
    fs = sampleRate;
    enable.prepare (fs, 20.0f);
    dryEnable.prepare (fs, 20.0f);
    for (int b = 0; b < 3; ++b)
        level[b].prepare (fs, 2.0 * kWindow[b]);
    nyHold.prepare ((int) std::lround (0.0125 * fs));
    nyAtt = onePoleCoeff (0.001f, fs);
    nyRel = onePoleCoeff (0.1f, fs);
    tsA = onePoleCoeff (0.001f, fs);
    reset();
}

void LoudnessModule::reset()
{
    enable.snap();
    dryEnable.snap();
    wasIdle = ! enable.active();
    for (int c = 0; c < 2; ++c)
    {
        xo1[c].reset();
        xo2[c].reset();
        apLo[c].reset();
        dryAp1[c].reset();
        dryAp2[c].reset();
        outAp1[c].reset();
        outAp2[c].reset();
        smLo[c].reset();
        smMid[c].reset();
        smHi[c].reset();
    }
    for (int b = 0; b < 3; ++b)
    {
        level[b].reset();
        gainNow[b] = 1.0f;
        gainStep[b] = 0.0f;
    }
    nyHold.reset();
    nyEnv = 0.0f;
    tsDb = 0.0f;
    for (auto* r : { &depthDown, &depthUp, &nyAmt, &tsAtt, &tsSus, &mix })
        r->reset (r->target);
    for (auto& r : outG)
        r.reset (r.target);
    dX1 = dX2 = dTime = dSmile = -1.0f;
}

void LoudnessModule::updateControl (const ParamEngine& pe, bool engaged)
{
    enable.setTarget (engaged);
    dryEnable.setTarget (engaged && mixedDry);

    const float x2 = pe.get (P::lOttX2), x1 = std::min (pe.get (P::lOttX1), 0.5f * x2);
    if (std::abs (x1 - dX1) > 0.1f)
    {
        for (int c = 0; c < 2; ++c)
        {
            xo1[c].set (x1, fs);
            dryAp1[c].set (x1, 0.70710678f, fs);
            outAp1[c].set (x1, 0.70710678f, fs);
        }
        dX1 = x1;
    }
    if (std::abs (x2 - dX2) > 0.1f)
    {
        for (int c = 0; c < 2; ++c)
        {
            xo2[c].set (x2, fs);
            apLo[c].set (x2, 0.70710678f, fs);
            dryAp2[c].set (x2, 0.70710678f, fs);
            outAp2[c].set (x2, 0.70710678f, fs);
        }
        dX2 = x2;
    }
    // Time: 0 % = 10x faster, 50 % = OTT-like, 100 % = 10x slower.
    const float t = pe.get (P::lOttTime) * 0.01f;
    if (std::abs (t - dTime) > 1.0e-3f)
    {
        const double k = std::pow (10.0, 2.0 * ((double) t - 0.5));
        for (int b = 0; b < 3; ++b)
            level[b].set (kWindow[b] * std::clamp (k, 1.0, 2.0), std::max (0.0005, kBaseAtt[b] * k), std::max (0.01, kBaseRel[b] * k));
        dTime = t;
    }
    const float depth = pe.get (P::lOttDepth) * 0.01f;
    const bool ottNow = depth > 0.0f || depthDown.cur > 0.0f || depthUp.cur > 0.0f;
    if (ottOn && ! ottNow)
        for (int b = 0; b < 3; ++b)
        {
            level[b].reset();
            gainNow[b] = 1.0f;
            gainStep[b] = 0.0f;
        }
    ottOn = ottNow;
    // Downward: ratio 1..10 -> slope (1 - 1/R); upward: ratio 1..4.
    const float rd = 1.0f + 9.0f * pe.get (P::lOttDown) * 0.01f;
    const float ru = 1.0f + 3.0f * pe.get (P::lOttUp) * 0.01f;
    depthDown.set (depth * (1.0f - 1.0f / rd), kTick);
    depthUp.set (depth * (1.0f - 1.0f / ru), kTick);
    outG[0].set (dbToGain (pe.get (P::lOttLo)), kTick);
    outG[1].set (dbToGain (pe.get (P::lOttMid)), kTick);
    outG[2].set (dbToGain (pe.get (P::lOttHi)), kTick);

    // NY: squash sets threshold -12..-42 dB and ratio 4..20; static make-up.
    const float sq = pe.get (P::lNySquash) * 0.01f;
    nyThr = -12.0f - 30.0f * sq;
    const float ratio = 4.0f + 16.0f * sq;
    nySlope = 1.0f - 1.0f / ratio;
    nyMakeup = 0.4f * -nyThr * nySlope;
    nyAmt.set (0.7f * pe.get (P::lNyAmt) * 0.01f, kTick);

    tsAtt.set (pe.get (P::lTsAttack) * 0.01f, kTick);
    tsSus.set (pe.get (P::lTsSustain) * 0.01f, kTick);

    const float sm = pe.get (P::lSmile) * 0.01f;
    if (std::abs (sm - dSmile) > 1.0e-3f)
    {
        for (int c = 0; c < 2; ++c)
        {
            smLo[c].lowShelf (fs, 100.0, 6.0 * sm, 0.7071);
            smMid[c].peak (fs, 1200.0, 0.5, -3.0 * sm);
            smHi[c].highShelf (fs, 7000.0, 6.0 * sm, 0.7071);
        }
        dSmile = sm;
    }
    mix.set (pe.get (P::lMix) * 0.01f, kTick);
}

void LoudnessModule::process (float* L, float* R, int n, const AnalysisView& an) noexcept
{
    if (enable.idle())
    {
        wasIdle = true;
        return;
    }
    if (wasIdle)
    {
        const auto e = enable;
        reset();
        enable = e;
        wasIdle = false;
    }

    for (int i = 0; i < n; ++i)
    {
        const float x[2] = { L[i], R[i] };
        float y[2], dry[2];
        float band[3][2];
        for (int c = 0; c < 2; ++c)
        {
            float lo, rest;
            xo1[c].process (x[c], lo, rest);
            xo2[c].process (rest, band[1][c], band[2][c]);
            band[0][c] = apLo[c].processAP (lo);
            dry[c] = dryAp2[c].processAP (dryAp1[c].processAP (x[c]));
        }

        // OTT gain computer per band (stereo-linked RMS envelope).
        const float dd = depthDown.next(), du = depthUp.next();
        for (int b = 0; b < 3; ++b)
        {
            float g = outG[b].next();
            if (ottOn)
            {
                if (level[b].push (std::max (band[b][0] * band[b][0], band[b][1] * band[b][1])))
                {
                    const float lv = level[b].level();
                    const float gDb = du * std::min (kMaxUp / 0.75f, above (kUpThr - lv)) * clamp01 ((lv - kFloor) / 10.0f) - dd * above (lv - kDownThr);
                    gainStep[b] = (dbToGain (std::min (kMaxUp, gDb)) - gainNow[b]) / (float) LevelDetector::kEvery;
                }
                gainNow[b] += gainStep[b];
                g *= gainNow[b];
            }
            band[b][0] *= g;
            band[b][1] *= g;
        }
        for (int c = 0; c < 2; ++c)
            y[c] = band[0][c] + band[1][c] + band[2][c];

        // New York compression, blended under.
        const float na = nyAmt.next();
        if (na > 0.0f)
        {
            const float sq = -nyHold.push (-std::max (y[0] * y[0], y[1] * y[1]));
            nyEnv = sq + (sq > nyEnv ? nyAtt : nyRel) * (nyEnv - sq);
            const float lv = 10.0f * std::log10 (nyEnv + 1.0e-12f);
            const float gr = above (lv - nyThr) * nySlope;
            const float g = 1.0f + na * dbToGain (nyMakeup - gr);
            y[0] *= g;
            y[1] *= g;
        }

        // Transient shaper from the shared analysis.
        const float ta = tsAtt.next(), ts = tsSus.next();
        if (ta != 0.0f || ts != 0.0f || std::abs (tsDb) > 1.0e-4f)
        {
            const auto& f = an[i];
            const float target = 12.0f * (ta * f.transient + ts * f.sustain);
            tsDb = target + tsA * (tsDb - target);
            const float g = dbToGain (tsDb);
            y[0] *= g;
            y[1] *= g;
        }

        // Mix against the all-pass-matched dry; the on/off fade goes to the
        // untouched input so switching off ends exactly on the raw signal.
        const float m = mix.next(), f = enable.next();
        for (int c = 0; c < 2; ++c)
        {
            const float s = smHi[c].process (smMid[c].process (smLo[c].process (y[c])));
            const float wet = dry[c] + m * (s - dry[c]);
            const float out = x[c] + f * (wet - x[c]);
            if (c == 0)
                L[i] = out;
            else
                R[i] = out;
        }
    }
}

void LoudnessModule::alignDry (float& l, float& r) noexcept
{
    if (dryEnable.idle())
        return;
    const float f = dryEnable.next();
    l += f * (outAp2[0].processAP (outAp1[0].processAP (l)) - l);
    r += f * (outAp2[1].processAP (outAp1[1].processAP (r)) - r);
}
} // namespace colossus
