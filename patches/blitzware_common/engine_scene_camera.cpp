#include "engine_scene_camera.h"

#include "guest_memory.h"
#include "kernel_video.h"
#include "log.h"
#include "port_config.h"

#include <atomic>
#include <bit>
#include <cmath>

namespace BKPatches::EngineSceneCamera
{
namespace
{
constexpr uint32_t kView = 288;          // block offsets (engine_scene_camera.h)
constexpr uint32_t kProjectionPtr = 864;
constexpr uint32_t kViewportWidth = 192, kViewportHeight = 196;

std::atomic<int> g_gate{-1}; // -1 unchecked, 0 off, 1 on (one title per process)

bool GateOpen(const Title& title)
{
    int gate = g_gate.load(std::memory_order_acquire);
    if (gate >= 0)
        return gate == 1;
    gate = 1;
    for (uint32_t c = 0; c < title.expected_count && gate == 1; ++c)
    {
        const CodeWords& code = title.expected[c];
        for (uint32_t i = 0; i < code.count; ++i)
        {
            const uint32_t word = GuestMemory::Read32(code.address + 4 * i);
            if (word != code.words[i])
            {
                LOG_PATCH(WARN, "Scene camera (%s): code at %08X is %08X, expected %08X; no scene camera is set", title.name,
                          code.address + 4 * i, word, code.words[i]);
                gate = 0;
                break;
            }
        }
    }
    if (gate == 1)
        LOG_PATCH(INFO, "Scene camera (%s): on (render block %08X: view +%u, projection *(+%u))", title.name, title.block, kView,
                  kProjectionPtr);
    g_gate.store(gate, std::memory_order_release);
    return gate == 1;
}

float ReadFloat(uint32_t address)
{
    return std::bit_cast<float>(GuestMemory::Read32(address));
}
} // namespace

void AfterViewSet(const Title& title)
{
    if (!GateOpen(title))
        return;
    // The scene's pass: the viewport is the whole screen.
    const Port::Config& config = Port::Config::Get();
    if (ReadFloat(title.block + kViewportWidth) != float(config.render_width) ||
        ReadFloat(title.block + kViewportHeight) != float(config.render_height))
        return;
    const uint32_t projection = GuestMemory::Read32(title.block + kProjectionPtr);
    if (projection < 0x82000000u || projection >= 0x90000000u)
        return;
    float v[16], p[16];
    for (int i = 0; i < 16; ++i)
    {
        v[i] = ReadFloat(title.block + kView + 4 * i);
        p[i] = ReadFloat(projection + 4 * i);
    }
    // Perspective only (_34 = 1, _44 = 0).
    if (std::fabs(p[11] - 1.0f) > 1e-3f || std::fabs(p[15]) > 1e-3f)
        return;
    // Not a mirrored view (a reflection's).
    const float det = v[0] * (v[5] * v[10] - v[6] * v[9]) - v[1] * (v[4] * v[10] - v[6] * v[8]) + v[2] * (v[4] * v[9] - v[5] * v[8]);
    if (!(det > 0.0f))
        return;
    // Row vectors (clip = v * View * Projection); Video::SceneCamera is row-major on column
    // vectors: world_to_clip = (View * Projection)^T, view_to_clip = Projection^T.
    Video::SceneCamera camera;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
        {
            double sum = 0;
            for (int k = 0; k < 4; ++k)
                sum += double(v[c * 4 + k]) * double(p[k * 4 + r]);
            camera.world_to_clip[r * 4 + c] = float(sum);
            camera.view_to_clip[r * 4 + c] = p[c * 4 + r];
        }
    // The eye: eye * R + t = 0, so eye = -t * R^T (R orthonormal).
    for (int j = 0; j < 3; ++j)
        camera.eye[j] = -(v[12] * v[j * 4 + 0] + v[13] * v[j * 4 + 1] + v[14] * v[j * 4 + 2]);
    Video::SetSceneCamera(Video::SwapsIssued() + 1, camera);
}
} // namespace BKPatches::EngineSceneCamera
