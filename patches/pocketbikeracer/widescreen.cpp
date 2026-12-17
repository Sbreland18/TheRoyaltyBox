// Pocketbike Racer: widescreen (graphics.ini AspectRatio; CLAUDE.md §8). This title's engine is
// not the Big Bumpin' / Sneak King one: its screen code already lays the HUD and menus out for
// each of its sizes (1280x720, 1280x1024, 1024x768), anchored to the screen's edges. So the
// patch gives it the back buffer's size instead of 1280x720 and the HUD follows on its own.
//
// 1. Screen sizes, sub_820EA938: the 720p branch puts 1280x720 into three pairs of globals
//      820EA968  390002D0  li r8,720
//      820EA96C  3BEB64F0  addi r31,r11,25840     0x826D64F0
//      820EA970  39600500  li r11,1280
//      820EA974  38C00500  li r6,1280
//      820EA978  38E002D0  li r7,720
//      820EA9BC  917F0000  stw r11,0(r31)         0x826D64F0 width
//      820EA9E8  911E0000  stw r8,0(r30)          0x826D64EC height
//      820EA9FC  90DD0000  stw r6,0(r29)          0x826D64E8 width
//      820EAA08  90FC0000  stw r7,0(r28)          0x826D64E4 height
//      820EAA24  917B64E0  stw r11,25824(r27)     0x826D64E0 width
//      820EAA2C  910B64DC  stw r8,25820(r11)      0x826D64DC height
//    then calls the device setup, sub_821852C0, and derives its aspect ratios from them. The
//    hook on sub_821852C0 (its first call) writes the back-buffer size into all three pairs.
//    Measured: the first pair sizes the menus, the third the race HUD; with only some of them
//    changed the HUD overlaps itself, so all three are written.
//
// 2. Presentation parameters, sub_821A6368(width*, height*, ...): after checking the size
//    against the modes it knows, it clears and fills them:
//      821A6374  7C9C2378  mr r28,r4              width*
//      821A6378  7CBD2B78  mr r29,r5              height*
//      821A6450  38A0007C  li r5,124
//      821A6454  3BEB0860  addi r31,r11,2144      0x826C0860
//      821A6460  4BF68B01  bl 0x8210ef60          memset(presentation parameters)
//      821A6470  917F0000  stw r11,0(r31)         back-buffer width  (from *r28)
//      821A6478  917F0004  stw r11,4(r31)         back-buffer height (from *r29)
//    The hook on that memset (sub_8210EF60, this call only) writes the size through r28/r29,
//    after the check, so the back buffer and the caller's surfaces (sub_821A6690 reads the
//    same width back) are made at that size. The title's own tiling follows the size.
//
// 3. The camera's pixel aspect, sub_8245FAB8 (as in the other two titles):
//      8245FB40  D1BF0084  stfs f13,132(r31)
//      8245FB48  D19F0088  stfs f12,136(r31)
//      8245FB54  C00B531C  lfs f0,21276(r11)      16/9 (0x8206531C)
//      8245FB64  EDAD6024  fdivs f13,f13,f12
//      8245FB78  EC006824  fdivs f0,f0,f13
//      8245FB7C  D01F008C  stfs f0,140(r31)
//    The hook stores 1 at +140 after it (square pixels: the view widens with the screen).
//
// Hash gate: the words above are compared once; on any difference nothing changes (the picture
// stays 1280x720, pillarboxed by the presenter) and a LOG_PATCH warning is written.

#include "../blitzware_common/engine_widescreen.h"

#include "log.h"

#include <ppc_recomp_shared.h>

#include <atomic>
#include <cstdint>

extern "C" void __imp__sub_821852C0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_821A6368(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8210EF60(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8245FAB8(PPCContext& ctx, uint8_t* base);

namespace
{
namespace W = BKPatches::EngineWidescreen;

constexpr uint32_t kWidths[] = {0x826D64F0, 0x826D64E8, 0x826D64E0};
constexpr uint32_t kHeights[] = {0x826D64EC, 0x826D64E4, 0x826D64DC};
constexpr uint32_t kPresentParams = 0x826C0860;
constexpr uint32_t kPresentParamsSize = 124;

struct CodeWords
{
    uint32_t address;
    uint32_t words[4];
    uint32_t count;
};

constexpr CodeWords kExpected[] = {
    {0x820EA968, {0x390002D0, 0x3BEB64F0, 0x39600500, 0x38C00500}, 4},
    {0x820EA978, {0x38E002D0}, 1},
    {0x820EA9BC, {0x917F0000}, 1},
    {0x820EA9E8, {0x911E0000}, 1},
    {0x820EA9FC, {0x90DD0000}, 1},
    {0x820EAA08, {0x90FC0000}, 1},
    {0x820EAA24, {0x917B64E0}, 1},
    {0x820EAA2C, {0x910B64DC}, 1},
    {0x821A6374, {0x7C9C2378, 0x7CBD2B78}, 2},
    {0x821A6450, {0x38A0007C, 0x3BEB0860}, 2},
    {0x821A6460, {0x4BF68B01}, 1},
    {0x821A6470, {0x917F0000}, 1},
    {0x821A6478, {0x917F0004}, 1},
    {0x8245FB40, {0xD1BF0084}, 1},
    {0x8245FB48, {0xD19F0088}, 1},
    {0x8245FB54, {0xC00B531C}, 1},
    {0x8245FB64, {0xEDAD6024}, 1},
    {0x8245FB78, {0xEC006824, 0xD01F008C}, 2},
};

bool Enabled(uint8_t* base)
{
    static const bool enabled = [base] {
        if (!W::Wide())
            return false;
        for (const CodeWords& c : kExpected)
        {
            for (uint32_t i = 0; i < c.count; ++i)
            {
                const uint32_t address = c.address + 4 * i;
                const uint32_t word = W::Load32(base, address);
                if (word != c.words[i])
                {
                    LOG_PATCH(WARN, "Widescreen: code at %08X is %08X, expected %08X; the picture stays 1280x720",
                              address, word, c.words[i]);
                    return false;
                }
            }
        }
        LOG_PATCH(INFO, "Widescreen: back buffer %ux%u (screen sizes, presentation parameters, pixel aspect)",
                  W::Width(), W::Height());
        return true;
    }();
    return enabled;
}

std::atomic<bool> g_sizes_written{false};
std::atomic<bool> g_in_params{false};
} // namespace

PPC_FUNC(sub_821852C0)
{
    if (Enabled(base) && !g_sizes_written.exchange(true))
    {
        for (uint32_t a : kWidths)
            W::Store32(base, a, W::Width());
        for (uint32_t a : kHeights)
            W::Store32(base, a, W::Height());
    }
    __imp__sub_821852C0(ctx, base);
}

PPC_FUNC(sub_821A6368)
{
    g_in_params = Enabled(base);
    __imp__sub_821A6368(ctx, base);
    g_in_params = false;
}

PPC_FUNC(sub_8210EF60)
{
    if (g_in_params && ctx.r3.u32 == kPresentParams && ctx.r5.u32 == kPresentParamsSize)
    {
        g_in_params = false;
        W::Store32(base, ctx.r28.u32, W::Width());
        W::Store32(base, ctx.r29.u32, W::Height());
    }
    __imp__sub_8210EF60(ctx, base);
}

PPC_FUNC(sub_8245FAB8)
{
    const uint32_t view = ctx.r3.u32;
    __imp__sub_8245FAB8(ctx, base);
    if (Enabled(base))
        W::StoreFloat(base, view + 140, 1.0f);
}
