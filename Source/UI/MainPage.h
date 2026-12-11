#pragma once

#include "Controls.h"
#include "Visualizers.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// Front page: the giant SIZE knob, seven macro knobs, stereo field
// (goniometer + correlation), spectrum, levels and the module strip.
class MainPage final : public juce::Component
{
public:
    explicit MainPage (ColossusAudioProcessor&);
    void tick();
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    bool engagedByMacro (P module) const;

    ColossusAudioProcessor& proc;
    ParamKnob size;
    std::vector<std::unique_ptr<ParamKnob>> macros;
    Vectorscope scope;
    CorrelationMeter corr;
    SpectrumView spectrum;
    LevelMeters levels;
    std::vector<std::pair<P, std::unique_ptr<ModuleChip>>> chips;
    ModuleChip freeze, impact;
    float impactGlow = 0.0f;
    juce::Rectangle<int> cardField, cardSpectrum, cardLevels, cardMacros, footer;
};
} // namespace colossus::ui
