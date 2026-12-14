#include "StereoDelay.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kTapFrac[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
constexpr float kTapGain[4] = { 0.45f, 0.6f, 0.75f, 1.0f };
constexpr float kTapPan[4] = { -0.85f, 0.85f, -0.45f, 0.45f };
} // namespace

void StereoDelay::prepare (double sampleRate, float maxSeconds)
{
    fs = sampleRate;
    const float modHeadroom = 0.006f * (float) fs;
    maxTime = maxSeconds * (float) fs;
    for (auto& l : line)
        l.prepare ((int) (maxTime + modHeadroom) + 8);
    timeA = onePoleCoeff (0.08f, fs);
    lfoInc = 0.45f / (float) fs;
    modeStep = 1.0f / (0.015f * (float) fs);
    for (auto& d : drift)
        d.setRate (0.2f, fs);
    reset();
}

void StereoDelay::reset (int fadeIn)
{
    feed.reset (fadeIn > 0 ? 0.0f : 1.0f);
    feed.set (1.0f, fadeIn);
    for (int c = 0; c < 2; ++c)
    {
        line[c].reset();
        hp[c].reset();
        lp[c].reset();
    }
    timeCur = timeTarget;
    mode = fromMode = pendingMode;
    modeFade = 1.0f;
    lfoPhase = 0.0f;
    drift[0].prepare (0x51ed27u);
    drift[1].prepare (0x2c9277u);
    fb.reset (fb.target);
    modDepth.reset (modDepth.target);
    dLow = dHigh = -1.0f;
}

void StereoDelay::setControl (const DelayControl& c)
{
    pendingMode = std::clamp (c.mode, 0, 2);
    timeTarget = std::min (maxTime, std::max (2.0f, msToSamples (c.timeMs, fs)));
    const float f = std::min (0.95f, std::max (0.0f, c.feedback));
    fb.set (f, kTick);
    modDepth.set (clamp01 (c.mod) * 0.004f * (float) fs, kTick);
    if (std::abs (c.lowCut - dLow) > 0.1f)
    {
        for (auto& h : hp)
            h.set (c.lowCut, 0.7071f, fs);
        dLow = c.lowCut;
    }
    if (std::abs (c.highCut - dHigh) > 1.0f)
    {
        for (auto& l : lp)
            l.set (c.highCut, 0.7071f, fs);
        dHigh = c.highCut;
    }
    // Time for the repeats to fall 60 dB (ping-pong / multitap decay at the same rate).
    const float t = c.timeMs * 0.001f;
    tailSeconds = f < 1.0e-3f ? t : std::min (60.0f, t * (1.0f + 3.0f / -std::log10 (f)));
}

void StereoDelay::process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        timeCur = timeTarget + timeA * (timeCur - timeTarget);
        // A mode change crossfades the patterns; one that arrives during a
        // crossfade waits for it to finish.
        if (modeFade >= 1.0f && pendingMode != mode)
        {
            fromMode = mode;
            mode = pendingMode;
            modeFade = 0.0f;
        }
        const float x = modeFade = std::min (1.0f, modeFade + modeStep);

        const float f = fb.next(), md = modDepth.next(), fd = feed.next();
        const float xL = fd * inL[i], xR = fd * inR[i];
        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0f)
            lfoPhase -= 1.0f;
        const float mL = md * (0.7f * std::sin (kTwoPi * lfoPhase) + 0.3f * drift[0].next());
        const float mR = md * (0.7f * std::cos (kTwoPi * lfoPhase) + 0.3f * drift[1].next());
        const float tL = std::max (1.0f, timeCur - 1.0f + mL);
        const float tR = std::max (1.0f, timeCur - 1.0f + mR);

        // Every pattern reads both lines at the delay time; Multitap also at
        // 1/4, 2/4 and 3/4 of it (its last tap is the full time).
        const float oL = line[0].readHermite (tL);
        const float oR = line[1].readHermite (tR);
        float tapL = 0.0f, tapR = 0.0f;
        if (mode == 2 || (x < 1.0f && fromMode == 2))
            for (int t = 0; t < 4; ++t)
            {
                const float e = t == 3 ? oL : line[0].readHermite (std::max (1.0f, timeCur * kTapFrac[t] - 1.0f + mL));
                const float g = kTapGain[t] * 0.8f;
                tapL += g * std::sqrt (0.5f * (1.0f - kTapPan[t])) * e;
                tapR += g * std::sqrt (0.5f * (1.0f + kTapPan[t])) * e;
            }
        const float mono = 0.5f * (xL + xR);

        // What a pattern plays, and what it writes into the two lines.
        auto pattern = [&] (int pat, float& yL, float& yR, float& w0, float& w1) noexcept
        {
            if (pat == 0)
            {
                yL = oL;
                yR = oR;
                w0 = xL + f * oL;
                w1 = xR + f * oR;
            }
            else if (pat == 1)
            {
                yL = oL;
                yR = oR;
                w0 = mono + f * oR;
                w1 = f * oL;
            }
            else
            {
                yL = tapL;
                yR = tapR;
                w0 = mono + f * oL;
                // The other line is not heard here.  It keeps running on
                // silence, or its old echoes would return when the mode
                // changes back.
                w1 = 0.0f;
            }
        };
        float yL, yR, w0, w1;
        pattern (mode, yL, yR, w0, w1);
        if (x < 1.0f)
        {
            float yL0, yR0, w00, w10;
            pattern (fromMode, yL0, yR0, w00, w10);
            yL = yL0 + x * (yL - yL0);
            yR = yR0 + x * (yR - yR0);
            w0 = w00 + x * (w0 - w00);
            w1 = w10 + x * (w1 - w10);
        }
        line[0].push (loop (0, w0));
        line[1].push (loop (1, w1));
        outL[i] = yL;
        outR[i] = yR;
    }
}
} // namespace colossus
