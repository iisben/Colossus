#include "FDNReverb.h"

namespace colossus
{
using namespace dsp;

namespace
{
// Mutually prime lengths (samples at 48 kHz), geometrically spread 26..98 ms.
constexpr int kPrimeLengths[16] = { 1249, 1367, 1493, 1627, 1777, 1949, 2129, 2311,
                                    2531, 2767, 3023, 3301, 3607, 3943, 4297, 4703 };
// Order the lines so neighbours (which share an input / output side) differ in length.
constexpr int kOrder16[16] = { 0, 9, 4, 13, 2, 11, 6, 15, 1, 8, 5, 12, 3, 10, 7, 14 };
constexpr int kOrder8[8] = { 1, 11, 5, 15, 3, 9, 7, 13 };
constexpr float kMaxScale = 1.85f;
constexpr int kApMs[8] = { 47, 36, 127, 93, 49, 34, 133, 89 }; // tenths of ms
} // namespace

void FDNReverb::prepare (double sampleRate)
{
    fs = sampleRate;
    const float srScale = (float) (fs / 48000.0);
    maxModSamples = 0.0015f * (float) fs * kMaxScale;
    for (int i = 0; i < kMaxLines; ++i)
        lines[(size_t) i].prepare ((int) (4703.0f * kMaxScale * srScale + maxModSamples) + 16);
    for (int k = 0; k < 8; ++k)
    {
        apLen[(size_t) k] = (int) std::lround (kApMs[k] * 0.0001 * fs * 1.3);
        apLine[(size_t) k].prepare (apLen[(size_t) k] + 4);
    }
    for (auto& s : shifters)
    {
        s.prepare (fs, 110.0f);
        s.setConvex (true);
    }
    for (int i = 0; i < kMaxLines; ++i)
        modScale[(size_t) i] = 0.55f + 0.45f * std::fmod (0.618034f * (float) (i + 1), 1.0f);
    setStructure (N, matrix);
    reset();
}

void FDNReverb::setStructure (int numLines, int matrixType)
{
    N = numLines >= 16 ? 16 : 8;
    matrix = matrixType;
    const float srScale = (float) (fs / 48000.0);
    for (int i = 0; i < N; ++i)
        baseLen[(size_t) i] = (float) kPrimeLengths[N == 16 ? kOrder16[i] : kOrder8[i]] * srScale;

    // Input vectors: L on even lines, R on odd lines (orthogonal supports).
    // Output vectors: L from lines {0,1,4,5,...}, R from {2,3,6,7,...}.
    const float inNorm = 1.0f / std::sqrt ((float) N * 0.5f);
    for (int i = 0; i < N; ++i)
    {
        const float sgn = ((i / 2) % 3 == 1) ? -1.0f : 1.0f;
        inL[(size_t) i] = (i % 2 == 0) ? sgn * inNorm : 0.0f;
        inR[(size_t) i] = (i % 2 == 1) ? sgn * inNorm : 0.0f;
        const bool left = (i % 4) < 2;
        const float osgn = (i % 3 == 2) ? -1.0f : 1.0f;
        outLv[(size_t) i] = left ? osgn * inNorm : 0.0f;
        outRv[(size_t) i] = left ? 0.0f : osgn * inNorm;
        // Second shimmer subspace (dual mode): same supports, alternating
        // signs, so it is orthogonal to both output vectors.
        const float alt = (i % 2 == 0) ? 1.0f : -1.0f;
        dnLv[(size_t) i] = outLv[(size_t) i] * alt;
        dnRv[(size_t) i] = outRv[(size_t) i] * alt;
    }
}

void FDNReverb::reset()
{
    for (auto& l : lines) l.reset();
    for (auto& a : apLine) a.reset();
    for (auto& s : shifters) s.reset();
    shifters[1].setPhase (0.25f);
    shifters[3].setPhase (0.25f);
    shimRun = dualRun = false;
    dualAmt.reset (ctl.shimMode == 1 ? 1.0f : 0.0f);
    lo1.fill (0.0f);
    lo2.fill (0.0f);
    hi1.fill (0.0f);
    hi2.fill (0.0f);
    scaleRamp.reset (ctl.scale);
    shimRamp.reset (ctl.shimmer);
    inRamp.reset (ctl.inputGain * (1.0f - ctl.freeze));
    for (auto& m : mod) m.reset (0.0f);
    for (int i = 0; i < kMaxLines; ++i)
        drift[(size_t) i].prepare (1234u + 977u * (uint32_t) i);
    setControl (ctl);
}

void FDNReverb::setControl (const FDNControl& c)
{
    ctl = c;
    scaleRamp.set (std::min (kMaxScale, std::max (0.05f, c.scale)), kTick);

    // Jot attenuation: per-line, per-band gains from the line length.
    const float tMid = std::max (0.05f, c.rt60);
    const float tLo = std::max (0.05f, c.rt60 * c.loMult);
    const float tHi = std::max (0.05f, c.rt60 * c.hiMult);
    const float fz = clamp01 (c.freeze);
    constexpr float frozenGain = 0.99999f;
    float sum = 0.0f;
    for (int i = 0; i < N; ++i)
    {
        const float d = baseLen[(size_t) i] * c.scale;
        auto g = [&] (float t) { return std::pow (10.0f, -3.0f * d / (t * (float) fs)); };
        const float gm0 = g (tMid);
        const float gm = lerp (gm0, frozenGain, fz);
        float gl = lerp (g (tLo), frozenGain, fz);
        float gh = lerp (g (tHi), frozenGain, fz);
        // Stability guard: the shelves can only combine boosts where both bands
        // exceed the mid gain; keep that product below unity.
        const float bound = gm * std::max (1.0f, gl / gm) * std::max (1.0f, gh / gm);
        if (bound > frozenGain)
        {
            const float k = std::sqrt (frozenGain / bound);
            gl = gm + (gl - gm) * (gl > gm ? k : 1.0f);
            gh = gm + (gh - gm) * (gh > gm ? k : 1.0f);
        }
        gMid[(size_t) i] = gm;
        rLo[(size_t) i] = std::sqrt (gl / gm);   // per shelf stage (two stages)
        rHi[(size_t) i] = std::sqrt (gh / gm);
        sum += gm0;   // un-frozen gain: level normalisation must not follow freeze
    }
    meanGain = sum / (float) N;
    aLo = std::exp (-kTwoPi * std::min (c.loX, 0.45f * (float) fs) / (float) fs);
    aHi = std::exp (-kTwoPi * std::min (c.hiX, 0.45f * (float) fs) / (float) fs);
    apG = 0.35f + 0.37f * clamp01 (c.diffusion);

    // Modulation: drift LFOs advanced at control rate, interpolated per sample.
    const float depth = clamp01 (c.modDepth) * 0.0011f * (float) fs * std::min (1.5f, std::max (0.3f, c.scale));
    for (int i = 0; i < N; ++i)
    {
        drift[(size_t) i].setRate (c.modRate * (0.6f + 0.8f * modScale[(size_t) i]), fs / (double) kTick);
        const float v = drift[(size_t) i].next();
        mod[(size_t) i].set (depth * modScale[(size_t) i] * (1.0f + v), kTick);
    }

    shimmer = clamp01 (c.shimmer);
    shimMode = c.shimMode;
    shimRamp.set (shimmer, kTick);
    const float dualT = c.shimMode == 1 ? 1.0f : 0.0f;
    if (dualT != dualAmt.target)
        dualAmt.set (dualT, (int) (0.05 * fs));
    const bool rev = c.shimMode == 2;
    for (int s = 0; s < 4; ++s)
    {
        shifters[(size_t) s].setReverse (rev);
        shifters[(size_t) s].setWindowMs (rev ? 95.0f : 75.0f);
        const bool second = (s >= 2);
        shifters[(size_t) s].setSemitones (second ? c.shimSemis2 : c.shimSemis1);
    }
    inRamp.set (c.inputGain * (1.0f - fz), kTick);
}

void FDNReverb::hadamard (float* v) const noexcept
{
    for (int h = 1; h < N; h <<= 1)
        for (int i = 0; i < N; i += h << 1)
            for (int j = i; j < i + h; ++j)
            {
                const float a = v[j], b = v[j + h];
                v[j] = a + b;
                v[j + h] = a - b;
            }
    const float norm = 1.0f / std::sqrt ((float) N);
    for (int i = 0; i < N; ++i)
        v[i] *= norm;
}

void FDNReverb::householder (float* v) const noexcept
{
    float sum = 0.0f;
    for (int i = 0; i < N; ++i)
        sum += v[i];
    const float k = 2.0f / (float) N * sum;
    for (int i = 0; i < N; ++i)
        v[i] -= k;
}

void FDNReverb::process (const float* xL, const float* xR, float* outL, float* outR, int n) noexcept
{
    std::array<float, kMaxLines> y {}, a {};
    for (int s = 0; s < n; ++s)
    {
        // Input diffusion (Schroeder all-passes, 4 per channel).
        const float gIn = inRamp.next();
        float dl = xL[s] * gIn, dr = xR[s] * gIn;
        for (int k = 0; k < 4; ++k)
        {
            auto& la = apLine[(size_t) k];
            auto& ra = apLine[(size_t) k + 4];
            const float zl = la.read (apLen[(size_t) k] - 1), zr = ra.read (apLen[(size_t) k + 4] - 1);
            const float vl = dl + apG * zl, vr = dr + apG * zr;
            la.push (vl);
            ra.push (vr);
            dl = zl - apG * vl;
            dr = zr - apG * vr;
        }

        // Read the (modulated) delay lines.
        const float sc = scaleRamp.next();
        float oL = 0.0f, oR = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            const auto ui = (size_t) i;
            const float d = std::max (4.0f, baseLen[ui] * sc + mod[ui].next());
            y[ui] = lines[ui].readHermite (d);
            oL += outLv[ui] * y[ui];
            oR += outRv[ui] * y[ui];
        }
        outL[s] = oL;
        outR[s] = oR;

        // Jot attenuation: g_mid x (two 1st-order low shelves) x (two 1st-order high shelves).
        for (int i = 0; i < N; ++i)
        {
            const auto ui = (size_t) i;
            float x = y[ui];
            lo1[ui] = x + aLo * (lo1[ui] - x);
            x += (rLo[ui] - 1.0f) * lo1[ui];
            lo2[ui] = x + aLo * (lo2[ui] - x);
            x += (rLo[ui] - 1.0f) * lo2[ui];
            hi1[ui] = x + aHi * (hi1[ui] - x);
            x = hi1[ui] + rHi[ui] * (x - hi1[ui]);
            hi2[ui] = x + aHi * (hi2[ui] - x);
            x = hi2[ui] + rHi[ui] * (x - hi2[ui]);
            a[ui] = gMid[ui] * x;
        }

        if (matrix == 1)
            hadamard (a.data());
        else
            householder (a.data());

        // Shimmer: replace a share of the output subspace by its pitch-shifted
        // copy.  Dual mode shifts a second, orthogonal subspace down, so each
        // direction is replaced independently (still non-expansive).
        const float sh = shimRamp.next();
        const float du = dualAmt.next();
        if (sh > 1.0e-4f)
        {
            if (! shimRun)
            {
                shifters[0].reset();
                shifters[1].reset();
                shifters[1].setPhase (0.25f);
                shimRun = true;
            }
            float uL = 0.0f, uR = 0.0f;
            for (int i = 0; i < N; ++i)
            {
                uL += outLv[(size_t) i] * a[(size_t) i];
                uR += outRv[(size_t) i] * a[(size_t) i];
            }
            const float dL = 0.98f * sh * (shifters[0].process (uL) - uL);
            const float dR = 0.98f * sh * (shifters[1].process (uR) - uR);
            for (int i = 0; i < N; ++i)
                a[(size_t) i] += outLv[(size_t) i] * dL + outRv[(size_t) i] * dR;
            if (du > 0.0f)
            {
                if (! dualRun)
                {
                    shifters[2].reset();
                    shifters[3].reset();
                    shifters[3].setPhase (0.25f);
                    dualRun = true;
                }
                float vL = 0.0f, vR = 0.0f;
                for (int i = 0; i < N; ++i)
                {
                    vL += dnLv[(size_t) i] * a[(size_t) i];
                    vR += dnRv[(size_t) i] * a[(size_t) i];
                }
                const float eL = du * 0.98f * sh * (shifters[2].process (vL) - vL);
                const float eR = du * 0.98f * sh * (shifters[3].process (vR) - vR);
                for (int i = 0; i < N; ++i)
                    a[(size_t) i] += dnLv[(size_t) i] * eL + dnRv[(size_t) i] * eR;
            }
            else
                dualRun = false;
        }
        else
            shimRun = dualRun = false;

        for (int i = 0; i < N; ++i)
            lines[(size_t) i].push (a[(size_t) i] + inL[(size_t) i] * dl + inR[(size_t) i] * dr);
    }
}
} // namespace colossus
