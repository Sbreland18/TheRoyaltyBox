// Big Bumpin': a PC SETTINGS row in the Options screen and in the pause menu (CLAUDE.md §0.2.10;
// graphics.ini PcSettingsInOptions). Selecting it opens the port's PC Settings
// (runtime/kernel/pc_settings.h); closing it leaves the cursor on the row.
//
// The screen is data in d:\Packages\w_frontend_fetm.xen (the stream's format is described in
// live_menu_rows.cpp; offsets below are in the disc file). os_20_HelpAndOptions (overlayset,
// class CFrontEndOptionsMenu) at 0x08D6A ends with 01 03 01 03 (0x08EDD): its three children,
// the rows strItemAudioOpt (0x08EE1) and strItemCredits (0x09170, to 0x093EC) and the sign-in
// popup. A row (refpoint, class CMenuItemString, with one stringoverlay child) has after its
// 01 16 five name hashes: the screen it opens, then the rows Up, Down, Left and Right of it, and
// later its stringoverlay's name hash. Names hash as the CRC-32 (MSB first, polynomial 04C11DB7,
// no initial or final inversion) of the lower-case name: strItemAudioOpt 8FA893BD, strItemCredits
// 55DC7608, os_20_HelpAndOptions 87CC3157. strItemCredits' stringoverlay so_Credits (y -52.92 at
// 0x092EA; AUDIO's is at -10.79) shows the text of the key HELP_CREDITS (0x093D4).
//
// Text: a stringoverlay looks its key up by hash (the same CRC of the key as written, kept at
// +432) in the strings table, sub_8243C660:
//     8243C76C  4BCEB3E5  bl 0x82127b50          record = find(table, hash, 0)
// and draws the record's UTF-16 text (+4) of length +8. sub_82127B50 is a hash map lookup
// (records: +0 owner, +4 text, +8 length, +16 hash):
//     82127B50  80E30024 8103002C 54EA083C 7D645396
// Activation: the menu's A handler sub_82578548 (menu in r3, user in r4, its current row at +660)
// plays the select sound and runs the row's action (vtable +208), comparing the row's name hash
// (+28) with a few names of its own (lwz r11,28(r11) / cmplw cr6,r11,r3).
//     82578548  7D8802A6 4BE782BD 9421FF80 7C7F1B78 7C9C2378 815F0294
//
// The patch: in the read filter (live_menu_rows.cpp) a copy of strItemCredits is put after it,
// named strItemPcSetup, opening its own screen (87CC3157), Up CREDITS, Down AUDIO, Left / Right
// itself, its stringoverlay so_PcSetup 42.13 lower (y -95.05) with the key HELP_PCSETUP; CREDITS'
// Down and AUDIO's Up name it, and the screen has four children. sub_82127B50 is hooked: when the
// game's table has no record for HELP_PCSETUP's hash, a record of the port's own (the HELP_CREDITS
// record with the text "PC SETTINGS") is returned. sub_82578548 is hooked: on the new row it opens
// PC Settings instead of the row's action. Hash gate: the file's FNV-1a 64 hash (in
// live_menu_rows.cpp), the bytes the edit changes, and the instruction words above; on any
// difference nothing changes and a LOG_PATCH warning is written.
//
// The pause menu is d:\Packages\w_pause_fetm.xen (32768 bytes, read whole; the stream at 0x1000,
// its size 0x30C1 in the directory word at 0x6008, the next block in use at 0x5000).
// 01_MainPauseMenu (overlayset, class FrontEndMenu, name hash C1A94766) at 0x01346 has eight
// children (01 08 01 08 at 0x014A6), among them the rows strItemResumeGame (0x015DF, text y 60,
// key RESUME_GAME), strItemAchievements (0x0185E, y 40) and strItemReturnMainMenu (0x01B08,
// y 20, key QUIT_GAME), linked in a loop. A row's fields are as on Options; the rows open their
// own menu (C1A94766) and are told apart by name in the same A handler. The patch puts a copy of
// strItemResumeGame before strItemReturnMainMenu, named strItemPcSettings (AAFB70C5), Up
// ACHIEVEMENTS, Down QUIT GAME, its text pcSettings (22B8DD86) at y 20 with the key PC_SETTINGS
// (0116373B); QUIT GAME moves to y 0, ACHIEVEMENTS' Down and QUIT GAME's Up name the new row,
// the menu has nine children and the size word grows by the row's 639 bytes. The text lookup
// and the A handler hooks above serve it too (the pause menu's strings table has no
// HELP_CREDITS: the record copied there is RESUME_GAME's). Same gate: the file's FNV-1a 64 hash
// and the bytes the edit changes.
#include "guest_memory.h"
#include "log.h"
#include "menu_rows.h"
#include "pc_settings.h"
#include "port_config.h"
#include "vfs.h"

#include <ppc_recomp_shared.h>

#include <cctype>
#include <cstring>
#include <string>

extern "C" void __imp__sub_82127B50(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__sub_82578548(PPCContext& ctx, uint8_t* base);

namespace
{
    // The disc file's offsets (before live_menu_rows.cpp's cuts, which all lie before 0x08D6A).
    constexpr uint32_t kScreen = 0x08D6A;          // 07 "overlayset" 07 "os_20_HelpAndOptions"
    constexpr uint32_t kScreenChildren = 0x08EDD;  // 01 03 01 03
    constexpr uint32_t kAudioUp = 0x08F1F;         // 05 55DC7608
    constexpr uint32_t kCredits = 0x09170;         // the row record ...
    constexpr uint32_t kCreditsEnd = 0x093EC;      // ... to the popup's record
    constexpr uint32_t kCreditsDown = 0x091B2;     // 05 8FA893BD
    // In the copy (offsets from the row's start).
    constexpr uint32_t kName = 0x0917A - kCredits;        // 07 "strItemCredits"
    constexpr uint32_t kOpens = 0x091A8 - kCredits;       // 05 83A9FD65 (os_28_Credits)
    constexpr uint32_t kUp = 0x091AD - kCredits;          // 05 8FA893BD
    constexpr uint32_t kDown = 0x091B2 - kCredits;        // 05 8FA893BD
    constexpr uint32_t kLeft = 0x091B7 - kCredits;        // 05 55DC7608
    constexpr uint32_t kRight = 0x091BC - kCredits;       // 05 55DC7608
    constexpr uint32_t kTextName = 0x091D5 - kCredits;    // 05 04AFABC1 (so_credits)
    constexpr uint32_t kTextNode = 0x092C7 - kCredits;    // 07 "so_Credits"
    constexpr uint32_t kTextY = 0x092EA - kCredits;       // 06 -52.9164
    constexpr uint32_t kKey = 0x093D4 - kCredits;         // 07 "HELP_CREDITS"
    constexpr uint32_t kTextScale = 0x092F4 - kCredits;   // 06 1, 06 1: the text's x and y scale
    constexpr float kTextScaleValue = 0.85f;              // "PC SETTINGS" fits the ticket

    constexpr uint32_t kAudioHash = 0x8FA893BD, kCreditsHash = 0x55DC7608, kScreenHash = 0x87CC3157,
                       kCreditsTextHash = 0x04AFABC1, kCreditsOpens = 0x83A9FD65;
    constexpr uint32_t kRowHash = 0xE8C0734C;      // stritempcsetup
    constexpr uint32_t kTextHash = 0xB9B3AE85;     // so_pcsetup
    constexpr uint32_t kKeyHash = 0xBDF883C7;      // HELP_PCSETUP (as written)
    constexpr uint32_t kCreditsKeyHash = 0x00E48683; // HELP_CREDITS
    constexpr uint32_t kResumeKeyHash = 0x64E01E78;  // RESUME_GAME (the pause menu's table)
    constexpr uint32_t kCreditsY = 0xC253AA70, kAudioY = 0xC12C8F8E; // -52.92, -10.79 (at 0x09061)

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[6];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x8243C76C, {0x4BCEB3E5}, 1},
        {0x82127B50, {0x80E30024, 0x8103002C, 0x54EA083C, 0x7D645396}, 4},
        {0x82578548, {0x7D8802A6, 0x4BE782BD, 0x9421FF80, 0x7C7F1B78, 0x7C9C2378, 0x815F0294}, 6},
    };
    constexpr char16_t kText[] = u"PC SETTINGS"; // the pause menu's font has lower case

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

    float Float(uint32_t bits)
    {
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    void StoreFloat(uint8_t* p, float f)
    {
        uint32_t v;
        std::memcpy(&v, &f, 4);
        Store32(p, v);
    }

    bool CodeMatches()
    {
        static const bool matches = [] {
            const uint8_t* base = GuestMemory::Base();
            for (const CodeWords& c : kExpected)
                for (uint32_t i = 0; i < c.count; ++i)
                    if (const uint32_t got = Load32(base + c.address + 4 * i); got != c.words[i])
                    {
                        LOG_PATCH(WARN, "PC Settings row: code at %08X is %08X, expected %08X; Options left as it is",
                                  c.address + 4 * i, got, c.words[i]);
                        return false;
                    }
            return true;
        }();
        return matches;
    }

    bool g_added = false; // the row is in the package the game read

    bool IsValue(const uint8_t* p, uint32_t value)
    {
        return p[0] == 0x05 && Load32(p + 1) == value;
    }

    bool IsFloat(const uint8_t* p, uint32_t bits)
    {
        return p[0] == 0x06 && Load32(p + 1) == bits;
    }

    bool IsText(const uint8_t* p, const char* text)
    {
        return p[0] == 0x07 && std::memcmp(p + 1, text, std::strlen(text) + 1) == 0;
    }

    void SetText(uint8_t* p, const char* text) // same length as the text it replaces
    {
        std::memcpy(p + 1, text, std::strlen(text));
    }

    // Our record for the new key in `table`: a copy of one of its records (HELP_CREDITS in the
    // front end's table, RESUME_GAME in the pause menu's) with our text.
    uint32_t Record(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t key_hash)
    {
        static uint32_t tables[4] = {}, records[4] = {};
        for (int i = 0; i < 4; ++i)
            if (tables[i] == table && records[i] != 0)
                return records[i];
        uint32_t model = 0;
        for (const uint32_t known : {kCreditsKeyHash, kResumeKeyHash})
        {
            PPCContext probe = ctx;
            probe.r3.u64 = table;
            probe.r4.u64 = known;
            probe.r5.u64 = 0;
            __imp__sub_82127B50(probe, base);
            if ((model = probe.r3.u32) != 0)
                break;
        }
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
        Store32(base + at + 16, key_hash);
        for (int i = 0; i < 4; ++i)
            if (records[i] == 0)
            {
                tables[i] = table, records[i] = at;
                break;
            }
        return at;
    }

    // --- The pause menu: d:\Packages\w_pause_fetm.xen ----------------------------------------
    constexpr const char* kPauseFile = "w_pause_fetm.xen";
    constexpr uint32_t kPauseFileSize = 32768;
    constexpr uint64_t kPauseFileHash = 0x268CE1E84EE9B6AFull; // FNV-1a 64 of the disc file
    constexpr uint32_t kPauseStream = 0x1000, kPauseSizeWord = 0x6008, kPauseStreamSize = 0x30C1;
    constexpr uint32_t kPauseLimit = 0x5000;           // the next block in use
    constexpr uint32_t kPauseChildren = 0x014A6;       // 01 08 01 08: 01_MainPauseMenu's children
    constexpr uint32_t kResume = 0x015DF, kResumeEnd = 0x0185E; // strItemResumeGame (to ACHIEVEMENTS)
    constexpr uint32_t kAchievementsDown = 0x018B7;    // 05 B3308AA8
    constexpr uint32_t kReturn = 0x01B08;              // strItemReturnMainMenu: the new row goes before it
    constexpr uint32_t kReturnUp = 0x01B4C;            // 05 A26325DB
    constexpr uint32_t kReturnY = 0x01C8D;             // 06 20
    // In the copy of strItemResumeGame (from its start).
    constexpr uint32_t kPName = 0x015E9 - kResume, kPOpens = 0x0161A - kResume, kPUp = 0x0161F - kResume,
                       kPDown = 0x01624 - kResume, kPLeft = 0x01629 - kResume, kPRight = 0x0162E - kResume,
                       kPTextName = 0x01647 - kResume, kPTextNode = 0x01739 - kResume, kPTextY = 0x0175C - kResume,
                       kPKey = 0x01847 - kResume;
    constexpr uint32_t kPauseMenuHash = 0xC1A94766, kResumeHash = 0x9CF84DA0, kAchievementsHash = 0xA26325DB,
                       kReturnHash = 0xB3308AA8, kResumeTextHash = 0x14BBE0E3;
    constexpr uint32_t kPauseRowHash = 0xAAFB70C5;  // stritempcsettings
    constexpr uint32_t kPauseTextHash = 0x22B8DD86; // pcsettings
    constexpr uint32_t kPauseKeyHash = 0x0116373B;  // PC_SETTINGS
    constexpr uint32_t kY60 = 0x42700000, kY20 = 0x41A00000;

    bool g_pause_added = false;

    uint64_t Fnv1a64(const uint8_t* data, uint32_t size)
    {
        uint64_t h = 0xCBF29CE484222325ull;
        for (uint32_t i = 0; i < size; ++i)
            h = (h ^ data[i]) * 0x100000001B3ull;
        return h;
    }

    bool IsPauseFile(const std::string& path)
    {
        const size_t n = std::strlen(kPauseFile);
        if (path.size() < n + 1 || (path[path.size() - n - 1] != '\\' && path[path.size() - n - 1] != '/'))
            return false;
        for (size_t i = 0; i < n; ++i)
            if (std::tolower(static_cast<unsigned char>(path[path.size() - n + i])) != kPauseFile[i])
                return false;
        return true;
    }

    void PauseFilter(const std::string& guest_path, uint64_t offset, uint8_t* data, uint32_t size)
    {
        if (!IsPauseFile(guest_path) || !BbMenuRows::PcSettingsRowWanted())
            return;
        if (offset != 0 || size != kPauseFileSize)
        {
            LOG_PATCH(WARN, "PC Settings row: %s read @%llu len %u, not whole; pause menu left as it is", guest_path.c_str(),
                      static_cast<unsigned long long>(offset), size);
            return;
        }
        if (const uint64_t hash = Fnv1a64(data, size); hash != kPauseFileHash)
        {
            LOG_PATCH(WARN, "PC Settings row: %s hash %016llX, expected %016llX; pause menu left as it is", guest_path.c_str(),
                      static_cast<unsigned long long>(hash), static_cast<unsigned long long>(kPauseFileHash));
            return;
        }
        // The hash fixes every byte; these checks only document what the offsets hold.
        const uint8_t* resume = data + kResume;
        const uint32_t length = kResumeEnd - kResume, end = kPauseStream + kPauseStreamSize;
        if (Load32(data + kPauseSizeWord) != kPauseStreamSize || std::memcmp(data + kPauseChildren, "\x01\x08\x01\x08", 4) != 0 ||
            !IsText(resume, "refpoint") || !IsText(resume + kPName, "strItemResumeGame") || !IsValue(resume + kPOpens, kPauseMenuHash) ||
            !IsValue(resume + kPUp, kReturnHash) || !IsValue(resume + kPDown, kAchievementsHash) ||
            !IsValue(resume + kPLeft, kResumeHash) || !IsValue(resume + kPRight, kResumeHash) ||
            !IsValue(resume + kPTextName, kResumeTextHash) || !IsText(resume + kPTextNode, "resumeGame") ||
            !IsFloat(resume + kPTextY, kY60) || !IsText(resume + kPKey, "RESUME_GAME") || !IsText(data + kReturn, "refpoint") ||
            !IsValue(data + kAchievementsDown, kReturnHash) || !IsValue(data + kReturnUp, kAchievementsHash) ||
            !IsFloat(data + kReturnY, kY20) || end + length > kPauseLimit)
        {
            LOG_PATCH(WARN, "PC Settings row: unexpected pause menu layout; left as it is");
            return;
        }
        // Moves of what comes after the insertion point first, so the fixed offsets before it
        // stay valid; the Return row's own offsets move by `length`.
        Store32(data + kAchievementsDown + 1, kPauseRowHash);
        Store32(data + kReturnUp + 1, kPauseRowHash);
        StoreFloat(data + kReturnY + 1, 0.0f);
        uint8_t* row = data + kReturn;
        std::memmove(row + length, row, end - kReturn);
        std::memcpy(row, resume, length);
        SetText(row + kPName, "strItemPcSettings");
        Store32(row + kPUp + 1, kAchievementsHash);
        Store32(row + kPDown + 1, kReturnHash);
        Store32(row + kPLeft + 1, kPauseRowHash);
        Store32(row + kPRight + 1, kPauseRowHash);
        Store32(row + kPTextName + 1, kPauseTextHash);
        SetText(row + kPTextNode, "pcSettings");
        Store32(row + kPTextY + 1, kY20);
        SetText(row + kPKey, "PC_SETTINGS");
        data[kPauseChildren + 1] = 9;
        data[kPauseChildren + 3] = 9;
        Store32(data + kPauseSizeWord, kPauseStreamSize + length);
        g_pause_added = true;
        LOG_PATCH(INFO, "PC Settings row: pause menu row PC SETTINGS added (%u bytes)", length);
    }

    [[maybe_unused]] const bool g_registered = (Vfs::AddReadFilter(PauseFilter), true);
}

namespace BbMenuRows
{
    bool PcSettingsRowWanted()
    {
        static const bool wanted = [] {
            if (!Port::Config::Get().pc_settings_in_options)
            {
                LOG_PATCH(INFO, "PC Settings row: off (PcSettingsInOptions off)");
                return false;
            }
            return CodeMatches();
        }();
        return wanted;
    }

    uint32_t AddPcSettingsRow(uint8_t* data, uint32_t end, uint32_t limit)
    {
        // Rows cut before the screen move it down by the same amount everywhere after it.
        static const char kScreenRecord[] = "\x07overlayset\0\x07os_20_HelpAndOptions";
        uint32_t screen = 0;
        for (uint32_t i = 0x1000; i + sizeof(kScreenRecord) <= end && screen == 0; ++i)
            if (std::memcmp(data + i, kScreenRecord, sizeof(kScreenRecord)) == 0)
                screen = i;
        const uint32_t length = kCreditsEnd - kCredits;
        if (screen == 0 || screen > kScreen || end + length > limit)
        {
            LOG_PATCH(WARN, "PC Settings row: Options screen not found or no room; left as it is");
            return end;
        }
        const uint32_t shift = kScreen - screen;
        uint8_t* credits = data + kCredits - shift;
        const uint8_t* children = data + kScreenChildren - shift;
        if (children[0] != 1 || children[1] != 3 || children[2] != 1 || children[3] != 3 ||
            !IsValue(data + kAudioUp - shift, kCreditsHash) || !IsValue(data + kCreditsDown - shift, kAudioHash) ||
            !IsText(credits, "refpoint") || !IsText(credits + kName, "strItemCredits") || !IsValue(credits + kOpens, kCreditsOpens) ||
            !IsValue(credits + kUp, kAudioHash) || !IsValue(credits + kDown, kAudioHash) ||
            !IsValue(credits + kLeft, kCreditsHash) || !IsValue(credits + kRight, kCreditsHash) ||
            !IsValue(credits + kTextName, kCreditsTextHash) || !IsText(credits + kTextNode, "so_Credits") ||
            !IsFloat(credits + kTextY, kCreditsY) || !IsFloat(credits + kTextScale, 0x3F800000) ||
            !IsFloat(credits + kTextScale + 5, 0x3F800000) || !IsText(credits + kKey, "HELP_CREDITS") ||
            !IsText(credits + length, "refpoint"))
        {
            LOG_PATCH(WARN, "PC Settings row: unexpected Options layout; left as it is");
            return end;
        }
        uint8_t* row = credits + length;
        std::memmove(row + length, row, end - (kCreditsEnd - shift));
        std::memcpy(row, credits, length);
        SetText(row + kName, "strItemPcSetup");
        Store32(row + kOpens + 1, kScreenHash);
        Store32(row + kUp + 1, kCreditsHash);
        Store32(row + kDown + 1, kAudioHash);
        Store32(row + kLeft + 1, kRowHash);
        Store32(row + kRight + 1, kRowHash);
        Store32(row + kTextName + 1, kTextHash);
        SetText(row + kTextNode, "so_PcSetup");
        StoreFloat(row + kTextScale + 1, kTextScaleValue);
        StoreFloat(row + kTextScale + 6, kTextScaleValue);
        StoreFloat(row + kTextY + 1, 2.0f * Float(kCreditsY) - Float(kAudioY)); // one step below CREDITS
        SetText(row + kKey, "HELP_PCSETUP");
        Store32(credits + kDown + 1, kRowHash);
        Store32(data + kAudioUp - shift + 1, kRowHash);
        data[kScreenChildren - shift + 1] = 4;
        data[kScreenChildren - shift + 3] = 4;
        g_added = true;
        LOG_PATCH(INFO, "PC Settings row: Options row PC SETTINGS added (%u bytes)", length);
        return end + length;
    }
}

PPC_FUNC(sub_82127B50)
{
    const uint32_t table = ctx.r3.u32, hash = ctx.r4.u32, index = ctx.r5.u32;
    __imp__sub_82127B50(ctx, base);
    if (ctx.r3.u32 == 0 && index == 0 && ((hash == kKeyHash && g_added) || (hash == kPauseKeyHash && g_pause_added)))
        ctx.r3.u64 = Record(ctx, base, table, hash);
}

PPC_FUNC(sub_82578548)
{
    const uint32_t row = Load32(base + ctx.r3.u32 + 660);
    const uint32_t name = row != 0 ? Load32(base + row + 28) : 0;
    if ((g_added && name == kRowHash) || (g_pause_added && name == kPauseRowHash))
    {
        LOG_PATCH(INFO, "PC Settings row: PC SETTINGS selected; opening PC Settings");
        Port::PcSettings::RequestOpen();
        return;
    }
    __imp__sub_82578548(ctx, base);
}
