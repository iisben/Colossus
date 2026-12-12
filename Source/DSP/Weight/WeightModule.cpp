#include "WeightModule.h"

namespace colossus
{
using namespace dsp;

namespace
{
// Psycho-bass level per device (Full-wave | Half-wave | Chebyshev | Multiplier).
constexpr float kTypeGain[4] = { 2.0f, 3.0f, 0.8f, 3.5f };
} // namespace

// ------------------------------------------------------------ BassTracker
void BassTracker::prepare (double fs)
{
    minP = (float) fs / 400.0f;
    maxP = (float) fs / 18.0f;
    reset();
}

void BassTracker::reset()
{
    prev = 0.0f;
    periodEst = 0.0f;
    sinceCross = 1.0e9f;
    armed = false;
}

bool BassTracker::process (float x, float env, float& ago) noexcept
{
    const float h = std::max (1.0e-5f, 0.1f * env);
    sinceCross += 1.0f;
    bool crossed = false;
    if (x < -h)
        armed = true;
    if (armed && prev < 0.0f && x >= 0.0f)
    {
        armed = false;
        ago = x / std::max (1.0e-12f, x - prev);   // fraction of a sample since the zero
        const float p = sinceCross - ago;
        if (p >= minP && p <= maxP)
        {
            if (periodEst <= 0.0f || std::abs (p - periodEst) > 0.25f * periodEst)
                periodEst = p;                          // new note: jump
            else
                periodEst += 0.35f * (p - periodEst);   // same note: smooth
        }
        sinceCross = ago;
        crossed = true;
    }
    if (sinceCross > 4.0f * maxP)
        periodEst = 0.0f;
    prev = x;
    return crossed;
}

// ------------------------------------------------------------ WeightModule
void WeightModule::prepare (double sampleRate)
{
    fs = sampleRate;
    enable.prepare (fs, 20.0f);
    pbEnv.set (0.001f, 0.15f, fs);
    trackEnv.set (0.001f, 0.12f, fs);
    sineEnv.set (0.005f, 0.08f, fs);
    tracker.prepare (fs);
    gateA = onePoleCoeff (0.02f, fs);
    msA = onePoleCoeff (0.4f, fs);
    reset();
}

void WeightModule::reset()
{
    enable.snap();
    wasIdle = ! enable.active();
    pbIso.reset();
    pbHP.reset();
    pbLP.reset();
    pbEnv.reset();
    trackLP.reset();
    subLP.reset();
    trackEnv.reset();
    sineEnv.reset();
    tracker.reset();
    fbY = 0.0f;
    flip = 1.0f;
    phase = inc = 0.0f;
    octBit = 0;
    sineGate = 0.0f;
    inMs = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        shelf[c].reset();
        contourLo[c].reset();
        contourHi[c].reset();
    }
    for (auto* r : { &pbGain, &subGain, &sineGain, &mix, &pbFade, &octFade })
        r->reset (r->target);
    pbPrev = pbType;
    settle = true;
    dPbFreq = dPbChar = dRange = dShelfFreq = dBoost = -1.0f;
    dShelf = -100.0f;
}

void WeightModule::updateControl (const ParamEngine& pe, bool engaged)
{
    enable.setTarget (engaged);

    // Psychoacoustic bass.
    const float f = pe.get (P::wPbFreq);
    const float ch = pe.get (P::wPbChar) * 0.01f;
    const int wantType = std::clamp (pe.choice (P::wPbType), 0, 3);
    if (settle)
    {
        pbType = pbPrev = wantType;
        pbFade.reset (1.0f);
    }
    else if (wantType != pbType && pbFade.cur >= 1.0f)   // a switch during a fade waits for it
    {
        pbPrev = pbType;
        pbType = wantType;
        if (pbType == 3)
            fbY = 0.0f;
        pbFade.reset (0.0f);
        pbFade.set (1.0f, (int) (0.02 * fs));
    }
    if (std::abs (f - dPbFreq) > 0.05f || std::abs (ch - dPbChar) > 1.0e-3f)
    {
        pbIso.set (f, fs);
        pbHP.set (0.9f * f, fs);
        pbLP.set (std::min (0.45f * (float) fs, f * (2.5f + 9.5f * ch)), 0.7071f, fs);
        // Harmonic weights / feedback for the polynomial and multiplier devices.
        w3 = 0.3f + 0.5f * ch;
        w4 = 0.12f + 0.5f * ch * ch;
        w5 = 0.04f + 0.4f * ch * ch * ch;
        kFb = 0.3f + 0.6f * ch;
        dPbFreq = f;
        dPbChar = ch;
    }
    pbGain.set (pe.get (P::wPbAmt) * 0.01f, kTick);

    // Tracking filter, sub-octave smoothing filter and PLL group-delay offset.
    const float range = pe.get (P::wSubRange);
    if (std::abs (range - dRange) > 0.05f)
    {
        trackLP.set (range, fs);
        subLP.set (0.7f * range, fs);
        gdSamples = 0.45f * (float) fs / range;   // LR4 low-frequency group delay
        dRange = range;
    }
    subGain.set (pe.get (P::wSubAmt) * 0.01f * 1.57f, kTick);
    sineGain.set (pe.get (P::wSineAmt) * 0.01f, kTick);
    const float octT = pe.choice (P::wSineOct) == 1 ? 1.0f : 0.0f;
    if (settle)
        octFade.reset (octT);
    else if (octT != octFade.target)
        octFade.set (octT, (int) (0.02 * fs));

    // Static low shelf.
    const float sh = pe.get (P::wShelf), shF = pe.get (P::wShelfFreq);
    if (std::abs (sh - dShelf) > 0.01f || std::abs (shF - dShelfFreq) > 0.1f)
    {
        for (auto& b : shelf)
            b.lowShelf (fs, shF, sh, 0.7071);
        dShelf = sh;
        dShelfFreq = shF;
    }

    // Loudness contour: the quieter the input, the more low/high lift
    // (full at <= -48 dBFS, none at >= -12 dBFS).
    const float contour = pe.get (P::wContour) * 0.01f;
    const float levelDb = 10.0f * std::log10 (inMs + 1.0e-12f) + 3.0f;
    const float boost = contour * clamp01 ((-12.0f - levelDb) / 36.0f);
    if (std::abs (boost - dBoost) > 0.005f || (boost == 0.0f && dBoost != 0.0f))
    {
        for (int c = 0; c < 2; ++c)
        {
            contourLo[c].lowShelf (fs, 100.0, 9.0 * boost, 0.7071);
            contourHi[c].highShelf (fs, 10000.0, 4.5 * boost, 0.7071);
        }
        dBoost = boost;
    }
    mix.set (pe.get (P::wMix) * 0.01f, kTick);
    settle = false;
}

float WeightModule::nld (int type, float b, float env) noexcept
{
    switch (type)
    {
        case 0: return std::abs (b);           // full-wave: even harmonics
        case 1: return std::max (b, 0.0f);     // half-wave: even + fundamental
        case 2:
        {
            // Chebyshev T2..T5 of the envelope-normalised signal: each Tk turns a
            // unit sine into exactly its k-th harmonic, so weights = spectrum.
            const float e = env + 1.0e-6f;
            const float x = std::clamp (b / e, -1.0f, 1.0f), x2 = x * x;
            const float t2 = 2.0f * x2 - 1.0f, t3 = x * (4.0f * x2 - 3.0f);
            const float t4 = 8.0f * x2 * x2 - 8.0f * x2 + 1.0f, t5 = x * (16.0f * x2 * x2 - 20.0f * x2 + 5.0f);
            return e * (t2 + w3 * t3 + w4 * t4 + w5 * t5);
        }
        default:
        {
            // Feedback multiplier y[n] = x[n] (1 + k y[n-1]); |y| <= 1 / (1 - k).
            const float e = env + 1.0e-6f;
            const float x = std::clamp (b / e, -1.0f, 1.0f);
            fbY = x * (1.0f + kFb * fbY);
            return e * fbY * (1.0f - kFb);
        }
    }
}

void WeightModule::process (float* L, float* R, int n) noexcept
{
    if (enable.idle())
    {
        wasIdle = true;
        return;
    }
    if (wasIdle)
    {
        const auto e = enable;
        reset();
        enable = e;
        wasIdle = false;
    }

    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]);
        inMs = m * m + msA * (inMs - m * m);

        // Psychoacoustic bass.
        float add = 0.0f;
        const float pg = pbGain.next();
        {
            const float b = pbIso.lp (m);
            const float env = pbEnv.process (b);
            float h = kTypeGain[pbType] * nld (pbType, b, env);
            const float fd = pbFade.next();
            if (fd < 1.0f)
            {
                const float hp = kTypeGain[pbPrev] * nld (pbPrev, b, env);
                h = hp + fd * (h - hp);
            }
            add += pg * pbLP.processLP (pbHP.hp (h));
        }

        // Tracking: flip-flop octave divider and PLL sine.
        const float sg = subGain.next(), ng = sineGain.next();
        {
            const float t = trackLP.lp (m);
            const float env = trackEnv.process (t);
            float ago = 0.0f;
            const bool crossed = tracker.process (t, env, ago);
            if (crossed)
            {
                flip = -flip;
                const float p = tracker.period();
                if (p > 0.0f)
                {
                    // Phase of the oscillator at the crossing, advanced by the
                    // tracking filter's group delay so the sine lines up with the
                    // un-filtered fundamental.
                    float e = phase - inc * ago - gdSamples / p;
                    e -= std::floor (e + 0.5f);
                    inc = (1.0f - 0.5f * e) / p;
                }
            }
            add += sg * subLP.lp (t * flip);

            const bool tracking = tracker.tracking();
            const float of = octFade.next();
            sineGate = (tracking ? 1.0f : 0.0f) + gateA * (sineGate - (tracking ? 1.0f : 0.0f));
            if (tracking || sineGate > 1.0e-4f)
            {
                phase += inc;
                if (phase >= 1.0f)
                {
                    phase -= std::floor (phase);
                    octBit ^= 1;
                }
                // Fundamental / octave-below sines, cross-faded on a switch
                // (the octave sine's phase differs, so a hard switch clicked).
                float sv;
                if (of <= 0.0f)
                    sv = std::sin (kTwoPi * phase);
                else if (of >= 1.0f)
                    sv = std::sin (kTwoPi * 0.5f * (phase + (float) octBit));
                else
                {
                    const float s0 = std::sin (kTwoPi * phase);
                    sv = s0 + of * (std::sin (kTwoPi * 0.5f * (phase + (float) octBit)) - s0);
                }
                add += ng * sineGate * sineEnv.process (t) * sv;
            }
        }

        float l = shelf[0].process (L[i] + add), r = shelf[1].process (R[i] + add);
        l = contourHi[0].process (contourLo[0].process (l));
        r = contourHi[1].process (contourLo[1].process (r));
        const float w = mix.next() * enable.next();
        L[i] += w * (l - L[i]);
        R[i] += w * (r - R[i]);
    }
}
} // namespace colossus
