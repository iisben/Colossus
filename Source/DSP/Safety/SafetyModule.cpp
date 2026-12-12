#include "SafetyModule.h"

namespace colossus
{
using namespace dsp;

// ---------------------------------------------------------------------------
// OutputKernel
// ---------------------------------------------------------------------------
void OutputKernel::prepare (double rate, int, int factor)
{
    laBase = std::max (1, (int) std::lround (kLookaheadSeconds * rate / (double) factor));
    la = laBase * factor;
    window = la + 1;
    holdMin.prepare (window);
    ring.assign ((size_t) window, 1.0f);
    dl.prepare (la + 1);
    dr.prepare (la + 1);
    relA = 1.0f - onePoleCoeff (0.08f, rate);
    clip.prepare (rate, 30.0f);
    reset();
}

void OutputKernel::reset()
{
    holdMin.reset();
    std::fill (ring.begin(), ring.end(), 1.0f);
    sum = (double) window;
    ringPos = 0;
    rel = 1.0f;
    dl.reset();
    dr.reset();
    clip.snap();
    minGain = 1.0f;
}

float OutputKernel::softClip (float x) const noexcept
{
    // Knee clipper: linear below T, tanh knee approaching C (= ceiling + 1 dB).
    const float c = ceiling * 1.122f;
    const float t = 0.5f * c;
    const float a = std::abs (x);
    if (a <= t)
        return x;
    const float y = t + (c - t) * fastTanh ((a - t) / (c - t));
    return x < 0.0f ? -y : y;
}

void OutputKernel::process (float* L, float* R, int n) noexcept
{
    const float thr = ceiling * 0.995f;
    for (int i = 0; i < n; ++i)
    {
        float xl = L[i], xr = R[i];
        const float c = clip.next();
        if (c > 0.0f)
        {
            const float yl = softClip (xl), yr = softClip (xr);
            xl = c < 1.0f ? xl + c * (yl - xl) : yl;
            xr = c < 1.0f ? xr + c * (yr - xr) : yr;
        }
        const float peak = std::max (std::abs (xl), std::abs (xr));
        const float req = peak > thr ? thr / peak : 1.0f;
        const float held = holdMin.push (req);
        rel = held < rel ? held : rel + relA * (held - rel);
        sum += (double) rel - (double) ring[(size_t) ringPos];
        ring[(size_t) ringPos] = rel;
        if (++ringPos == window)
            ringPos = 0;
        const float g = std::min (1.0f, (float) (sum / (double) window));
        minGain = std::min (minGain, g);
        dl.push (xl);
        dr.push (xr);
        L[i] = dl.read (la) * g;
        R[i] = dr.read (la) * g;
    }
}

// ---------------------------------------------------------------------------
// SafetyModule
// ---------------------------------------------------------------------------
void SafetyModule::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    for (auto* e : { &enable, &bassMono, &monoSafe })
        e->prepare (fs, 30.0f);
    dcL.prepare (fs);
    dcR.prepare (fs);
    outMeter.prepare (fs);
    agSmoothA = 1.0f - onePoleCoeff (0.6f, fs / (double) kTick);
    msA = onePoleCoeff (0.08f, fs);
    msDown = onePoleCoeff (0.02f, fs);
    msUp = onePoleCoeff (0.3f, fs);

    outStage.prepare (fs, maxBlock, maxOversamplingLog2 (fs));
    kernelLatency = 0;
    outStage.forEachKernel ([this] (OutputKernel& k) { kernelLatency = k.getBaseLatency(); });
    reset();
}

void SafetyModule::reset (bool keepAutoGain)
{
    enable.snap();
    clearUnusedFilters (true);
    if (! keepAutoGain)
        outMeter.reset();
    if (! keepAutoGain || ! autoGain)
        agDb = 0.0f;
    agRamp.reset (dbToGain (agDb));
    settle = true;
    designedBassFreq = -1.0f;
    designedTilt = designedLcLo = designedLcHi = 1000.0f;
    designTone();
    outStage.reset();
    limiterMinGain = 1.0f;
}

void SafetyModule::designTone()
{
    if (std::abs (bassFreq - designedBassFreq) > 0.01f)
    {
        sideHP.set (bassFreq, fs);
        designedBassFreq = bassFreq;
    }
    if (std::abs (tilt - designedTilt) > 0.01f)
    {
        for (auto* b : { &tiltLoL, &tiltLoR })
            b->lowShelf (fs, 800.0, -0.5 * tilt, 0.5);
        for (auto* b : { &tiltHiL, &tiltHiR })
            b->highShelf (fs, 800.0, 0.5 * tilt, 0.5);
        designedTilt = tilt;
    }
    // Loudness compensation (equal-loudness idea): when auto-gain turns the
    // processed signal down, lift lows (and a little air) so it does not seem thinner.
    // (Switched off, auto-gain glides back to 0 dB, and this goes with it.)
    const float att = std::max (0.0f, -agDb);
    const float lo = std::min (6.0f, 0.3f * att * lcAmt);
    const float hi = std::min (3.0f, 0.12f * att * lcAmt);
    if (std::abs (lo - designedLcLo) > 0.05f)
    {
        for (auto* b : { &lcLoL, &lcLoR })
            b->lowShelf (fs, 110.0, lo, 0.6);
        designedLcLo = lo;
    }
    if (std::abs (hi - designedLcHi) > 0.05f)
    {
        for (auto* b : { &lcHiL, &lcHiR })
            b->highShelf (fs, 9000.0, hi, 0.6);
        designedLcHi = hi;
    }
}

void SafetyModule::updateControl (const ParamEngine& pe, int osTargetLog2, const LoudnessMeter& input)
{
    enable.setTarget (pe.on (P::sfOn));
    bassMono.setTarget (pe.on (P::sfBassMono));
    monoSafe.setTarget (pe.on (P::sfMonoSafe));
    if (settle || enable.idle())   // not heard yet
    {
        bassMono.snap();
        monoSafe.snap();
    }
    bassFreq = pe.get (P::sfBassFreq);
    tilt = pe.get (P::sfTilt);
    autoGain = pe.on (P::sfAutoGain);
    lcAmt = pe.get (P::sfLComp) * 0.01f;

    // Auto-gain: match the wet loudness to the plugin input loudness.  Only
    // adapts while the input is clearly present, so tails keep their gain.
    if (autoGain)
    {
        constexpr float gateMs = 1.0e-6f; // ~ -60 LUFS
        if (input.fast > gateMs && input.ms > gateMs && outMeter.ms > 1.0e-9f)
        {
            // outMeter measures the wet *before* the auto-gain is applied.
            const float target = juce::jlimit (-18.0f, 12.0f, 10.0f * std::log10 (input.ms / outMeter.ms));
            agDb += (target - agDb) * agSmoothA;
        }
    }
    else
    {
        agDb += (0.0f - agDb) * agSmoothA;
    }
    agRamp.set (dbToGain (agDb), kTick);
    designTone();

    ceiling = dbToGain (pe.get (P::sfCeiling));
    const bool clipOn = pe.on (P::sfClip);
    outStage.forEachKernel ([this, clipOn] (OutputKernel& k) { k.setParams (ceiling, clipOn, settle); });
    outStage.setTargetFactorLog2 (osTargetLog2);
    settle = false;
}

// A filter that is out of the wet path stands still.  It is kept clear, or the
// sound it held would come out when its control, or SAFETY, is switched back on.
void SafetyModule::clearUnusedFilters (bool all) noexcept
{
    if (all)
    {
        dcL.reset();
        dcR.reset();
        eM = eS = 0.0f;
        msGain = 1.0f;
    }
    if (all || bassMono.idle())
        sideHP.reset();
    if (all || std::abs (tilt) <= 0.01f)
        for (auto* b : { &tiltLoL, &tiltLoR, &tiltHiL, &tiltHiR })
            b->reset();
    if (all || designedLcLo <= 0.05f)
        for (auto* b : { &lcLoL, &lcLoR })
            b->reset();
    if (all || designedLcHi <= 0.05f)
        for (auto* b : { &lcHiL, &lcHiR })
            b->reset();
}

void SafetyModule::processWet (float* L, float* R, int n) noexcept
{
    clearUnusedFilters (enable.idle());
    if (enable.idle())
    {
        for (int i = 0; i < n; ++i)
            outMeter.process (L[i], R[i]);
        return;
    }

    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R[i];
        float l = dcL.process (inL), r = dcR.process (inR);

        float m, s;
        toMS (l, r, m, s);
        const float bm = bassMono.next(), ms = monoSafe.next();
        if (bm > 0.0f)
        {
            const float hp = sideHP.hp (s);
            s = bm < 1.0f ? s + bm * (hp - s) : hp;
        }
        // Mono Safe's gain is followed all the time, so it is right when the switch comes on.
        eM = m * m + msA * (eM - m * m);
        eS = s * s + msA * (eS - s * s);
        const float target = eS > eM && eS > 1.0e-12f ? std::sqrt (eM / eS) : 1.0f;
        msGain = target + (target < msGain ? msDown : msUp) * (msGain - target);
        s *= ms < 1.0f ? 1.0f + ms * (msGain - 1.0f) : msGain;
        fromMS (m, s, l, r);

        if (std::abs (tilt) > 0.01f)
        {
            l = tiltHiL.process (tiltLoL.process (l));
            r = tiltHiR.process (tiltLoR.process (r));
        }

        outMeter.process (l, r);
        const float g = agRamp.next();
        l *= g;
        r *= g;
        if (designedLcLo > 0.05f)
        {
            l = lcLoL.process (l);
            r = lcLoR.process (r);
        }
        if (designedLcHi > 0.05f)
        {
            l = lcHiL.process (l);
            r = lcHiR.process (r);
        }

        const float f = enable.next();
        L[i] = inL + f * (l - inL);
        R[i] = inR + f * (r - inR);
    }
}

void SafetyModule::processOutput (float* L, float* R, int n) noexcept
{
    outStage.process (L, R, n);
    outStage.forEachKernel ([this] (OutputKernel& k) { limiterMinGain = std::min (limiterMinGain, k.takeMinGain()); });
    for (int i = 0; i < n; ++i)
    {
        L[i] = juce::jlimit (-ceiling, ceiling, L[i]);
        R[i] = juce::jlimit (-ceiling, ceiling, R[i]);
    }
}

float SafetyModule::takeLimiterGainDb() noexcept
{
    const float g = limiterMinGain;
    limiterMinGain = 1.0f;
    return gainToDb (g);
}
} // namespace colossus
