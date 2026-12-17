#include "engine_scene_lights.h"

#include "guest_memory.h"
#include "log.h"

#include <atomic>
#include <cstring>

namespace BKPatches::EngineSceneLights
{
namespace
{
std::atomic<int> g_gate{-1}; // -1 unchecked, 0 off, 1 on (one title per process)

uint8_t ReadByte(uint32_t address)
{
    const uint16_t v = GuestMemory::Read16(address & ~1u); // big-endian: the even byte is the high one
    return uint8_t((address & 1u) != 0 ? v & 0xFF : v >> 8);
}

bool GateOpen(const Title& title)
{
    for (uint32_t c = 0; c < title.code_count; ++c)
        for (uint32_t i = 0; i < title.code[c].count; ++i)
        {
            const uint32_t address = title.code[c].address + 4 * i, word = GuestMemory::Read32(address);
            if (word != title.code[c].words[i])
            {
                LOG_PATCH(WARN, "Scene lights (%s): code at %08X is %08X, expected %08X; no lights for ray tracing", title.name, address,
                          word, title.code[c].words[i]);
                return false;
            }
        }
    for (uint32_t t = 0; t < title.text_count; ++t)
    {
        const size_t n = std::strlen(title.texts[t].text) + 1;
        for (size_t i = 0; i < n; ++i)
            if (ReadByte(title.texts[t].address + uint32_t(i)) != uint8_t(title.texts[t].text[i]))
            {
                LOG_PATCH(WARN, "Scene lights (%s): \"%s\" is not at %08X; no lights for ray tracing", title.name, title.texts[t].text,
                          title.texts[t].address);
                return false;
            }
    }
    return true;
}
} // namespace

void Register(const Title& title)
{
    int expected = -1;
    if (g_gate.load(std::memory_order_acquire) != -1)
        return;
    const int gate = GateOpen(title) ? 1 : 0;
    if (!g_gate.compare_exchange_strong(expected, gate))
        return;
    if (gate == 0)
        return;
    Video::SetLightRegisterLayouts(std::vector<Video::LightRegisterLayout>(title.layouts, title.layouts + title.layout_count));
    if (title.emissive_count != 0)
        Video::SetEmissiveSources(std::vector<Video::EmissiveSource>(title.emissive, title.emissive + title.emissive_count));
    LOG_PATCH(INFO, "Scene lights (%s): %u register layouts (cNoofLights / dirLights / pointLights)%s for ray tracing", title.name,
              title.layout_count, title.emissive_count != 0 ? ", emissive from the pixel shaders' cRadiantEmittance" : "");
}
} // namespace BKPatches::EngineSceneLights
