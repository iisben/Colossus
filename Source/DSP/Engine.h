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
    void reset();
    void setNonRealtime (bool b) noexcept { offline = b; }

    // Total plug-in latency (oversampling + look-ahead only).  Fixed per sample rate.
    int getLatencySamples() const noexcept { return latency; }
    double getTailSeconds() const noexcept { return tailSeconds.load(); }
    ConvolutionReverb& getConvolution() noexcept { return space.getConvolution(); }

    void process (float* L, float* R, int numSamples, bool hostBypass, const PlayInfo& info) noexcept;

private:
    void controlTick() noexcept;
    void processChunk (float* L, float* R, int n) noexcept;
    void updateMeters (const float* L, const float* R, int n, bool input) noexcept;
    void applyBraam (bool on) noexcept;

    ParamEngine& params;
    Meters& meters;

    double fs = 48000.0;
    bool offline = false, forceBypass = false;
    PlayInfo play;
    int tickPos = 0;
    int latency = 0, preMixLatency = 0;
    std::atomic<double> tailSeconds { 5.0 };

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
