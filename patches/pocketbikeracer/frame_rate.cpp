// Pocketbike Racer: unlocked frame rate (graphics.ini UnlockFrameRate, FrameRateLimit; CLAUDE.md
// §8), pause on focus loss and the background frame-rate cap
// (patches/blitzware_common/frame_pacing.h).
//
// This title has no frame limiter of its own: it is held at the display's 60 Hz by the D3D
// presentation interval (one vertical blank per swap; about 46 fps in a race when frames take
// longer). Its swap, sub_82219080 (VdSwap), is preceded by sub_82218EF8, called from the
// present paths sub_821A60E8, sub_82219640 and sub_8222F010, which queues the swap's wait for
// the vertical blank unless the device's interval at +13220 is D3DPRESENT_INTERVAL_IMMEDIATE:
//      82218F04  7C7F1B78  mr r31,r3
//      82218F08  3D608000  lis r11,-32768
//      82218F0C  815F33A4  lwz r10,13220(r31)
//      82218F10  7F0A5840  cmplw cr6,r10,r11
//      82218F14  419A0158  beq cr6,0x8221906c     no wait
// The wait itself is a WAIT_REG_MEM on the word after the device's swap counter (device+10772,
// + 4, endian 2) until it reads 1, queued into the command buffer:
//      82218F48  39400579  li r10,1401
//      82218F50  3D00C004  lis r8,-16380
//      82218F58  611E3C00  ori r30,r8,15360       0xC0043C00: WAIT_REG_MEM
//      82218F60  39400013  li r10,19              memory, equal
//      82218F80  815F2A14  lwz r10,10772(r31)
//      82218F84  394A0004  addi r10,r10,4
// (the title's vertical-blank interrupt handler sets that word), then a second wait for 0.
// While UnlockFrameRate is on the hook presents at the immediate interval for the call and puts
// the title's value back, so the GPU never waits for a vertical blank and the frame rate is
// set by FrameRateLimit (frame_pacing.h, paced here: called once per presented frame) or by
// how fast frames are made. The title's race clock and its AI step by measured time: round 41
// of the port measured the race clock (1.0 s per real second) and the AI field's last-lap
// times at 46 fps and at 39-72 fps, the same within 3 s.
//
// Hash gate: the instruction words above are compared first; on any difference the interval is
// left as it is (the frame pacing still runs) and a LOG_PATCH warning is written.
#include "../blitzware_common/frame_pacing.h"
#include "log.h"

#include <ppc_recomp_shared.h>

#include <cstring>

extern "C" void __imp__sub_82218EF8(PPCContext& ctx, uint8_t* base);

namespace
{
    namespace P = BKPatches::FramePacing;

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[5];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x82218F04, {0x7C7F1B78, 0x3D608000, 0x815F33A4, 0x7F0A5840, 0x419A0158}, 5},
        {0x82218F48, {0x39400579}, 1},
        {0x82218F50, {0x3D00C004}, 1},
        {0x82218F58, {0x611E3C00}, 1},
        {0x82218F60, {0x39400013}, 1},
        {0x82218F80, {0x815F2A14, 0x394A0004}, 2},
    };

    uint32_t Load32(const uint8_t* base, uint32_t address)
    {
        uint32_t v;
        std::memcpy(&v, base + address, 4);
        return _byteswap_ulong(v);
    }

    void Store32(uint8_t* base, uint32_t address, uint32_t value)
    {
        value = _byteswap_ulong(value);
        std::memcpy(base + address, &value, 4);
    }

    bool CodeMatches(const uint8_t* base)
    {
        for (const CodeWords& c : kExpected)
            for (uint32_t i = 0; i < c.count; ++i)
                if (const uint32_t got = Load32(base, c.address + 4 * i); got != c.words[i])
                {
                    LOG_PATCH(WARN, "Frame rate: code at %08X is %08X, expected %08X; the title keeps its presentation interval",
                              c.address + 4 * i, got, c.words[i]);
                    return false;
                }
        return true;
    }

    bool Unlock(const uint8_t* base)
    {
        static const bool unlock = [base] {
            if (!P::Unlocked())
            {
                LOG_PATCH(INFO, "Frame rate: locked (UnlockFrameRate off): vertical-blank swaps");
                return false;
            }
            if (!CodeMatches(base))
                return false;
            LOG_PATCH(INFO, "Frame rate: unlocked (immediate presentation interval)");
            return true;
        }();
        return unlock;
    }
}

PPC_FUNC(sub_82218EF8)
{
    P::Pace();
    if (!Unlock(base))
    {
        __imp__sub_82218EF8(ctx, base);
        return;
    }
    const uint32_t device = ctx.r3.u32;
    const uint32_t interval = Load32(base, device + P::kPresentIntervalOffset);
    Store32(base, device + P::kPresentIntervalOffset, P::kIntervalImmediate);
    __imp__sub_82218EF8(ctx, base);
    Store32(base, device + P::kPresentIntervalOffset, interval);
}
