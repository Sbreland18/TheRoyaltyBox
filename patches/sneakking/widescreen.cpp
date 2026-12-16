// Sneak King: widescreen (graphics.ini AspectRatio; CLAUDE.md §8). The same engine as Big
// Bumpin' (patches/bigbumpin/widescreen.cpp, patches/blitzware_common/engine_widescreen.h),
// re-derived from this title's own code:
//
// 1. Device setup, sub_82476BC0, global 0x82640D50, 720p tiling tables from 0x825AB250:
//      82476BD0  3D608264  lis r11,-32156
//      82476BD8  3BEB0D50  addi r31,r11,3408
//      82476C04  2F0B0780  cmpwi cr6,r11,1920
//      82476C28  39600500  li r11,1280
//      82476C30  396002D0  li r11,720
//      82476D68  7D68582E  lwzx r11,r8,r11
//      82476D70  917F011C  stw r11,284(r31)       the table
//      82476D74  38A0007C  li r5,124
//      82476D78  38800000  li r4,0
//      82476D7C  387F006C  addi r3,r31,108
//      82476D80  4BC4C251  bl 0x820c2fd0          memset(presentation parameters)
//    The hook on that memset (sub_820C2FD0, this call only) writes the back-buffer size and a
//    tiling table for it.
//
// 2. The movie renderer's pixel aspect, sub_822CC718 (as sub_822E88F8 in Big Bumpin'):
//      822CC7A0  D1BF0084  stfs f13,132(r31)
//      822CC7A8  D19F0088  stfs f12,136(r31)
//      822CC7B4  C00B7C5C  lfs f0,31836(r11)      16/9 (0x82077C5C)
//      822CC7C4  EDAD6024  fdivs f13,f13,f12
//      822CC7D8  EC006824  fdivs f0,f0,f13
//      822CC7DC  D01F008C  stfs f0,140(r31)
//    The hook stores 1 at +140 after it. As in Big Bumpin' (item 2 there), the visible movie
//    and the menu backdrop are a 1280x720 texture drawn with the viewport over the whole target
//    (logged: fetch constant 0 1280x720, viewport scale 848 at 1696x720), so the renderer is
//    told that size (Port::SetPillarboxedPicture): 16:9, centred, with black bars.
//
// 3. The HUD and menus: the functions that scale the 640x480 layout (1/640 at 0x82077AAC) by
//    the engine object's screen size (+92, the object at the pointer 0x82649D0C), e.g.
//    sub_823FD728:
//      823FD8B0  816B9D0C  lwz r11,-25332(r11)
//      823FD8B8  816B005C  lwz r11,92(r11)
//      823FD928  C1AB7AAC  lfs f13,31404(r11)
//    and sub_8253E098, sub_82540EA0, sub_825419A8, sub_82555558, sub_82555DE8,
//    sub_8255B258, sub_8255C218 (their words are in the gate below). These are the ones the
//    title calls on its way to a level (measured); while they run the object reads as the
//    16:9 box. Measured at 21:9: the main menu and the level HUD (map, missions) are centred
//    at their own proportions. Two more such functions, sub_823EC918 and sub_82413E68, were
//    not called on that route and are left alone.
//
// 4. The camera's field of view: the vertical angle from the horizontal one and the screen
//    aspect at 0x82643C38, in sub_8246EE30(hfov):
//      8246EE48  4BC55DC9  bl 0x820c4c10          tan(hfov / 2)
//      8246EE4C  FDA00818  frsp f13,f1
//      8246EE50  3D608264  lis r11,-32156
//      8246EE54  396B3870  addi r11,r11,14448
//      8246EE58  C00B03C8  lfs f0,968(r11)        screen aspect
//      8246EE5C  EC2D0024  fdivs f1,f13,f0
//      8246EE60  4BC538E9  bl 0x820c2748          atan
//    and inline in the camera's field-of-view setter, sub_8242A998:
//      8242A9F0  4BC9A221  bl 0x820c4c10
//      8242A9F4  FDA00818  frsp f13,f1
//      8242A9F8  3D608264  lis r11,-32156
//      8242A9FC  396B3870  addi r11,r11,14448
//      8242AA00  C00B03C8  lfs f0,968(r11)
//      8242AA04  EC2D0024  fdivs f1,f13,f0
//      8242AA08  4BC97D41  bl 0x820c2748
//    As in Big Bumpin' (item 4 there): while they run the aspect reads as at most 16/9
//    (FovScope), so above 16:9 the view is as tall as at 16:9 and wider (Hor+); 16:10 keeps
//    the title's own Vert+.
//
// Hash gate: the words above are compared once; on any difference nothing changes (1280x720,
// pillarboxed) and a LOG_PATCH warning is written.
#include "../blitzware_common/engine_widescreen.h"
#include "log.h"
#include "port_config.h"

#include <ppc_recomp_shared.h>

#include <atomic>

extern "C" void __imp__sub_82476BC0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_820C2FD0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_822CC718(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_823FD728(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8253E098(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_82540EA0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_825419A8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_82555558(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_82555DE8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8255B258(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8255C218(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8246EE30(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_8242A998(PPCContext& ctx, uint8_t* base);

namespace
{
    namespace W = BKPatches::EngineWidescreen;

    constexpr uint32_t kScreenGlobal = 0x82640D50;
    constexpr uint32_t kTables720 = 0x825AB250; // 3 pointers: 2x, 2x, 4x multisampling
    constexpr uint32_t kEnginePointer = 0x82649D0C;
    constexpr uint32_t kScreenAspect = 0x82643C38; // 0x82643870 + 968

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[4];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x82476BD0, {0x3D608264}, 1},
        {0x82476BD8, {0x3BEB0D50}, 1},
        {0x82476C04, {0x2F0B0780}, 1},
        {0x82476C28, {0x39600500}, 1},
        {0x82476C30, {0x396002D0}, 1},
        {0x82476D68, {0x7D68582E}, 1},
        {0x82476D70, {0x917F011C, 0x38A0007C, 0x38800000, 0x387F006C}, 4},
        {0x82476D80, {0x4BC4C251}, 1},
        {0x822CC7A0, {0xD1BF0084}, 1},
        {0x822CC7A8, {0xD19F0088}, 1},
        {0x822CC7B4, {0xC00B7C5C}, 1},
        {0x822CC7C4, {0xEDAD6024}, 1},
        {0x822CC7D8, {0xEC006824, 0xD01F008C}, 2},
        {0x823FD8B0, {0x816B9D0C}, 1},
        {0x823FD8B8, {0x816B005C}, 1},
        {0x823FD928, {0xC1AB7AAC}, 1},
        {0x8253E0D4, {0x816B9D0C}, 1},
        {0x8253E0DC, {0x816B005C}, 1},
        {0x8253E120, {0xC00B7AAC}, 1},
        {0x82540EDC, {0x816B9D0C}, 1},
        {0x82540EE4, {0x816B005C}, 1},
        {0x82540F28, {0xC00B7AAC}, 1},
        {0x825419F0, {0x816B9D0C}, 1},
        {0x825419F8, {0x816B005C}, 1},
        {0x82541A3C, {0xC00B7AAC}, 1},
        {0x825555EC, {0x812A9D0C}, 1},
        {0x825555FC, {0x8109005C}, 1},
        {0x8255562C, {0xC0077AAC}, 1},
        {0x82555E08, {0x814B9D0C}, 1},
        {0x82555E1C, {0x812A005C}, 1},
        {0x82555E44, {0xC0087AAC}, 1},
        {0x8255B32C, {0x816B9D0C}, 1},
        {0x8255B330, {0x814B005C}, 1},
        {0x8255B36C, {0xC00B7AAC}, 1},
        {0x8255C2DC, {0x807D9D0C}, 1},
        {0x8255C2F8, {0x8163005C}, 1},
        {0x8246EE48, {0x4BC55DC9, 0xFDA00818, 0x3D608264, 0x396B3870}, 4},
        {0x8246EE58, {0xC00B03C8, 0xEC2D0024, 0x4BC538E9}, 3},
        {0x8242A9F0, {0x4BC9A221, 0xFDA00818, 0x3D608264, 0x396B3870}, 4},
        {0x8242AA00, {0xC00B03C8, 0xEC2D0024, 0x4BC97D41}, 3},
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

PPC_FUNC(sub_82476BC0)
{
    g_in_setup = Enabled(base);
    __imp__sub_82476BC0(ctx, base);
    g_in_setup = false;
}

PPC_FUNC(sub_820C2FD0)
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
    __imp__sub_820C2FD0(ctx, base);
}

PPC_FUNC(sub_822CC718)
{
    const uint32_t view = ctx.r3.u32;
    __imp__sub_822CC718(ctx, base);
    if (Enabled(base))
        W::StoreFloat(base, view + 140, 1.0f);
}

// The HUD and menu functions (above): the engine object reads as the 16:9 box while they run.
#define UI_HOOK(name)                                  \
    PPC_FUNC(name)                                     \
    {                                                  \
        if (!Enabled(base))                            \
        {                                              \
            __imp__##name(ctx, base);                  \
            return;                                    \
        }                                              \
        W::UiScope ui(base, kEnginePointer);           \
        __imp__##name(ctx, base);                      \
    }
UI_HOOK(sub_823FD728)
UI_HOOK(sub_8253E098)
UI_HOOK(sub_82540EA0)
UI_HOOK(sub_825419A8)
UI_HOOK(sub_82555558)
UI_HOOK(sub_82555DE8)
UI_HOOK(sub_8255B258)
UI_HOOK(sub_8255C218)

// The field-of-view code (above): the screen aspect reads as at most 16/9 while it runs.
#define FOV_HOOK(name)                                 \
    PPC_FUNC(name)                                     \
    {                                                  \
        if (!Enabled(base))                            \
        {                                              \
            __imp__##name(ctx, base);                  \
            return;                                    \
        }                                              \
        W::FovScope fov(base, kScreenAspect);          \
        __imp__##name(ctx, base);                      \
    }
FOV_HOOK(sub_8246EE30)
FOV_HOOK(sub_8242A998)
