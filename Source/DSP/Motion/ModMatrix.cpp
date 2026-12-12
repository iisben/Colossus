#include "ModMatrix.h"

namespace colossus
{
using namespace dsp;

namespace
{
// Order matches COLOSSUS_MOD_DSTS.
constexpr P kDest[] = { P::bypass /* None */, P::sSize, P::sDecay, P::sMix, P::sPredelay, P::sShimAmt, P::sModDepth,
                        P::wdWidth, P::wdHaas, P::wdDecor, P::moFiltCut, P::moFiltRes, P::moPanDepth,
                        P::tmGrainDens, P::tmGrainSize, P::tmBlur, P::tmResAmt, P::dFb, P::dLevel,
                        P::tSatDrive, P::tEnsAmt, P::wPbAmt, P::lOttDepth, P::sfTilt };
constexpr int kNumDest = (int) (sizeof (kDest) / sizeof (kDest[0]));

// Order matches COLOSSUS_LFO_DIVS: length in quarter notes.
constexpr double kDivBeats[] = { 64.0, 32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0 };

constexpr P kSrc[8] = { P::modSrc1, P::modSrc2, P::modSrc3, P::modSrc4, P::modSrc5, P::modSrc6, P::modSrc7, P::modSrc8 };
constexpr P kDst[8] = { P::modDst1, P::modDst2, P::modDst3, P::modDst4, P::modDst5, P::modDst6, P::modDst7, P::modDst8 };
constexpr P kAmt[8] = { P::modAmt1, P::modAmt2, P::modAmt3, P::modAmt4, P::modAmt5, P::modAmt6, P::modAmt7, P::modAmt8 };
} // namespace

void Lfo::prepare (double controlRate, uint32_t seed)
{
    ctlRate = controlRate;
    seed0 = seed;
    slew = 1.0f - std::exp (-1.0f / (0.004f * (float) ctlRate));
    reset();
}

void Lfo::reset() noexcept
{
    rng.seed (seed0);
    phase = 0.0;
    cycle = -1.0e300;
    out = 0.0f;
    held = rng.bi();
    from = rng.bi();
    to = rng.bi();
}

void Lfo::nextCycle() noexcept
{
    held = rng.bi();
    from = to;
    to = rng.bi();
}

float Lfo::tick (float rateHz, int shape, bool locked, double cycles) noexcept
{
    if (locked)
    {
        const double idx = std::floor (cycles);
        if (idx != cycle)
        {
            nextCycle();
            cycle = idx;
        }
        phase = cycles - idx;
    }
    else
    {
        phase += (double) rateHz / ctlRate;
        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            nextCycle();
        }
        cycle = -1.0e300;   // re-sync (new cycle) when the transport starts
    }
    const float p = (float) phase;
    float v = 0.0f;
    switch (shape)
    {
        case 0: v = std::sin (kTwoPi * p); break;
        case 1: v = 1.0f - 4.0f * std::abs (p - 0.5f); break;
        case 2: v = 2.0f * p - 1.0f; break;
        case 3: v = 1.0f - 2.0f * p; break;
        case 4: v = p < 0.5f ? 1.0f : -1.0f; break;
        case 5: v = held; break;
        default: v = from + (to - from) * (0.5f - 0.5f * std::cos (kPi * p)); break;   // drift
    }
    out += slew * (v - out);
    return out;
}

void ModMatrix::prepare (double sampleRate, int tick)
{
    fs = sampleRate;
    tickLen = tick;
    lfos[0].prepare (fs / tick, 0x1f0e1u);
    lfos[1].prepare (fs / tick, 0x2f0e2u);
    envFast = onePoleCoeff (0.005f, fs);
    dAtt = dRel = -1.0f;
    reset();
}

void ModMatrix::reset() noexcept
{
    for (auto& l : lfos)
        l.reset();
    envLin = envVal = 0.0f;
    lfo1 = lfo2 = env = 0.0f;
}

void ModMatrix::pushEnvelope (const float* L, const float* R, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const float x = std::max (std::abs (L[i]), std::abs (R[i]));
        envLin = std::max (x, envFast * envLin);
    }
}

void ModMatrix::apply (ParamEngine& pe, bool engaged, double bpm, bool hostPlaying, double ppq) noexcept
{
    pe.clearModOffsets();
    const float att = pe.get (P::moEnvAtt), rel = pe.get (P::moEnvRel);
    if (att != dAtt || rel != dRel)
    {
        envAtt = onePoleCoeff (att * 0.001f, fs / tickLen);
        envRel = onePoleCoeff (rel * 0.001f, fs / tickLen);
        dAtt = att;
        dRel = rel;
    }
    if (! engaged)
        return;

    auto beats = [&] (P div) {
        return kDivBeats[std::clamp (pe.choice (div), 0, (int) (sizeof (kDivBeats) / sizeof (kDivBeats[0])) - 1)];
    };
    auto runLfo = [&] (Lfo& lfo, P r, P sync, P div, P shape) {
        if (! pe.on (sync))
            return lfo.tick (pe.get (r), pe.choice (shape));
        const double b = beats (div);
        const float hz = (float) (std::max (20.0, bpm) / 60.0 / b);
        return lfo.tick (hz, pe.choice (shape), hostPlaying, ppq / b);
    };
    const float src[4] = {
        0.0f,
        runLfo (lfos[0], P::moL1Rate, P::moL1Sync, P::moL1Div, P::moL1Shape),
        runLfo (lfos[1], P::moL2Rate, P::moL2Sync, P::moL2Div, P::moL2Shape),
        // Envelope: 0 at the floor, 1 at -6 dBFS; Sensitivity moves the floor -24..-60 dB.
        [&] {
            const float floorDb = -24.0f - 36.0f * pe.get (P::moEnvSens) * 0.01f;
            const float target = clamp01 ((gainToDb (envLin + 1.0e-9f) - floorDb) / (-6.0f - floorDb));
            envVal = target + (target > envVal ? envAtt : envRel) * (envVal - target);
            return envVal;
        }(),
    };
    lfo1.store (src[1], std::memory_order_relaxed);
    lfo2.store (src[2], std::memory_order_relaxed);
    env.store (src[3], std::memory_order_relaxed);

    const float depth = pe.get (P::moDepth) * 0.01f;
    for (int s = 0; s < 8; ++s)
    {
        const int si = pe.choice (kSrc[s]), di = pe.choice (kDst[s]);
        const float amt = pe.get (kAmt[s]) * 0.01f;
        if (si <= 0 || si > 3 || di <= 0 || di >= kNumDest || amt == 0.0f)
            continue;
        pe.addModOffset (kDest[di], src[si] * amt * depth);
    }
}
} // namespace colossus
