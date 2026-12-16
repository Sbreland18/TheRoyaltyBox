// Host-side helpers for the XMA decoder register hooks (patches/<game>/xma_apu.cpp). No guest
// addresses here: each title's file names its own functions and quotes its own instructions.
//
// Why the writes are replayed rather than read back. A title's writer loops over the contexts
// of one voice and stores each one's bit with `stwbrx` to the register word of its group:
// on the console each store is a separate register write, but in guest memory a later store to
// the same word replaces an earlier one's bit, so after the function returns the word holds the
// last context's bit only. The words are therefore zeroed (a nonzero word shows the loop ran),
// and every context the loop wrote is written again from the voice table it read.
#pragma once

#include "xma_apu.h"

#include <cstdint>
#include <cstdlib> // _byteswap_* (MSVC CRT; host_compat.h elsewhere)
#include <cstring>
#include <map>
#include <vector>

namespace BKPatches::XmaRegisters
{
    constexpr uint32_t kContext0Kick = 0x650, kContext0Lock = 0x690, kContext0Clear = 0x6A0;
    constexpr uint32_t kGroupCount = 10; // 320 contexts, 32 per register

    // The voice table each writer is passed in r3, as the titles' code reads it: count at +0,
    // voice array pointer at +8, 96-byte entries, the context pointer at +64 of an entry and its
    // context index (a halfword) at +80.
    constexpr uint32_t kCount = 0, kVoices = 8, kStride = 96, kEntryContext = 64, kEntryIndex = 80;

    inline uint32_t Load32(const uint8_t* base, uint32_t addr)
    {
        uint32_t v;
        std::memcpy(&v, base + addr, 4);
        return _byteswap_ulong(v);
    }

    inline uint16_t Load16(const uint8_t* base, uint32_t addr)
    {
        uint16_t v;
        std::memcpy(&v, base + addr, 2);
        return _byteswap_ushort(v);
    }

    // Zeroes the words the title stored to one register group; true if any was nonzero.
    inline bool DiscardGroup(uint8_t* base, uint32_t first_reg)
    {
        bool written = false;
        for (uint32_t i = 0; i < kGroupCount; ++i)
        {
            auto* word = base + Kernel::XmaRegisterAddress(first_reg + i);
            uint32_t v;
            std::memcpy(&v, word, 4);
            if (v != 0)
            {
                written = true;
                std::memset(word, 0, 4);
            }
        }
        return written;
    }

    inline uint32_t VoiceCount(const uint8_t* base, uint32_t table)
    {
        return Load32(base, table + kCount);
    }

    inline uint32_t VoiceEntry(const uint8_t* base, uint32_t table, uint32_t i)
    {
        return Load32(base, table + kVoices) + i * kStride;
    }

    // Context pointers of every voice (0 where none is created yet).
    inline std::vector<uint32_t> VoiceContexts(const uint8_t* base, uint32_t table)
    {
        std::vector<uint32_t> out(VoiceCount(base, table));
        for (uint32_t i = 0; i < out.size(); ++i)
            out[i] = Load32(base, VoiceEntry(base, table, i) + kEntryContext);
        return out;
    }

    // One register write per group word for the contexts of the voices `use` selects (all
    // when it is empty), as the title's loop wrote them one at a time.
    inline void WriteVoices(const uint8_t* base, uint32_t table, uint32_t first_reg,
                            const std::vector<bool>& use = {})
    {
        std::map<uint32_t, uint32_t> masks;
        const uint32_t count = VoiceCount(base, table);
        for (uint32_t i = 0; i < count; ++i)
        {
            if (!use.empty() && (i >= use.size() || !use[i]))
                continue;
            const uint32_t index = Load16(base, VoiceEntry(base, table, i) + kEntryIndex);
            if (index / 32 < kGroupCount)
                masks[first_reg + index / 32] |= 1u << (index % 32);
        }
        for (const auto& [reg, mask] : masks)
            Kernel::XmaRegisterWrite(reg, mask);
    }
}
