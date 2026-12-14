#include "WidthModule.h"

namespace colossus
{
using namespace dsp;

void WidthModule::prepare (double sampleRate)
{
    fs = sampleRate;
    enable.prepare (fs, 20.0f);
    midLine.prepare ((int) (0.045 * fs) + 8);
    rightLine.prepare ((int) (0.045 * fs) + 8);
    haasHP.set (180.0f, 0.7071f, fs);
    decorHP.set (150.0f, 0.7071f, fs);
    haasTime.setCutoff (4.0f, fs);
    velvet.prepare (fs);
    allpass.prepare (fs);
    lfoInc = 0.37f / (float) fs;
    guardRel = onePoleCoeff (0.03f, fs);
    feedFade = (int) msToSamples (kFeedFadeMs, fs);
    reset();
}

void WidthModule::reset()
{
    enable.snap();
    wasIdle = ! enable.active();
    settle = true;
    for (auto* r : { &feed, &velvetFeed, &allpassFeed })
        r->reset (1.0f);
    resetState();
    lfoPhase = 0.0f;
    for (auto* r : { &mix, &midGain, &sideGain, &width, &loW, &hiW, &haasAmt, &decorAmt, &monoAmt, &classicAmt, &typeFade })
        r->reset (r->target);
    type = seed = apSeed = -1;   // the next control tick builds both decorrelators
    vndLen = designedX = -1.0f;
}

// Signal state only (delay lines, filters, decorrelator histories): cleared
// when the module re-engages so no audio from before it was switched off
// leaks out of the Haas / decorrelation paths.
void WidthModule::resetState() noexcept
{
    xover.reset();
    midLine.reset();
    rightLine.reset();
    haasHP.reset();
    decorHP.reset();
    haasTime.reset (haasMs);
    velvet.reset();
    allpass.reset();
    guard = 0.0f;
}

void WidthModule::updateControl (const ParamEngine& pe, bool engaged)
{
    enable.setTarget (engaged);
    mix.set (pe.get (P::wdMix) * 0.01f, kTick);
    midGain.set (dbToGain (pe.get (P::wdMid)), kTick);
    sideGain.set (dbToGain (pe.get (P::wdSide)), kTick);
    width.set (pe.get (P::wdWidth) * 0.01f, kTick);
    loW.set (pe.get (P::wdLoWidth) * 0.01f, kTick);
    hiW.set (pe.get (P::wdHiWidth) * 0.01f, kTick);
    haasAmt.set (pe.get (P::wdHaasAmt) * 0.01f, kTick);
    decorAmt.set (pe.get (P::wdDecor) * 0.01f, kTick);
    haasMs = pe.get (P::wdHaas);
    haasDetune = pe.get (P::wdHaasDetune) * 0.01f;
    protect = pe.get (P::wdProtect) * 0.01f;
    const int switchFade = (int) (0.02 * fs);
    const float monoT = pe.on (P::wdMonoIn) ? 1.0f : 0.0f;
    if (monoT != monoAmt.target)
        monoAmt.set (monoT, switchFade);
    const float classicT = pe.choice (P::wdHaasMode) == 1 ? 1.0f : 0.0f;
    if (classicT != classicAmt.target)
        classicAmt.set (classicT, switchFade);

    const float x = pe.get (P::wdXover);
    if (std::abs (x - designedX) > 0.5f)
    {
        xover.set (x, 0.7071f, fs);
        designedX = x;
    }

    const int newType = pe.choice (P::wdDecorType);
    const int newSeed = pe.choice (P::wdDecorSeed);
    const float newLen = pe.get (P::wdDecorLen);
    if (type < 0)
    {
        // First control tick after reset(): build both engines, no fades.
        velvet.generate ((uint32_t) newSeed, newLen, false);
        allpass.generate ((uint32_t) newSeed, false);
        seed = apSeed = newSeed;
        vndLen = newLen;
        type = newType;
        typeFade.reset (type == 0 ? 0.0f : 1.0f);
        monoAmt.reset (monoT);
        classicAmt.reset (classicT);
    }
    else if (newType != type)
    {
        // Engine switch: the incoming engine starts clean (unless a quick
        // switch-back finds it still sounding) and is cross-faded in.
        if (newType == 0 && typeFade.cur >= 1.0f)
        {
            velvet.reset();
            velvetFeed.reset (0.0f);
            velvetFeed.set (1.0f, feedFade);
        }
        else if (newType == 1 && typeFade.cur <= 0.0f)
        {
            allpass.reset();
            allpassFeed.reset (0.0f);
            allpassFeed.set (1.0f, feedFade);
        }
        type = newType;
        typeFade.set (type == 0 ? 0.0f : 1.0f, (int) (0.05 * fs));
    }

    // A sequence is regenerated only once the previous cross-fade has ended:
    // a gliding Velvet Length (250 ms smoothing) then steps through complete
    // 50 ms fades instead of restarting one every tick (which crackled).
    const bool velvetHeard = typeFade.cur < 1.0f || typeFade.target < 1.0f;
    const bool allpassHeard = typeFade.cur > 0.0f || typeFade.target > 0.0f;
    if ((newSeed != seed || std::abs (newLen - vndLen) > 0.25f) && ! velvet.fading())
    {
        velvet.generate ((uint32_t) newSeed, newLen, velvetHeard);
        seed = newSeed;
        vndLen = newLen;
    }
    if (newSeed != apSeed && ! allpass.fading())
    {
        allpass.generate ((uint32_t) newSeed, allpassHeard);
        apSeed = newSeed;
    }
}

void WidthModule::process (float* L, float* R, int n, const AnalysisView& an) noexcept
{
    // Only in the middle of playback: its first sound reaches the lines in full.
    const int fadeIn = settle ? 0 : feedFade;
    settle = false;

    if (enable.idle())
    {
        wasIdle = true;
        return;
    }
    if (wasIdle)
    {
        resetState();
        feed.reset (0.0f);
        feed.set (1.0f, fadeIn);
        wasIdle = false;
    }
    // A high-pass that is not in use stands still.  It is kept clear, or the
    // sound it held would come out when its control is turned back up.
    if (haasAmt.cur <= 0.0f || classicAmt.cur >= 1.0f)
        haasHP.reset();
    if (decorAmt.cur <= 0.0f)
        decorHP.reset();

    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R[i];
        float l = inL, r = inR;
        const float mi = monoAmt.next();
        if (mi > 0.0f)
        {
            const float c = 0.5f * (l + r);
            l += mi * (c - l);
            r += mi * (c - r);
        }

        float m, s;
        toMS (l, r, m, s);
        m *= midGain.next();

        // Frequency-dependent width: complementary split (exact sum when equal).
        const float sLo = xover.processLP (s);
        const float lw = loW.next(), hw = hiW.next();
        s = lw * sLo + hw * (s - sLo);

        // Haas: delayed mid injected into the side (mono-safe) or classic R delay.
        const float fd = feed.next();
        midLine.push (fd * m);
        const float ha = haasAmt.next();
        const float tMs = haasTime.lp (haasMs);
        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0f)
            lfoPhase -= 1.0f;
        const float detuneMs = haasDetune * 0.35f * std::sin (kTwoPi * lfoPhase);
        const float dSamp = std::max (1.0f, msToSamples (std::max (0.0f, tMs + detuneMs), fs));
        const float ca = classicAmt.next();
        if (ha > 0.0f && ca < 1.0f)
            s += ha * (1.0f - ca) * haasHP.processHP (midLine.readHermite (dSamp));

        // Decorrelation of the mid, injected into the side; ducked on attacks.
        const float da = decorAmt.next();
        const float tr = an[i].transient;
        guard = tr > guard ? tr : tr + guardRel * (guard - tr);
        const float tf = typeFade.next();
        const float vm = velvetFeed.next() * fd * m, am = allpassFeed.next() * fd * m;
        float d;
        if (tf <= 0.0f)
            d = velvet.process (vm);
        else if (tf >= 1.0f)
            d = allpass.process (am);
        else
        {
            const float dv = velvet.process (vm);
            d = dv + tf * (allpass.process (am) - dv);
        }
        if (da > 0.0f)
            s += da * (1.0f - protect * guard) * decorHP.processHP (d);

        s *= sideGain.next() * width.next();
        fromMS (m, s, l, r);

        // Classic Haas: the right channel is delayed (not mono-safe).
        rightLine.push (fd * r);
        if (ha > 0.0f && ca > 0.0f)
            r += ha * ca * (rightLine.readHermite (dSamp) - r);

        const float f = enable.next() * mix.next();
        L[i] = inL + f * (l - inL);
        R[i] = inR + f * (r - inR);
    }
}
} // namespace colossus
