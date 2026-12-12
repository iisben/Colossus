#pragma once

#include <atomic>
#include "Common/DSPCommon.h"
#include "Params/ParamEngine.h"
#include "Shared/Meters.h"
#include "Safety/SafetyModule.h"
#include "Analysis/TransientSplitter.h"
#include "Weight/WeightModule.h"
#include "Thickness/ThicknessModule.h"
#include "Loudness/LoudnessModule.h"
#include "Width/WidthModule.h"
#include "Space/SpaceModule.h"
#include "Time/TimeModule.h"
#include "Motion/ModMatrix.h"
#include "Motion/MotionModule.h"
#include "Impact/ImpactModule.h"
#include "Macro/MacroLayer.h"

namespace colossus
{
struct PlayInfo
{
    double bpm = 120.0;
    bool playing = false;   // host transport running and ppq valid
    double ppq = 0.0;       // song position (quarter notes) at the first sample of the block
};

// The complete COLOSSUS signal chain.
//
// Audio is processed in chunks of at most dsp::kTick samples; a control tick
// (parameter smoothing, macros, modulation) runs every kTick samples regardless
// of the host block size, so the output is independent of how the host slices
// its buffers (including 1-sample and odd-sized blocks).
class Engine
{
public:
    Engine (ParamEngine& paramEngine, Meters& meterData) : params (paramEngine), meters (meterData) {}

    void prepare (double sampleRate, int maxBlockSize, bool nonRealtime);
    // Audio stopped or on the audio thread: clears everything, starts settled.
    // Auto Gain may keep the level it has learned.
    void reset (bool keepAutoGain = false);
    // Any thread: the next block starts anew.  For a host that stops or jumps
    // without preparing again.
    void restart() noexcept { starting.store (true); }
    void setNonRealtime (bool b) noexcept { offline.store (b, std::memory_order_relaxed); }

    // Total plug-in latency (oversampling + look-ahead only).  Fixed per sample rate.
    int getLatencySamples() const noexcept { return latency; }
    double getTailSeconds() const noexcept { return tailSeconds.load(); }
    ConvolutionReverb& getConvolution() noexcept { return space.getConvolution(); }

    // Number of times a non-finite sample was caught and the DSP state was
    // recovered (diagnostics / tests).
    int getNonFiniteEvents() const noexcept { return nonFiniteEvents.load (std::memory_order_relaxed); }

    void process (float* L, float* R, int numSamples, bool hostBypass, const PlayInfo& info) noexcept;

private:
    friend struct EngineTestAccess;   // AuditTests.cpp: plants NaNs in the modules, reads the recovery state
    void controlTick() noexcept;
    void processChunk (float* L, float* R, int n) noexcept;
    void updateMeters (const float* L, const float* R, int n, bool input) noexcept;
    void applyBraam (bool on) noexcept;
    void resetDsp (bool keepAutoGain = false) noexcept;
    void recoverFromNonFinite (float* L, float* R, int n) noexcept;

    ParamEngine& params;
    Meters& meters;

    double fs = 48000.0;
    std::atomic<bool> offline { false };   // written by the host thread (setNonRealtime)
    bool forceBypass = false;
    PlayInfo play;
    double tickPpq = 0.0;   // song position at the current control tick
    int tickPos = 0;
    std::atomic<bool> starting { true };   // the next block is the first one
    int latency = 0, preMixLatency = 0;
    std::atomic<double> tailSeconds { 5.0 };

    // Non-finite protection: host samples are sanitised on the way in; a NaN /
    // Inf produced inside the chain mutes the chunk, resets the DSP state (at
    // most every kNanCooldownSeconds) and fades the output back in.
    static constexpr float kMaxInput = 1000.0f;   // +60 dBFS: bounds every energy estimate
    static constexpr double kNanCooldownSeconds = 0.25;
    int nanCooldown = 0;
    dsp::Ramp recoverFade;
    int recoverWait = 0;   // samples until the first sound after a reset is through the delay lines
    std::atomic<int> nonFiniteEvents { 0 };

    dsp::Ramp inGain, outGain, mixRamp;
    dsp::Enabler bypass;
    LoudnessMeter inLoud;
    dsp::DelayLine dryL, dryR, byL, byR;

    TransientSplitter splitter;
    AnalysisRing analysis;
    int analysisLag = 0;   // latency of the stages before the post-THICKNESS modules

    WeightModule weight;
    ThicknessModule thickness;
    LoudnessModule loudness;
    WidthModule width;
    SpaceModule space;
    TimeModule timeMod;
    ModMatrix modMatrix;
    MotionModule motion;
    ImpactModule impact;
    MacroLayer macros;
    int lastHits = 0;
    bool braamActive = false;
    SpaceImpactControl impactToSpace;
    SafetyModule safety;

    // Metering accumulators.
    float inPk[2] {}, inSq[2] {}, outPk[2] {}, outSq[2] {};
    int meterCount = 0;
    float cLR = 0.0f, cLL = 0.0f, cRR = 0.0f, corrA = 0.0f;
    int scopeDecim = 0;
};
} // namespace colossus
