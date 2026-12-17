// The lights for ray tracing (Video::SetLightRegisterLayouts): where the vertex-lit draws keep
// their lights. The engine and the rule are in patches/blitzware_common/engine_scene_lights.h.
//
// The effect setup functions look the light parameters up by name. sub_824985E8 (and its twins
// sub_824987A8, sub_82519568, sub_825199A0) load the names:
//   lis r11,-32248 / addi r30,r11,-4104   "dirLights"   at 8207EFF8 -> handle +28
//   addi r29,r11,-4092                   "pointLights" at 8207F004 -> +32
//   addi r28,r11,-4080                   "spotLights"  at 8207F010 -> +36
//   addi r5,r11,-4068                    "cNoofLights" at 8207F01C -> +40
// and call the effect's GetParameterByName (lwz r11,36(r11) / bctrl). The registers, from the
// shaders' constant tables: in the level packages (w_HockeyLevel.xen, w_KeepAway.xen, ... 29
// shaders) cNoofLights c9, dirLights c10 (4 registers: 2 lights), pointLights c14 (6: 2
// lights), spotLights c20 (6); in the executable's two vertex-lit shaders cNoofLights c4,
// dirLights c6, pointLights c10 (or c188). Measured in a match (The Deep): every vertex-lit
// draw has cNoofLights (1, 2, 0, 0); 1 directional light and 4 point lights in the frame.
// Spot lights (no draw has one) are not read: their slot layout is not known.
//
// Emissive surfaces: the level packages' "radiant emittance" materials (ma_radiantemittance_
// glow, ma_lightmapspecularradiantemittance_lightbox / _stallhighbloom, ma_specularnormals
// radiantemittance_metalwithlightspuckonly, ma_skinnedspecularradiantemittance_rides..., ma_
// alpharadiantemittance_stars, _moon, ...: 58 pixel shaders) have a float4 cRadiantEmittance
// (c4 or c8, by shader) and a radiantEmittanceMap sampler; the effect sets the constant from
// the material. The renderer finds the register in each pixel shader's constant table.

#include "../blitzware_common/engine_scene_lights.h"

#include <ppc_recomp_shared.h>

extern "C" void __imp__sub_824985E8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_824987A8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_82519568(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_825199A0(PPCContext& ctx, uint8_t* base);

namespace
{
using namespace BKPatches::EngineSceneLights;

constexpr CodeWords kCode[] = {
    {0x824985E8, {0x7D8802A6, 0x4BF5821D, 0x9421FF80, 0x39000000, 0x38E00000, 0x38C00000, 0x38A00000, 0x4BC93855, 0x7C7F1B78, 0x2B1F0000, 0x409A0010, 0x38600000}, 12},
    {0x824987A8, {0x7D8802A6, 0x4BF5805D, 0x9421FF80, 0x39000000, 0x38E00000, 0x38C00000, 0x38A00000, 0x4BC93695, 0x7C7F1B78, 0x2B1F0000, 0x409A0010, 0x38600000}, 12},
    {0x82519568, {0x7D8802A6, 0x4BED7295, 0x9421FF40, 0x3D608207, 0x7C9E2378, 0x3BAB0B68, 0x7C7B1B78, 0x7CBA2B78, 0x38C02002, 0x38A00000, 0x7FA4EB78, 0x387E0031}, 12},
    {0x825199A0, {0x7D8802A6, 0x4BED6E61, 0x9421FF80, 0x3D608207, 0x7C9E2378, 0x3B8B0B68, 0x7C7D1B78, 0x38C02002, 0x38A00000, 0x7F84E378, 0x387E0031, 0x4BC13915}, 12},
};
constexpr Text kTexts[] = {
    {0x8207EFF8, "dirLights"}, {0x8207F004, "pointLights"}, {0x8207F010, "spotLights"}, {0x8207F01C, "cNoofLights"},
};

Video::LightRegisterLayout Counted(uint32_t count, uint32_t directional, uint32_t point)
{
    Video::LightRegisterLayout l;
    l.kind = Video::LightRegisterLayout::Kind::Counted;
    l.count_register = count;
    l.directional_base = directional, l.directional_max = 2;
    l.point_base = point, l.point_max = 2;
    l.direction_to_light = true;
    // The constants give no reach (the third register is 0); an arena is about 7000 units across.
    l.point_radius = 2500.0f;
    return l;
}
Video::LightRegisterLayout WithAmbient(Video::LightRegisterLayout l, uint32_t ambient)
{
    l.ambient_register = ambient;
    return l;
}
// The executable's shaders have cAmbientLight c5 (the sun's share of the light is measured on
// their draws); the level shaders have no ambient term in their vertex constants.
const Video::LightRegisterLayout kLayouts[] = {Counted(9, 10, 14), WithAmbient(Counted(4, 6, 10), 5)};
const Video::EmissiveSource kEmissive[] = {{true, 0, "cRadiantEmittance", 1.0f}};
constexpr Title kTitle{"Big Bumpin'", kCode, 4, kTexts, 4, kLayouts, 2, kEmissive, 1};
} // namespace

PPC_FUNC(sub_824985E8)
{
    Register(kTitle);
    __imp__sub_824985E8(ctx, base);
}

PPC_FUNC(sub_824987A8)
{
    Register(kTitle);
    __imp__sub_824987A8(ctx, base);
}

PPC_FUNC(sub_82519568)
{
    Register(kTitle);
    __imp__sub_82519568(ctx, base);
}

PPC_FUNC(sub_825199A0)
{
    Register(kTitle);
    __imp__sub_825199A0(ctx, base);
}
