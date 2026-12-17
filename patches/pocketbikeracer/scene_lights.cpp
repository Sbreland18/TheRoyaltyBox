// The lights for ray tracing (Video::SetLightRegisterLayouts; docs/phase5-lights.md).
//
// This title builds its shaders at run time from HLSL text. sub_821E74A8 writes the constant
// declarations, one sub_821E6EB0 (a printf into the shader text) per register:
//   821E75A8: lis r11,-32255 / li r6,11 / addi r5,r11,-8704 ... "global_ambient : register(c%d);"
//   821E75C0: lis r11,-32255 / li r6,22 / addi r5,r11,-8752 ... "light0_colour : register(c%d);"
//   then light0_pos c23, light0_attenuation c24, light1_* c25-c27, light2_* c28-c30,
//   821E76C8: lis r11,-32255 / li r6,33 / addi r5,r11,-9280 ... "light3_attenuation : register(c%d);"
// The generated vertex shaders light with
//   NdotL = dot(light%d_pos.xyz, -unpacked_normal.xyz)
// so the lights are in the object's space (unpacked_normal is the vertex's own normal), and
// for a directional light (w 0) light%d_pos is the direction the light travels. A slot with a
// zero colour is unused. The object's transform to the screen is declared with them:
//   821E77D4: lis r11,-32255 / li r6,4 / addi r5,r11,-9732 ... "model_screen_matrix : register(c%d);"
// a float4x4 (c4-c7, one register per column: clip = dot(object, c4 + i)), used as
//   Out.position = mul(vector_source, model_screen_matrix);
// The renderer takes each light through it and the scene camera's inverse to world space.
// Measured in a race: every draw has 3 directional lights of one colour (0.38, 0.22, 0.13);
// in object space their directions differ per object (each bike, prop and road piece is
// turned), in world space they are the same three.
//
// Emissive surfaces: the material's emitted light is declared with them,
//   821E7530: lis r11,-32255 / li r6,15 / addi r5,r11,-8416 ... "material_emissive : register(c%d);"
// and the generated vertex shaders start their lighting from it:
//   total_diffuse.xyzw = material_emissive.xyzw;
// Measured in a race: a third of the draws have one, nearly all grey (0.13, 0.19, 0.25, 0.38
// or 0.5, w 0.5): the materials' own ambient, not light. Only a full one (1.0: 8 draws of the
// 300 sampled) is taken as emissive.

#include "kernel_video.h"
#include "guest_memory.h"
#include "log.h"

#include <ppc_recomp_shared.h>

#include <atomic>

extern "C" void __imp__sub_821E74A8(PPCContext& ctx, uint8_t* base);

namespace
{
struct CodeWords
{
    uint32_t address;
    uint32_t words[12];
    uint32_t count;
};
constexpr CodeWords kCode[] = {
    {0x821E74A8, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0, 0x3D608201, 0x38C00000, 0x38ABE010, 0x38801000, 0x7C7F1B78, 0x4BFFF9E5, 0x3D608201, 0x38C00001}, 12},
    {0x821E75A8, {0x3D608201, 0x38C0000B, 0x38ABDE00, 0x38801000}, 4},
    {0x821E75C0, {0x3D608201, 0x38C00016, 0x38ABDDD0, 0x38801000}, 4},
    {0x821E76C8, {0x3D608201, 0x38C00021, 0x38ABDBC0, 0x38801000}, 4},
    {0x821E77D4, {0x3D608201, 0x38C00004, 0x38ABD9FC, 0x38801000}, 4}, // model_screen_matrix c4
    {0x821E7530, {0x3D608201, 0x38C0000F, 0x38ABDF20, 0x38801000}, 4}, // material_emissive c15
};

constexpr uint32_t kSlotBase = 22, kSlots = 4, kModelScreen = 4, kMaterialEmissive = 15, kGlobalAmbient = 11;

std::atomic<int> g_gate{-1};

void Register()
{
    int expected = -1;
    if (g_gate.load(std::memory_order_acquire) != -1)
        return;
    int gate = 1;
    for (const CodeWords& c : kCode)
        for (uint32_t i = 0; i < c.count && gate == 1; ++i)
            if (const uint32_t word = GuestMemory::Read32(c.address + 4 * i); word != c.words[i])
            {
                LOG_PATCH(WARN, "Scene lights: code at %08X is %08X, expected %08X; no lights for ray tracing", c.address + 4 * i, word,
                          c.words[i]);
                gate = 0;
            }
    if (!g_gate.compare_exchange_strong(expected, gate) || gate == 0)
        return;
    Video::LightRegisterLayout l;
    l.kind = Video::LightRegisterLayout::Kind::Slots;
    l.slot_base = kSlotBase;
    l.slot_count = kSlots;
    l.direction_to_light = false; // light%d_pos is the travel direction (NdotL with -normal)
    // Point slots (w 1) are not taken: in a race the only ones are on a few draws near the
    // start line, with the sun's colour and positions a few units from the world origin (not
    // lamps: to be looked at).
    l.point_radius = 0.0f;
    l.object_to_clip_base = kModelScreen;
    l.ambient_register = kGlobalAmbient; // the sun's (moon's) share of the light is measured
    Video::SetLightRegisterLayouts({l});
    Video::EmissiveSource e;
    e.vertex_register = kMaterialEmissive;
    e.min_level = 0.95f;
    Video::SetEmissiveSources({e});
    LOG_PATCH(INFO, "Scene lights: light0-3 colour / pos / attenuation at c%u-c%u (object space, model_screen_matrix c%u), "
              "material_emissive c%u, for ray tracing", kSlotBase, kSlotBase + 3 * kSlots - 1, kModelScreen, kMaterialEmissive);
}
} // namespace

PPC_FUNC(sub_821E74A8)
{
    Register();
    __imp__sub_821E74A8(ctx, base);
}
