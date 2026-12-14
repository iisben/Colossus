#include "TimeModule.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kSplitLo = 250.0f, kSplitHi = 2500.0f;
constexpr float kStereoSpread = 0.75f;   // L/R phase spread: correlation ~0.3
} // namespace

void TimeModule::prepare (double sampleRate)
{
    fs = sampleRate;
    rateShift = (int) std::lround (std::log2 (fs / 48000.0));
    enable.prepare (fs, 30.0f);
    // Window orders: Small..Colossal = 2^11..2^15 at 48 kHz, scaled with rate;
    // MultiRes uses +1 (lows) and -2 (highs).
    spec[0].prepare (fs, std::min (SpectralEngine::kMaxOrder, 16 + rateShift), 0.0f);
    spec[1].prepare (fs, std::min (SpectralEngine::kMaxOrder, 15 + rateShift), 1.0f / 3.0f);
    spec[2].prepare (fs, std::min (SpectralEngine::kMaxOrder, 13 + rateShift), 2.0f / 3.0f);
    grains.prepare (fs);
    res.prepare (fs);
    specFadeStep = 1.0f / (0.04f * (float) fs);
    curMode = curWindow = -1;
    reset();
}

void TimeModule::resetEngines() noexcept
{
    for (auto& e : spec)
        e.reset();
    grains.reset();
    res.reset();
    resRunning = false;
}

void TimeModule::reset()
{
    enable.snap();
    wasIdle = ! enable.active();
    if (curMode != wantMode || curWindow != wantWindow)
        applyConfig (false);
    resetEngines();
    settle = true;
    feed.reset (1.0f);
    specFeed.reset (1.0f);
    specFade = reconfig ? 0.0f : 1.0f;
    for (auto* r : { &specGain, &grainGain, &resGain, &dryW, &wetW })
        r->reset (r->target);
}

void TimeModule::applyConfig (bool fadeIn) noexcept
{
    const int base = 11 + wantWindow + rateShift;
    if (wantMode == 0)
    {
        spec[1].setOrder (base);
        spec[1].setBand (0.0f, 0.0f);
        specActive[0] = specActive[2] = false;
        specActive[1] = true;
    }
    else
    {
        spec[0].setOrder (base + 1);
        spec[0].setBand (0.0f, kSplitLo);
        spec[1].setOrder (base);
        spec[1].setBand (kSplitLo, kSplitHi);
        spec[2].setOrder (base - 2);
        spec[2].setBand (kSplitHi, 0.0f);
        specActive[0] = specActive[1] = specActive[2] = true;
    }
    for (auto& e : spec)
        e.reset();
    curMode = wantMode;
    curWindow = wantWindow;
    reconfig = false;
    // The engines are empty: their input comes back over the same 40 ms their
    // output took to leave, or the first frame holds a sound that starts at once.
    if (fadeIn)
    {
        specFeed.reset (0.0f);
        specFeed.set (1.0f, (int) (0.04 * fs));
    }
}

void TimeModule::updateControl (const ParamEngine& pe, bool engaged)
{
    enable.setTarget (engaged);

    wantMode = pe.choice (P::tmMode);
    wantWindow = pe.choice (P::tmWindow);
    // Reconfigure only on a tick boundary (block-size independent), once the
    // spectral texture has faded out.
    if (reconfig && specFade <= 0.0f)
        applyConfig (true);
    if (wantMode != curMode || wantWindow != curWindow)
        reconfig = true;

    const bool freeze = pe.on (P::tmFreeze);
    const float sustain = 0.1f * std::pow (300.0f, pe.get (P::tmSmear) * 0.01f);
    for (auto& e : spec)
        e.setControl (sustain, freeze, kStereoSpread);

    GranularParams gp;
    gp.sizeMs = pe.get (P::tmGrainSize);
    gp.density = pe.get (P::tmGrainDens);
    gp.spray = pe.get (P::tmGrainSpray) * 0.01f;
    gp.pitch = (float) pe.get (P::tmGrainPitch);
    gp.pitchRand = pe.get (P::tmGrainPRand);
    gp.reverse = pe.get (P::tmGrainRev) * 0.01f;
    gp.pan = pe.get (P::tmGrainPan) * 0.01f;
    grains.setParams (gp);

    res.set ((int) pe.get (P::tmResRoot), pe.choice (P::tmResChord), pe.get (P::tmResDecay), pe.get (P::tmResBright) * 0.01f);

    // Texture levels; normalised when several engines are up.
    const float aS = freeze ? 1.0f : pe.get (P::tmBlur) * 0.01f;
    const float aG = pe.get (P::tmGrainAmt) * 0.01f, aR = pe.get (P::tmResAmt) * 0.01f;
    const float norm = 1.0f / std::sqrt (std::max (1.0f, aS * aS + aG * aG + aR * aR));
    const int slow = (int) (0.25 * fs);   // freeze-length fade for the spectral level
    specGain.set (aS * norm, slow);
    grainGain.set (aG * norm, kTick);
    resGain.set (aR * norm, kTick);

    const float m = pe.get (P::tmMix) * 0.01f;
    dryW.set (std::cos (0.5f * kPi * m), kTick);
    wetW.set (std::sin (0.5f * kPi * m), kTick);

    // Tail: the longest texture still sounding after the input stops.
    float t = sustain + 1.25f * (float) (1 << (12 + wantWindow + rateShift)) / (float) fs;
    if (freeze)
        t = 120.0f;
    if (aG > 0.0f)
        t = std::max (t, grains.getTailSeconds());
    if (aR > 0.0f)
        t = std::max (t, pe.get (P::tmResDecay));
    tail = engaged ? t : 0.0f;
}

void TimeModule::process (float* L, float* R, int n) noexcept
{
    // Only in the middle of playback: its first sound reaches the engines in full.
    const int fadeIn = settle ? 0 : (int) msToSamples (kFeedFadeMs, fs);
    settle = false;

    if (enable.idle())
    {
        wasIdle = true;
        return;
    }
    bool started = false;   // the module itself comes on: `feed` fades everything in
    if (wasIdle)
    {
        resetEngines();
        feed.reset (0.0f);
        feed.set (1.0f, fadeIn);
        wasIdle = false;
        started = true;
    }

    for (int off = 0; off < n; off += kTick)
    {
        const int m = std::min (kTick, n - off);
        float* l = L + off;
        float* r = R + off;
        float sL[kTick] {}, sR[kTick] {}, gL[kTick] {}, gR[kTick] {}, rL[kTick] {}, rR[kTick] {};
        float xL[kTick], xR[kTick];
        for (int i = 0; i < m; ++i)
        {
            const float f = feed.next();
            xL[i] = f * l[i];
            xR[i] = f * r[i];
        }

        float sxL[kTick], sxR[kTick];
        for (int i = 0; i < m; ++i)
        {
            const float sf = specFeed.next();
            sxL[i] = sf * xL[i];
            sxR[i] = sf * xR[i];
        }
        for (int e = 0; e < 3; ++e)
            if (specActive[e])
                spec[e].process (sxL, sxR, sL, sR, m);

        // The grain buffer always records, so a cloud starts with history.
        grains.process (xL, xR, gL, gR, m, grainGain.target > 0.0f);

        const bool resWanted = resGain.target > 0.0f || resGain.cur > 0.0f;
        if (resWanted && ! resRunning)
        {
            // Turned up in the middle of a sound: its input glides in.  Not at
            // the start of playback or with the module: a hit reaches it in full.
            res.reset (fadeIn > 0 && ! started);
            resRunning = true;
        }
        else if (! resWanted)
            resRunning = false;
        if (resRunning)
            res.process (xL, xR, rL, rR, m);

        for (int i = 0; i < m; ++i)
        {
            specFade = reconfig ? std::max (0.0f, specFade - specFadeStep) : std::min (1.0f, specFade + specFadeStep);
            const float sg = specGain.next() * specFade, gg = grainGain.next(), rg = resGain.next();
            const float tL = sg * sL[i] + gg * gL[i] + rg * rL[i];
            const float tR = sg * sR[i] + gg * gR[i] + rg * rR[i];
            const float d = dryW.next(), w = wetW.next(), f = enable.next();
            l[i] += f * (d * l[i] + w * tL - l[i]);
            r[i] += f * (d * r[i] + w * tR - r[i]);
        }
    }
}
} // namespace colossus
