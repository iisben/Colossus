#include "SpaceModule.h"
#include "Params/ParamLayout.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kMaxScale = 1.85f;
constexpr float kMaxPredelayMs = 1000.0f;
constexpr float kMaxDelaySeconds = 4.0f;

float sizeToScale (float sizePct) noexcept
{
    return 0.12f + 1.68f * std::pow (clamp01 (sizePct * 0.01f), 1.3f);
}
} // namespace

void SpaceModule::prepare (double sampleRate)
{
    fs = sampleRate;
    enable.prepare (fs, 25.0f);
    revEnable.prepare (fs, 25.0f);
    dlyEnable.prepare (fs, 25.0f);
    convEnable.prepare (fs, 30.0f);
    conv.prepare (fs);
    preL.prepare ((int) (kMaxPredelayMs * 0.001 * fs) + 8);
    preR.prepare ((int) (kMaxPredelayMs * 0.001 * fs) + 8);
    preA = onePoleCoeff (0.08f, fs);
    er.prepare (fs, kMaxScale);
    fdn.prepare (fs);
    plate.prepare (fs);
    delay.prepare (fs, kMaxDelaySeconds);
    structStep = 1.0f / (0.01f * (float) fs);
    algoStep = 1.0f / (0.12f * (float) fs);
    freezeStep = (float) kTick / (0.1f * (float) fs);
    duckEnv.set (0.005f, 0.25f, fs);
    gateKey.set (0.0005f, 0.05f, fs);
    gateAtt = onePoleCoeff (0.001f, fs);
    gateRel = onePoleCoeff (0.03f, fs);
    gateMixStep = 1.0f / (0.02f * (float) fs);
    swellA = onePoleCoeff (0.012f, fs);
    reset();
}

// Switches to a waiting line count / matrix; the reverb must be silent, and
// fdn.reset() has to follow.
bool SpaceModule::takeStructure()
{
    if (pendLines == fdnLines && pendMatrix == fdnMatrix)
        return false;
    fdnLines = pendLines;
    fdnMatrix = pendMatrix;
    fdn.setStructure (fdnLines, fdnMatrix);
    return true;
}

void SpaceModule::resetReverb()
{
    preL.reset();
    preR.reset();
    preCur = preTarget;
    er.reset();
    takeStructure();
    fdn.reset();
    plate.reset();
    algoFade = (float) algoTarget;
    fdnActive = algoTarget == 0;
    plateActive = algoTarget == 1;
    for (int c = 0; c < 2; ++c)
    {
        tcLo[c].reset();
        tcHi[c].reset();
        lowCut[c].reset();
        hiCut[c].reset();
        air[c].reset();
    }
    structFade = 1.0f;
    gateKey.reset();
    gateGain = 1.0f;
    gateCount = 0;
    swellPos = 1.0f;
    swellGain = 1.0f;
    swellArmed = swellGap = true;
}

void SpaceModule::reset()
{
    enable.snap();
    revEnable.snap();
    dlyEnable.snap();
    wasIdle = ! enable.active();
    revIdle = ! revEnable.active();
    dlyIdle = ! dlyEnable.active();
    convEnable.snap();
    convIdle = ! convEnable.active();
    conv.reset();
    resetReverb();
    delay.reset();
    duckEnv.reset();
    direct[0].reset();
    direct[1].reset();
    gateMix = gateMixTarget;
    for (auto* r : { &dryGain, &wetGain, &erGain, &lateGain, &plateGain, &wetWidth, &duckAmt, &dlyLevel, &dlySend, &convLevel })
        r->reset (r->target);
    dLoMult = dHiMult = dLoX = dHiX = dLowCut = dHiCut = dAir = dDirect = -1.0f;
    settle = true;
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

void SpaceModule::updateControl (const ParamEngine& pe, bool reverbOn, bool delayOn, double bpm, const SpaceImpactControl& impact)
{
    enable.setTarget (reverbOn || delayOn);
    revEnable.setTarget (reverbOn);
    dlyEnable.setTarget (delayOn);
    const bool convOn = reverbOn && pe.on (P::cOn);
    convEnable.setTarget (convOn);
    convLevel.set (pe.get (P::cLevel) * 0.01f, kTick);

    const float sizeN = pe.get (P::sSize) * 0.01f;
    const float dist = pe.get (P::sDistance) * 0.01f;
    const float damp = pe.get (P::sDamp) * 0.01f;
    const float scale = sizeToScale (pe.get (P::sSize));
    const float beatMs = 60000.0f / (float) std::max (20.0, bpm);

    // Pre-delay (free or tempo-synced); distance pulls reflections closer.
    float preMs = pe.get (P::sPredelay);
    if (pe.on (P::sPdSync))
        preMs = std::min (kMaxPredelayMs, noteDivisionBeats (pe.choice (P::sPdDiv)) * beatMs);
    preMs *= 1.0f - 0.7f * dist;
    preTarget = std::min ((float) preL.capacity() - 2.0f, msToSamples (preMs, fs));

    // Structure changes (line count / matrix) fade the wet out, switch, fade in;
    // an algorithm change crossfades the two engines.
    pendLines = pe.choice (P::sLines) == 0 ? 8 : 16;
    pendMatrix = pe.choice (P::sMatrix);
    algoTarget = std::clamp (pe.choice (P::sAlgo), 0, 1);

    // Freeze: crossfaded over 100 ms (loop gain -> 1, input -> 0).
    const float fzTarget = pe.on (P::sFreeze) ? 1.0f : 0.0f;
    freezeAmt = settle ? fzTarget : freezeAmt + std::clamp (fzTarget - freezeAmt, -freezeStep, freezeStep);
    settle = false;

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
    fdnCtl.freeze = freezeAmt;
    fdnCtl.shimmer = pe.get (P::sShimAmt) * 0.01f;
    fdnCtl.shimMode = pe.choice (P::sShimMode);
    fdnCtl.shimSemis1 = pe.get (P::sShimPitch);
    fdnCtl.shimSemis2 = pe.get (P::sShimPitch2);
    fdnCtl.inputGain = 1.0f + 1.0f * boost;
    fdn.setControl (fdnCtl);

    plateCtl.scale = 0.35f + 1.15f * sizeN;
    plateCtl.rt60 = fdnCtl.rt60;
    plateCtl.loMult = loMult;
    plateCtl.hiMult = hiMult;
    plateCtl.loX = fdnCtl.loX;
    plateCtl.hiX = fdnCtl.hiX;
    plateCtl.diffusion = fdnCtl.diffusion;
    plateCtl.modDepth = fdnCtl.modDepth;
    plateCtl.modRate = fdnCtl.modRate;
    plateCtl.freeze = freezeAmt;
    plateCtl.shimmer = fdnCtl.shimmer;
    plateCtl.shimMode = fdnCtl.shimMode;
    plateCtl.shimSemis1 = fdnCtl.shimSemis1;
    plateCtl.shimSemis2 = fdnCtl.shimSemis2;
    plateCtl.inputGain = fdnCtl.inputGain;
    plate.setControl (plateCtl);

    er.setScale (0.25f + 1.2f * sizeN);
    er.setAbsorption (std::max (2500.0f, 11000.0f * (1.0f - 0.55f * damp * sizeN)));

    const float airHz = 22000.0f * std::pow (0.15f, damp * (0.5f * sizeN + 0.5f * dist));
    const float directHz = 22000.0f * std::pow (0.2f, dist);
    useDirectLP = dist > 0.01f;
    designFilters (loMult, hiMult, fdnCtl.loX, fdnCtl.hiX, pe.get (P::sLoCut), pe.get (P::sHiCut), airHz, directHz);

    // Level: normalise the late field so stationary input gives equal wet power
    // whatever the decay (FDN: sqrt(N (1 - g^2) / 2); plate: sqrt(1 - g_trip)),
    // then let long rooms bloom a little.  At equal settings the plate is within
    // 2 dB of the FDN from about 3 s up and some 3 dB quieter at 1 s and below
    // (pink noise; SpaceTests checks the level at 2.8 s).
    const float g = fdn.getMeanLoopGain();
    const float norm = std::sqrt ((float) fdnLines * std::max (1.0e-4f, 1.0f - g * g) * 0.5f);
    const float pnorm = std::sqrt (std::max (1.0e-4f, 1.0f - plate.getLoopGain()));
    const float bloom = std::pow (std::max (0.2f, fdnCtl.rt60) / 2.0f, 0.12f) * (1.0f + 0.6f * dist);

    const float m = pe.get (P::sMix) * 0.01f;
    dryGain.set (std::min (1.0f, 2.0f * (1.0f - m)) * (1.0f - 0.55f * dist), kTick);
    wetGain.set (std::min (1.0f, 2.0f * m) * std::clamp (impact.wetDuck, 0.0f, 1.0f), kTick);
    lateGain.set (norm * bloom, kTick);
    plateGain.set (pnorm * bloom, kTick);
    erGain.set (pe.get (P::sErLevel) * 0.01f * (1.0f + 0.5f * dist) * 0.9f * (1.0f - freezeAmt), kTick);
    wetWidth.set (pe.get (P::sWidth) * 0.01f, kTick);
    duckAmt.set (pe.get (P::sDuck) * 0.01f, kTick);
    duckEnv.set (0.005f, pe.get (P::sDuckRel) * 0.001f, fs);

    // Gate: 80s gated tail keyed by the dry input (hold, then a fast close).
    gateMixTarget = pe.on (P::sGate) ? 1.0f : 0.0f;
    gateThr = dbToGain (pe.get (P::sGateThr));
    gateHold = (int) (pe.get (P::sGateHold) * 0.001f * (float) fs);

    // Swell: after each onset the reverb wet rises from `floor` to unity.
    const float sw = pe.get (P::sSwell) * 0.01f;
    swellFloor = 1.0f - std::min (1.0f, 2.0f * sw);
    swellInc = 1.0f / ((0.25f + 3.75f * std::pow (sw, 1.5f)) * (float) fs);

    // Delay (tempo-synced or free); its echoes can feed the reverb.
    dlyCtl.mode = pe.choice (P::dMode);
    dlyCtl.timeMs = pe.on (P::dSync) ? noteDivisionBeats (pe.choice (P::dDiv)) * beatMs : pe.get (P::dTime);
    dlyCtl.timeMs = std::min (dlyCtl.timeMs, kMaxDelaySeconds * 1000.0f - 10.0f);
    dlyCtl.feedback = pe.get (P::dFb) * 0.01f;
    dlyCtl.lowCut = pe.get (P::dLoCut);
    dlyCtl.highCut = pe.get (P::dHiCut);
    dlyCtl.mod = pe.get (P::dMod) * 0.01f;
    delay.setControl (dlyCtl);
    dlyLevel.set (pe.get (P::dLevel) * 0.01f, kTick);
    dlySend.set (pe.get (P::dToVerb) * 0.01f, kTick);

    float tail = 0.0f;
    if (reverbOn)
        tail = freezeAmt > 0.0f || fzTarget > 0.0f ? 120.0f : fdnCtl.rt60 * std::max (1.0f, loMult) + preMs * 0.001f;
    if (convOn)
        tail = std::max (tail, conv.getSeconds() + preMs * 0.001f + (float) conv.getLatency() / (float) fs);
    if (delayOn)
        tail = std::max (tail, delay.getTailSeconds() + (reverbOn && pe.get (P::dToVerb) > 0.0f ? fdnCtl.rt60 : 0.0f));
    tailSeconds = tail;
}

float SpaceModule::swellStep (const AnalysisFrame& a) noexcept
{
    // Onsets: a sharp attack (fast/slow envelope ratio > 6 dB, re-armed below
    // 2 dB) or a note entering after a gap (< -55 dBFS -> > -45 dBFS).
    if (a.level < 0.0018f)
        swellGap = true;
    if (! swellArmed && a.ratioDb < 2.0f)
        swellArmed = true;
    if ((swellArmed && a.ratioDb > 6.0f && a.level > 0.003f) || (swellGap && a.level > 0.0056f))
    {
        swellPos = 0.0f;
        swellArmed = swellGap = false;
    }
    swellPos = std::min (1.0f, swellPos + swellInc);
    const float sm = swellPos * swellPos * (3.0f - 2.0f * swellPos);
    const float target = swellFloor + (1.0f - swellFloor) * sm;
    swellGain = target + swellA * (swellGain - target);
    return swellGain;
}

void SpaceModule::process (float* L, float* R, int n, const AnalysisView& an) noexcept
{
    if (enable.idle())
    {
        wasIdle = revIdle = dlyIdle = convIdle = true;
        return;
    }
    if (wasIdle)
    {
        duckEnv.reset();
        direct[0].reset();
        direct[1].reset();
        wasIdle = false;
    }

    const bool revRun = ! revEnable.idle();
    const bool dlyRun = ! dlyEnable.idle();
    if (revRun && revIdle)
        resetReverb();
    revIdle = ! revRun;
    if (dlyRun && dlyIdle)
        delay.reset();
    dlyIdle = ! dlyRun;
    const bool convRun = revRun && ! convEnable.idle();
    if (convRun && convIdle)
        conv.reset();
    convIdle = ! convRun;

    // Delay first: its echoes may be sent into the reverb.
    if (dlyRun)
        delay.process (L, R, dL.data(), dR.data(), n);
    else
    {
        std::fill (dL.begin(), dL.begin() + n, 0.0f);
        std::fill (dR.begin(), dR.begin() + n, 0.0f);
    }

    if (revRun)
    {
        // Pre-delay (smoothed, Hermite-interpolated).
        for (int i = 0; i < n; ++i)
        {
            preL.push (L[i]);
            preR.push (R[i]);
            preCur = preTarget + preA * (preCur - preTarget);
            const float d = std::max (0.0f, preCur);
            pL[(size_t) i] = d < 1.0f ? L[i] : preL.readHermite (d);
            pR[(size_t) i] = d < 1.0f ? R[i] : preR.readHermite (d);
            if (convRun)
            {
                // The convolution engine's own block delay comes out of the pre-delay.
                const float dc = d - (float) conv.getLatency();
                const float in = 1.0f - freezeAmt;
                cInL[(size_t) i] = in * (dc < 1.0f ? L[i] : preL.readHermite (dc));
                cInR[(size_t) i] = in * (dc < 1.0f ? R[i] : preR.readHermite (dc));
            }
        }

        // Early reflections, then the late field (fed with the pre-delayed
        // signal, a little ER for a natural build-up and the delay send).
        er.process (pL.data(), pR.data(), eL.data(), eR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const auto ui = (size_t) i;
            const float send = dlySend.next();
            pL[ui] += 0.35f * eL[ui] + send * dL[ui];
            pR[ui] += 0.35f * eR[ui] + send * dR[ui];
            cInL[ui] += send * dL[ui];
            cInR[ui] += send * dR[ui];
        }

        // Line-count / matrix change: fade out, switch, reset, fade in.
        if (structFade <= 0.0f && takeStructure())
            fdn.reset();
        // Algorithm change: start the incoming engine from silence, crossfade.
        if (algoTarget == 0 && ! fdnActive)
        {
            fdn.reset();
            fdnActive = true;
        }
        if (algoTarget == 1 && ! plateActive)
        {
            plate.reset();
            plateActive = true;
        }
        if (fdnActive)
            fdn.process (pL.data(), pR.data(), rL.data(), rR.data(), n);
        if (plateActive)
            plate.process (pL.data(), pR.data(), qL.data(), qR.data(), n);
        if (convRun)
            conv.process (cInL.data(), cInR.data(), cL.data(), cR.data(), n);
    }

    const bool switching = pendLines != fdnLines || pendMatrix != fdnMatrix;
    for (int i = 0; i < n; ++i)
    {
        const auto ui = (size_t) i;
        float wl = 0.0f, wr = 0.0f;

        if (revRun)
        {
            structFade = switching ? std::max (0.0f, structFade - structStep) : std::min (1.0f, structFade + structStep);
            algoFade = algoTarget == 1 ? std::min (1.0f, algoFade + algoStep) : std::max (0.0f, algoFade - algoStep);
            const float lg = lateGain.next(), pg = plateGain.next();
            const float wF = fdnActive ? std::sqrt (1.0f - algoFade) * lg * structFade : 0.0f;
            const float wP = plateActive ? std::sqrt (algoFade) * pg : 0.0f;
            float l = (fdnActive ? wF * rL[ui] : 0.0f) + (plateActive ? wP * qL[ui] : 0.0f);
            float r = (fdnActive ? wF * rR[ui] : 0.0f) + (plateActive ? wP * qR[ui] : 0.0f);
            l = tcHi[0].process (tcLo[0].process (l));
            r = tcHi[1].process (tcLo[1].process (r));
            // Convolution vs algorithmic late field: equal-power blend.
            const float blend = convEnable.next() * convLevel.next();
            if (convRun)
            {
                const float wA = std::sqrt (1.0f - blend), wC = std::sqrt (blend);
                l = wA * l + wC * cL[ui];
                r = wA * r + wC * cR[ui];
            }
            const float eg = erGain.next();
            l += eg * eL[ui];
            r += eg * eR[ui];

            l = air[0].lp (hiCut[0].processLP (lowCut[0].processHP (l)));
            r = air[1].lp (hiCut[1].processLP (lowCut[1].processHP (r)));

            float m, s;
            toMS (l, r, m, s);
            s *= wetWidth.next();
            fromMS (m, s, l, r);

            // Gate: open while the dry key is above threshold, hold, then close fast.
            const float key = gateKey.process (std::max (std::abs (L[i]), std::abs (R[i])));
            gateMix += std::clamp (gateMixTarget - gateMix, -gateMixStep, gateMixStep);
            if (gateMix > 0.0f)
            {
                if (key > gateThr)
                    gateCount = gateHold;
                const bool open = gateCount > 0;
                if (gateCount > 0)
                    --gateCount;
                const float tgt = open ? 1.0f : 0.0f;
                gateGain = tgt + (open ? gateAtt : gateRel) * (gateGain - tgt);
                const float gg = 1.0f + gateMix * (gateGain - 1.0f);
                l *= gg;
                r *= gg;
            }

            const float sg = swellStep (an[i]);
            const float re = revEnable.next();
            wl = l * sg * re;
            wr = r * sg * re;
        }
        else
        {
            lateGain.next();
            plateGain.next();
            erGain.next();
            wetWidth.next();
            convEnable.next();
            convLevel.next();
        }

        const float de = dlyEnable.next(), dlv = dlyLevel.next() * de;
        wl += dlv * dL[ui];
        wr += dlv * dR[ui];

        // Ducking: reverb and echoes bloom in the gaps of the dry signal.
        const float env = duckEnv.process (std::max (std::abs (L[i]), std::abs (R[i])));
        const float da = duckAmt.next();
        if (da > 0.0f)
        {
            const float red = da * 30.0f * clamp01 ((gainToDb (env) + 45.0f) / 35.0f);
            const float g = dbToGain (-red);
            wl *= g;
            wr *= g;
        }

        float dl = L[i], dr = R[i];
        if (useDirectLP)
        {
            dl = direct[0].lp (dl);
            dr = direct[1].lp (dr);
        }
        else
        {
            // Follows the signal while it is not in use, so that it comes in
            // without a step and holds no old sound.
            direct[0].reset (dl);
            direct[1].reset (dr);
        }
        const float dg = dryGain.next(), wg = wetGain.next();
        const float outL = dg * dl + wg * wl;
        const float outR = dg * dr + wg * wr;
        const float f = enable.next();
        L[i] += f * (outL - L[i]);
        R[i] += f * (outR - R[i]);
    }

    if (revRun)
    {
        if (algoTarget == 0 && algoFade <= 0.0f)
            plateActive = false;
        if (algoTarget == 1 && algoFade >= 1.0f)
            fdnActive = false;
    }
}
} // namespace colossus
