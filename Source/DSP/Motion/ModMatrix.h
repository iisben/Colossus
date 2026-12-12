#pragma once

#include <atomic>
#include "../Common/DSPCommon.h"
#include "Params/ParamEngine.h"

namespace colossus
{
// Control-rate LFO: Sine | Triangle | Saw Up | Saw Down | Square | S&H | Drift.
// Bipolar output, with a 4 ms slew so square / S&H steps never click.
// Free-running, or (tempo sync while the host plays) locked to the song
// position: `cycles` = host position in LFO cycles, so the wave lands on the
// grid and every render of the same passage is identical.
class Lfo
{
public:
    void prepare (double controlRate, uint32_t seed);
    void reset() noexcept;
    float tick (float rateHz, int shape, bool locked = false, double cycles = 0.0) noexcept;   // one control tick
    float value() const noexcept { return out; }

private:
    void nextCycle() noexcept;

    double ctlRate = 1500.0;
    double phase = 0.0, cycle = -1.0e300;
    float out = 0.0f, held = 0.0f, from = 0.0f, to = 0.0f, slew = 0.0f;
    uint32_t seed0 = 1;
    dsp::Rng rng;
};

// MOTION's modulation matrix: LFO 1, LFO 2 and an envelope follower routed
// to up to 8 destinations (source -> destination -> amount).  Runs once per
// control tick, before ParamEngine::update(); writes normalised offsets:
// offset = source * amount * Mod Depth (amount 100 % at depth 100 % sweeps
// the destination's whole range).  The envelope follows the trimmed input:
// a fast peak detector (5 ms release) -> dB -> 0..1 between a floor set by
// Sensitivity and -6 dBFS -> attack / release smoothing of that 0..1 value,
// so the times are how fast the modulation itself moves.
class ModMatrix
{
public:
    void prepare (double fs, int tick);
    void reset() noexcept;
    void pushEnvelope (const float* L, const float* R, int n) noexcept;
    // ppq: host song position (quarter notes) at this tick, valid while playing.
    void apply (ParamEngine& pe, bool engaged, double bpm, bool hostPlaying = false, double ppq = 0.0) noexcept;

    // For the UI.
    std::atomic<float> lfo1 { 0.0f }, lfo2 { 0.0f }, env { 0.0f };

private:
    double fs = 48000.0;
    int tickLen = 32;
    Lfo lfos[2];
    float envLin = 0.0f, envFast = 0.0f, envVal = 0.0f, envAtt = 0.0f, envRel = 0.0f;
    float dAtt = -1.0f, dRel = -1.0f;
};
} // namespace colossus
