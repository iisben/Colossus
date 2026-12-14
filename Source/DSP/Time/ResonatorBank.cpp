#include "ResonatorBank.h"

namespace colossus
{
using namespace dsp;

namespace
{
// Unison|Octaves|Fifths|Minor|Major|Sus4|Minor 7|Dark Cluster|Phrygian
struct Chord
{
    int count;
    int semis[ResonatorBank::kMaxNotes];
};
constexpr Chord kChords[] = {
    { 1, { 0 } },
    { 3, { 0, 12, 24 } },
    { 4, { 0, 7, 12, 19 } },
    { 4, { 0, 3, 7, 12 } },
    { 4, { 0, 4, 7, 12 } },
    { 4, { 0, 5, 7, 12 } },
    { 4, { 0, 3, 7, 10 } },
    { 4, { 0, 1, 6, 7 } },
    { 7, { 0, 1, 3, 5, 7, 8, 10 } },
};
constexpr int kNumChords = (int) (sizeof (kChords) / sizeof (kChords[0]));
} // namespace

void ResonatorBank::prepare (double sampleRate)
{
    fs = sampleRate;
    const int maxD = (int) std::ceil (fs / 30.0) + 8;   // lowest root (C1, 32.7 Hz)
    for (auto& side : comb)
        for (auto& c : side)
            c.line.prepare (maxD);
    glide = onePoleCoeff (0.03f, fs);
    gainStep = 1.0f / (0.05f * (float) fs);
    reset();
}

void ResonatorBank::reset (bool softStart) noexcept
{
    for (auto& side : comb)
        for (auto& c : side)
        {
            c.line.reset();
            c.lp = 0.0f;
            c.d = c.dTarget;
            c.gNow = c.g;
            c.aNow = c.a;
            c.inNow = softStart ? 0.0f : c.inGain;
        }
    for (int i = 0; i < kMaxNotes; ++i)
        noteGain[i] = noteTarget[i];
    busNorm = busTarget;
}

void ResonatorBank::set (int rootNote, int chord, float decaySeconds, float brightness) noexcept
{
    const auto& ch = kChords[std::clamp (chord, 0, kNumChords - 1)];
    busTarget = 1.0f / std::sqrt ((float) ch.count);
    const float b = clamp01 (brightness);
    for (int i = 0; i < kMaxNotes; ++i)
    {
        const bool wake = i < ch.count && noteGain[i] <= 0.0f && noteTarget[i] <= 0.0f;
        noteTarget[i] = i < ch.count ? 1.0f : 0.0f;
        // A note that leaves keeps its tuning while it fades (retuning it to
        // the root, as before, moved its loop gain against a loud resonance).
        if (i >= ch.count)
            continue;
        const int note = rootNote + ch.semis[i];
        for (int s = 0; s < 2; ++s)
        {
            auto& c = comb[s][i];
            const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0 + (s == 0 ? -1.5 : 1.5) / 1200.0);
            const double fc = std::min (0.45 * fs, f * (1.5 + 300.0 * (double) (b * b * b)));
            const double a = std::exp (-2.0 * kPiD * fc / fs);
            const double w0 = 2.0 * kPiD * f / fs;
            // Phase delay of the loop low-pass at the fundamental.
            const double tau = std::atan2 (a * std::sin (w0), 1.0 - a * std::cos (w0)) / w0;
            c.a = (float) a;
            c.dTarget = (float) std::max (2.0, fs / f - tau);
            const double period = fs / f;
            c.g = (float) std::pow (10.0, -3.0 * period / (std::max (0.05f, decaySeconds) * fs));
            c.inGain = std::sqrt (std::max (1.0e-4f, 1.0f - c.g * c.g));
            if (wake)
            {
                c.line.reset();
                c.lp = 0.0f;
                c.d = c.dTarget;
                c.gNow = c.g;
                c.aNow = c.a;
                c.inNow = 0.0f;   // the input glides in: a sound that starts at once would circle the loop as a step
            }
        }
    }
}

void ResonatorBank::process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        float yl = 0.0f, yr = 0.0f;
        for (int k = 0; k < kMaxNotes; ++k)
        {
            noteGain[k] += std::clamp (noteTarget[k] - noteGain[k], -gainStep, gainStep);
            if (noteGain[k] <= 0.0f && noteTarget[k] <= 0.0f)
                continue;
            for (int s = 0; s < 2; ++s)
            {
                auto& c = comb[s][k];
                c.d = c.dTarget + glide * (c.d - c.dTarget);
                c.gNow = c.g + glide * (c.gNow - c.g);
                c.aNow = c.a + glide * (c.aNow - c.a);
                c.inNow = c.inGain + glide * (c.inNow - c.inGain);
                // After push, read(0) is the newest sample: a delay of d
                // samples relative to the sample about to be written is d - 1.
                const float fb = c.line.readHermite (c.d - 1.0f);
                c.lp = fb + c.aNow * (c.lp - fb);
                const float x = s == 0 ? inL[i] : inR[i];
                const float y = 2.0f * fastTanh (0.5f * (c.inNow * x + c.gNow * c.lp));
                c.line.push (y);
                (s == 0 ? yl : yr) += noteGain[k] * y;
            }
        }
        busNorm += std::clamp (busTarget - busNorm, -gainStep, gainStep);
        outL[i] += busNorm * yl;
        outR[i] += busNorm * yr;
    }
}
} // namespace colossus
