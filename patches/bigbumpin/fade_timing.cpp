// Big Bumpin': a three-channel fade that stepped by frames (CLAUDE.md §8, the fixed-tick audit
// for the unlocked frame rate).
//
// sub_82557C58 (called once a frame from sub_825E0580 with that object's +356) fades three
// values (0..255, each sent on with sub_82462EB0(handle, value) when its handle at -16 is not
// negative) toward their targets in a given time. Per channel i (value at +20 + 4i, target at
// +32 + 4i, handle at +4 + 4i; the time left at +16; a channel at its target is skipped):
//     step = (value - target) / time_left * (1 / 60), at most 255
//     value -= step; time_left -= frame time (the engine's, 0x82708B9C); at least 0
//     value kept within 0..255; when time_left is 0 the value is the target
// The 1 / 60 is a fixed amount per frame where the frame time belongs: at 30 fps a frame moves
// the value by 1 / 60 / time_left of the way, at 180 fps six times as often, so with the frame
// rate unlocked the fade reaches its end sooner (it still lands on the target when the time is
// up). Measured: once a frame (30 calls a second locked, 140-176 unlocked); the frame time global
// read 0.0333 locked and 0.0051-0.0059 unlocked.
//
// The patch runs the same steps with half the frame time in place of 1 / 60: identical at 30 fps
// (1/30 / 2 = 1/60) and the 30 fps fade at any other rate. Gate: the function's first 16
// instruction words (they load the three constants and the frame time):
//     82557C58  7D8802A6 4BE98BB1 9421FF80 3D008206 3D208208 3D408208 3D608271 7C7E1B78
//     82557C78  C1686594 3BA00003 C1495DF0 3BFE0014 C12A5DDC C10B8B9C C19F000C C1BF0000
// with 0 at 0x82066594, 255 at 0x82085DF0 and 1 / 60 at 0x82085DDC; on any difference the
// title's function runs as it is and a LOG_PATCH warning is written once.
#include "log.h"

#include <ppc_recomp_shared.h>

#include <cstring>

extern "C" void __imp__sub_82557C58(PPCContext& ctx, uint8_t* base);

namespace
{
    constexpr uint32_t kFunction = 0x82557C58;
    constexpr uint32_t kWords[16] = {0x7D8802A6, 0x4BE98BB1, 0x9421FF80, 0x3D008206, 0x3D208208, 0x3D408208,
                                     0x3D608271, 0x7C7E1B78, 0xC1686594, 0x3BA00003, 0xC1495DF0, 0x3BFE0014,
                                     0xC12A5DDC, 0xC10B8B9C, 0xC19F000C, 0xC1BF0000};
    constexpr uint32_t kZero = 0x82066594, kMax = 0x82085DF0, kSixtieth = 0x82085DDC;
    constexpr uint32_t kFrameTime = 0x82708B9C;

    uint32_t Load32(const uint8_t* base, uint32_t address)
    {
        uint32_t v;
        std::memcpy(&v, base + address, 4);
        return _byteswap_ulong(v);
    }

    float LoadFloat(const uint8_t* base, uint32_t address)
    {
        const uint32_t bits = Load32(base, address);
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    void StoreFloat(uint8_t* base, uint32_t address, float f)
    {
        uint32_t bits;
        std::memcpy(&bits, &f, 4);
        bits = _byteswap_ulong(bits);
        std::memcpy(base + address, &bits, 4);
    }

    bool Matches(const uint8_t* base)
    {
        static const bool matches = [base] {
            for (uint32_t i = 0; i < 16; ++i)
                if (const uint32_t got = Load32(base, kFunction + 4 * i); got != kWords[i])
                {
                    LOG_PATCH(WARN, "Fade timing: code at %08X is %08X, expected %08X; the fade steps by frames",
                              kFunction + 4 * i, got, kWords[i]);
                    return false;
                }
            if (LoadFloat(base, kZero) != 0.0f || LoadFloat(base, kMax) != 255.0f ||
                LoadFloat(base, kSixtieth) != 1.0f / 60.0f)
            {
                LOG_PATCH(WARN, "Fade timing: unexpected constants; the fade steps by frames");
                return false;
            }
            LOG_PATCH(INFO, "Fade timing: sub_82557C58 steps by the frame time (half of it per 1/60 step)");
            return true;
        }();
        return matches;
    }
}

PPC_FUNC(sub_82557C58)
{
    if (!Matches(base))
    {
        __imp__sub_82557C58(ctx, base);
        return;
    }
    const uint32_t fade = ctx.r3.u32;
    const float step_scale = LoadFloat(base, kFrameTime) * 0.5f; // the title's 1 / 60 at 30 fps
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t value_at = fade + 20 + 4 * i;
        const float value = LoadFloat(base, value_at), target = LoadFloat(base, value_at + 12);
        if (value != target)
        {
            const float time_left = LoadFloat(base, fade + 16);
            if (time_left > 0.0f)
            {
                float step = (value - target) / time_left * step_scale;
                if (step > 255.0f)
                    step = 255.0f;
                float next = value - step;
                float left = time_left - LoadFloat(base, kFrameTime);
                StoreFloat(base, fade + 16, left > 0.0f ? left : 0.0f);
                if (next > 255.0f)
                    next = 255.0f;
                else if (!(next > 0.0f))
                    next = 0.0f;
                StoreFloat(base, value_at, next);
            }
            else if (time_left == 0.0f)
                StoreFloat(base, value_at, target);
            const int32_t handle = int32_t(Load32(base, value_at - 16));
            if (handle >= 0)
            {
                ctx.r3.u64 = uint32_t(handle);
                ctx.r4.u64 = uint32_t(int32_t(LoadFloat(base, value_at)));
                sub_82462EB0(ctx, base);
            }
        }
    }
}
