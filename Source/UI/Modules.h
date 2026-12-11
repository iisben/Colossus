#pragma once

#include "Controls.h"

namespace colossus::ui
{
// The nine processors of the chain in signal order (the foundation the
// monument stands on), plus the modulation page.  One table drives both the
// foundation strip and the module pages, so they can never disagree.
struct ModuleDef
{
    const char* index;      // "01"
    const char* name;       // "WEIGHT"
    const char* tagline;    // the page's subtitle and the stone's hint
    P power;                // the module's on / off parameter
    std::vector<Group> groups;
    std::vector<juce::String> only, skip;   // section filters within those groups
};

constexpr int kNumModules = 10;   // 9 processors + MOD
constexpr int kModPage = 9;       // MOD is a view of MOTION's modulators, not a processor of its own

const std::vector<ModuleDef>& modules();

bool moduleOn (APVTS&, int module);        // its own switch
bool moduleByMacro (APVTS&, int module);   // processing because a macro (or Braam) has switched it in
} // namespace colossus::ui
