#pragma once

#include <utility>
#include <vector>

namespace colossus
{
// A factory preset is a list of plain parameter values; anything not listed
// is the parameter default.  Every preset passes the Section 8 safety suite.
struct FactoryPreset
{
    const char* name;
    const char* category;
    std::vector<std::pair<const char*, float>> values;
};

inline constexpr const char* kPresetCategories[] = { "Pads", "Vocals", "Drums", "Bass", "Guitars", "Cinematic Hits",
                                                     "Ambient/Drones", "Witch House", "Trailer", "Recorded Spaces", "Utility" };

const std::vector<FactoryPreset>& factoryPresets();
} // namespace colossus
