#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
struct DelayControl
{
    int mode = 1;               // 0 stereo, 1 ping-pong, 2 multitap
    float timeMs = 375.0f;
    float feedback = 0.35f;     // 0 .. 0.95
    float lowCut = 150.0f, highCut = 6000.0f;
    float mod = 0.15f;          // 0..1 "tape wow" depth
};

// Tempo-syncable delay (wet only).
//   Stereo   : L->L and R->R, each with its own feedback loop.
//   Ping-pong: the mono sum enters the left line and the lines feed each
//              other, so repeats alternate L, R, L ... (x feedback each).
//   Multitap : one line read at 1/4, 2/4, 3/4 and 4/4 of the time, taps
//              panned alternately; the last tap feeds back.
// Loop processing: 12 dB/oct high-pass + low-pass on the line input (the
// first repeat is filtered too, each later one darker), slow sine + drift
// modulation of the read position, and a non-expansive soft saturator.  With
// feedback <= 0.95 and |H| <= 1 the loop is unconditionally stable.
// A mode change runs the old and the new pattern together for 15 ms and
// crossfades both what is read and what is written: a line that was fed by one
// pattern and then at once by the other returned the seam as a step one delay
// time later.  Crossfading the writes keeps the loop stable (the blended
// feedback matrix has norm <= feedback).
class StereoDelay
{
public:
    void prepare (double fs, float maxSeconds);
    // fadeIn > 0 (samples): the input fades in (a delay switched on in the
    // middle of a sound would otherwise return the sound's start as a step).
    void reset (int fadeIn = 0);
    void setControl (const DelayControl& c);
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;
    float getTailSeconds() const noexcept { return tailSeconds; }

private:
    static float sat (float x) noexcept { return 2.0f * dsp::fastTanh (0.5f * x); }
    float loop (int c, float x) noexcept { return sat (lp[c].processLP (hp[c].processHP (x))); }

    double fs = 48000.0;
    dsp::DelayLine line[2];
    dsp::SVF hp[2], lp[2];
    float dLow = -1.0f, dHigh = -1.0f;
    float timeCur = 0.0f, timeTarget = 0.0f, timeA = 0.0f, maxTime = 0.0f;
    dsp::Ramp fb, modDepth, feed;
    float lfoPhase = 0.0f, lfoInc = 0.0f;
    dsp::DriftLFO drift[2];
    int mode = 1, pendingMode = 1, fromMode = 1;
    float modeFade = 1.0f, modeStep = 0.001f, tailSeconds = 1.0f;   // modeFade: weight of `mode` against `fromMode`
};
} // namespace colossus
