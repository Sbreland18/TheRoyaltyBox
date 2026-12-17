// Sneak King: unlocked frame rate (graphics.ini UnlockFrameRate, FrameRateLimit; CLAUDE.md §8),
// pause on focus loss and the background frame-rate cap (patches/blitzware_common/frame_pacing.h).
//
// Two limits hold this title at 30 fps, and both are lifted while UnlockFrameRate is on.
//
// 1. The engine's frame clock, sub_82421CA0 (called once a frame from sub_8241B618 and
//    sub_8253D968). Its object is at the pointer 0x82649D0C:
//      82421CB8  3D608265  lis r11,-32155
//      82421CC4  83EB9D0C  lwz r31,-25332(r11)
//    It reads mftb, turns the ticks since the previous frame into a frame rate (timebase
//    frequency / ticks), picks a cap from the table at +36 (30, 20, 15, 12, ...; +68 entries)
//    and, while the flag at +72 is set (it is 1), waits in Sleep(0) until the frame rate is no
//    longer above the cap:
//      82421D78  817F0048  lwz r11,72(r31)
//      82421D7C  2F0B0000  cmpwi cr6,r11,0
//      82421D80  419A0070  beq cr6,0x82421df0
//      82421D84  FF00F800  fcmpu cr6,f0,f31
//      82421D88  40990068  ble cr6,0x82421df0
//      82421D8C  38600000  li r3,0
//      82421D90  4BC9A319  bl 0x820bc0a8          Sleep(0)
//      82421D94  7D6C42E6  mftb r11
//      ...
//      82421DE4  817F0048  lwz r11,72(r31)
//      82421DE8  2F0B0000  cmpwi cr6,r11,0
//      82421DEC  409AFF98  bne cr6,0x82421d84
//    After the wait it stores the frame time (1 / frame rate, at most 1 / the +32 minimum of 20
//    fps) that the game advances by, so the simulation steps by measured time. Round 41 of the
//    port measured the level's opening camera at 30 fps and at 134-186 fps: the same positions
//    at the same real times. The hook clears +72 for the call and puts the title's value back.
//
// 2. The D3D presentation interval: sub_820B7AB8 queues the swap's wait for the vertical blank
//    (WAIT_REG_MEM on the swap flag) unless the device's interval at +13220 is
//    D3DPRESENT_INTERVAL_IMMEDIATE:
//      820B7AC4  7C7F1B78  mr r31,r3
//      820B7AC8  3D608000  lis r11,-32768
//      820B7ACC  815F33A4  lwz r10,13220(r31)
//      820B7AD0  7F0A5840  cmplw cr6,r10,r11
//      820B7AD4  419A0158  beq cr6,0x820b7c2c     no wait
//    The hook presents at that interval for the call and puts the title's value back. It is
//    also where each frame is paced (frame_pacing.h): called once per presented frame.
//
// Hash gate: the instruction words above are compared first; on any difference neither hook
// changes anything (the frame pacing still runs) and a LOG_PATCH warning is written.
#include "../blitzware_common/engine_scene_camera.h"
#include "../blitzware_common/frame_pacing.h"
#include "log.h"

#include <ppc_recomp_shared.h>

#include <cstring>

extern "C" void __imp__sub_82421CA0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_820B7AB8(PPCContext& ctx, uint8_t* base);

namespace
{
    namespace P = BKPatches::FramePacing;

    constexpr uint32_t kClockPointer = 0x82649D0C;
    constexpr uint32_t kLimiterFlag = 72;

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[3];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x82421CB8, {0x3D608265}, 1},
        {0x82421CC4, {0x83EB9D0C}, 1},
        {0x82421D78, {0x817F0048, 0x2F0B0000, 0x419A0070}, 3},
        {0x82421D84, {0xFF00F800, 0x40990068, 0x38600000}, 3},
        {0x82421D90, {0x4BC9A319, 0x7D6C42E6}, 2},
        {0x82421DE4, {0x817F0048, 0x2F0B0000, 0x409AFF98}, 3},
        {0x820B7AC4, {0x7C7F1B78, 0x3D608000, 0x815F33A4}, 3},
        {0x820B7AD0, {0x7F0A5840, 0x419A0158}, 2},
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
                    LOG_PATCH(WARN, "Frame rate: code at %08X is %08X, expected %08X; the title keeps its own frame limits",
                              c.address + 4 * i, got, c.words[i]);
                    return false;
                }
        return true;
    }

    // Photo Mode (frame_pacing.h): the clock's stores of the frame's steps and running totals,
    // all at lis r11,-32154 (0x82660000) + offset:
    //   stfs f11,30544(r11)  D16B7750   1 / the measured frame rate
    //   stfs f0,30628(r11)   D00B77A4   the frame's step (the rate held at its minimum)
    //   stfs f12,30608(r11)  D18B7790   the step, scaled
    //   stfs f13,30624(r11)  D1AB77A0   the measured step, scaled
    //   stfs f13,30636(r11)  D1AB77AC   the scaled steps' total
    //   stfs f0,30612(r11)   D00B7794   the steps' total
    constexpr P::FrameSteps kFrameSteps{"Sneak King", 0x82421CA0, 0x82421F00,
                                        {0x82667750, 0x826677A4, 0x82667790, 0x826677A0},
                                        {0x826677AC, 0x82667794},
                                        {0xD16B7750, 0xD00B77A4, 0xD18B7790, 0xD1AB77A0, 0xD1AB77AC, 0xD00B7794}};

    // UnlockFrameRate on and the code is this title's: lift both limits.
    bool Unlock(const uint8_t* base)
    {
        static const bool unlock = [base] {
            if (!P::Unlocked())
            {
                LOG_PATCH(INFO, "Frame rate: locked (UnlockFrameRate off): the title's 30 fps clock and vertical-blank swaps");
                return false;
            }
            if (!CodeMatches(base))
                return false;
            LOG_PATCH(INFO, "Frame rate: unlocked (engine clock cap lifted, immediate presentation interval)");
            return true;
        }();
        return unlock;
    }
}

PPC_FUNC(sub_82421CA0)
{
    BKPatches::EngineSceneCamera::RestoreView();
    const P::FrameTotals totals = P::ReadTotals(kFrameSteps);
    const uint32_t clock = Unlock(base) ? Load32(base, kClockPointer) : 0;
    if (clock == 0)
    {
        __imp__sub_82421CA0(ctx, base);
        P::FreezeSteps(kFrameSteps, totals);
        return;
    }
    const uint32_t flag = Load32(base, clock + kLimiterFlag);
    Store32(base, clock + kLimiterFlag, 0);
    __imp__sub_82421CA0(ctx, base);
    Store32(base, clock + kLimiterFlag, flag);
    P::FreezeSteps(kFrameSteps, totals);
}

PPC_FUNC(sub_820B7AB8)
{
    P::Pace();
    if (!Unlock(base))
    {
        __imp__sub_820B7AB8(ctx, base);
        return;
    }
    const uint32_t device = ctx.r3.u32;
    const uint32_t interval = Load32(base, device + P::kPresentIntervalOffset);
    Store32(base, device + P::kPresentIntervalOffset, P::kIntervalImmediate);
    __imp__sub_820B7AB8(ctx, base);
    Store32(base, device + P::kPresentIntervalOffset, interval);
}
