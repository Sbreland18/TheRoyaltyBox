// Pocketbike Racer: the Bloom toggle (graphics.ini Bloom; CLAUDE.md §8 "Effect Toggles"). The
// title's glow is the console variable cl_glow ("Type of glow effect to use. 0 = off. 1 = 0n",
// default 1), registered in sub_820EF5E0 with the change callback sub_820EAD68. The mode is kept
// at 0x825BD4CC, and every place that applies it (the callback, sub_820CAF10 at level start and
// two more) calls one of three functions by it:
//     0  sub_821A6C28  glow off   7D8802A6 9181FFF8 FBC1FFE8 FBE1FFF0 9421FF90 3FC08260
//     1  sub_821A6BB8  glow on    7D8802A6 9181FFF8 FBC1FFE8 FBE1FFF0 9421FF90 3FC08260
//     2  sub_821A6C98  (also on)  7D8802A6 9181FFF8 FBE1FFF0 9421FFA0 3D408260 816AB8CC
// Each walks the scene's objects and records the state at 0x825FB8CC. While Bloom is off the
// two "on" functions run the "off" one in their place. Gate: the three functions' first six
// words; on any difference the title's functions run as they are (a LOG_PATCH warning once).
#include "log.h"
#include "port_config.h"

#include <ppc_recomp_shared.h>

#include <cstring>

extern "C" void __imp__sub_821A6BB8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_821A6C98(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_821A6C28(PPCContext& ctx, uint8_t* base);

namespace
{
    struct Gate
    {
        uint32_t at;
        uint32_t words[6];
    };
    constexpr Gate kGates[] = {
        {0x821A6C28, {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0, 0x9421FF90, 0x3FC08260}},
        {0x821A6BB8, {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0, 0x9421FF90, 0x3FC08260}},
        {0x821A6C98, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0, 0x3D408260, 0x816AB8CC}},
    };

    bool GlowOff(const uint8_t* base)
    {
        static const bool hooked = [base] {
            for (const Gate& g : kGates)
                for (uint32_t i = 0; i < 6; ++i)
                {
                    uint32_t v;
                    std::memcpy(&v, base + g.at + 4 * i, 4);
                    if (const uint32_t got = _byteswap_ulong(v); got != g.words[i])
                    {
                        LOG_PATCH(WARN, "Effect toggles: code at %08X is %08X, expected %08X; Bloom not hooked", g.at + 4 * i,
                                  got, g.words[i]);
                        return false;
                    }
                }
            LOG_PATCH(INFO, "Effect toggles: Bloom %s (cl_glow's on functions)", Port::Config::Get().bloom ? "on" : "off");
            return true;
        }();
        return hooked && !Port::Config::Get().bloom;
    }
}

PPC_FUNC(sub_821A6BB8)
{
    if (GlowOff(base))
        __imp__sub_821A6C28(ctx, base);
    else
        __imp__sub_821A6BB8(ctx, base);
}

PPC_FUNC(sub_821A6C98)
{
    if (GlowOff(base))
        __imp__sub_821A6C28(ctx, base);
    else
        __imp__sub_821A6C98(ctx, base);
}

