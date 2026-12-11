#include "FactoryPresets.h"

namespace colossus
{
const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        { "Colossus", "Utility", {} },
    };
    return presets;
}
} // namespace colossus
