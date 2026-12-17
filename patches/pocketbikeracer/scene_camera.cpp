// Pocketbike Racer: the scene camera for the renderer (Video::SetSceneCamera; CLAUDE.md §8:
// upscalers, frame generation, motion vectors). The renderer jitters the scene's draws itself
// (CommandProcessor, while an upscaler is on) and finds where the HUD starts on its own
// (element_masks.h), so the game only has to say which view and projection draw the scene.
//
// The engine keeps the D3D-style transforms in one block at 0x825FBB58 (world +720, view +400,
// projection +208, view*projection +272) and hands them to every effect from there
// (sub_821AC5B8: matView, matProjection, matViewProjection). One function sets view and
// projection for a camera before its objects are drawn, sub_821D00E0(offset r3, camera r4):
//      821D0384  38610060  addi r3,r1,96
//      821D0388  4BFDB981  bl 0x821abd08          SetWorld
//      821D038C  387D0008  addi r3,r29,8          the camera's view matrix
//      821D0390  4BFDB9A1  bl 0x821abd30          SetView: copies it to 0x825FBCE8
//      821D0394  7FE3FB78  mr r3,r31              its projection
//      821D0398  4BFDB9C1  bl 0x821abd58          SetProjection: copies it to 0x825FBC28
//    SetView       821ABD30  3D608260 39400000 396BBCE8 7C641B78  lis/li/addi r11,-17176/mr
//    SetProjection 821ABD58  3D608260 39400000 396BBC28 7C641B78  lis/li/addi r11,-17368/mr
//
// Measured in a race (a probe, round 53), per frame: first the water reflection's camera (a
// mirrored view: translation x and y negated, its 3x3 has determinant -1), then the race
// camera for the scene's objects (about 400-900 calls), then that same camera object with an
// orthographic projection (2/640, 2/480) for the 2D overlay. So the scene camera is the last
// perspective call (projection _34 = 1) whose view is not mirrored; each such call replaces
// the frame's camera, and the renderer reads it at the frame's first scene draw, which follows
// the call that set up its object.
//
// Conventions: D3DX row vectors, clip = v * View * Projection. Video::SceneCamera wants
// row-major matrices acting on column vectors, so world_to_clip = (View * Projection)^T and
// view_to_clip = Projection^T (row 2 = (0, 0, f/(f-n), -n f/(f-n)): near 0.1 here).
//
// Hash gate: the words above are compared once; on any difference no camera is set (no
// upscaler jitter, no motion vectors: the picture as before) and a LOG_PATCH warning is written.

#include "guest_memory.h"
#include "kernel_video.h"
#include "log.h"

#include <ppc_recomp_shared.h>

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

extern "C" void __imp__sub_821D00E0(PPCContext& ctx, uint8_t* base);

namespace
{
constexpr uint32_t kView = 0x825FBCE8;
constexpr uint32_t kProjection = 0x825FBC28;

struct CodeWords
{
    uint32_t address;
    uint32_t words[6];
    uint32_t count;
};

constexpr CodeWords kExpected[] = {
    {0x821D0384, {0x38610060, 0x4BFDB981, 0x387D0008, 0x4BFDB9A1, 0x7FE3FB78, 0x4BFDB9C1}, 6},
    {0x821ABD30, {0x3D608260, 0x39400000, 0x396BBCE8, 0x7C641B78}, 4},
    {0x821ABD58, {0x3D608260, 0x39400000, 0x396BBC28, 0x7C641B78}, 4},
};

std::atomic<int> g_gate{-1}; // -1 unchecked, 0 off, 1 on

bool GateOpen()
{
    int gate = g_gate.load(std::memory_order_acquire);
    if (gate >= 0)
        return gate == 1;
    gate = 1;
    for (const CodeWords& c : kExpected)
        for (uint32_t i = 0; i < c.count && gate == 1; ++i)
        {
            const uint32_t word = GuestMemory::Read32(c.address + 4 * i);
            if (word != c.words[i])
            {
                LOG_PATCH(WARN, "Scene camera: code at %08X is %08X, expected %08X; no scene camera is set", c.address + 4 * i,
                          word, c.words[i]);
                gate = 0;
            }
        }
    if (gate == 1)
        LOG_PATCH(INFO, "Scene camera: on (view %08X, projection %08X)", kView, kProjection);
    g_gate.store(gate, std::memory_order_release);
    return gate == 1;
}

void ReadMatrix(uint32_t address, float (&m)[16])
{
    for (int i = 0; i < 16; ++i)
        m[i] = std::bit_cast<float>(GuestMemory::Read32(address + 4 * i));
}
} // namespace

PPC_FUNC(sub_821D00E0)
{
    __imp__sub_821D00E0(ctx, base);
    if (!GateOpen())
        return;
    float v[16], p[16];
    ReadMatrix(kView, v);
    ReadMatrix(kProjection, p);
    // Perspective only (_34 = 1, _44 = 0): the 2D overlay's orthographic projection is not it.
    if (std::fabs(p[11] - 1.0f) > 1e-3f || std::fabs(p[15]) > 1e-3f)
        return;
    // The water reflection's camera is the scene's mirrored: its 3x3 has determinant -1.
    const float det = v[0] * (v[5] * v[10] - v[6] * v[9]) - v[1] * (v[4] * v[10] - v[6] * v[8]) + v[2] * (v[4] * v[9] - v[5] * v[8]);
    if (!(det > 0.0f))
        return;
    Video::SceneCamera camera;
    // (View * Projection)^T: element (r, c) is row c of View times column r of Projection.
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
        {
            double sum = 0;
            for (int k = 0; k < 4; ++k)
                sum += double(v[c * 4 + k]) * double(p[k * 4 + r]);
            camera.world_to_clip[r * 4 + c] = float(sum);
            camera.view_to_clip[r * 4 + c] = p[c * 4 + r];
        }
    // The eye: the view maps it to the origin, eye * R + t = 0, so eye = -t * R^T.
    for (int j = 0; j < 3; ++j)
        camera.eye[j] = -(v[12] * v[j * 4 + 0] + v[13] * v[j * 4 + 1] + v[14] * v[j * 4 + 2]);
    Video::SetSceneCamera(Video::SwapsIssued() + 1, camera);
}
