// Sneak King: a PC SETTINGS row in the Help & Options menu (CLAUDE.md §0.2.10; graphics.ini
// PcSettingsInOptions). Selecting it opens the port's PC Settings (runtime/kernel/pc_settings.h);
// closing it leaves the cursor on the row.
//
// The menu is data: d:\Packages\L_KingMe_fetm.xen (692224 bytes), the same tagged stream as the
// other Blitz titles' packages (01 b, 05 u32, 06 float, 07 text, big-endian). Its page
// 4-OptionsMenu (MenuOptionsPage) has the rows (refpoint, class MenuOption, one stringoverlay
// child each; offsets in the disc file):
//     0x089E3 4-1-HowToPlay       HOW TO PLAY     text y  36.47 @ 0x08B74
//     0x08C7E 4-2-Controls        (hidden)        text y 300    @ 0x08E2C, key FE_Controls @ 0x08F1E
//     0x08F35 4-3-AudioOptions    AUDIO OPTIONS   text y  -2.35 @ 0x090EB
//     0x091F8 4-4-DisplayOptions  GAME SETTINGS   text y -42.35 @ 0x093B2
//     0x096D1 4-5-Credits         CREDITS         text y -82.35 @ 0x0985E
// A MenuOption holds action lists: on select, on Up, on Down, each action a class hash and its
// parameters; navigation is SetMenuFocusItem (EBF39ABC) naming the next row, a page change is
// SelectMenuPage (BE3169CE) naming the page. Names hash as the CRC-32 (MSB first, polynomial
// 04C11DB7, no inversions) of the lower-case name. 4-2-Controls is a row the Xbox 360 build keeps
// off screen and out of the Up / Down chain (its select opens 5-Controls).
//     0x08CB4  05 BE3169CE  Controls' select action: SelectMenuPage
//     0x08CCE  05 51D8C281  its parameter: the page 5-Controls
//     0x08CEF  05 6B92708A  Controls' Up: 4-1-HowToPlay
//     0x08D10  05 E563C66D  Controls' Down: 4-3-AudioOptions
//     0x09290  05 6A67CAAC  GAME SETTINGS' Down: 4-5-Credits
//     0x09741  05 40E0C662  CREDITS' Up: 4-4-DisplayOptions
// SelectMenuPage's execute is sub_8253F660 (the action object in r3: the page's name hash at +44,
// the page node, looked up on first use, at +48):
//     8253F660  7D8802A6 4BB83389 9421FF90 3FA08267 7C7F1B78 83DDE36C
// The game finds a text key by hash in its strings table, sub_820BB188 (records: +4 text,
// +8 length, +16 hash), as Big Bumpin' does:
//     820BB188  80E30024 8103002C 54EA083C 7D645396 7D6B51D6 7D6B2050
//
// The patch (a read filter, runtime/kernel/vfs.h): the game reads the file in 256 KiB parts; when
// the first part (offset 0, 262144 bytes, which holds every byte changed) has the disc's FNV-1a 64
// hash, the hidden row becomes PC SETTINGS between GAME SETTINGS and CREDITS: its select's page
// becomes "pc-settings" (22C90F61, no such node), its Up / Down name GAME SETTINGS and CREDITS,
// which name it back, its key is FE_PC_Setup, and the five texts are laid out 40 apart from
// y 56.47 (20 higher than before). sub_8253F660 is hooked: a SelectMenuPage of 22C90F61 opens
// PC Settings and does nothing else, so the page and its focus stay as they are. sub_820BB188 is
// hooked: when the table has no record for FE_PC_Setup, a copy of FE_Controls' record with the
// text "PC SETTINGS" is returned. The pause menu has no spare row and is not changed.
// Gate: the first part's hash and the bytes the edit changes, and the
// instruction words above; on any difference nothing changes and a LOG_PATCH warning is written.
#include "guest_memory.h"
#include "log.h"
#include "pc_settings.h"
#include "port_config.h"
#include "vfs.h"

#include <ppc_recomp_shared.h>

#include <cctype>
#include <cstring>
#include <string>

extern "C" void __imp__sub_8253F660(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_820BB188(PPCContext& ctx, uint8_t* base);

namespace
{
    constexpr const char* kFileName = "l_kingme_fetm.xen";
    // The game reads the file in 256 KiB parts; every byte the edit changes is in the first.
    constexpr uint32_t kPartSize = 262144;
    constexpr uint64_t kPartHash = 0x4E7F45ED2A0D95CCull; // FNV-1a 64 of the disc file's first part

    constexpr uint32_t kHowToPlay = 0x6B92708A, kControls = 0xC1B11322, kAudio = 0xE563C66D,
                       kDisplay = 0x40E0C662, kCredits = 0x6A67CAAC, kControlsPage = 0x51D8C281;
    constexpr uint32_t kPage = 0x22C90F61;    // "pc-settings": no node has it
    constexpr uint32_t kKeyHash = 0xB4AE336F; // FE_PC_Setup (as written)
    constexpr uint32_t kModelKeyHash = 0xF54B14A0; // FE_Controls

    struct Link
    {
        uint32_t offset, from, to;
    };
    constexpr Link kLinks[] = {
        {0x08CCE, kControlsPage, kPage}, {0x08CEF, kHowToPlay, kDisplay}, {0x08D10, kAudio, kCredits},
        {0x09290, kCredits, kControls}, {0x09741, kDisplay, kControls},
    };
    struct Move
    {
        uint32_t offset, from, to; // float bits
    };
    constexpr Move kMoves[] = {
        {0x08B74, 0x4211E1DF, 0x4261E1DF},  // HOW TO PLAY    36.47 -> 56.47
        {0x090EB, 0xC01696C0, 0x418D2D28},  // AUDIO OPTIONS  -2.35 -> 17.65
        {0x093B2, 0xC229696C, 0xC1B2D2D8},  // GAME SETTINGS -42.35 -> -22.35
        {0x08E2C, 0x43960000, 0xC279696C},  // PC SETTINGS     300  -> -62.35
        {0x0985E, 0xC2A4B4B6, 0xC2CCB4B6},  // CREDITS       -82.35 -> -102.35
    };
    constexpr uint32_t kKey = 0x08F1E; // 07 "FE_Controls"

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[6];
    };
    constexpr CodeWords kExpected[] = {
        {0x8253F660, {0x7D8802A6, 0x4BB83389, 0x9421FF90, 0x3FA08267, 0x7C7F1B78, 0x83DDE36C}},
        {0x820BB188, {0x80E30024, 0x8103002C, 0x54EA083C, 0x7D645396, 0x7D6B51D6, 0x7D6B2050}},
    };
    constexpr char16_t kText[] = u"PC SETTINGS";

    bool g_added = false;

    uint32_t Load32(const uint8_t* p)
    {
        return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    }

    void Store32(uint8_t* p, uint32_t v)
    {
        p[0] = uint8_t(v >> 24);
        p[1] = uint8_t(v >> 16);
        p[2] = uint8_t(v >> 8);
        p[3] = uint8_t(v);
    }

    uint64_t Fnv1a64(const uint8_t* data, uint32_t size)
    {
        uint64_t h = 0xCBF29CE484222325ull;
        for (uint32_t i = 0; i < size; ++i)
            h = (h ^ data[i]) * 0x100000001B3ull;
        return h;
    }

    bool Wanted()
    {
        static const bool wanted = [] {
            if (!Port::Config::Get().pc_settings_in_options)
            {
                LOG_PATCH(INFO, "PC Settings row: off (PcSettingsInOptions off)");
                return false;
            }
            const uint8_t* base = GuestMemory::Base();
            for (const CodeWords& c : kExpected)
                for (uint32_t i = 0; i < 6; ++i)
                    if (const uint32_t got = Load32(base + c.address + 4 * i); got != c.words[i])
                    {
                        LOG_PATCH(WARN, "PC Settings row: code at %08X is %08X, expected %08X; Options left as it is",
                                  c.address + 4 * i, got, c.words[i]);
                        return false;
                    }
            return true;
        }();
        return wanted;
    }

    bool IsMenuPackage(const std::string& path)
    {
        const size_t n = std::strlen(kFileName);
        if (path.size() < n + 1 || (path[path.size() - n - 1] != '\\' && path[path.size() - n - 1] != '/'))
            return false;
        for (size_t i = 0; i < n; ++i)
            if (std::tolower(static_cast<unsigned char>(path[path.size() - n + i])) != kFileName[i])
                return false;
        return true;
    }

    void Filter(const std::string& guest_path, uint64_t offset, uint8_t* data, uint32_t size)
    {
        if (!IsMenuPackage(guest_path) || !Wanted())
            return;
        if (offset != 0)
            return; // a later part: nothing to change there
        if (size != kPartSize)
        {
            LOG_PATCH(WARN, "PC Settings row: %s read @0 len %u, not the expected first part; Options left as it is",
                      guest_path.c_str(), size);
            return;
        }
        if (const uint64_t hash = Fnv1a64(data, size); hash != kPartHash)
        {
            LOG_PATCH(WARN, "PC Settings row: %s first part hash %016llX, expected %016llX; Options left as it is",
                      guest_path.c_str(), static_cast<unsigned long long>(hash), static_cast<unsigned long long>(kPartHash));
            return;
        }
        // The hash fixes every byte; these checks only document what the offsets hold.
        bool ok = std::memcmp(data + kKey, "\x07" "FE_Controls", 13) == 0;
        for (const Link& l : kLinks)
            ok = ok && data[l.offset] == 0x05 && Load32(data + l.offset + 1) == l.from;
        for (const Move& m : kMoves)
            ok = ok && data[m.offset] == 0x06 && Load32(data + m.offset + 1) == m.from;
        if (!ok)
        {
            LOG_PATCH(WARN, "PC Settings row: unexpected Options layout; left as it is");
            return;
        }
        for (const Link& l : kLinks)
            Store32(data + l.offset + 1, l.to);
        for (const Move& m : kMoves)
            Store32(data + m.offset + 1, m.to);
        std::memcpy(data + kKey + 1, "FE_PC_Setup", 11);
        g_added = true;
        LOG_PATCH(INFO, "PC Settings row: Help & Options row PC SETTINGS added (the hidden Controls row)");
    }

    [[maybe_unused]] const bool g_registered = (Vfs::AddReadFilter(Filter), true);

    // A copy of FE_Controls' record in `table` with our text (one table: KingMeStrings).
    uint32_t Record(PPCContext& ctx, uint8_t* base, uint32_t table)
    {
        static uint32_t record = 0;
        if (record != 0)
            return record;
        PPCContext probe = ctx;
        probe.r3.u64 = table;
        probe.r4.u64 = kModelKeyHash;
        probe.r5.u64 = 0;
        __imp__sub_820BB188(probe, base);
        const uint32_t model = probe.r3.u32;
        if (model == 0)
            return 0;
        const uint32_t at = GuestMemory::Alloc(24 + sizeof(kText));
        if (at == 0)
            return 0;
        std::memcpy(base + at, base + model, 24);
        for (size_t i = 0; i < std::size(kText); ++i)
        {
            base[at + 24 + 2 * i] = uint8_t(uint16_t(kText[i]) >> 8);
            base[at + 24 + 2 * i + 1] = uint8_t(kText[i]);
        }
        Store32(base + at + 4, at + 24);
        Store32(base + at + 8, uint32_t(std::size(kText) - 1));
        Store32(base + at + 16, kKeyHash);
        record = at;
        return record;
    }
}

PPC_FUNC(sub_820BB188)
{
    const uint32_t table = ctx.r3.u32, hash = ctx.r4.u32, index = ctx.r5.u32;
    __imp__sub_820BB188(ctx, base);
    if (ctx.r3.u32 == 0 && hash == kKeyHash && index == 0 && g_added)
        ctx.r3.u64 = Record(ctx, base, table);
}

PPC_FUNC(sub_8253F660)
{
    if (g_added && Load32(base + ctx.r3.u32 + 44) == kPage)
    {
        LOG_PATCH(INFO, "PC Settings row: PC SETTINGS selected; opening PC Settings");
        Port::PcSettings::RequestOpen();
        return;
    }
    __imp__sub_8253F660(ctx, base);
}
