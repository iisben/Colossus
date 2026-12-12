#pragma once

#include <array>
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include "ParamDefs.h"
#include "DSP/Common/DSPCommon.h"

namespace colossus
{
// Control-rate view of every parameter.
//
// effective = fromNormalised( clamp( normalised(base) + macroOffset + modOffset, floor, ceiling ) )
//
// The base value is what the user set (APVTS).  Macros and the modulation
// matrix only ever add offsets here — they never move the base parameters.
// Float values are smoothed in the normalised domain (one-pole per control
// tick) so automation steps, macro jumps and preset loads never zipper.
class ParamEngine
{
public:
    void attach (juce::AudioProcessorValueTreeState& state);
    void prepare (double sampleRate, int controlInterval);

    // Snap every smoothed value to its current target (no glide).
    void reset();

    // Runs once per control tick (call after offsets for this tick are set).
    void update();

    float get (P p) const noexcept { return eff[(size_t) idx (p)]; }
    bool on (P p) const noexcept { return eff[(size_t) idx (p)] >= 0.5f; }
    int choice (P p) const noexcept { return (int) eff[(size_t) idx (p)]; }
    float normalised (P p) const noexcept { return curN[(size_t) idx (p)]; }
    float base (P p) const noexcept { return raw[(size_t) idx (p)] != nullptr ? sanitise (spec (p), raw[(size_t) idx (p)]->load (std::memory_order_relaxed)) : spec (p).defaultValue; }

    // A host, a corrupt session or a buggy automation lane can hand us NaN / Inf
    // or out-of-range values: never let them reach the DSP.
    static float sanitise (const ParamSpec& s, float v) noexcept
    {
        return dsp::isFinite (v) ? juce::jlimit (s.minValue, s.maxValue, v) : s.defaultValue;
    }

    // Offsets in the normalised domain.
    void setMacroOffset (P p, float n) noexcept { macroOff[(size_t) idx (p)] = n; }
    void clearMacroOffsets() noexcept { macroOff.fill (0.0f); }
    void addModOffset (P p, float n) noexcept { modOff[(size_t) idx (p)] += n; }
    void clearModOffsets() noexcept { modOff.fill (0.0f); }

    // Floors / ceilings in the normalised domain (used by Braam mode).  They
    // also bound the modulation, and come and go with the value's own glide.
    void setFloor (P p, float n) noexcept { floorN[(size_t) idx (p)] = n; }
    void setCeiling (P p, float n) noexcept { ceilN[(size_t) idx (p)] = n; }
    void clearLimits() noexcept { floorN.fill (0.0f); ceilN.fill (1.0f); }

    void setSmoothingTime (P p, float seconds);

    // Effective normalised value (base + macros + modulation) for the editor:
    // written on change by the audio thread, read lock-free by the UI.
    float uiNormalised (P p) const noexcept { return uiN[(size_t) idx (p)].load (std::memory_order_relaxed); }

private:
    std::array<std::atomic<float>*, kNumParams> raw {};
    std::array<float, kNumParams> eff {}, effN {}, curN {}, lastRaw {}, lastRawN {}, macroOff {}, modOff {}, floorN {}, ceilN {}, floorCur {}, ceilCur {}, alpha {}, smoothSeconds {};
    std::array<std::atomic<float>, kNumParams> uiN {};
    double fs = 48000.0;
    int interval = 32;
    bool first = true;
};
} // namespace colossus
