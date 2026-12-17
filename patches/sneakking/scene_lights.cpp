// The lights for ray tracing (Video::SetLightRegisterLayouts): where the vertex-lit draws keep
// their lights. The engine and the rule are in patches/blitzware_common/engine_scene_lights.h.
//
// The effect setup functions look the light parameters up by name. sub_824678B8 (and its twins
// sub_82467A78, sub_824E9040, sub_824E9478) load the names:
//   addi r30,r11,2712   "dirLights"   at 82070A98 -> handle +28
//   addi r29,r11,2724   "pointLights" at 82070AA4 -> +32
//   addi r28,r11,2736   "spotLights"  at 82070AB0 -> +36
//   "cNoofLights" at 82070ABC -> +40
// and call the effect's GetParameterByName (lwz r11,36(r11) / bctrl). The registers, from the
// shaders' constant tables: the level package's vertex-lit shader (L_KingMe_World.xen)
// cNoofLights c9, dirLights c10 (2 registers: 1 light), pointLights c12 (3: 1 light),
// spotLights c15; the executable's two vertex-lit shaders cNoofLights c4, dirLights c6,
// pointLights c10. Measured in the first level: the sun, direction towards it (-0.57, 0.60,
// 0.56), colour (1.0, 0.75, 0.61), on the King, the NPCs and the props. Spot lights are not
// read: their slot layout is not known.

#include "../blitzware_common/engine_scene_lights.h"

#include <ppc_recomp_shared.h>

extern "C" void __imp__sub_824678B8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_82467A78(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_824E9040(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_824E9478(PPCContext& ctx, uint8_t* base);

namespace
{
using namespace BKPatches::EngineSceneLights;

constexpr CodeWords kCode[] = {
    {0x824678B8, {0x7D8802A6, 0x4BC5B12D, 0x9421FF80, 0x39000000, 0x38E00000, 0x38C00000, 0x38A00000, 0x4BC57B15, 0x7C7F1B78, 0x2B1F0000, 0x409A0010, 0x38600000}, 12},
    {0x82467A78, {0x7D8802A6, 0x4BC5AF6D, 0x9421FF80, 0x39000000, 0x38E00000, 0x38C00000, 0x38A00000, 0x4BC57955, 0x7C7F1B78, 0x2B1F0000, 0x409A0010, 0x38600000}, 12},
    {0x824E9040, {0x7D8802A6, 0x4BBD999D, 0x9421FF40, 0x3D608207, 0x7C9E2378, 0x3BABA264, 0x7C7B1B78, 0x7CBA2B78, 0x38C02002, 0x38A00000, 0x7FA4EB78, 0x387E0031}, 12},
    {0x824E9478, {0x7D8802A6, 0x4BBD9569, 0x9421FF80, 0x3D608207, 0x7C9E2378, 0x3B8BA264, 0x7C7D1B78, 0x38C02002, 0x38A00000, 0x7F84E378, 0x387E0031, 0x4BBD73CD}, 12},
};
constexpr Text kTexts[] = {
    {0x82070A98, "dirLights"}, {0x82070AA4, "pointLights"}, {0x82070AB0, "spotLights"}, {0x82070ABC, "cNoofLights"},
};

Video::LightRegisterLayout Counted(uint32_t count, uint32_t directional, uint32_t point, uint32_t max)
{
    Video::LightRegisterLayout l;
    l.kind = Video::LightRegisterLayout::Kind::Counted;
    l.count_register = count;
    l.directional_base = directional, l.directional_max = max;
    l.point_base = point, l.point_max = max;
    l.direction_to_light = true;
    // The constants give no reach; none was lit in the first level.
    l.point_radius = 1000.0f;
    return l;
}
Video::LightRegisterLayout WithAmbient(Video::LightRegisterLayout l, uint32_t ambient)
{
    l.ambient_register = ambient;
    return l;
}
// The executable's shaders have cAmbientLight c5 (the sun's share of the light is measured on
// their draws); the level shader has no ambient term in its vertex constants.
const Video::LightRegisterLayout kLayouts[] = {Counted(9, 10, 12, 1), WithAmbient(Counted(4, 6, 10, 2), 5)};
// No emissive source: the executable names cRadiantEmittance (82066270), but no shader of the
// title (executable or packages) declares it, and no other emissive constant was found.
constexpr Title kTitle{"Sneak King", kCode, 4, kTexts, 4, kLayouts, 2, nullptr, 0};
} // namespace

PPC_FUNC(sub_824678B8)
{
    Register(kTitle);
    __imp__sub_824678B8(ctx, base);
}

PPC_FUNC(sub_82467A78)
{
    Register(kTitle);
    __imp__sub_82467A78(ctx, base);
}

PPC_FUNC(sub_824E9040)
{
    Register(kTitle);
    __imp__sub_824E9040(ctx, base);
}

PPC_FUNC(sub_824E9478)
{
    Register(kTitle);
    __imp__sub_824E9478(ctx, base);
}
