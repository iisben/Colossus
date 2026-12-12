#include "ThicknessModule.h"

namespace colossus
{
using namespace dsp;

namespace
{
struct EnsembleMode
{
    float rateHz, depthMs, centreMs;
};
// Dimension-D-like modes: I-III slow and progressively deeper, IV faster.
constexpr EnsembleMode kEnsModes[4] = { { 0.25f, 0.9f, 7.0f }, { 0.25f, 1.5f, 7.5f }, { 0.3f, 2.1f, 8.0f }, { 0.5f, 1.3f, 6.5f } };
constexpr float kOctSemis[4] = { -24.0f, -12.0f, 12.0f, 7.0f };

float bbdSat (float x) noexcept { return fastTanh (1.5f * x) * (1.0f / 1.5f); }
} // namespace

void ThicknessModule::prepare (double sampleRate)
{
    fs = sampleRate;
    enable.prepare (fs, 20.0f);
    feedFade = (int) msToSamples (kFeedFadeMs, fs);
    nl.prepare (fs, kTick, maxOversamplingLog2 (fs));
    nl.setTargetFactorLog2 (nl.getMaxFactorLog2());
    latency = nl.getLatency() + ThicknessNL::baseLatency (fs);
    dryL.prepare (latency + kTick + 4);
    dryR.prepare (latency + kTick + 4);

    for (auto& d : dbl)
        d.prepare (fs, 40.0f);
    ens.prepare ((int) (0.02 * fs) + 8);
    ensPre.set (9000.0f, 0.7071f, fs);
    ensPostA.set (7500.0f, 0.7071f, fs);
    ensPostB.set (7500.0f, 0.7071f, fs);
    ensTriA = onePoleCoeff (1.0f / (kTwoPi * 3.0f), fs);
    ensModeA = 1.0f - onePoleCoeff (0.05f, fs / (double) kTick);
    for (auto& u : uni)
        u.prepare (fs, 40.0f);
    oct.prepare (fs);
    for (int k = 0; k < 4; ++k)
        oct.setSemitones (k, kOctSemis[k]);
    octFilt[0].set (900.0f, 0.7071f, fs);
    octFilt[1].set (1800.0f, 0.7071f, fs);
    octFilt[2].set (150.0f, 0.7071f, fs);
    octFilt[3].set (150.0f, 0.7071f, fs);
    for (auto& d : octDc)
        d.set (30.0f, 0.7071f, fs);
    reset();
}

void ThicknessModule::resetLayers()
{
    for (auto& d : dbl)
        d.reset();
    ens.reset();
    ensPre.reset();
    ensPostA.reset();
    ensPostB.reset();
    for (auto& u : uni)
        u.reset();
    oct.reset();
    for (int k = 0; k < 4; ++k)
    {
        oct.setActive (k, false);
        octFilt[k].reset();
    }
    for (auto& d : octDc)
        d.reset();
    dblRun = ensRun = uniRun = false;
    for (auto& r : octRun)
        r = false;
    nl.reset();
    for (auto& b : airShelf)
        b.reset();
}

void ThicknessModule::reset()
{
    enable.snap();
    wasIdle = ! enable.active();
    warm = 0;
    dryL.reset();
    dryR.reset();
    resetLayers();
    for (auto* r : { &dblAmt, &ensAmt, &ensDepth, &ensCenter, &uniAmt, &mix })
        r->reset (r->target);
    for (auto* r : { &uniNorm })
        r->reset (r->target);
    for (int v = 0; v < kMaxVoices; ++v)
        for (auto* r : { &uniGain[v], &uniPanL[v], &uniPanR[v] })
            r->reset (r->target);
    ensPhase = 0.25f;   // both taps at the centre
    ensTri = 0.0f;
    settle = true;
    dShelf = dShelfF = -1.0f;
    for (auto& r : octAmt)
        r.reset (r.target);
}

void ThicknessModule::updateControl (const ParamEngine& pe, bool engaged)
{
    enable.setTarget (engaged);

    // Doubler: L up, R down, independent pre-delays.
    const float cents = pe.get (P::tDblCents), dms = pe.get (P::tDblDelay);
    dbl[0].setSemitones (cents * 0.01f);
    dbl[1].setSemitones (-cents * 0.01f);
    dbl[0].setWindowMs (12.0f);
    dbl[1].setWindowMs (12.0f);
    dbl[0].setOffsetMs (dms);
    dbl[1].setOffsetMs (std::min (41.0f, dms * 1.37f));
    dblAmt.set (pe.get (P::tDblAmt) * 0.01f * 0.7f, kTick);

    // Ensemble.
    const auto& em = kEnsModes[std::clamp (pe.choice (P::tEnsMode), 0, 3)];
    const float ma = settle ? 1.0f : ensModeA;
    ensRateS += ma * (em.rateHz - ensRateS);
    ensDepthMsS += ma * (em.depthMs - ensDepthMsS);
    ensCentreMsS += ma * (em.centreMs - ensCentreMsS);
    const float depthScale = 0.4f + 1.2f * pe.get (P::tEnsDepth) * 0.01f;
    ensInc = ensRateS / (float) fs;
    ensDepth.set (msToSamples (ensDepthMsS * depthScale, fs), kTick);
    ensCenter.set (msToSamples (ensCentreMsS, fs), kTick);
    ensAmt.set (pe.get (P::tEnsAmt) * 0.01f * 0.8f, kTick);

    // Unison: detune spread -d..+d, voices alternately left / right.
    const int V = std::clamp ((int) std::lround (pe.get (P::tUniVoices)), 2, kMaxVoices);
    const float det = pe.get (P::tUniDetune), spread = pe.get (P::tUniSpread) * 0.01f;
    const int fade = (int) (0.02 * fs);
    auto glide = [this, fade] (Ramp& r, float t) {
        if (settle)
            r.reset (t);
        else if (t != r.target)
            r.set (t, fade);
    };
    for (int v = 0; v < kMaxVoices; ++v)
    {
        const bool on = v < V;
        const bool back = on && uniGain[v].cur <= 0.0f && uniGain[v].target <= 0.0f;
        glide (uniGain[v], on ? 1.0f : 0.0f);
        if (! on)
            continue;
        const float pos = 2.0f * (float) v / (float) (V - 1) - 1.0f;
        uni[v].setSemitones (det * pos * 0.01f);
        uni[v].setWindowMs (12.0f);
        uni[v].setOffsetMs (3.0f + 2.1f * (float) v);
        // A voice that comes back starts from silence, not from the audio it
        // held when it was switched off, and at the delay set just now.
        if (back)
            uni[v].reset (settle ? 0 : feedFade);
        const float side = (v % 2 == 0) ? -1.0f : 1.0f;
        const float pan = spread * side * (1.0f - (float) (v / 2) * 2.0f / (float) V);
        glide (uniPanL[v], std::sqrt (0.5f * (1.0f - pan)));
        glide (uniPanR[v], std::sqrt (0.5f * (1.0f + pan)));
    }
    glide (uniNorm, 1.0f / std::sqrt ((float) V));
    uniAmt.set (pe.get (P::tUniAmt) * 0.01f, kTick);

    // Octave layers.
    const float octLv[4] = { pe.get (P::tOctM2), pe.get (P::tOctM1), pe.get (P::tOctP1), pe.get (P::tFifth) };
    for (int k = 0; k < 4; ++k)
        octAmt[k].set (octLv[k] * 0.01f, kTick);
    oct.setFormant (pe.get (P::tFormant) * 0.01f);

    // Nonlinear stage: drive x per-band amount; residual weight saturates at 25 %.
    const float drive = pe.get (P::tSatDrive) * 0.01f;
    const float bandAmt[3] = { pe.get (P::tSatLo), pe.get (P::tSatMid), pe.get (P::tSatHi) };
    const int bandType[3] = { pe.choice (P::tSatLoType), pe.choice (P::tSatMidType), pe.choice (P::tSatHiType) };
    for (int b = 0; b < 3; ++b)
    {
        const float a = drive * bandAmt[b] * 0.01f;
        nlp.satGain[b] = dbToGain (30.0f * a);
        nlp.satWeight[b] = std::min (1.0f, 4.0f * a);
        nlp.satType[b] = bandType[b];
    }
    nlp.x1 = pe.get (P::tSatX1);
    nlp.x2 = pe.get (P::tSatX2);
    nlp.air = pe.get (P::tAir) * 0.01f;
    nlp.airFreq = pe.get (P::tAirFreq);
    nlp.distAmt = pe.get (P::tDistAmt) * 0.01f;
    nlp.distDrive = dbToGain (36.0f * pe.get (P::tDistDrive) * 0.01f);
    nlp.distTone = pe.get (P::tDistTone);
    nl.forEachKernel ([this] (ThicknessNL& k) { k.setParams (nlp); });

    const float sh = pe.get (P::tAirShelf), shF = std::min (16000.0f, nlp.airFreq * 1.5f);
    if (std::abs (sh - dShelf) > 0.01f || std::abs (shF - dShelfF) > 1.0f)
    {
        for (auto& b : airShelf)
            b.highShelf (fs, shF, sh, 0.7071);
        dShelf = sh;
        dShelfF = shF;
    }
    mix.set (pe.get (P::tMix) * 0.01f, kTick);
}

void ThicknessModule::process (float* L, float* R, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        dryL.push (L[i]);
        dryR.push (R[i]);
    }
    // Only in the middle of playback: its first sound reaches the layers in full.
    const int fadeIn = settle ? 0 : feedFade;
    settle = false;

    if (enable.idle())
    {
        // Latency-matched pass-through.
        wasIdle = true;
        for (int i = 0; i < n; ++i)
        {
            L[i] = dryL.read (latency + n - 1 - i);
            R[i] = dryR.read (latency + n - 1 - i);
        }
        return;
    }
    if (wasIdle)
    {
        resetLayers();
        warm = 2 * latency + kTick;   // let the oversampler fill before fading in
        wasIdle = false;
    }

    // Activate / retire layers (a layer that restarts begins from silence).
    if (! dblRun && dblAmt.target > 0.0f)
    {
        for (auto& d : dbl)
            d.reset (fadeIn);
        dblRun = true;
    }
    if (! ensRun && ensAmt.target > 0.0f)
    {
        ens.reset();
        ensPre.reset();
        ensPostA.reset();
        ensPostB.reset();
        ensFeed.reset (0.0f);
        ensFeed.set (1.0f, fadeIn);
        ensRun = true;
    }
    if (! uniRun && uniAmt.target > 0.0f)
    {
        for (auto& u : uni)
            u.reset (fadeIn);
        uniRun = true;
    }
    for (int k = 0; k < 4; ++k)
        if (! octRun[k] && octAmt[k].target > 0.0f)
        {
            if (octRun[0] || octRun[1] || octRun[2] || octRun[3])
                oct.resetLayer (k);
            else
                oct.reset (fadeIn);
            oct.setActive (k, true);
            octFilt[k].reset();
            if (k < 2)
                octDc[k].reset();
            octRun[k] = true;
        }
    const bool octAny = octRun[0] || octRun[1] || octRun[2] || octRun[3];
    std::array<float, SpectralShifter::kLayers> octOut {};

    for (int i = 0; i < n; ++i)
    {
        const float xl = L[i], xr = R[i], m = 0.5f * (xl + xr);
        float yl = xl, yr = xr;

        const float da = dblAmt.next();
        if (dblRun)
        {
            yl += da * dbl[0].process (xl);
            yr += da * dbl[1].process (xr);
        }

        const float ea = ensAmt.next(), ed = ensDepth.next(), ec = ensCenter.next();
        if (ensRun)
        {
            ensPhase += ensInc;
            if (ensPhase >= 1.0f)
                ensPhase -= 1.0f;
            const float tri = 1.0f - 4.0f * std::abs (ensPhase - 0.5f);
            ensTri = tri + ensTriA * (ensTri - tri);   // rounded corners: no pitch steps
            ens.push (bbdSat (ensPre.processLP (ensFeed.next() * m)));
            const float a = ensPostA.processLP (ens.readHermite (ec + ed * ensTri));
            const float b = ensPostB.processLP (ens.readHermite (ec - ed * ensTri));
            yl += ea * (a - 0.4f * b);
            yr += ea * (b - 0.4f * a);
        }

        const float ua = uniAmt.next() * uniNorm.next();
        if (uniRun)
        {
            float ul = 0.0f, ur = 0.0f;
            for (int v = 0; v < kMaxVoices; ++v)
            {
                const float gv = uniGain[v].next();
                if (gv <= 0.0f)
                    continue;
                const float y = gv * uni[v].process (m);
                ul += uniPanL[v].next() * y;
                ur += uniPanR[v].next() * y;
            }
            yl += ua * ul;
            yr += ua * ur;
        }

        if (octAny)
            oct.process (m, octOut);
        for (int k = 0; k < 4; ++k)
        {
            const float oa = octAmt[k].next();
            if (! octRun[k])
                continue;
            const float o = octOut[(size_t) k];
            const float f = k < 2 ? octDc[k].processHP (octFilt[k].processLP (o)) : octFilt[k].processHP (o);
            yl += oa * f;
            yr += oa * f;
        }

        wl[(size_t) i] = yl;
        wr[(size_t) i] = yr;
    }

    // Retire layers whose level has reached zero.
    if (dblRun && dblAmt.cur <= 0.0f && dblAmt.target <= 0.0f)
        dblRun = false;
    if (ensRun && ensAmt.cur <= 0.0f && ensAmt.target <= 0.0f)
        ensRun = false;
    if (uniRun && uniAmt.cur <= 0.0f && uniAmt.target <= 0.0f)
        uniRun = false;
    for (int k = 0; k < 4; ++k)
        if (octRun[k] && octAmt[k].cur <= 0.0f && octAmt[k].target <= 0.0f)
        {
            octRun[k] = false;
            oct.setActive (k, false);
        }

    nl.process (wl.data(), wr.data(), n);

    for (int i = 0; i < n; ++i)
    {
        const auto ui = (size_t) i;
        const float dl = dryL.read (latency + n - 1 - i), dr = dryR.read (latency + n - 1 - i);
        const float yl = airShelf[0].process (wl[ui]), yr = airShelf[1].process (wr[ui]);
        float f = 0.0f;
        if (warm > 0)
            --warm;
        else
            f = enable.next();
        const float w = mix.next() * f;
        L[i] = dl + w * (yl - dl);
        R[i] = dr + w * (yr - dr);
    }
}
} // namespace colossus
