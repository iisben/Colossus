#include "LateReverb.h"

namespace colossus
{
using namespace dsp;

namespace
{
// Line lengths in samples at 48 kHz, mutually prime, evenly spread on a
// logarithmic scale.  Neighbours in the order of use (which share an input or
// output side) differ in length.
constexpr int kHallLengths[16] = { 1867, 2017, 2179, 2351, 2539, 2741, 2957, 3191, 3449, 3719, 4019, 4337, 4679, 5051, 5449, 5881 };
constexpr int kPlateLengths[16] = { 2003, 2143, 2293, 2447, 2617, 2797, 2999, 3203, 3433, 3671, 3923, 4201, 4493, 4801, 5147, 5503 };
constexpr int kOrder[16] = { 0, 9, 4, 13, 2, 11, 6, 15, 1, 8, 5, 12, 3, 10, 7, 14 };
constexpr int kScatterLengths[16] = { 107, 263, 431, 587, 751, 907, 1049, 1213, 1361, 1511, 1657, 1823, 1973, 2129, 2267, 2437 };
constexpr int kScatterOrder[16] = { 7, 0, 12, 4, 9, 2, 14, 5, 10, 1, 15, 6, 8, 3, 13, 11 };
constexpr int kHallDiffusers[8] = { 293, 224, 791, 580, 307, 211, 829, 557 };
constexpr int kPlateDiffusers[8] = { 229, 173, 613, 449, 241, 163, 587, 467 };
constexpr float kMaxScale = 1.9f;

// The modal density follows the total length of the lines, so small rooms must
// not shrink them in proportion: they would ring.
float lineScale (float scale) noexcept { return std::min (kMaxScale, 0.62f + 0.70f * scale); }

template <int N> inline void hadamard (float* v) noexcept
{
    for (int h = 1; h < N; h <<= 1)
        for (int i = 0; i < N; i += h << 1)
            for (int j = i; j < i + h; ++j)
            {
                const float a = v[j], b = v[j + h];
                v[j] = a + b;
                v[j + h] = a - b;
            }
}
} // namespace

void LateReverb::Ring::prepare (int length)
{
    int size = 64;
    while (size < length + 2 * kGuard)
        size <<= 1;
    mask = size - 1;
    b.assign ((size_t) (size + kGuard), 0.0f);
}

void LateReverb::Ring::write (int64_t index, const float* x, int n) noexcept
{
    const int size = mask + 1;
    for (int i = 0; i < n; ++i)
    {
        const int p = (int) ((index + i) & mask);
        b[(size_t) p] = x[i];
        if (p < kGuard)
            b[(size_t) (p + size)] = x[i];
    }
}

void LateReverb::prepare (double sampleRate, Voice voiceToUse)
{
    fs = sampleRate;
    voice = voiceToUse;
    const float sr = (float) (fs / 48000.0);
    for (auto& l : lines)
        l.prepare ((int) ((6000.0f * kMaxScale * 1.25f + 0.004f * 48000.0f) * sr) + 64);
    for (int i = 0; i < kMaxLines; ++i)
    {
        scatterLen[(size_t) i] = (int) std::lround ((float) kScatterLengths[kScatterOrder[i]] * sr);
        scatter[(size_t) i].prepare (scatterLen[(size_t) i] + 8);
        modScale[(size_t) i] = 0.55f + 0.45f * std::fmod (0.618034f * (float) (i + 1), 1.0f);
    }
    for (int k = 0; k < 2 * kDiffusers; ++k)
    {
        auto& d = diffusers[(size_t) k];
        d.length = (int) std::lround ((float) (voice == Voice::hall ? kHallDiffusers : kPlateDiffusers)[k] * sr);
        d.ring.prepare (d.length + 8);
    }
    for (auto& f : sheet)
        f.setCutoff (10000.0f, fs);
    for (auto& s : shifter)
        s.prepare (fs);
    for (auto& g : grains)
    {
        g.prepare (fs, 110.0f);
        g.setConvex (true);
        g.setReverse (true);
    }
    eCoeff = onePoleCoeff (0.05f, fs);

    // 8-point windowed sinc; point i lies (i - 3) samples behind the whole delay.
    table.resize ((size_t) kPhases + 1);
    for (int p = 0; p <= kPhases; ++p)
    {
        const double f = (double) p / kPhases;
        double sum = 0.0, c[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const double x = (double) (i - 3) - f, u = x / 4.0;
            const double w = std::abs (u) >= 1.0 ? 0.0 : 0.40 + 0.50 * std::cos (kPiD * u) + 0.10 * std::cos (2.0 * kPiD * u);
            c[i] = w * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPiD * x) / (kPiD * x));
            sum += c[i];
        }
        for (int i = 0; i < kPoints; ++i)   // stored oldest first
            table[(size_t) p][(size_t) (kPoints - 1 - i)] = (float) (c[i] / sum);
    }
    setStructure (N, matrix);
    reset();
}

void LateReverb::setStructure (int numLines, int matrixType)
{
    N = voice == Voice::plate || numLines >= 16 ? 16 : 8;
    matrix = matrixType;
    const float sr = (float) (fs / 48000.0);
    const int* lengths = voice == Voice::hall ? kHallLengths : kPlateLengths;
    const float norm = 1.0f / std::sqrt ((float) N * 0.5f);
    for (int i = 0; i < N; ++i)
    {
        const auto u = (size_t) i;
        baseLen[u] = (float) (N == 16 ? lengths[kOrder[i]] : lengths[kOrder[2 * i]] * 5 / 4 + 2 * i + 1) * sr;

        // Input: left on even lines, right on odd lines.  Line ends: left from
        // {0,1,4,5,..}, right from {2,3,6,7,..}; points inside the lines the
        // other way round, so that each side hears every line.
        const float sgn = ((i / 2) % 3 == 1) ? -1.0f : 1.0f;
        inL[u] = (i % 2 == 0) ? sgn * norm : 0.0f;
        inR[u] = (i % 2 == 1) ? sgn * norm : 0.0f;
        const bool left = (i % 4) < 2;
        const float osgn = (i % 3 == 2) ? -1.0f : 1.0f;
        endL[u] = left ? osgn * norm : 0.0f;
        endR[u] = left ? 0.0f : osgn * norm;

        // The shimmer works on four directions of the loop, at right angles to
        // each other: two per side.
        shL[u] = endL[u];
        shR[u] = endR[u];
        const float alt = (i % 2 == 0) ? 1.0f : -1.0f;
        dnL[u] = endL[u] * alt;
        dnR[u] = endR[u] * alt;

        // Points inside the lines: hall 10 to 70 % of the length, plate from 1 %.
        const float g1 = std::fmod (0.618034f * (float) (i + 1), 1.0f), g2 = std::fmod (0.754878f * (float) (i + 1), 1.0f);
        tapAt[u] = voice == Voice::hall ? std::array<float, 2> { 0.10f + 0.28f * g1, 0.42f + 0.28f * g2 }
                                        : std::array<float, 2> { 0.01f + 0.22f * g1, 0.26f + 0.40f * g2 };
    }
}

void LateReverb::reset (int fadeIn)
{
    feed.reset (fadeIn > 0 ? 0.0f : 1.0f);
    feed.set (1.0f, fadeIn);
    for (auto& l : lines) l.reset();
    for (auto& l : scatter) l.reset();
    for (auto& d : diffusers) d.ring.reset();
    for (auto& z : dispZ) z.fill (0.0f);
    for (auto& f : sheet) f.reset();
    for (auto* z : { &lo1, &lo2, &hi1, &hi2 }) z->fill (0.0f);
    t = 0;
    forwardRun = reverseRun = false;
    eIn.fill (0.0f);
    eOut.fill (0.0f);
    for (int i = 0; i < kMaxLines; ++i)
        drift[(size_t) i].prepare (1234u + 977u * (uint32_t) i);
    for (int i = 0; i < kMaxLines / 2; ++i)
        turn[(size_t) i].prepare (5501u + 1213u * (uint32_t) i);
    settle = true;
    designed.fill (-1.0f);
    setControl (ctl, true);
    settle = true;
}

// Points inside the lines move in whole samples; a change is faded over one tick.
void LateReverb::chooseTaps (float scaleNow) noexcept
{
    for (int i = 0; i < N; ++i)
        for (int k = 0; k < 2; ++k)
            tapNow[(size_t) i][(size_t) k] = kGuard + (int) std::lround (tapAt[(size_t) i][(size_t) k] * baseLen[(size_t) i] * scaleNow);
    if (settle)
        tapWas = tapNow;
    tapFade = 0;
}

void LateReverb::setControl (const LateControl& c, bool running)
{
    const std::array<float, 8> key { c.scale, c.rt60, c.loMult, c.hiMult, c.loX, c.hiX, c.freeze, (float) N };
    ctl = c;
    if (key != designed)
    {
        designed = key;
        design();
    }
    if (! running)
        return;

    const int glide = settle ? 0 : kTick;
    const float scaleNow = lineScale (c.scale), fz = clamp01 (c.freeze);
    const bool frozen = fz >= 1.0f;
    const float depth = clamp01 (c.modDepth) * 0.0014f * (float) fs * std::min (1.5f, std::max (0.5f, scaleNow));
    for (int i = 0; i < N; ++i)
    {
        const auto u = (size_t) i;
        const float d = baseLen[u] * scaleNow;
        drift[u].setRate (c.modRate * (0.6f + 0.8f * modScale[u]), fs / (double) kTick);
        const float v = drift[u].next();
        if (! (frozen && len[u].target == std::round (len[u].target) && std::abs (len[u].target - d) < 2.0f * depth + 2.0f))
        {
            const float want = d + depth * modScale[u] * (1.0f + v);
            len[u].set (frozen ? std::round (want) : want, glide);
        }
    }
    for (int i = 0; i < N / 2; ++i)
    {
        const auto u = (size_t) i;
        turn[u].setRate (std::min (4.0f, 0.8f * c.modRate + 0.1f) * (0.7f + 0.6f * modScale[u]), fs / (double) kTick);
        const float angle = 2.5f * std::sqrt (clamp01 (c.modDepth)) * turn[u].next();
        co[u].set (std::cos (angle), glide);
        si[u].set (std::sin (angle), glide);
    }
    diffG = voice == Voice::hall ? 0.35f + 0.37f * clamp01 (c.diffusion) : 0.72f * clamp01 (c.diffusion / 0.75f);

    shimRamp.set (clamp01 (c.shimmer), glide);
    const int fade = settle ? 0 : (int) (0.05 * fs);
    const float dualT = c.shimMode == 1 ? 1.0f : 0.0f, revT = c.shimMode == 2 ? 1.0f : 0.0f;
    if (dualT != dualAmt.target || settle)
        dualAmt.set (dualT, fade);
    if (revT != reverseAmt.target || settle)
        reverseAmt.set (revT, fade);
    if (c.shimmer > 0.0f)
        for (int s = 0; s < 2; ++s)
        {
            shifter[(size_t) s].setSemitones (0, c.shimSemis1);
            shifter[(size_t) s].setSemitones (1, c.shimSemis2);
            grains[(size_t) s].setWindowMs (95.0f);
            grains[(size_t) s].setSemitones (c.shimSemis1);
        }
    inRamp.set (c.inputGain * (1.0f - fz), glide);
    settle = false;
}

// Everything that follows from the size and the decay settings.
void LateReverb::design() noexcept
{
    const auto& c = ctl;
    const float scaleNow = lineScale (c.scale);
    chooseTaps (scaleNow);

    // Jot attenuation: per-line, per-band gains from the length of a pass.
    const float tMid = std::max (0.05f, c.rt60);
    const float tLo = std::max (0.05f, c.rt60 * c.loMult);
    const float tHi = std::max (0.05f, c.rt60 * c.hiMult);
    const float fz = clamp01 (c.freeze);
    auto g = [this] (float d, float rt) { return std::pow (10.0f, -3.0f * d / (rt * (float) fs)); };
    float meanScatter = 0.0f, scatterPower = 0.0f;
    for (int i = 0; i < N; ++i)
    {
        meanScatter += (float) scatterLen[(size_t) i] / (float) N;
        const float gs = g ((float) scatterLen[(size_t) i], tMid);
        scatterGain[(size_t) i] = lerp (gs, 1.0f, fz);
        scatterPower += gs * gs / (float) N;
    }
    float linePower = 0.0f, outPower = 0.0f;
    for (int i = 0; i < N; ++i)
    {
        const auto u = (size_t) i;
        const float d = baseLen[u] * scaleNow, pass = d + meanScatter;
        const float gm0 = g (d, tMid), gm = lerp (gm0, 1.0f, fz);
        // The scattering delays take the mid-band gain only; what the other
        // bands need for them is in the line's filter.  No band may gain.
        const float lo = std::min (g (pass, tLo) / g (pass, tMid), 0.99999f / (gm0 * std::sqrt (scatterPower)));
        const float hi = std::min (g (pass, tHi) / g (pass, tMid), 0.99999f / (gm0 * std::sqrt (scatterPower)));
        const float both = std::max (1.0f, lo) * std::max (1.0f, hi) * gm0 * std::sqrt (scatterPower);
        const float tame = both > 0.99999f ? std::sqrt (0.99999f / both) : 1.0f;
        gMid[u] = gm;
        rLo[u] = lerp (std::sqrt (lo > 1.0f ? std::max (1.0f, lo * tame) : lo), 1.0f, fz);   // two stages each
        rHi[u] = lerp (std::sqrt (hi > 1.0f ? std::max (1.0f, hi * tame) : hi), 1.0f, fz);
        linePower += gm0 * gm0 / (float) N;

        // Outputs follow the decay along the line.
        endGain[u] = gm;
        tapGain[u] = { std::pow (gm, tapAt[u][0]), std::pow (gm, tapAt[u][1]) };
        outPower += 0.5f * gm0 * gm0 + 0.5f * std::pow (gm0 * gm0, tapAt[u][0]) + 0.5f * std::pow (gm0 * gm0, tapAt[u][1]);
    }
    // Power in the lines for unit power at both inputs: 2 / (1 - g^2) over N lines.
    const float loop = std::min (0.999999f, linePower * scatterPower);
    const float perLine = 2.0f / ((1.0f - loop) * (float) N);
    level = 1.0f / std::sqrt (std::max (1.0e-9f, perLine * outPower * 2.0f / (float) N));

    aLo = std::exp (-kTwoPi * std::min (c.loX, 0.45f * (float) fs) / (float) fs);
    aHi = std::exp (-kTwoPi * std::min (c.hiX, 0.45f * (float) fs) / (float) fs);
}

void LateReverb::process (const float* xL, const float* xR, float* outL, float* outR, int n) noexcept
{
    if (N == 16)
        run<16> (xL, xR, outL, outR, n);
    else
        run<8> (xL, xR, outL, outR, n);
    t += n;
}

template <int kN> void LateReverb::run (const float* xL, const float* xR, float* outL, float* outR, int n) noexcept
{
    alignas (16) float a[kTick][kMaxLines], col[kTick], in[2][kTick];

    // Input: gain, dispersion (plate), diffusion.
    for (int s = 0; s < n; ++s)
    {
        const float g = inRamp.next() * feed.next();
        in[0][s] = g * xL[s];
        in[1][s] = g * xR[s];
    }
    if (voice == Voice::plate)
    {
        // One driver moves the sheet: the sides are nearly the same, and the top
        // octave is weaker.  Then a
        // chain of first-order all-passes that holds back the lows.
        constexpr float a1 = -0.62f;
        for (int s = 0; s < n; ++s)
        {
            const float l = in[0][s], r = in[1][s];
            in[0][s] = sheet[0].lp (0.70f * l + 0.52f * r);
            in[1][s] = sheet[1].lp (0.52f * l + 0.70f * r);
        }
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < kDispersion; ++k)
            {
                float z = dispZ[(size_t) ch][(size_t) k];
                for (int s = 0; s < n; ++s)
                {
                    const float x = in[ch][s], y = a1 * x + z;
                    z = x - a1 * y;
                    in[ch][s] = y;
                }
                dispZ[(size_t) ch][(size_t) k] = z;
            }
    }
    for (int k = 0; k < 2 * kDiffusers; ++k)
    {
        auto& d = diffusers[(size_t) k];
        float* x = in[k / kDiffusers];
        const float* z = d.ring.at (t - d.length);
        for (int s = 0; s < n; ++s)
        {
            const float v = x[s] + diffG * z[s];
            x[s] = z[s] - diffG * v;
            col[s] = v;
        }
        d.ring.write (t, col, n);
    }

    // Lines: the ends (drifting) and the points inside.
    std::fill (outL, outL + n, 0.0f);
    std::fill (outR, outR + n, 0.0f);
    const float inner = 1.0f / std::sqrt ((float) kN * 0.5f);
    for (int i = 0; i < kN; ++i)
    {
        const auto u = (size_t) i;
        const auto& line = lines[u];
        const float gl = endL[u] * endGain[u], gr = endR[u] * endGain[u];
        for (int s = 0; s < n; ++s)
        {
            const float d = len[u].next();
            const int whole = (int) d;
            const float f = (d - (float) whole) * (float) kPhases;
            const int p = (int) f;
            const float w = f - (float) p;
            const float* c0 = table[(size_t) p].data();
            const float* c1 = table[(size_t) std::min (p + 1, kPhases)].data();
            const float* x = line.at (t + s - whole - (kPoints - 4));
            float y = 0.0f;
            for (int k = 0; k < kPoints; ++k)
                y += (c0[k] + w * (c1[k] - c0[k])) * x[k];
            a[s][i] = y;
            outL[s] += gl * y;
            outR[s] += gr * y;
        }
        for (int k = 0; k < 2; ++k)
        {
            const auto uk = (size_t) k;
            const float g = ((i * 5 + k * 3) % 4 < 2 ? inner : -inner) * tapGain[u][uk];
            float* out = (gl != 0.0f) == (k == 0) ? outR : outL;
            const float* now = line.at (t - tapNow[u][uk]);
            if (tapNow[u][uk] == tapWas[u][uk])
                for (int s = 0; s < n; ++s)
                    out[s] += g * now[s];
            else
            {
                const float* was = line.at (t - tapWas[u][uk]);
                for (int s = 0; s < n; ++s)
                    out[s] += g * (was[s] + (float) (tapFade + s + 1) / (float) kTick * (now[s] - was[s]));
            }
        }
    }
    tapFade += n;
    if (tapFade >= kTick)
        tapWas = tapNow;

    // Attenuation: mid gain, two first-order low shelves, two high shelves.
    const float* __restrict gm = gMid.data();
    const float* __restrict gLo = rLo.data();
    const float* __restrict gHi = rHi.data();
    for (int s = 0; s < n; ++s)
    {
        float* __restrict v = a[s];
        for (int i = 0; i < kN; ++i)
        {
            float x = v[i];
            const float l1 = x + aLo * (lo1[(size_t) i] - x);
            lo1[(size_t) i] = l1;
            x += (gLo[i] - 1.0f) * l1;
            const float l2 = x + aLo * (lo2[(size_t) i] - x);
            lo2[(size_t) i] = l2;
            x += (gLo[i] - 1.0f) * l2;
            const float h1 = x + aHi * (hi1[(size_t) i] - x);
            hi1[(size_t) i] = h1;
            x = h1 + gHi[i] * (x - h1);
            const float h2 = x + aHi * (hi2[(size_t) i] - x);
            hi2[(size_t) i] = h2;
            x = h2 + gHi[i] * (x - h2);
            v[i] = gm[i] * x;
        }
    }

    // Scattering matrix: mix, short delays, mix.
    const float unit = 1.0f / std::sqrt ((float) kN);
    for (int s = 0; s < n; ++s)
    {
        float* v = a[s];
        if (matrix == 1)
        {
            hadamard<kN> (v);
            for (int i = 0; i < kN; ++i)
                v[i] *= unit;
        }
        else
        {
            float sum = 0.0f;
            for (int i = 0; i < kN; ++i)
                sum += v[i];
            for (int i = 0; i < kN; ++i)
                v[i] -= 2.0f / (float) kN * sum;
        }
    }
    for (int i = 0; i < kN; ++i)
    {
        const auto u = (size_t) i;
        for (int s = 0; s < n; ++s)
            col[s] = a[s][i];
        scatter[u].write (t, col, n);
        const float* z = scatter[u].at (t - scatterLen[u]);
        const float g = scatterGain[u] * unit;
        for (int s = 0; s < n; ++s)
            a[s][i] = g * z[s];
    }
    for (int s = 0; s < n; ++s)
        hadamard<kN> (a[s]);

    // Slow rotations of line pairs.
    for (int i = 0; i < kN / 2; ++i)
        for (int s = 0; s < n; ++s)
        {
            const float c = co[(size_t) i].next(), d = si[(size_t) i].next(), x = a[s][i], y = a[s][i + kN / 2];
            a[s][i] = c * x - d * y;
            a[s][i + kN / 2] = d * x + c * y;
        }

    shimmerBlock<kN> (a, n);

    for (int i = 0; i < kN; ++i)
    {
        const auto u = (size_t) i;
        const float gl = inL[u], gr = inR[u];
        for (int s = 0; s < n; ++s)
            col[s] = a[s][i] + gl * in[0][s] + gr * in[1][s];
        lines[u].write (t, col, n);
    }
}

// Turns four directions of the loop towards their shifted copies.  Sound and
// copy are unrelated, so a rotation keeps the power and the tail lasts as long
// as without shimmer.  Where they are related (a shift by 0 semitones), or the
// copy is louder, the result is scaled back: it never carries more energy than
// the sound it replaces, measured over 50 ms.
template <int kN> void LateReverb::shimmerBlock (float (*a)[kMaxLines], int n) noexcept
{
    if (shimRamp.cur <= 1.0e-4f && shimRamp.target <= 1.0e-4f)
    {
        for (auto* r : { &shimRamp, &dualAmt, &reverseAmt })
            for (int s = 0; s < n; ++s)
                r->next();
        forwardRun = reverseRun = false;
        return;
    }
    const int fade = t == 0 ? 0 : (int) (kFeedFadeMs * 0.001 * fs);
    if (reverseAmt.cur < 1.0f || reverseAmt.target < 1.0f)
    {
        if (! forwardRun)
            for (auto& s : shifter)
            {
                s.reset (fade);
                s.setActive (0, true);
            }
        forwardRun = true;
        const bool dual = dualAmt.cur > 0.0f || dualAmt.target > 0.0f;
        for (auto& s : shifter)
        {
            if (dual && ! dualRun)
                s.resetLayer (1);
            s.setActive (1, dual);
        }
        dualRun = dual;
    }
    else
        forwardRun = false;
    if (reverseAmt.cur > 0.0f || reverseAmt.target > 0.0f)
    {
        if (! reverseRun)
            for (int s = 0; s < 2; ++s)
            {
                grains[(size_t) s].reset (fade);
                grains[(size_t) s].setPhase (s == 0 ? 0.0f : 0.31f);
            }
        reverseRun = true;
    }
    else
        reverseRun = false;

    const std::array<float, kMaxLines>* dir[4] = { &shL, &shR, &dnL, &dnR };
    for (int s = 0; s < n; ++s)
    {
        const float share = shimRamp.next(), dual = dualAmt.next(), rev = reverseAmt.next();
        const float angle = 0.5f * kPi * share, along = std::cos (angle), across = std::sin (angle);
        float u[4] {};
        for (int k = 0; k < 4; ++k)
            for (int i = 0; i < kN; ++i)
                u[k] += (*dir[k])[(size_t) i] * a[s][i];
        float y[4] {};
        for (int ch = 0; ch < 2; ++ch)
        {
            std::array<float, SpectralShifter::kLayers> up {};
            if (forwardRun)
                shifter[(size_t) ch].process (0.70710678f * (u[ch] + u[ch + 2]), up);
            float r = 0.0f;
            if (reverseRun)
                r = grains[(size_t) ch].process (0.70710678f * (u[ch] + u[ch + 2]));
            // Single: the copy goes to both directions of its side.  Dual: the
            // second pitch takes the other direction.
            y[ch] = lerp (up[0], r, rev);
            y[ch + 2] = lerp (lerp (up[0], up[1], dual), r, rev);
        }
        for (int k = 0; k < 4; ++k)
        {
            const auto uk = (size_t) k;
            eIn[uk] = u[k] * u[k] + eCoeff * (eIn[uk] - u[k] * u[k]);
            const float v = along * u[k] + across * y[k];
            eOut[uk] = v * v + eCoeff * (eOut[uk] - v * v);
            const float keep = eOut[uk] > eIn[uk] ? std::sqrt (eIn[uk] / eOut[uk]) : 1.0f;
            const float d = keep * v - u[k];
            for (int i = 0; i < kN; ++i)
                a[s][i] += (*dir[k])[(size_t) i] * d;
        }
    }
}
} // namespace colossus
