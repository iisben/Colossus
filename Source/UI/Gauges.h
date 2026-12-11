#pragma once

#include "Controls.h"
#include "Telemetry.h"

namespace colossus::ui
{
// IN / OUT: a level column at each edge of the window, present in every view.
// It stands on the same ground line as the pillars and carries its trim.
//   bar = peak, bright core = RMS, line = peak hold, box on top = clip.
//   OUT only: the red block hanging from the top is the limiter's gain
//   reduction; AG is the auto-gain correction.
class LevelColumn final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LevelColumn (APVTS&, UndoHistory&, Telemetry&, bool output);
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

    static float position (float dB) noexcept;   // 0 (bottom, -60 dB) .. 1 (top, 0 dB)

private:
    Telemetry& tel;
    bool output;
    DragNumber trim;
    juce::uint32 shown = 0;
    juce::Image backdrop;   // the site behind the column, kept: the bars repaint 30 times a second
    float backdropScale = 0.0f;
};

// The stereo field and the spectrum in miniature, for the module pages:
// the monument is out of sight there, its meters are not.
class MiniScope final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MiniScope (Telemetry&);
    void tick();
    void paint (juce::Graphics&) override;

private:
    Telemetry& tel;
    juce::uint32 shown = 0;
};
} // namespace colossus::ui
