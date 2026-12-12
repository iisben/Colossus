#include "ImpactModule.h"

namespace colossus
{
using namespace dsp;

void ImpactModule::prepare (double sampleRate)
{
    fs = sampleRate;
    minGap = (int) (0.06 * fs);
    lookBack = (int) (0.01 * fs);
    int size = 1;
    while (size <= lookBack)
        size <<= 1;
    lvlRing.assign ((size_t) size, 0.0f);
    ringMask = size - 1;
    boostRel = onePoleCoeff (0.4f, fs);
    ampA = onePoleCoeff (0.003f, fs);
    reset();
}

void ImpactModule::reset()
{
    armed = true;
    std::fill (lvlRing.begin(), lvlRing.end(), 0.0f);
    ringPos = 0;
    sinceHit = 1 << 30;
    hits = 0;
    phase = 0.0;
    dropT = 1.0f;
    vel = amp = 0.0f;
    boostEnv = duckEnv = 0.0f;
    duckHold = 0;
    dropLevel.reset (dropLevel.target);
    dropHp.reset();
}

void ImpactModule::updateControl (const ParamEngine& pe, bool on)
{
    engaged = on;
    const float sens = pe.get (P::imSens) * 0.01f;
    thrLin = dbToGain (15.0f - 9.0f * sens);
    minJump = dbToGain (-20.0f - 25.0f * sens);

    dropLevel.set (on ? 0.5f * pe.get (P::imDrop) * 0.01f : 0.0f, kTick);
    const float lenS = pe.get (P::imDropLen) * 0.001f;
    dropInc = 1.0f / (lenS * (float) fs);
    f0 = pe.get (P::imDropStart);
    f1 = std::min (pe.get (P::imDropEnd), f0);
    dropHp.setCutoff (15.0f, fs);

    tailAmt = on ? pe.get (P::imTail) * 0.01f : 0.0f;
    contrast = on ? pe.get (P::imContrast) * 0.01f : 0.0f;
    const float ct = pe.get (P::imContrastTime) * 0.001f;
    duckHoldLen = (int) (0.5f * ct * (float) fs);
    duckRel = onePoleCoeff (0.5f * ct, fs);
}

SpaceImpactControl ImpactModule::spaceControl() const noexcept
{
    SpaceImpactControl c;
    c.sendBoost = tailAmt * boostEnv;
    c.wetDuck = 1.0f - 0.9f * contrast * duckEnv;
    return c;
}

void ImpactModule::process (float* L, float* R, int n, const AnalysisView& an) noexcept
{
    if (! engaged && amp < 1.0e-6f && boostEnv < 1.0e-6f && duckEnv < 1.0e-6f)
    {
        // Idle: keep the detector's level history current, so switching
        // IMPACT on during a sustained passage does not read stale (silent)
        // history and fire a false hit.
        for (int i = 0; i < n; ++i)
        {
            lvlRing[(size_t) ringPos] = an[i].level;
            ringPos = (ringPos + 1) & ringMask;
        }
        sinceHit = std::min (sinceHit + n, 1 << 30);
        armed = true;
        return;
    }

    for (int i = 0; i < n; ++i)
    {
        // ---- detector -----------------------------------------------------
        const auto& f = an[i];
        const float past = lvlRing[(size_t) ((ringPos - lookBack) & ringMask)];
        lvlRing[(size_t) ringPos] = f.level;
        ringPos = (ringPos + 1) & ringMask;
        if (sinceHit < (1 << 30))
            ++sinceHit;   // saturates: hours without a hit must not overflow
        bool hit = false;
        if (engaged)
        {
            if (armed && f.level > thrLin * (past + 1.0e-6f) && f.level - past > minJump && sinceHit >= minGap)
            {
                hit = true;
                armed = false;
                sinceHit = 0;
                ++hits;
            }
            else if (! armed && f.level < 1.4125f * (past + 1.0e-6f))
                armed = true;
        }
        if (hit)
        {
            dropT = 0.0f;
            vel = std::sqrt (clamp01 (2.0f * f.level));
            boostEnv = 1.0f;
            duckEnv = 1.0f;
            duckHold = duckHoldLen;
        }

        // ---- envelopes for SPACE --------------------------------------------
        boostEnv *= boostRel;
        if (duckHold > 0)
            --duckHold;
        else
            duckEnv *= duckRel;

        // ---- sub drop -------------------------------------------------------
        float target = 0.0f;
        if (dropT < 1.0f)
        {
            const float u = 1.0f - dropT;
            target = vel * u * std::sqrt (u);
            dropT += dropInc;
        }
        amp = target + ampA * (amp - target);
        const float lvl = dropLevel.next();
        if (amp > 1.0e-6f)
        {
            const float t = std::min (1.0f, dropT);
            const float freq = f1 * std::pow (f0 / f1, (1.0f - t) * (1.0f - t));
            phase += (double) freq / fs;
            if (phase >= 1.0)
                phase -= 1.0;
            const float s = dropHp.hp (lvl * amp * std::sin (kTwoPi * (float) phase));
            L[i] += s;
            R[i] += s;
        }
    }
}
} // namespace colossus
