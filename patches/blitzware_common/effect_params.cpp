// See effect_params.h.
#include "effect_params.h"

#include "log.h"
#include "port_config.h"

#include <cstring>

namespace BlitzEffects
{
    namespace
    {
        uint32_t Load32(const uint8_t* base, uint32_t address)
        {
            uint32_t v;
            std::memcpy(&v, base + address, 4);
            return _byteswap_ulong(v);
        }

        bool Matches(const Names& n, const uint8_t* base)
        {
            static const bool matches = [&n, base] {
                for (uint32_t i = 0; i < 6; ++i)
                    if (const uint32_t got = Load32(base, n.setter + 4 * i); got != n.setter_words[i])
                    {
                        LOG_PATCH(WARN, "Effect toggles: code at %08X is %08X, expected %08X; Bloom and Depth of field not hooked",
                                  n.setter + 4 * i, got, n.setter_words[i]);
                        return false;
                    }
                const struct
                {
                    uint32_t at;
                    const char* text;
                } strings[] = {{n.bloom_scale, "g_fBloomScale"}, {n.star_scale, "g_fStarScale"}, {n.blur_amount, "cBlurAmount"}};
                for (const auto& s : strings)
                    if (std::memcmp(base + s.at, s.text, std::strlen(s.text) + 1) != 0)
                    {
                        LOG_PATCH(WARN, "Effect toggles: no \"%s\" at %08X; Bloom and Depth of field not hooked", s.text, s.at);
                        return false;
                    }
                const Port::Config& c = Port::Config::Get();
                LOG_PATCH(INFO, "Effect toggles: Bloom %s, Depth of field %s (effect parameters through sub_%08X)",
                          c.bloom ? "on" : "off", c.depth_of_field ? "on" : "off", n.setter);
                return true;
            }();
            return matches;
        }
    }

    float Filter(const Names& n, const uint8_t* base, uint32_t name, float value)
    {
        if (name != n.bloom_scale && name != n.star_scale && name != n.blur_amount)
            return value;
        if (!Matches(n, base))
            return value;
        const Port::Config& c = Port::Config::Get();
        if (name == n.blur_amount)
            return c.depth_of_field ? value : 0.0f;
        return c.bloom ? value : 0.0f;
    }
}
