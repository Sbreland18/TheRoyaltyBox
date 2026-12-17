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
#include "photo_mode.h"

#include <ppc_recomp_shared.h>

#include <algorithm>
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
    // Photo Mode: sub_821D00E0's camera r4 (view +8, projection +284), its object's
    // world-view r3, and the camera's inverse view at [+56]+32.
    {0x821D00F4, {0x7C9D2378, 0x7C7E1B78, 0x3BFD011C}, 3},
    {0x821D0370, {0x817D0038, 0x7FC4F378, 0x38610060, 0x38AB0020}, 4},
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
    {
        LOG_PATCH(INFO, "Scene camera: on (view %08X, projection %08X)", kView, kProjection);
        Port::Photo::SetWorldScale(0.0254f); // this world is in metres
    }
    g_gate.store(gate, std::memory_order_release);
    return gate == 1;
}

void ReadMatrix(uint32_t address, float (&m)[16])
{
    for (int i = 0; i < 16; ++i)
        m[i] = std::bit_cast<float>(GuestMemory::Read32(address + 4 * i));
}
void WriteMatrix(uint32_t address, const float* m, int count)
{
    for (int i = 0; i < count; ++i)
        GuestMemory::Write32(address + 4 * i, std::bit_cast<uint32_t>(m[i]));
}

void ReadFloats(uint32_t address, float* m, int count)
{
    for (int i = 0; i < count; ++i)
        m[i] = std::bit_cast<float>(GuestMemory::Read32(address + 4 * i));
}

// A 4x3 affine matrix (D3DX rows: three axes, then the translation) times another.
void Multiply43(const float* a, const float* b, float* out)
{
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c)
        {
            double sum = r == 3 ? double(b[9 + c]) : 0.0;
            for (int k = 0; k < 3; ++k)
                sum += double(a[r * 3 + k]) * double(b[k * 3 + c]);
            out[r * 3 + c] = float(sum);
        }
}

// A view's 4x3 inverse: the rotation's transpose, then -t * R^T.
void InverseView43(const float* v, float* out)
{
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            out[r * 3 + c] = v[c * 3 + r];
    for (int c = 0; c < 3; ++c)
        out[9 + c] = -(v[9] * out[c] + v[10] * out[3 + c] + v[11] * out[6 + c]);
}

// The race camera's view this frame as the title set it, for its reflection's plane.
float g_last_main[16] = {};
bool g_have_main = false;

// The free camera's view for the water reflection's view `v` (in place): the race camera's
// free view mirrored in the plane halfway between the two eyes, its right axis negated (the
// reflection's own make-up: its 3x3 keeps determinant +1).
bool MirrorFreeView(float (&v)[16], float* fov_scale)
{
    if (!g_have_main)
        return false;
    auto eye_y = [](const float* m) { return -(m[12] * m[4] + m[13] * m[5] + m[14] * m[6]); };
    const float plane = 0.5f * (eye_y(v) + eye_y(g_last_main));
    float f[16];
    std::copy(std::begin(g_last_main), std::end(g_last_main), std::begin(f));
    if (!Port::Photo::ResolveRowView(true, f, fov_scale))
        return false;
    float eye[3];
    for (int j = 0; j < 3; ++j)
        eye[j] = -(f[12] * f[j * 4 + 0] + f[13] * f[j * 4 + 1] + f[14] * f[j * 4 + 2]);
    eye[1] = 2.0f * plane - eye[1];
    for (int c = 0; c < 3; ++c)
    {
        float a[3] = {f[0 * 4 + c], -f[1 * 4 + c], f[2 * 4 + c]};
        if (c == 0)
            a[0] = -a[0], a[1] = -a[1], a[2] = -a[2];
        for (int k = 0; k < 3; ++k)
            v[k * 4 + c] = a[k];
        v[12 + c] = -(eye[0] * a[0] + eye[1] * a[1] + eye[2] * a[2]);
    }
    v[3] = v[7] = v[11] = 0.0f;
    v[15] = 1.0f;
    return true;
}

// Photo Mode's free camera for one sub_821D00E0 call. Its object's world-view (r3, a 4x3 the
// caller made with the camera's view) goes straight into a shader constant (c4, times the
// camera's projection): the level's draws take only that. The objects drawn through effects
// take SetView's copy, and their world is the world-view times the camera's inverse view. So
// for the call: the world-view becomes world * free view, and the camera's view, inverse view
// and projection the free camera's; all of it is put back once the call returns.
struct Swap
{
    uint32_t address;
    float saved[16];
    int count;
};

int FreeCamera(PPCContext& ctx, Swap (&swaps)[4])
{
    const uint32_t camera = ctx.r4.u32;
    const uint32_t world_view = ctx.r3.u32;
    // The camera's view is a 4x3 (three axes, then the translation); SetView widens it.
    float v43[12], v[16], p[16];
    ReadFloats(camera + 8, v43, 12);
    for (int r = 0; r < 4; ++r)
    {
        for (int c = 0; c < 3; ++c)
            v[r * 4 + c] = v43[r * 3 + c];
        v[r * 4 + 3] = r == 3 ? 1.0f : 0.0f;
    }
    ReadMatrix(camera + 284, p);
    float probe[16];
    std::copy(std::begin(v), std::end(v), std::begin(probe));
    float unused = 1.0f;
    if (!Port::Photo::Active())
    {
        Port::Photo::ResolveRowView(true, probe, &unused); // marks the camera as hooked
        return 0;
    }
    // Perspective only (_34 = 1, _44 = 0): the 2D overlay's orthographic projection is not it.
    if (std::fabs(p[11] - 1.0f) > 1e-3f || std::fabs(p[15]) > 1e-3f)
        return 0;
    const float det = v[0] * (v[5] * v[10] - v[6] * v[9]) - v[1] * (v[4] * v[10] - v[6] * v[8]) + v[2] * (v[4] * v[9] - v[5] * v[8]);
    if (!(det > 0.0f))
        return 0;
    const uint32_t inverse_at = GuestMemory::Read32(camera + 56);
    if (inverse_at == 0)
        return 0;
    // This world's y points down: the race camera's up axis is (0, -1, 0), the water
    // reflection's (0, +1, 0).
    const bool reflection = v[5] > 0.0f;
    if (!reflection)
    {
        std::copy(std::begin(v), std::end(v), std::begin(g_last_main));
        g_have_main = true;
    }
    float free_view[16];
    std::copy(std::begin(v), std::end(v), std::begin(free_view));
    float fov_scale = 1.0f;
    if (!(reflection ? MirrorFreeView(free_view, &fov_scale) : Port::Photo::ResolveRowView(true, free_view, &fov_scale)))
        return 0;
    float inverse[12], m[12], world[12], free43[12], free_inverse[12], new_m[12];
    ReadFloats(inverse_at + 32, inverse, 12);
    ReadFloats(world_view, m, 12);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c)
            free43[r * 3 + c] = free_view[r * 4 + c];
    Multiply43(m, inverse, world);
    Multiply43(world, free43, new_m);
    InverseView43(free43, free_inverse);
    int n = 0;
    auto put = [&](uint32_t address, const float* value, int count) {
        swaps[n].address = address;
        swaps[n].count = count;
        ReadFloats(address, swaps[n].saved, count);
        WriteMatrix(address, value, count);
        ++n;
    };
    put(world_view, new_m, 12);
    put(camera + 8, free43, 12);
    put(inverse_at + 32, free_inverse, 12);
    if (fov_scale != 1.0f && fov_scale > 0.0f)
    {
        p[0] /= fov_scale;
        p[5] /= fov_scale;
        put(camera + 284, p, 16);
    }
    return n;
}
} // namespace

PPC_FUNC(sub_821D00E0)
{
    if (!GateOpen())
    {
        __imp__sub_821D00E0(ctx, base);
        return;
    }
    Swap swaps[4];
    const int swapped = FreeCamera(ctx, swaps);
    __imp__sub_821D00E0(ctx, base);
    for (int i = swapped - 1; i >= 0; --i)
        WriteMatrix(swaps[i].address, swaps[i].saved, swaps[i].count);
    // SetView's copy (below) keeps the free camera's view: the renderer's scene camera follows.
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
