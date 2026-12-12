#include "Engine.h"

namespace colossus
{
using namespace dsp;

void Engine::prepare (double sampleRate, int, bool nonRealtime)
{
    fs = sampleRate;
    offline.store (nonRealtime, std::memory_order_relaxed);
    params.prepare (fs, kTick);

    inLoud.prepare (fs);
    bypass.prepare (fs, 20.0f);
    splitter.prepare (fs);
    weight.prepare (fs);
    thickness.prepare (fs);
    loudness.prepare (fs);
    width.prepare (fs);
    space.prepare (fs);
    timeMod.prepare (fs);
    modMatrix.prepare (fs, kTick);
    motion.prepare (fs);
    impact.prepare (fs);
    safety.prepare (fs, kTick);

    // Only oversampling + look-ahead contribute latency (spec: fixed, <= 10 ms).
    analysisLag = thickness.getLatency();
    preMixLatency = analysisLag;
    latency = preMixLatency + safety.getOutputLatency();
    analysis.prepare (analysisLag + 64);

    dryL.prepare (preMixLatency + kTick + 4);
    dryR.prepare (preMixLatency + kTick + 4);
    byL.prepare (latency + kTick + 4);
    byR.prepare (latency + kTick + 4);
    corrA = onePoleCoeff (0.3f, fs);
    reset();
    starting = true;
}

// Clears everything and starts settled: no glide, no module fading in.
void Engine::reset (bool keepAutoGain)
{
    // The effective values first: macro offsets and Braam limits are applied
    // before the smoothers are snapped.
    braamActive = false;
    params.clearLimits();
    params.clearModOffsets();
    params.reset();
    macros.apply (params);
    applyBraam (params.on (P::imOn) && params.on (P::imBraam));
    params.reset();
    // One control tick tells the modules their settings, then their reset
    // lands on them.  The two that move the settings of others go first.
    modMatrix.reset();
    impact.reset();
    tickPpq = play.ppq;
    controlTick();
    tickPos = 0;
    dryL.reset();
    dryR.reset();
    byL.reset();
    byR.reset();
    resetDsp (keepAutoGain);
    nanCooldown = 0;
    recoverFade.reset (1.0f);
    recoverWait = 0;
    for (auto* r : { &inGain, &outGain, &mixRamp })
        r->reset (r->target);
    bypass.snap();
    for (int c = 0; c < 2; ++c)
        inPk[c] = inSq[c] = outPk[c] = outSq[c] = 0.0f;
    meterCount = 0;
    cLR = cLL = cRR = 0.0f;
}

// Clears every piece of signal state (filters, delay lines, reverbs, analysis)
// without touching the parameter smoothers.  Allocation-free.
void Engine::resetDsp (bool keepAutoGain) noexcept
{
    if (! keepAutoGain)
        inLoud.reset();
    splitter.reset();
    analysis.reset();
    weight.reset();
    thickness.reset();
    loudness.reset();
    width.reset();
    space.reset();
    timeMod.reset();
    modMatrix.reset();
    motion.reset();
    impact.reset();
    lastHits = impact.hitCount();   // the count restarts: that is not a hit
    safety.reset (keepAutoGain);
}

// A NaN / Inf escaped a module (it would otherwise live forever in a feedback
// loop and the output clamps let NaN through): mute this chunk, clear the
// state and fade back in.  Resets are rate-limited so a pathological setting
// cannot turn this into a CPU storm.
void Engine::recoverFromNonFinite (float* L, float* R, int n) noexcept
{
    std::fill_n (L, n, 0.0f);
    std::fill_n (R, n, 0.0f);
    nonFiniteEvents.fetch_add (1, std::memory_order_relaxed);
    if (nanCooldown <= 0)
    {
        resetDsp();
        nanCooldown = (int) (kNanCooldownSeconds * fs);
    }
    recoverFade.reset (0.0f);
    recoverFade.set (1.0f, std::max (1, (int) (0.005 * fs)));
    recoverWait = latency;
}

void Engine::controlTick() noexcept
{
    // Offsets / limits for this tick first (from last tick's settings), then smoothing.
    macros.apply (params);
    modMatrix.apply (params, params.on (P::moOn) || macros.motion, play.bpm, play.playing, tickPpq);
    applyBraam (params.on (P::imOn) && params.on (P::imBraam));
    params.update();

    inGain.set (dbToGain (params.get (P::inTrim)), kTick);
    outGain.set (dbToGain (params.get (P::outGain)), kTick);
    mixRamp.set (params.get (P::mix) * 0.01f, kTick);
    bypass.setTarget (forceBypass || params.on (P::bypass));

    weight.updateControl (params, params.on (P::wOn) || macros.weight);
    thickness.updateControl (params, params.on (P::tOn) || braamActive || macros.thick);
    loudness.setDryUsed (mixRamp.cur > 0.0f || mixRamp.target > 0.0f);
    loudness.updateControl (params, params.on (P::lOn) || macros.loud);
    width.updateControl (params, params.on (P::wdOn) || macros.width);
    impact.updateControl (params, params.on (P::imOn));
    impactToSpace = impact.spaceControl();
    space.updateControl (params, params.on (P::sOn) || braamActive || macros.space, params.on (P::dOn), play.bpm, impactToSpace);
    timeMod.updateControl (params, params.on (P::tmOn));
    motion.updateControl (params, params.on (P::moOn) || macros.motion);

    const int maxLog2 = maxOversamplingLog2 (fs);
    const int osTarget = offline.load (std::memory_order_relaxed) ? maxLog2 : std::min (maxLog2, params.choice (P::osMode) + 1);
    safety.updateControl (params, osTarget, inLoud);

    tailSeconds.store (std::min (120.0, 2.0 * (double) (space.getTailSeconds() + timeMod.getTailSeconds()) + 1.0));
}

void Engine::process (float* L, float* R, int numSamples, bool hostBypass, const PlayInfo& info) noexcept
{
    forceBypass = hostBypass;
    play = info;
    // A host may restore the settings after prepare(), and the tempo only comes
    // with the audio: settle again right before the first sample.  Auto Gain
    // keeps its level over a restart (there is none yet after prepare()), or
    // every press of Play would begin at the wrong one.  A bounce does not: it
    // must not depend on what was played before.
    if (starting.exchange (false))
        reset (! offline.load (std::memory_order_relaxed));
    int pos = 0;
    while (pos < numSamples)
    {
        if (tickPos == 0)
        {
            tickPpq = play.ppq + (double) pos * play.bpm / (60.0 * fs);
            controlTick();
        }
        const int len = std::min (numSamples - pos, kTick - tickPos);
        processChunk (L + pos, R + pos, len);
        pos += len;
        tickPos = (tickPos + len) % kTick;
    }
}

// Braam: one switch that forces an octave-down layer, parallel distortion and
// a long, dark tail, as floors / ceilings on the user's values (smoothed, and
// released when Braam is switched off).
void Engine::applyBraam (bool on) noexcept
{
    if (on == braamActive)
        return;
    braamActive = on;
    params.clearLimits();
    if (! on)
        return;
    auto floorAt = [&] (P p, float v) { params.setFloor (p, toNormalised (spec (p), v)); };
    auto ceilAt = [&] (P p, float v) { params.setCeiling (p, toNormalised (spec (p), v)); };
    floorAt (P::tOctM1, 70.0f);
    floorAt (P::tDistAmt, 45.0f);
    floorAt (P::tDistDrive, 60.0f);
    ceilAt (P::tDistTone, 1400.0f);
    floorAt (P::sDecay, 9.0f);
    floorAt (P::sSize, 75.0f);
    floorAt (P::sMix, 35.0f);
    ceilAt (P::sHiMult, 0.35f);
}

void Engine::processChunk (float* L, float* R, int n) noexcept
{
    // Host samples that are NaN / Inf become silence before they touch any
    // state (the bypass path included).
    if (! allFinite (L, n) || ! allFinite (R, n))
    {
        for (int i = 0; i < n; ++i)
        {
            L[i] = isFinite (L[i]) ? L[i] : 0.0f;
            R[i] = isFinite (R[i]) ? R[i] : 0.0f;
        }
    }

    // Raw input feeds the latency-matched bypass path.
    for (int i = 0; i < n; ++i)
    {
        byL.push (L[i]);
        byR.push (R[i]);
    }

    // Input trim; the trimmed signal is the phase-aligned dry path.
    for (int i = 0; i < n; ++i)
    {
        const float g = inGain.next();
        L[i] = std::clamp (L[i], -kMaxInput, kMaxInput) * g;
        R[i] = std::clamp (R[i], -kMaxInput, kMaxInput) * g;
        inLoud.process (L[i], R[i]);
        dryL.push (L[i]);
        dryR.push (R[i]);
    }
    updateMeters (L, R, n, true);
    modMatrix.pushEnvelope (L, R, n);

    // Shared transient/tonal analysis of the (trimmed) input.
    analysis.beginChunk();
    for (int i = 0; i < n; ++i)
        analysis.write (splitter.process (L[i], R[i]));
    const AnalysisView postView { &analysis, analysisLag };

    // ---- wet chain -------------------------------------------------------
    weight.process (L, R, n);
    thickness.process (L, R, n);
    loudness.process (L, R, n, postView);
    width.process (L, R, n, postView);
    space.process (L, R, n, postView);
    timeMod.process (L, R, n);
    motion.process (L, R, n);
    impact.process (L, R, n, postView);   // sub drop summed just before SAFETY
    if (impact.hitCount() != lastHits)
    {
        lastHits = impact.hitCount();
        meters.impactFlash.store (1.0f, std::memory_order_relaxed);
    }
    safety.processWet (L, R, n);

    // Catch a NaN / Inf from any module before it reaches the mix (Inf would
    // otherwise be clamped into a full-scale blast and NaN passes every clamp).
    const bool wetFinite = allFinite (L, n) && allFinite (R, n);
    if (! wetFinite)
    {
        std::fill_n (L, n, 0.0f);
        std::fill_n (R, n, 0.0f);
    }

    // ---- global dry/wet (dry delayed by the wet path latency) ------------
    for (int i = 0; i < n; ++i)
    {
        const int d = preMixLatency + (n - 1 - i);
        const float m = mixRamp.next();
        const float g = outGain.next();
        float dl = dryL.read (d), dr = dryR.read (d);
        loudness.alignDry (dl, dr);
        L[i] = g * (dl + m * (L[i] - dl));
        R[i] = g * (dr + m * (R[i] - dr));
    }

    // ---- output protection: oversampled soft clip + look-ahead limiter ---
    {
        float pk = meters.preLimiterPeak.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
            pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i])));
        meters.preLimiterPeak.store (pk, std::memory_order_relaxed);
    }
    safety.processOutput (L, R, n);

    if (nanCooldown > 0)
        nanCooldown -= n;
    if (! wetFinite || ! allFinite (L, n) || ! allFinite (R, n))
        recoverFromNonFinite (L, R, n);
    else if (recoverFade.remaining > 0)
    {
        for (int i = 0; i < n; ++i)
        {
            const float f = recoverWait > 0 ? 0.0f : recoverFade.next();
            recoverWait = std::max (0, recoverWait - 1);
            L[i] *= f;
            R[i] *= f;
        }
    }

    // ---- host / parameter bypass, latency compensated ---------------------
    if (! bypass.idle())
    {
        for (int i = 0; i < n; ++i)
        {
            const float b = bypass.next();
            const int d = latency + (n - 1 - i);
            L[i] += b * (byL.read (d) - L[i]);
            R[i] += b * (byR.read (d) - R[i]);
        }
    }

    updateMeters (L, R, n, false);
}

void Engine::updateMeters (const float* L, const float* R, int n, bool input) noexcept
{
    float* pk = input ? inPk : outPk;
    float* sq = input ? inSq : outSq;
    for (int i = 0; i < n; ++i)
    {
        pk[0] = std::max (pk[0], std::abs (L[i]));
        pk[1] = std::max (pk[1], std::abs (R[i]));
        sq[0] += L[i] * L[i];
        sq[1] += R[i] * R[i];
    }
    if (input)
        return;

    for (int i = 0; i < n; ++i)
    {
        cLR = L[i] * R[i] + corrA * (cLR - L[i] * R[i]);
        cLL = L[i] * L[i] + corrA * (cLL - L[i] * L[i]);
        cRR = R[i] * R[i] + corrA * (cRR - R[i] * R[i]);
        if ((++scopeDecim & 1) == 0)
            meters.scope.push (L[i], R[i]);
        meters.spectrum.push (L[i], R[i]);
    }

    meterCount += n;
    if (meterCount >= 1024)
    {
        const float inv = 1.0f / (float) meterCount;
        for (size_t c = 0; c < 2; ++c)
        {
            meters.inPeak[c].store (inPk[c]);
            meters.outPeak[c].store (outPk[c]);
            meters.inRms[c].store (std::sqrt (inSq[c] * inv));
            meters.outRms[c].store (std::sqrt (outSq[c] * inv));
            inPk[c] = outPk[c] = inSq[c] = outSq[c] = 0.0f;
        }
        const float den = std::sqrt (cLL * cRR);
        meters.correlation.store (den > 1.0e-9f ? juce::jlimit (-1.0f, 1.0f, cLR / den) : 1.0f);
        meters.limiterGainDb.store (safety.takeLimiterGainDb());
        meters.autoGainDb.store (safety.getAutoGainDb());
        meterCount = 0;
    }
}
} // namespace colossus
