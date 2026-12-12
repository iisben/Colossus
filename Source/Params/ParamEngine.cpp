#include "ParamEngine.h"
#include <cmath>

namespace colossus
{
void ParamEngine::attach (juce::AudioProcessorValueTreeState& state)
{
    for (int i = 0; i < kNumParams; ++i)
    {
        raw[(size_t) i] = state.getRawParameterValue (kParamSpecs[i].key);
        jassert (raw[(size_t) i] != nullptr);
        smoothSeconds[(size_t) i] = kParamSpecs[i].kind == Kind::Float ? 0.03f : 0.0f;
    }
    clearLimits();
    // Parameters whose changes re-pitch delay lines glide more slowly.
    for (auto p : { P::sSize, P::sDecay, P::sPredelay, P::dTime, P::tDblDelay, P::wdHaas, P::wdDecorLen })
        smoothSeconds[(size_t) idx (p)] = 0.25f;
    prepare (fs, interval);
}

void ParamEngine::setSmoothingTime (P p, float seconds)
{
    smoothSeconds[(size_t) idx (p)] = seconds;
    prepare (fs, interval);
}

void ParamEngine::prepare (double sampleRate, int controlInterval)
{
    fs = sampleRate;
    interval = controlInterval;
    for (int i = 0; i < kNumParams; ++i)
    {
        const float t = smoothSeconds[(size_t) i];
        alpha[(size_t) i] = t <= 0.0f ? 1.0f : 1.0f - std::exp (-(float) interval / (t * (float) fs));
    }
    first = true;
}

void ParamEngine::reset()
{
    first = true;
    update();
}

void ParamEngine::update()
{
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto ui = (size_t) i;
        const ParamSpec& s = kParamSpecs[i];
        const float r = raw[ui] != nullptr ? sanitise (s, raw[ui]->load (std::memory_order_relaxed)) : s.defaultValue;

        if (s.kind != Kind::Float)
        {
            eff[ui] = s.kind == Kind::Bool ? (r >= 0.5f ? 1.0f : 0.0f) : (float) juce::roundToInt (r);
            curN[ui] = toNormalised (s, eff[ui]);
            continue;
        }

        if (first || r != lastRaw[ui])
        {
            lastRaw[ui] = r;
            lastRawN[ui] = toNormalised (s, r);
        }

        // Base + macro offsets are smoothed; modulation is added after the
        // smoother so LFOs keep their shape (sources are already smooth).
        const float lo = floorN[ui], hi = juce::jmax (floorN[ui], ceilN[ui]);
        const float mo = dsp::isFinite (macroOff[ui]) ? macroOff[ui] : 0.0f;
        const float target = juce::jlimit (lo, hi, juce::jlimit (0.0f, 1.0f, lastRawN[ui] + mo));
        auto glide = [this, ui] (float& v, float t) {
            const float diff = t - v;
            if (first)
                v = t;
            else if (std::abs (diff) > 1.0e-6f)
                v = std::abs (diff) < 2.0e-5f ? t : v + diff * alpha[ui];
        };
        glide (curN[ui], target);
        glide (floorCur[ui], lo);
        glide (ceilCur[ui], hi);

        const float md = dsp::isFinite (modOff[ui]) ? modOff[ui] : 0.0f;
        const float e = juce::jlimit (floorCur[ui], juce::jmax (floorCur[ui], ceilCur[ui]), juce::jlimit (0.0f, 1.0f, curN[ui] + md));
        if (first || e != effN[ui])
        {
            effN[ui] = e;
            uiN[ui].store (e, std::memory_order_relaxed);
            eff[ui] = fromNormalised (s, e);
        }
    }
    first = false;
}
} // namespace colossus
