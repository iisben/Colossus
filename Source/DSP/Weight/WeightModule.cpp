#include "WeightModule.h"

namespace colossus
{
using namespace dsp;

namespace
{
// Psycho-bass level per device (Full-wave | Half-wave | Chebyshev | Multiplier).
constexpr float kTypeGain[4] = { 2.0f, 3.0f, 0.8f, 3.5f };
constexpr float kFlip = 0.849f;   // octave below in (sine x flip-flop)

// An LR4 low-pass at one frequency: gain and phase (unwrapped).
std::pair<float, float> lowpassAt (float freq, float fc, double fs) noexcept
{
    const float r = std::tan (kPi * freq / (float) fs) / std::tan (kPi * fc / (float) fs);
    return { 1.0f / (1.0f + r * r * r * r), 2.0f * std::atan2 (-1.41421356f * r, 1.0f - r * r) };
}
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
    alike = 0;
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
            alike = periodEst > 0.0f && std::abs (p - periodEst) < 0.06f * periodEst ? std::min (alike + 1, 100) : 0;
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
    voices.prepare (fs);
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
    voices.reset();
    seen.fill ({});
    voicesRun = onVoice = false;
    voiceShare = voiceLevel = 0.0f;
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

float WeightModule::shape (int type, float x, float& feedback) const noexcept
{
    switch (type)
    {
        case 0: return std::abs (x);           // full-wave: even harmonics
        case 1: return std::max (x, 0.0f);     // half-wave: even + fundamental
        case 2:
        {
            // Chebyshev T2..T5: each Tk turns a unit sine into exactly its k-th
            // harmonic, so weights = spectrum.
            const float x2 = x * x;
            const float t2 = 2.0f * x2 - 1.0f, t3 = x * (4.0f * x2 - 3.0f);
            const float t4 = 8.0f * x2 * x2 - 8.0f * x2 + 1.0f, t5 = x * (16.0f * x2 * x2 - 20.0f * x2 + 5.0f);
            return t2 + w3 * t3 + w4 * t4 + w5 * t5;
        }
        default:
            // Feedback multiplier y[n] = x[n] (1 + k y[n-1]); |y| <= 1 / (1 - k).
            feedback = x * (1.0f + kFb * feedback);
            return feedback * (1.0f - kFb);
    }
}

// After a control step of the voices: what the low-passes do to each of them,
// and the sine's oscillator if it follows one.
void WeightModule::updateVoices() noexcept
{
    const float over = 1.0f / (float) voices.getStep();
    for (size_t i = 0; i < seen.size(); ++i)
    {
        auto& v = voices.get()[i];
        auto& s = seen[i];
        if (! v.on)
            continue;
        const auto [pbG, pbPh] = lowpassAt (v.freq, dPbFreq, fs);
        const auto [trG, trPh] = lowpassAt (v.freq, dRange, fs);
        const auto turn = std::polar (1.0f, 0.5f * (trPh + 0.5f * kPi));
        // Half a phase has two answers; a new voice takes the one nearer to the flip-flop.
        if (v.age == 1)
        {
            const float p = tracker.period() > 0.0f ? tracker.period() : (float) fs / v.freq;
            const auto side = flip * std::polar (1.0f, kPi * std::min (1.0f, tracker.sinceCrossing() / p));
            if (std::real (v.half * turn * std::conj (side)) < 0.0f)
                v.half = -v.half;
        }
        const auto pb = std::polar (pbG, pbPh), tr = std::polar (trG, trPh), sub = kFlip * trG * turn;
        if (v.age <= 1)
            s = { pb, {}, tr, {}, sub, {}, 0.0f };
        s.pbStep = over * (pb - s.pb);
        s.trStep = over * (tr - s.tr);
        s.subStep = over * (sub - s.sub);
    }
    // The zero crossings find a new single note sooner; until its voice stands,
    // or while the voice of the last note dies away, they lead.
    int low = voices.bassNote();
    if (low >= 0 && tracker.regular())
    {
        const auto& v = voices.get()[(size_t) low];
        if (v.trust < 0.9f || v.level < 0.93f * v.usual)
            low = -1;
    }
    if (low >= 0)
    {
        const auto& v = voices.get()[(size_t) low];
        float e = phase - (2.0f * std::arg (v.half) + 0.5f * kPi) / kTwoPi;
        e -= std::floor (e + 0.5f);
        inc = v.freq / (float) fs - 0.1f * e * over;
        const float level = v.level * lowpassAt (v.freq, dRange, fs).first;
        voiceLevel = onVoice ? voiceLevel + 0.3f * (level - voiceLevel) : level;
    }
    onVoice = low >= 0;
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
    const bool wanted = std::max ({ pbGain.cur, pbGain.target, subGain.cur, subGain.target, sineGain.cur, sineGain.target }) > 0.0f;
    if (wanted && ! voicesRun)
    {
        voices.reset();
        onVoice = false;
    }
    voicesRun = wanted;

    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]);
        inMs = m * m + msA * (inMs - m * m);

        const float pg = pbGain.next(), sg = subGain.next(), ng = sineGain.next(), fd = pbFade.next();
        float add = 0.0f;
        const float b = pbIso.lp (m), t = trackLP.lp (m);

        // The voices: their share of the bass, their harmonics, their octaves.
        float pbKnown = 0.0f, trKnown = 0.0f, harmonics = 0.0f, octaves = 0.0f;
        if (voicesRun)
        {
            if (voices.process (m))
                updateVoices();
            for (size_t k = 0; k < seen.size(); ++k)
            {
                const auto& v = voices.get()[k];
                if (! v.on)
                    continue;
                auto& s = seen[k];
                s.pb += s.pbStep;
                s.tr += s.trStep;
                s.sub += s.subStep;
                const auto whole = v.half * v.half;
                const float gain = std::sqrt (std::norm (s.pb)) + 1.0e-9f;
                const float x = std::clamp ((whole.real() * s.pb.real() - whole.imag() * s.pb.imag()) / gain, -1.0f, 1.0f), e = v.amp * gain;
                pbKnown += e * x;
                trKnown += v.amp * (whole.real() * s.tr.real() - whole.imag() * s.tr.imag());
                octaves += v.amp * (v.half.real() * s.sub.real() - v.half.imag() * s.sub.imag());
                float h = kTypeGain[pbType] * shape (pbType, x, s.fb);
                if (fd < 1.0f)
                {
                    const float hp = kTypeGain[pbPrev] * shape (pbPrev, x, s.fb);
                    h = hp + fd * (h - hp);
                }
                harmonics += e * h;
            }
            voices.advance();
        }

        // Psychoacoustic bass.
        {
            const float rest = b - pbKnown, env = pbEnv.process (rest) + 1.0e-6f, x = std::clamp (rest / env, -1.0f, 1.0f);
            float h = kTypeGain[pbType] * shape (pbType, x, fbY);
            if (fd < 1.0f)
            {
                const float hp = kTypeGain[pbPrev] * shape (pbPrev, x, fbY);
                h = hp + fd * (h - hp);
            }
            add += pg * pbLP.processLP (pbHP.hp (harmonics + env * h));
        }

        // Tracking: flip-flop octave divider and PLL sine.
        {
            const float env = trackEnv.process (t);
            float ago = 0.0f;
            const bool crossed = tracker.process (t, env, ago);
            if (crossed)
            {
                flip = -flip;
                const float p = tracker.period();
                if (p > 0.0f && ! onVoice)
                {
                    // Phase of the oscillator at the crossing, advanced by the
                    // tracking filter's group delay so the sine lines up with the
                    // un-filtered fundamental.
                    float e = phase - inc * ago - gdSamples / p;
                    e -= std::floor (e + 0.5f);
                    inc = (1.0f - 0.5f * e) / p;
                }
            }
            add += sg * subLP.lp ((t - trKnown) * flip + octaves);

            const bool tracking = tracker.tracking() || onVoice;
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
                voiceShare = (onVoice ? 1.0f : 0.0f) + gateA * (voiceShare - (onVoice ? 1.0f : 0.0f));
                const float level = sineEnv.process (t);
                add += ng * sineGate * (level + voiceShare * (voiceLevel - level)) * sv;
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
