#pragma once

#include "Modules.h"
#include "Telemetry.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// The foundation the monument stands on: the nine processors as stones in
// signal order.  A stone's power mark switches the module; its body opens the
// module's page.  A stone glows when its module is processing, half-lit when
// a macro (rather than its own switch) has brought it in.
// Under the stones runs the status line: what the control under the pointer
// does, and the plug-in's vital signs.
class Foundation final : public juce::Component
{
public:
    Foundation (ColossusAudioProcessor&, Telemetry&);
    ~Foundation() override;

    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

    void setCurrent (int view);            // -1: the monument, 0..9: a module page
    void setHint (const juce::String&);    // "TITLE  |  what it does  |  how to use it"
    std::function<void (int)> onSelect;

private:
    class Stone;

    ColossusAudioProcessor& proc;
    Telemetry& tel;
    std::vector<std::unique_ptr<Stone>> stones;   // [0] home, [1..9] modules, [10] MOD
    int current = -1;
    juce::String hint, vitals;
};
} // namespace colossus::ui
