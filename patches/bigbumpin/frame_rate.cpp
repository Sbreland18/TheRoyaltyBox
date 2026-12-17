// Big Bumpin': unlocked frame rate (graphics.ini UnlockFrameRate, FrameRateLimit; CLAUDE.md §8),
// pause on focus loss and the background frame-rate cap (patches/blitzware_common/frame_pacing.h).
//
// Two limits hold this title at 30 fps, and both are lifted while UnlockFrameRate is on.
//
// 1. The engine's frame clock, sub_82451408 (called once a frame from sub_8244AFB0 and
//    sub_82565418). Its object is at the pointer 0x826EB104:
//      82451420  3D60826F  lis r11,-32145
//      8245142C  83EBB104  lwz r31,-20220(r11)
//    It reads mftb, turns the ticks since the previous frame into a frame rate (sub_820A7248:
//    timebase frequency / ticks), picks a cap from the table at +36 (30, 20, 15, 12, ...; +68
//    entries) and, while the flag at +72 is set (it is 1), waits in Sleep(0) until the frame rate
//    is no longer above the cap:
//      824514AC  817F0048  lwz r11,72(r31)
//      824514B0  2F0B0000  cmpwi cr6,r11,0
//      824514C0  419A0074  beq cr6,0x82451534
//      824514C8  FF01F800  fcmpu cr6,f1,f31
//      824514CC  40990068  ble cr6,0x82451534
//      824514D0  38600000  li r3,0
//      824514D4  4BCD7665  bl 0x82128b38          Sleep(0)
//      824514D8  7D6C42E6  mftb r11
//      ...
//      82451528  817F0048  lwz r11,72(r31)
//      8245152C  2F0B0000  cmpwi cr6,r11,0
//      82451530  409AFF98  bne cr6,0x824514c8
//    After the wait it stores the frame time (1 / frame rate, at most 1 / the +32 minimum of 12
//    fps) that the game advances by, so the simulation steps by measured time. Round 41 of the
//    port measured the Shockball round timer at 30 fps and at 84-110 fps: the same readings at
//    the same real times. The hook clears +72 for the call and puts the title's value back.
//
// 2. The D3D presentation interval: sub_820CC8E0 queues the swap's wait for the vertical blank
//    (WAIT_REG_MEM on the swap flag) unless the device's interval at +13220 is
//    D3DPRESENT_INTERVAL_IMMEDIATE:
//      820CC8EC  7C7F1B78  mr r31,r3
//      820CC8F0  3D608000  lis r11,-32768
//      820CC8F4  815F33A4  lwz r10,13220(r31)
//      820CC8F8  7F0A5840  cmplw cr6,r10,r11
//      820CC8FC  419A0158  beq cr6,0x820cca54     no wait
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

extern "C" void __imp__sub_82451408(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_820CC8E0(PPCContext& ctx, uint8_t* base);

namespace
{
    namespace P = BKPatches::FramePacing;

    constexpr uint32_t kClockPointer = 0x826EB104;
    constexpr uint32_t kLimiterFlag = 72;

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[3];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x82451420, {0x3D60826F}, 1},
        {0x8245142C, {0x83EBB104}, 1},
        {0x824514AC, {0x817F0048, 0x2F0B0000}, 2},
        {0x824514C0, {0x419A0074}, 1},
        {0x824514C8, {0xFF01F800, 0x40990068, 0x38600000}, 3},
        {0x824514D4, {0x4BCD7665, 0x7D6C42E6}, 2},
        {0x82451528, {0x817F0048, 0x2F0B0000, 0x409AFF98}, 3},
        {0x820CC8EC, {0x7C7F1B78, 0x3D608000, 0x815F33A4}, 3},
        {0x820CC8F8, {0x7F0A5840, 0x419A0158}, 2},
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
    // all at lis r11,-32143 (0x82710000) + offset (as in Sneak King's clock):
    //   stfs f11,-29880(r11)  D16B8B48   1 / the measured frame rate
    //   stfs f0,-29796(r11)   D00B8B9C   the frame's step (the rate held at its minimum)
    //   stfs f12,-29816(r11)  D18B8B88   the step, scaled
    //   stfs f13,-29800(r11)  D1AB8B98   the measured step, scaled
    //   stfs f13,-29788(r11)  D1AB8BA4   the scaled steps' total
    //   stfs f0,-29812(r11)   D00B8B8C   the steps' total
    constexpr P::FrameSteps kFrameSteps{"Big Bumpin'", 0x82451408, 0x82451680,
                                        {0x82708B48, 0x82708B9C, 0x82708B88, 0x82708B98},
                                        {0x82708BA4, 0x82708B8C},
                                        {0xD16B8B48, 0xD00B8B9C, 0xD18B8B88, 0xD1AB8B98, 0xD1AB8BA4, 0xD00B8B8C}};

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

PPC_FUNC(sub_82451408)
{
    BKPatches::EngineSceneCamera::RestoreView();
    const P::FrameTotals totals = P::ReadTotals(kFrameSteps);
    const uint32_t clock = Unlock(base) ? Load32(base, kClockPointer) : 0;
    if (clock == 0)
    {
        __imp__sub_82451408(ctx, base);
        P::FreezeSteps(kFrameSteps, totals);
        return;
    }
    const uint32_t flag = Load32(base, clock + kLimiterFlag);
    Store32(base, clock + kLimiterFlag, 0);
    __imp__sub_82451408(ctx, base);
    Store32(base, clock + kLimiterFlag, flag);
    P::FreezeSteps(kFrameSteps, totals);
}

PPC_FUNC(sub_820CC8E0)
{
    P::Pace();
    if (!Unlock(base))
    {
        __imp__sub_820CC8E0(ctx, base);
        return;
    }
    const uint32_t device = ctx.r3.u32;
    const uint32_t interval = Load32(base, device + P::kPresentIntervalOffset);
    Store32(base, device + P::kPresentIntervalOffset, P::kIntervalImmediate);
    __imp__sub_820CC8E0(ctx, base);
    Store32(base, device + P::kPresentIntervalOffset, interval);
}
