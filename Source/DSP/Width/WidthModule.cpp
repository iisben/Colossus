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
    seed = -1;
    type = -1;
    vndLen = -1.0f;
    designedX = -1.0f;
    reset();
}

void WidthModule::reset()
{
    enable.snap();
    xover.reset();
    midLine.reset();
    rightLine.reset();
    haasHP.reset();
    decorHP.reset();
    haasTime.reset (haasMs);
    velvet.reset();
    allpass.reset();
    lfoPhase = 0.0f;
    guard = 0.0f;
    for (auto* r : { &mix, &midGain, &sideGain, &width, &loW, &hiW, &haasAmt, &decorAmt })
        r->reset (r->target);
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
    classicHaas = pe.choice (P::wdHaasMode) == 1;
    monoIn = pe.on (P::wdMonoIn);
    protect = pe.get (P::wdProtect) * 0.01f;

    const float x = pe.get (P::wdXover);
    if (std::abs (x - designedX) > 0.5f)
    {
        xover.set (x, 0.7071f, fs);
        designedX = x;
    }

    const int newType = pe.choice (P::wdDecorType);
    const int newSeed = pe.choice (P::wdDecorSeed);
    const float newLen = pe.get (P::wdDecorLen);
    if (newSeed != seed || std::abs (newLen - vndLen) > 0.25f || newType != type)
    {
        if (newType == 0)
            velvet.generate ((uint32_t) newSeed, newLen);
        else if (newSeed != seed || type != 1)
            allpass.generate ((uint32_t) newSeed);
        seed = newSeed;
        vndLen = newLen;
        type = newType;
    }
    useVelvet = type == 0;
}

void WidthModule::process (float* L, float* R, int n, const AnalysisView& an) noexcept
{
    if (enable.idle())
        return;

    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R[i];
        float l = inL, r = inR;
        if (monoIn)
            l = r = 0.5f * (l + r);

        float m, s;
        toMS (l, r, m, s);
        m *= midGain.next();

        // Frequency-dependent width: complementary split (exact sum when equal).
        const float sLo = xover.processLP (s);
        const float lw = loW.next(), hw = hiW.next();
        s = lw * sLo + hw * (s - sLo);

        // Haas: delayed mid injected into the side (mono-safe) or classic R delay.
        midLine.push (m);
        const float ha = haasAmt.next();
        const float tMs = haasTime.lp (haasMs);
        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0f)
            lfoPhase -= 1.0f;
        const float detuneMs = haasDetune * 0.35f * std::sin (kTwoPi * lfoPhase);
        const float dSamp = std::max (1.0f, msToSamples (std::max (0.0f, tMs + detuneMs), fs));
        if (ha > 0.0f && ! classicHaas)
            s += ha * haasHP.processHP (midLine.readHermite (dSamp));

        // Decorrelation of the mid, injected into the side; ducked on attacks.
        const float da = decorAmt.next();
        const float tr = an[i].transient;
        guard = tr > guard ? tr : tr + guardRel * (guard - tr);
        const float d = useVelvet ? velvet.process (m) : allpass.process (m);
        if (da > 0.0f)
            s += da * (1.0f - protect * guard) * decorHP.processHP (d);

        s *= sideGain.next() * width.next();
        fromMS (m, s, l, r);

        // Classic Haas: the right channel is delayed (not mono-safe).
        rightLine.push (r);
        if (ha > 0.0f && classicHaas)
            r += ha * (rightLine.readHermite (dSamp) - r);

        const float f = enable.next() * mix.next();
        L[i] = inL + f * (l - inL);
        R[i] = inR + f * (r - inR);
    }
}
} // namespace colossus
