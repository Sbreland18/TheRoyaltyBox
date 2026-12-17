// Widescreen helpers for the Big Bumpin' / Sneak King engine (see engine_widescreen.h).
#include "engine_widescreen.h"

#include "guest_memory.h"
#include "log.h"
#include "port_config.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace BKPatches::EngineWidescreen
{
    uint32_t Width() { return Port::Config::Get().render_width; }
    uint32_t Height() { return Port::Config::Get().render_height; }
    bool Wide() { return Width() != 1280 || Height() != 720; }

    uint32_t Load32(const uint8_t* base, uint32_t address)
    {
        uint32_t v;
        std::memcpy(&v, base + address, 4);
        return _byteswap_ulong(v);
    }

    void Store32(uint8_t* base, uint32_t address, uint32_t value)
    {
        value = _byteswap_ulong(value);
        std::memcpy(base + address, &value, 4);
    }

    float LoadFloat(const uint8_t* base, uint32_t address)
    {
        const uint32_t v = Load32(base, address);
        float f;
        std::memcpy(&f, &v, 4);
        return f;
    }

    void StoreFloat(uint8_t* base, uint32_t address, float value)
    {
        uint32_t v;
        std::memcpy(&v, &value, 4);
        Store32(base, address, v);
    }

    uint32_t MakeTilingTable(uint32_t width, uint32_t height, uint32_t samples)
    {
        // 10 MiB of eDRAM; leave room for the tile padding of the width (80-sample tiles).
        constexpr uint64_t kBudget = 9'000'000;
        const uint64_t line = uint64_t(width) * samples * 8;
        uint32_t band = uint32_t(std::min<uint64_t>(height, kBudget / line)) / 32 * 32;
        band = std::max<uint32_t>(band, 32);
        std::vector<uint32_t> words;
        for (uint32_t y = 0; y < height; y += band)
            words.insert(words.end(), {0u, y, width, std::min(height, y + band)});
        words.insert(words.end(), 4, 0xFFFFFFFFu);
        const uint32_t table = GuestMemory::Alloc(uint32_t(words.size() * 4), 16);
        if (table == 0)
            return 0;
        for (size_t i = 0; i < words.size(); ++i)
            GuestMemory::Write32(table + uint32_t(i * 4), words[i]);
        LOG_PATCH(INFO, "Widescreen: tiling table at %08X for %ux%u, %u samples: %zu bands of %u lines", table, width,
                  height, samples, words.size() / 4 - 1, band);
        return table;
    }

    void UiBox(uint32_t& width, uint32_t& height)
    {
        const uint32_t w = Width(), h = Height();
        if (uint64_t(w) * 9 >= uint64_t(h) * 16)
            width = h * 16 / 9, height = h;
        else
            width = w, height = w * 9 / 16;
    }

    UiScope::UiScope(uint8_t* base, uint32_t engine_pointer) : m_base(base)
    {
        if (!Wide())
            return;
        m_object = Load32(base, engine_pointer);
        if (m_object == 0)
            return;
        m_width = Load32(base, m_object + 92);
        m_height = Load32(base, m_object + 96);
        uint32_t w, h;
        UiBox(w, h);
        Store32(base, m_object + 92, w);
        Store32(base, m_object + 96, h);
    }

    UiScope::~UiScope()
    {
        if (m_object == 0)
            return;
        Store32(m_base, m_object + 92, m_width);
        Store32(m_base, m_object + 96, m_height);
    }

    FovScope::FovScope(uint8_t* base, uint32_t aspect_address) : m_base(base)
    {
        constexpr float kWidest = 16.0f / 9.0f;
        const float aspect = LoadFloat(base, aspect_address);
        if (!(aspect > kWidest))
            return;
        m_address = aspect_address;
        m_aspect = aspect;
        StoreFloat(base, aspect_address, kWidest);
    }

    FovScope::~FovScope()
    {
        if (m_address != 0)
            StoreFloat(m_base, m_address, m_aspect);
    }
}
