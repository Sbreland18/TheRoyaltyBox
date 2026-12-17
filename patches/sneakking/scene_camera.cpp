// The scene camera (Video::SetSceneCamera): for the scene buffers, upscalers and frame generation.
// The engine and the rule are in patches/blitzware_common/engine_scene_camera.h.
//
// sub_82093408 is the view setter: it builds the view at block+288 from the camera's axes and position
// and marks view * projection dirty. Its first instructions (the hash gate) load the block:
//   82093408: mflr r12 / stw r12,-8(r1) / stwu r1,-96(r1) / lis r11,-32156 / addi r11,r11,14448
//   (block 82643870)
// sub_820932D8 recomputes view * projection (block+352) from block+288 and *(block+864):
//   820932D8: ... addi r5,r6,288 / lwz r4,864(r6) / addi r3,r6,352 / bl (multiply)

#include "../blitzware_common/engine_scene_camera.h"

#include <ppc_recomp_shared.h>

extern "C" void __imp__sub_82093408(PPCContext& ctx, uint8_t* base);

namespace
{
using namespace BKPatches::EngineSceneCamera;

constexpr CodeWords kExpected[] = {
    {0x82093408, {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x3D608264, 0x396B3870, 0x38EB0010, 0x386B0120}, 7},
    {0x820932D8, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0, 0x3FE08267, 0x817FE964, 0x556B00C6, 0x2F0B0000, 0x3D608264, 0x38CB3870, 0x419A0020, 0x38A60120, 0x80860360, 0x38660160, 0x483CB8B9, 0x817FE964}, 16},
};
constexpr Title kTitle{"Sneak King", 0x82643870, kExpected, sizeof(kExpected) / sizeof(kExpected[0])};
} // namespace

PPC_FUNC(sub_82093408)
{
    __imp__sub_82093408(ctx, base);
    AfterViewSet(kTitle);
}
