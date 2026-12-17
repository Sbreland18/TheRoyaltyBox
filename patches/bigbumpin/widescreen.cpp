// Big Bumpin': widescreen (graphics.ini AspectRatio; CLAUDE.md §8). The back buffer is the
// size Port::ResolveRenderSize picked (1696x720 at 21:9, 1280x800 at 16:10); the engine is
// told about it as in patches/blitzware_common/engine_widescreen.h.
//
// 1. Device setup, sub_824A78E0. Its global is 0x826E2110; it rounds the size down to
//    1280x720 (below 1920x1080) and picks the 720p tiling table from 0x8264B0C4:
//      824A78F0  3D60826E  lis r11,-32146
//      824A78F8  3BEB2110  addi r31,r11,8464
//      824A7924  2F0B0780  cmpwi cr6,r11,1920
//      824A7948  39600500  li r11,1280
//      824A7950  396002D0  li r11,720
//      ...
//      824A7A88  7D68582E  lwzx r11,r8,r11
//      824A7A90  917F011C  stw r11,284(r31)       the table
//      824A7A94  38A0007C  li r5,124
//      824A7A98  38800000  li r4,0
//      824A7A9C  387F006C  addi r3,r31,108
//      824A7AA0  4BF49351  bl 0x823f0df0          memset(presentation parameters)
//    after which it copies +0 / +4 into the parameters' width and height. The hook on that
//    memset (sub_823F0DF0, only while sub_824A78E0 runs and only for this call) writes the
//    back-buffer size and a tiling table for it (MakeTilingTable; the 720p tables are two
//    640-wide columns for 2x multisampling and four 192-line bands for 4x).
//
// 2. The movie renderer's pixel aspect, sub_822E88F8 (its view object r3; sub_822E8D40 fits
//    the movie's quad to the screen with it):
//      822E8980  D1BF0084  stfs f13,132(r31)      back-buffer width
//      822E8988  D19F0088  stfs f12,136(r31)      height
//      822E8994  C00B6254  lfs f0,25172(r11)      16/9 (0x82086254)
//      822E89A4  EDAD6024  fdivs f13,f13,f12
//      822E89B8  EC006824  fdivs f0,f0,f13
//      822E89BC  D01F008C  stfs f0,140(r31)       (16/9) / (width / height)
//    The hook stores 1 at +140 after it (square pixels: the quad is fitted at 16:9, centred).
//    Measured: the movies still fill the width; what draws them is not this quad. Traced
//    (--trace-draws on a title-movie frame at 21:9): the movie is drawn into a 1280x720
//    surface, and the frame's picture is then a 1280x720 texture (fetch constant 0, PS
//    12094A31B644AAEF) drawn with the viewport over the whole 1696x720 target, once per tile.
//    The menu backdrops are drawn the same way. So the renderer is told that size
//    (Port::SetPillarboxedPicture): those draws come out 16:9, centred, with black sides.
//    (The menus' side areas: the title clears each band's eDRAM at its resolve; the renderer
//    carries that clear to the next band's rows, CarryBandClear in command_processor.h.)
//
// 3. The HUD and menus, sub_8242BCB0, read the engine object's screen size (the object at
//    the pointer 0x826EB104) and scale their 640x480 layout by it:
//      8242BE38  816BB104  lwz r11,-20220(r11)
//      8242BE3C  814B0060  lwz r10,96(r11)
//      8242BE40  816B005C  lwz r11,92(r11)
//      8242BEA4  C00B6040  lfs f0,24640(r11)      1/480
//      8242BEB0  C1AB6044  lfs f13,24644(r11)     1/640
//    While it runs the object reads as the 16:9 box (UiScope): the HUD and menus keep their
//    proportions, centred. The other readers of +92 (the 3D viewport, sub_8244AE70, among
//    them) see the full size. Measured at 21:9: the match HUD sits in the centred 16:9 area
//    and the bar over the player's car stays over the car.
//
// 4. The camera's field of view, sub_8249FAD8(hfov in radians): the vertical angle from the
//    horizontal one and the screen aspect at 0x826E5008:
//      8249FAF8  4BF4ECA1  bl 0x823ee798          tan(hfov / 2)
//      8249FAFC  FDA00818  frsp f13,f1
//      8249FB00  3D60826E  lis r11,-32146
//      8249FB04  396B4C40  addi r11,r11,19520
//      8249FB08  C00B03C8  lfs f0,968(r11)        screen aspect
//      8249FB0C  EC2D0024  fdivs f1,f13,f0
//      8249FB10  4BF4EED9  bl 0x823ee9e8          atan
//    So the horizontal view is kept: Vert+ at 16:10, but above 16:9 the top and bottom are
//    cut (measured at 21:9: 70 degrees across gives 33 degrees up, against 43 at 16:9). While
//    it runs the aspect reads as at most 16/9 (FovScope): above 16:9 the view is as tall as
//    at 16:9 and wider (Hor+).
//
// Hash gate: the words above are compared once; on any difference nothing changes (the
// picture stays 1280x720, pillarboxed by the presenter) and a LOG_PATCH warning is written.
#include "../blitzware_common/engine_widescreen.h"
#include "log.h"
#include "port_config.h"

#include <ppc_recomp_shared.h>

#include <atomic>

extern "C" void __imp__sub_824A78E0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_823F0DF0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_822E88F8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8242BCB0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8249FAD8(PPCContext& ctx, uint8_t* base);

namespace
{
    namespace W = BKPatches::EngineWidescreen;

    constexpr uint32_t kScreenGlobal = 0x826E2110;
    constexpr uint32_t kTables720 = 0x8264B0C4; // 3 pointers: 2x, 2x, 4x multisampling
    constexpr uint32_t kEnginePointer = 0x826EB104;
    constexpr uint32_t kScreenAspect = 0x826E5008; // 0x826E4C40 + 968

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[4];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x824A78F0, {0x3D60826E}, 1},
        {0x824A78F8, {0x3BEB2110}, 1},
        {0x824A7924, {0x2F0B0780}, 1},
        {0x824A7948, {0x39600500}, 1},
        {0x824A7950, {0x396002D0}, 1},
        {0x824A7A88, {0x7D68582E}, 1},
        {0x824A7A90, {0x917F011C, 0x38A0007C, 0x38800000, 0x387F006C}, 4},
        {0x824A7AA0, {0x4BF49351}, 1},
        {0x822E8980, {0xD1BF0084}, 1},
        {0x822E8988, {0xD19F0088}, 1},
        {0x822E8994, {0xC00B6254}, 1},
        {0x822E89A4, {0xEDAD6024}, 1},
        {0x822E89B8, {0xEC006824, 0xD01F008C}, 2},
        {0x8242BE38, {0x816BB104, 0x814B0060, 0x816B005C}, 3},
        {0x8242BEA4, {0xC00B6040}, 1},
        {0x8242BEB0, {0xC1AB6044}, 1},
        {0x8249FAF8, {0x4BF4ECA1, 0xFDA00818, 0x3D60826E, 0x396B4C40}, 4},
        {0x8249FB08, {0xC00B03C8, 0xEC2D0024, 0x4BF4EED9}, 3},
    };

    bool Enabled(const uint8_t* base)
    {
        static const bool enabled = [base] {
            if (!W::Wide())
                return false;
            for (const CodeWords& c : kExpected)
                for (uint32_t i = 0; i < c.count; ++i)
                    if (const uint32_t got = W::Load32(base, c.address + 4 * i); got != c.words[i])
                    {
                        LOG_PATCH(WARN, "Widescreen: code at %08X is %08X, expected %08X; the picture stays 1280x720",
                                  c.address + 4 * i, got, c.words[i]);
                        return false;
                    }
            Port::SetPillarboxedPicture(1280, 720);
            LOG_PATCH(INFO, "Widescreen: back buffer %ux%u (engine size, tiling, 16:9 HUD, Hor+ view, 16:9 movies)", W::Width(),
                      W::Height());
            return true;
        }();
        return enabled;
    }

    std::atomic<bool> g_in_setup{false};
}

PPC_FUNC(sub_824A78E0)
{
    g_in_setup = Enabled(base);
    __imp__sub_824A78E0(ctx, base);
    g_in_setup = false;
}

PPC_FUNC(sub_823F0DF0)
{
    if (g_in_setup.load(std::memory_order_relaxed) && ctx.r3.u32 == kScreenGlobal + 108 && ctx.r5.u32 == 124)
    {
        g_in_setup = false;
        const uint32_t table = W::Load32(base, kScreenGlobal + 284);
        const uint32_t samples = table == W::Load32(base, kTables720 + 8) ? 4 : 2;
        if (const uint32_t wide = W::MakeTilingTable(W::Width(), W::Height(), samples); wide != 0)
        {
            W::Store32(base, kScreenGlobal + 284, wide);
            W::Store32(base, kScreenGlobal + 0, W::Width());
            W::Store32(base, kScreenGlobal + 4, W::Height());
        }
    }
    __imp__sub_823F0DF0(ctx, base);
}

PPC_FUNC(sub_822E88F8)
{
    const uint32_t view = ctx.r3.u32;
    __imp__sub_822E88F8(ctx, base);
    if (Enabled(base))
        W::StoreFloat(base, view + 140, 1.0f);
}

PPC_FUNC(sub_8242BCB0)
{
    if (!Enabled(base))
    {
        __imp__sub_8242BCB0(ctx, base);
        return;
    }
    W::UiScope ui(base, kEnginePointer);
    __imp__sub_8242BCB0(ctx, base);
}

PPC_FUNC(sub_8249FAD8)
{
    if (!Enabled(base))
    {
        __imp__sub_8249FAD8(ctx, base);
        return;
    }
    W::FovScope fov(base, kScreenAspect);
    __imp__sub_8249FAD8(ctx, base);
}
