#pragma once

#include "Gauges.h"
#include "Modules.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// A module's page: every parameter of one processor, as a sheet of cards built
// from the parameter table.  A card is one section; a row is one parameter.
// Rows show the value you set as the bar and, as a bright tick, the value the
// macros and the modulation are driving it to right now.
class ModulePage final : public juce::Component
{
public:
    ModulePage (ColossusAudioProcessor&, Telemetry&, int module);
    ~ModulePage() override;

    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose;

    static constexpr int kHeaderH = 100;

private:
    class Card;
    class MatrixCard;
    class Body;

    ColossusAudioProcessor& proc;
    int module;
    const ModuleDef& def;
    PowerButton power;
    GlyphButton close { Glyph::close };
    MiniScope scope;
    std::vector<std::unique_ptr<ParamRow>> headRows;   // the module's own Mix / Mod Depth
    std::unique_ptr<Body> sheet;
    juce::Viewport view;
    bool byMacro = false;
};

// The ten pages, built on first use; one is shown at a time over the site.
class ModulePages final : public juce::Component
{
public:
    ModulePages (ColossusAudioProcessor&, Telemetry&);

    void show (int module);   // 0..9
    int current() const noexcept { return shown; }
    void tick();
    void resized() override;

    std::function<void()> onClose;

private:
    ColossusAudioProcessor& proc;
    Telemetry& tel;
    std::unique_ptr<ModulePage> pages[kNumModules];
    int shown = -1;
};
} // namespace colossus::ui
