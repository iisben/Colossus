#pragma once

#include <vector>
#include "Params/ParamEngine.h"

namespace colossus
{
// The macro layer (spec section 5).  Each macro adds offsets, in the
// normalised domain, to many Advanced parameters; the Advanced value is the
// base and is never moved (and macros are never moved by Advanced edits).
// ParamEngine clamps base + offsets to each parameter's range and smooths them.
//
// Mapping curves: above a macro's neutral point m0 the offset is a fixed
// curve, "a parameter at its default reaches value V at 100 %":
//     offset = (n(V) - n(default)) * u^curve,   u = (m - m0) / (1 - m0).
// SIZE is bipolar around its default position (m0 = 40 %): at the default the
// Advanced values are heard exactly; below it the SIZE-driven parameters glide
// from their base toward neutral values ("0 = untouched": no reverb send,
// unity width, no decorrelation, no psycho-bass):
//     offset = (n(V0) - n(base)) * d^curve,     d = (m0 - m) / m0.
// The other macros are unipolar (m0 = 0).  A macro above its neutral point
// engages the modules it drives, so every macro works from any preset.
class MacroLayer
{
public:
    MacroLayer();
    void apply (ParamEngine& pe) noexcept;   // once per control tick, before update()

    bool thick = false, loud = false, motion = false, space = false, width = false, weight = false;

    static constexpr float kSizeNeutral = 0.4f;   // m_size default (40 %)

private:
    struct Map
    {
        int macro;          // index into the macro list
        P target;
        float upDelta, upCurve;
        bool hasDown;
        float downN, downCurve;
    };
    std::vector<Map> maps;
};
} // namespace colossus
