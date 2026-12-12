#include "DattorroPlate.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kRef = 29761.0f;
constexpr float kInLen[4] = { 142.0f, 107.0f, 379.0f, 277.0f };
constexpr float kAP1[2] = { 672.0f, 908.0f };
constexpr float kD1[2] = { 4453.0f, 4217.0f };
constexpr float kAP2[2] = { 1800.0f, 2656.0f };
constexpr float kD2[2] = { 3720.0f, 3163.0f };
constexpr float kMinScale = 0.3f, kMaxScale = 1.5f;
constexpr float kMaxExcursion = 16.0f * 1.7f;
constexpr float kTripLen = 672.0f + 4453.0f + 1800.0f + 3720.0f + 908.0f + 4217.0f + 2656.0f + 3163.0f;
} // namespace

void DattorroPlate::prepare (double sampleRate)
{
    fs = sampleRate;
    k = (float) fs / kRef;
    auto prep = [this] (DelayLine& l, float len, float scaleMax) { l.prepare ((int) ((len * scaleMax + kMaxExcursion) * k) + 16); };
    for (int i = 0; i < 4; ++i)
        prep (inAP[i].line, kInLen[i], 1.0f);
    for (int h = 0; h < 2; ++h)
    {
        prep (tankAP1[h].line, kAP1[h], kMaxScale);
        prep (tankD1[h], kD1[h], kMaxScale);
        prep (tankAP2[h].line, kAP2[h], kMaxScale);
        prep (tankD2[h], kD2[h], kMaxScale);
    }
    for (auto& s : shifters)
    {
        s.prepare (fs, 110.0f);
        s.setConvex (true);
    }
    bandwidth.setCutoff (16000.0f, fs);
    reset();
}

void DattorroPlate::reset()
{
    for (auto& a : inAP)
        a.line.reset();
    for (int h = 0; h < 2; ++h)
    {
        tankAP1[h].line.reset();
        tankD1[h].reset();
        tankAP2[h].line.reset();
        tankD2[h].reset();
        dampZ[h] = loZ[h] = feedback[h] = 0.0f;
    }
    for (auto& s : shifters)
        s.reset();
    shifters[1].setPhase (0.31f);
    shifters[3].setPhase (0.67f);
    shimRun = dualRun = false;
    dualAmt.reset (dualAmt.target);
    bandwidth.reset();
    lfoPhase = 0.0f;
    for (auto* r : { &scale, &decay, &damp, &rLo, &shim, &inGain, &excursion })
        r->reset (r->target);
}

void DattorroPlate::setControl (const PlateControl& c)
{
    const float sc = std::min (kMaxScale, std::max (kMinScale, c.scale));
    const float fz = clamp01 (c.freeze);
    const float trip = kTripLen * sc / kRef;   // seconds per trip around the figure-8

    // The decay multiplier is applied four times per trip: d^4 = 10^(-3 trip / T60).
    auto stage = [trip] (float t60) { return std::pow (10.0f, -3.0f * trip / (4.0f * std::max (0.05f, t60))); };
    const float dMid = std::min (0.9995f, stage (c.rt60));
    const float dLo = std::min (0.9995f, stage (c.rt60 * c.loMult));
    const float dHi = stage (c.rt60 * c.hiMult);
    loopGain = std::pow (dMid, 4.0f);

    // Low shelf, once per half (twice per trip): rLo^2 dMid^4 = dLo^4.
    const float rl = (dLo * dLo) / (dMid * dMid);
    aLo = std::exp (-kTwoPi * std::min (c.loX, 0.45f * (float) fs) / (float) fs);

    // Damping one-pole, twice per trip: |H(hiX)|^2 dMid^4 = dHi^4.  Solving
    // |(1-a)/(1-a e^-jw)| = t for the pole a gives a = B - sqrt(B^2 - 1).
    const float t = std::min (0.9999f, (dHi * dHi) / (dMid * dMid));
    const float w = kTwoPi * std::min (c.hiX, 0.45f * (float) fs) / (float) fs;
    const float B = (1.0f - t * t * std::cos (w)) / (1.0f - t * t);
    // Never closed below 1 Hz: at very short decays the pole would reach 1, and
    // the filter would hold its last value until the settings change back.
    const float a = std::clamp (B - std::sqrt (std::max (0.0f, B * B - 1.0f)), 0.0f, std::exp (-kTwoPi / (float) fs));

    scale.set (sc, kTick);
    decay.set (lerp (dMid, 0.99999f, fz), kTick);
    rLo.set (lerp (rl, 1.0f, fz), kTick);
    damp.set (lerp (a, 0.0f, fz), kTick);
    decDiff2 = std::min (0.5f, std::max (0.25f, dMid + 0.15f));

    const float d = clamp01 (c.diffusion / 0.75f);
    inDiff1 = 0.75f * d;
    inDiff2 = 0.625f * d;

    excursion.set (16.0f * k * (0.2f + 1.5f * clamp01 (c.modDepth)), kTick);
    lfoInc = std::max (0.1f, c.modRate * 1.6f) / (float) fs;

    shim.set (clamp01 (c.shimmer), kTick);
    shimMode = c.shimMode;
    const float dualT = c.shimMode == 1 ? 1.0f : 0.0f;
    if (dualT != dualAmt.target)
        dualAmt.set (dualT, (int) (0.05 * fs));
    for (int s = 0; s < 4; ++s)
    {
        shifters[s].setReverse (c.shimMode == 2);
        shifters[s].setWindowMs (c.shimMode == 2 ? 95.0f : 75.0f);
        shifters[s].setSemitones (s < 2 ? c.shimSemis1 : c.shimSemis2);
    }
    inGain.set (c.inputGain * (1.0f - fz), kTick);
}

void DattorroPlate::process (const float* xL, const float* xR, float* outL, float* outR, int n) noexcept
{
    for (int s = 0; s < n; ++s)
    {
        const float sc = scale.next() * k;
        const float dec = decay.next(), dmp = damp.next(), rl = rLo.next(), exc = excursion.next();
        float x = bandwidth.lp (0.5f * (xL[s] + xR[s]) * inGain.next());
        x = inAP[0].process (x, inDiff1, kInLen[0] * k - 1.0f);
        x = inAP[1].process (x, inDiff1, kInLen[1] * k - 1.0f);
        x = inAP[2].process (x, inDiff2, kInLen[2] * k - 1.0f);
        x = inAP[3].process (x, inDiff2, kInLen[3] * k - 1.0f);

        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0f)
            lfoPhase -= 1.0f;
        const float lfo[2] = { std::sin (kTwoPi * lfoPhase), std::cos (kTwoPi * lfoPhase) };
        const float sh = shim.next();
        const float du = dualAmt.next();
        if (sh > 1.0e-4f)
        {
            if (! shimRun)
            {
                shifters[0].reset();
                shifters[1].reset();
                shifters[1].setPhase (0.31f);
                shimRun = true;
            }
            if (du > 0.0f && ! dualRun)
            {
                shifters[2].reset();
                shifters[3].reset();
                shifters[3].setPhase (0.67f);
                dualRun = true;
            }
            else if (du <= 0.0f)
                dualRun = false;
        }
        else
            shimRun = dualRun = false;

        float halfOut[2];
        for (int h = 0; h < 2; ++h)
        {
            float v = x + feedback[1 - h];
            v = tankAP1[h].process (v, -0.7f, kAP1[h] * sc - 1.0f + exc * lfo[h]);
            tankD1[h].push (v);
            float y = tankD1[h].readLinear (kD1[h] * sc);
            dampZ[h] = y + dmp * (dampZ[h] - y);
            y = dampZ[h];
            loZ[h] = y + aLo * (loZ[h] - y);
            y = (y + (rl - 1.0f) * loZ[h]) * dec;
            y = tankAP2[h].process (y, decDiff2, kAP2[h] * sc - 1.0f);
            tankD2[h].push (y);
            halfOut[h] = tankD2[h].readLinear (kD2[h] * sc) * dec;
        }
        for (int h = 0; h < 2; ++h)
        {
            float f = halfOut[h];
            if (sh > 1.0e-4f)
            {
                float p = shifters[h].process (f);
                if (du > 0.0f)
                    p += 0.5f * du * (shifters[h + 2].process (f) - p);
                f += 0.98f * sh * (p - f);
            }
            feedback[h] = f;
        }

        // Dattorro's output taps (Table 2), scaled with the tank.
        auto T = [sc] (float t) { return std::max (1.0f, t * sc); };
        const float l = tankD1[1].readLinear (T (266)) + tankD1[1].readLinear (T (2974)) - tankAP2[1].tap (T (1913))
                        + tankD2[1].readLinear (T (1996)) - tankD1[0].readLinear (T (1990)) - tankAP2[0].tap (T (187))
                        - tankD2[0].readLinear (T (1066));
        const float r = tankD1[0].readLinear (T (353)) + tankD1[0].readLinear (T (3627)) - tankAP2[0].tap (T (1228))
                        + tankD2[0].readLinear (T (2673)) - tankD1[1].readLinear (T (2111)) - tankAP2[1].tap (T (335))
                        - tankD2[1].readLinear (T (121));
        outL[s] = 0.6f * l;
        outR[s] = 0.6f * r;
    }
}
} // namespace colossus
