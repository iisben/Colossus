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
        const float r = raw[ui] != nullptr ? raw[ui]->load (std::memory_order_relaxed) : s.defaultValue;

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

        const float target = juce::jlimit (floorN[ui], juce::jmax (floorN[ui], ceilN[ui]),
                                           juce::jlimit (0.0f, 1.0f, lastRawN[ui] + macroOff[ui] + modOff[ui]));
        const float diff = target - curN[ui];
        if (first)
        {
            curN[ui] = target;
            eff[ui] = fromNormalised (s, target);
        }
        else if (std::abs (diff) > 1.0e-6f)
        {
            curN[ui] = std::abs (diff) < 2.0e-5f ? target : curN[ui] + diff * alpha[ui];
            eff[ui] = fromNormalised (s, curN[ui]);
        }
    }
    first = false;
}
} // namespace colossus
