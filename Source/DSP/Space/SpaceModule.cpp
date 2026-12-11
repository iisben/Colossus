#include "SpaceModule.h"
#include "Params/ParamLayout.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kMaxScale = 1.85f;
constexpr float kMaxPredelayMs = 1000.0f;

float sizeToScale (float sizePct) noexcept
{
    return 0.12f + 1.68f * std::pow (clamp01 (sizePct * 0.01f), 1.3f);
}
} // namespace

void SpaceModule::prepare (double sampleRate)
{
    fs = sampleRate;
    enable.prepare (fs, 25.0f);
    preL.prepare ((int) (kMaxPredelayMs * 0.001 * fs) + 8);
    preR.prepare ((int) (kMaxPredelayMs * 0.001 * fs) + 8);
    preA = onePoleCoeff (0.08f, fs);
    er.prepare (fs, kMaxScale);
    fdn.prepare (fs);
    structStep = 1.0f / (0.01f * (float) fs);
    duckEnv.set (0.005f, 0.25f, fs);
    dLoMult = dHiMult = dLoX = dHiX = dLowCut = dHiCut = dAir = dDirect = -1.0f;
    reset();
}

void SpaceModule::resetState()
{
    preL.reset();
    preR.reset();
    preCur = preTarget;
    er.reset();
    fdn.reset();
    for (int c = 0; c < 2; ++c)
    {
        tcLo[c].reset();
        tcHi[c].reset();
        lowCut[c].reset();
        hiCut[c].reset();
        air[c].reset();
        direct[c].reset();
    }
    duckEnv.reset();
    structFade = 1.0f;
}

void SpaceModule::reset()
{
    enable.snap();
    wasIdle = ! enable.active();
    resetState();
    for (auto* r : { &dryGain, &wetGain, &erGain, &lateGain, &wetWidth, &duckAmt })
        r->reset (r->target);
}

void SpaceModule::designFilters (float loMult, float hiMult, float loX, float hiX, float lowCutHz, float hiCutHz, float airHz, float directHz)
{
    // Jot tonal correction: tail energy is proportional to RT60, so each band
    // is corrected by 1/sqrt(multiplier) to keep the reverb spectrum balanced.
    if (std::abs (loMult - dLoMult) > 1e-3f || std::abs (loX - dLoX) > 0.5f)
    {
        for (auto& b : tcLo)
            b.lowShelf (fs, loX, -10.0 * std::log10 (std::max (0.05f, loMult)), 0.6);
        dLoMult = loMult;
        dLoX = loX;
    }
    if (std::abs (hiMult - dHiMult) > 1e-3f || std::abs (hiX - dHiX) > 0.5f)
    {
        for (auto& b : tcHi)
            b.highShelf (fs, hiX, -10.0 * std::log10 (std::max (0.05f, hiMult)), 0.6);
        dHiMult = hiMult;
        dHiX = hiX;
    }
    if (std::abs (lowCutHz - dLowCut) > 0.1f)
    {
        for (auto& f : lowCut)
            f.set (lowCutHz, 0.7071f, fs);
        dLowCut = lowCutHz;
    }
    if (std::abs (hiCutHz - dHiCut) > 1.0f)
    {
        for (auto& f : hiCut)
            f.set (hiCutHz, 0.7071f, fs);
        dHiCut = hiCutHz;
    }
    if (std::abs (airHz - dAir) > 1.0f)
    {
        for (auto& f : air)
            f.setCutoff (airHz, fs);
        dAir = airHz;
    }
    if (std::abs (directHz - dDirect) > 1.0f)
    {
        for (auto& f : direct)
            f.setCutoff (directHz, fs);
        dDirect = directHz;
    }
}

void SpaceModule::updateControl (const ParamEngine& pe, bool engaged, double bpm, const SpaceImpactControl& impact)
{
    enable.setTarget (engaged);

    const float sizeN = pe.get (P::sSize) * 0.01f;
    const float dist = pe.get (P::sDistance) * 0.01f;
    const float damp = pe.get (P::sDamp) * 0.01f;
    const float scale = sizeToScale (pe.get (P::sSize));

    // Pre-delay (free or tempo-synced); distance pulls reflections closer.
    float preMs = pe.get (P::sPredelay);
    if (pe.on (P::sPdSync))
        preMs = std::min (kMaxPredelayMs, noteDivisionBeats (pe.choice (P::sPdDiv)) * 60000.0f / (float) bpm);
    preMs *= 1.0f - 0.7f * dist;
    preTarget = std::min ((float) preL.capacity() - 2.0f, msToSamples (preMs, fs));

    // Structure changes (line count / matrix) fade the wet out, switch, fade in.
    pendLines = pe.choice (P::sLines) == 0 ? 8 : 16;
    pendMatrix = pe.choice (P::sMatrix);

    // Air absorption grows with size, distance and the damping amount.
    const float loMult = pe.get (P::sLoMult);
    const float hiMult = std::max (0.06f, pe.get (P::sHiMult) * (1.0f - 0.6f * damp * (0.3f + 0.7f * sizeN)));
    const float boost = clamp01 (impact.sendBoost);

    fdnCtl.scale = scale;
    fdnCtl.rt60 = pe.get (P::sDecay) * (1.0f + 0.6f * boost);
    fdnCtl.loMult = loMult;
    fdnCtl.hiMult = hiMult;
    fdnCtl.loX = pe.get (P::sLoX);
    fdnCtl.hiX = pe.get (P::sHiX);
    fdnCtl.diffusion = pe.get (P::sDiff) * 0.01f;
    fdnCtl.modDepth = pe.get (P::sModDepth) * 0.01f;
    fdnCtl.modRate = pe.get (P::sModRate);
    fdnCtl.freeze = 0.0f;
    fdnCtl.shimmer = 0.0f;
    fdnCtl.inputGain = 1.0f + 1.0f * boost;
    fdn.setControl (fdnCtl);

    er.setScale (0.25f + 1.2f * sizeN);
    er.setAbsorption (std::max (2500.0f, 11000.0f * (1.0f - 0.55f * damp * sizeN)));

    const float airHz = 22000.0f * std::pow (0.15f, damp * (0.5f * sizeN + 0.5f * dist));
    const float directHz = 22000.0f * std::pow (0.2f, dist);
    useDirectLP = dist > 0.01f;
    designFilters (loMult, hiMult, fdnCtl.loX, fdnCtl.hiX, pe.get (P::sLoCut), pe.get (P::sHiCut), airHz, directHz);

    // Level: normalise the late field so stationary input gives equal wet power
    // whatever the decay (sqrt(N (1 - g^2) / 2)), then let long rooms bloom a little.
    const float g = fdn.getMeanLoopGain();
    const float norm = std::sqrt ((float) fdnLines * std::max (1.0e-4f, 1.0f - g * g) * 0.5f);
    const float bloom = std::pow (std::max (0.2f, fdnCtl.rt60) / 2.0f, 0.12f);

    const float m = pe.get (P::sMix) * 0.01f;
    dryGain.set (std::min (1.0f, 2.0f * (1.0f - m)) * (1.0f - 0.55f * dist), kTick);
    wetGain.set (std::min (1.0f, 2.0f * m), kTick);
    lateGain.set (norm * bloom * (1.0f + 0.6f * dist), kTick);
    erGain.set (pe.get (P::sErLevel) * 0.01f * (1.0f + 0.5f * dist) * 0.9f, kTick);
    wetWidth.set (pe.get (P::sWidth) * 0.01f, kTick);
    duckAmt.set (pe.get (P::sDuck) * 0.01f, kTick);
    duckEnv.set (0.005f, pe.get (P::sDuckRel) * 0.001f, fs);

    tailSeconds = fdnCtl.rt60 * std::max (1.0f, loMult) + preMs * 0.001f;
}

void SpaceModule::process (float* L, float* R, int n, const AnalysisView&) noexcept
{
    if (enable.idle())
    {
        wasIdle = true;
        return;
    }
    if (wasIdle)
    {
        resetState();
        wasIdle = false;
    }

    // Pre-delay (smoothed, Hermite-interpolated).
    for (int i = 0; i < n; ++i)
    {
        preL.push (L[i]);
        preR.push (R[i]);
        preCur = preTarget + preA * (preCur - preTarget);
        const float d = std::max (0.0f, preCur);
        pL[(size_t) i] = d < 1.0f ? L[i] : preL.readHermite (d);
        pR[(size_t) i] = d < 1.0f ? R[i] : preR.readHermite (d);
    }

    // Early reflections, then the late field (fed with the pre-delayed signal
    // plus a little ER for a natural build-up).
    er.process (pL.data(), pR.data(), eL.data(), eR.data(), n);
    for (int i = 0; i < n; ++i)
    {
        pL[(size_t) i] += 0.35f * eL[(size_t) i];
        pR[(size_t) i] += 0.35f * eR[(size_t) i];
    }

    // Line-count / matrix change: fade out, switch, reset, fade in.
    if (pendLines != fdnLines || pendMatrix != fdnMatrix)
    {
        if (structFade <= 0.0f)
        {
            fdnLines = pendLines;
            fdnMatrix = pendMatrix;
            fdn.setStructure (fdnLines, fdnMatrix);
            fdn.reset();
        }
    }
    fdn.process (pL.data(), pR.data(), rL.data(), rR.data(), n);

    for (int i = 0; i < n; ++i)
    {
        const auto ui = (size_t) i;
        const bool switching = pendLines != fdnLines || pendMatrix != fdnMatrix;
        structFade = switching ? std::max (0.0f, structFade - structStep) : std::min (1.0f, structFade + structStep);

        float l = rL[ui], r = rR[ui];
        l = tcHi[0].process (tcLo[0].process (l));
        r = tcHi[1].process (tcLo[1].process (r));
        const float lg = lateGain.next() * structFade, eg = erGain.next();
        l = lg * l + eg * eL[ui];
        r = lg * r + eg * eR[ui];

        l = air[0].lp (hiCut[0].processLP (lowCut[0].processHP (l)));
        r = air[1].lp (hiCut[1].processLP (lowCut[1].processHP (r)));

        float m, s;
        toMS (l, r, m, s);
        s *= wetWidth.next();
        fromMS (m, s, l, r);

        // Ducking: the wet blooms in the gaps of the dry signal.
        const float env = duckEnv.process (std::max (std::abs (L[i]), std::abs (R[i])));
        const float da = duckAmt.next();
        if (da > 0.0f)
        {
            const float envDb = gainToDb (env);
            const float red = da * 30.0f * clamp01 ((envDb + 45.0f) / 35.0f);
            const float g = dbToGain (-red);
            l *= g;
            r *= g;
        }

        float dl = L[i], dr = R[i];
        if (useDirectLP)
        {
            dl = direct[0].lp (dl);
            dr = direct[1].lp (dr);
        }
        const float dg = dryGain.next(), wg = wetGain.next();
        const float outL = dg * dl + wg * l;
        const float outR = dg * dr + wg * r;
        const float f = enable.next();
        L[i] += f * (outL - L[i]);
        R[i] += f * (outR - R[i]);
    }
}
} // namespace colossus
