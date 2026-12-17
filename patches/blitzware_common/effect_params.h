// Effect toggles of the Blitz engine titles (CLAUDE.md §8 "Effect Toggles"; graphics.ini Bloom,
// DepthOfField). The engine's post effects read their strength from effect parameters that the
// renderer sets each frame by name through one setter, SetFloat(effect, name, value): the HDR
// pass sets g_fBloomScale and g_fStarScale (the glow and the star streaks around bright lights),
// the depth-of-field pass sets cBlurAmount. Each title's patch (patches/<game>/effects.cpp) hooks
// its setter and, for those names (compared by the address of the title's own name string), puts
// 0 in place of the value while the setting is off: the passes still run and add nothing.
#pragma once

#include <cstdint>

namespace BlitzEffects
{
    struct Names
    {
        uint32_t setter;           // SetFloat(r3 effect, r4 name, f1 value)
        uint32_t setter_words[6];  // its first instructions
        uint32_t bloom_scale, star_scale, blur_amount; // the name strings
    };

    // The value to set for `name`: `value`, or 0 for a switched-off effect's parameter. `base`
    // is guest memory; the gate (setter words and the three strings) is checked once.
    float Filter(const Names& names, const uint8_t* base, uint32_t name, float value);
}
