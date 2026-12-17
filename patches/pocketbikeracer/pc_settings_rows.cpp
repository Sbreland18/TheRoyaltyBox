// Pocketbike Racer: a PC SETTINGS row in the Options screen and in the pause menu (CLAUDE.md
// §0.2.10; graphics.ini PcSettingsInOptions), and an ACHIEVEMENTS row in the pause menu.
// Selecting PC SETTINGS opens the port's PC Settings (runtime/kernel/pc_settings.h); closing it
// leaves the cursor on the row.
//
// How the rows work (every address and instruction below is this title's own; the screens
// and their builder are described in live_menu_rows.cpp).
//   Options is screen 39: the EFFECTS and MUSIC sliders (action ids 1, 2), then PLAYER STATS
//   (3) and CREDITS (4) on line 1, whose explicit Left / Right neighbours (+436 / +440) name
//   each other. The pause menu is screen 32: RESUME (1), OPTIONS (2) and MAIN MENU (5) on line
//   1, with no explicit neighbours (the nearest-row search, which wraps).
//   A row's text is a pointer at +252, written by the row parser from the row's string id and
//   drawn each frame by the row drawer sub_820B64F0:
//     820B6564  806400FC  lwz r3,252(r4)        the text
//     820B6594  4BFFAA6D  bl 0x820b1000         draw it
//   A pressed on a row: the menu input (820C5B98) calls sub_820C50B8(screen, row, row + 284,
//   ...), which runs the row's action record at +284 (its type at +0: a screen to go to at +4,
//   a callback at +8, or a screen's own handler):
//     820C5B90  7FC3F378  mr r3,r30
//     820C5B94  38A4011C  addi r5,r4,284
//     820C5B98  4BFFF521  bl 0x820c50b8
//     820C50B8  7D8802A6 9181FFF8 FBE1FFF0 9421FFA0 7C7F1B78 7CAB2B78   (its prologue)
//
// The patch: after the outermost parse of screen 39 or 32 (before the copy and the layout), a
// copy of the screen's last line-1 text row is put after it (Options: after CREDITS; pause:
// after OPTIONS, before MAIN MENU), with the action id 20 (no row of either screen has it), its
// text pointing at "PC SETTINGS" in a block of guest memory of the port's own, and the action
// id -> row index table (screen + 128 + 4 * id) written again for the rows after it. On
// Options, CREDITS' Right neighbour becomes the new row and the new row's Right neighbour is
// PLAYER STATS (the line wraps as before). sub_820C50B8 is hooked: for a row with action 20 on
// those screens it opens PC Settings and returns 1 (handled), as the game's own actions do.
// The pause menu also gets an ACHIEVEMENTS row (CLAUDE.md §0.2.5; graphics.ini
// AchievementsInPauseMenu, whatever PcSettingsInOptions says), a copy of OPTIONS with the action id 21 put before PC SETTINGS: RESUME / OPTIONS /
// ACHIEVEMENTS / PC SETTINGS / MAIN MENU. The same hook opens the achievement list for it
// (runtime/kernel/achievement_list.h, as XamShowAchievementsUI does) and returns 1; closing the
// list (F4, Escape, B, right click) leaves the cursor on the row.
// Hash gate: the instruction words above and live_menu_rows.cpp's are compared first; on any
// difference nothing changes and a LOG_PATCH warning is written.
#include "achievement_list.h"
#include "guest_memory.h"
#include "log.h"
#include "menu_rows.h"
#include "pc_settings.h"
#include "port_config.h"

#include <ppc_recomp_shared.h>

#include <cstring>

extern "C" void __imp__sub_820C50B8(PPCContext& ctx, uint8_t* base);

namespace
{
    constexpr uint32_t kRowSize = 488;
    constexpr uint32_t kOptionsScreen = 39;
    constexpr uint32_t kPauseScreen = 32;
    constexpr uint32_t kAction = 20; // the new row's action id; unused on both screens
    constexpr uint32_t kAchievementsAction = 21; // the pause menu's ACHIEVEMENTS row; unused too
    constexpr uint32_t kIdTable = 128; // screen + 128 + 4 * action id: that row's index
    constexpr uint32_t kMaxRows = 40;  // the builder's stack buffer holds about 50
    constexpr char kText[] = "PC SETTINGS";
    constexpr char kAchievementsText[] = "ACHIEVEMENTS";

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[6];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x820B6564, {0x806400FC}, 1},
        {0x820B6594, {0x4BFFAA6D}, 1},
        {0x820C5B90, {0x7FC3F378, 0x38A4011C, 0x4BFFF521}, 3},
        {0x820C50B8, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0, 0x7C7F1B78, 0x7CAB2B78}, 6},
        {0x820CA700, {0x38A10050, 0x7FE3FB78, 0x4BFFF9F9, 0x817F0004}, 4},
    };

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

    // The instruction words are the title's (checked once).
    bool CodeMatches(const uint8_t* base)
    {
        static const bool matches = [base] {
            for (const CodeWords& c : kExpected)
                for (uint32_t i = 0; i < c.count; ++i)
                    if (const uint32_t got = Load32(base, c.address + 4 * i); got != c.words[i])
                    {
                        LOG_PATCH(WARN, "PC Settings rows: code at %08X is %08X, expected %08X; menus left as they are",
                                  c.address + 4 * i, got, c.words[i]);
                        return false;
                    }
            return true;
        }();
        return matches;
    }

    bool Enabled(const uint8_t* base)
    {
        static const bool enabled = [base] {
            if (!Port::Config::Get().pc_settings_in_options)
            {
                LOG_PATCH(INFO, "PC Settings rows: off (PcSettingsInOptions off)");
                return false;
            }
            return CodeMatches(base);
        }();
        return enabled;
    }

    bool AchievementsWanted(const uint8_t* base)
    {
        return Port::Config::Get().achievements_in_pause_menu && CodeMatches(base);
    }

    // `text` in guest memory, made once per text.
    uint32_t Text(uint8_t* base, const char* text, uint32_t& at)
    {
        if (at == 0 && (at = GuestMemory::Alloc(uint32_t(std::strlen(text) + 1))) != 0)
            std::memcpy(base + at, text, std::strlen(text) + 1);
        return at;
    }

    // The rows' action id -> row index table, written again for every row.
    void WriteIdTable(uint8_t* base, uint32_t screen, uint32_t rows)
    {
        const uint32_t count = Load32(base, screen + 4);
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t action = Load32(base, rows + i * kRowSize + 332);
            if (action < 64)
                Store32(base, screen + kIdTable + 4 * action, i);
        }
    }

    // A copy of row `source` put after it, with `action` and `text`; returns its address.
    uint32_t InsertAfter(uint8_t* base, uint32_t screen, uint32_t rows, uint32_t source, uint32_t action, uint32_t text)
    {
        const uint32_t count = Load32(base, screen + 4), at = source + 1;
        const uint32_t from = rows + source * kRowSize, row = rows + at * kRowSize;
        std::memmove(base + row + kRowSize, base + row, size_t(count - at) * kRowSize);
        std::memcpy(base + row, base + from, kRowSize);
        Store32(base, row + 332, action);
        Store32(base, row + 252, text);
        Store32(base, screen + 4, count + 1);
        return row;
    }

    bool IsTextRow(const uint8_t* base, uint32_t row)
    {
        return Load32(base, row + 404) == 1 && Load32(base, row + 252) != 0 && Load32(base, row + 20) != 0;
    }
}

namespace PbrMenuRows
{
    void AddPcSettingsRow(uint8_t* base, uint32_t screen, uint32_t rows)
    {
        const uint32_t id = Load32(base, screen);
        if (id != kOptionsScreen && id != kPauseScreen)
            return;
        const bool pc_settings = Enabled(base);
        const bool achievements = id == kPauseScreen && AchievementsWanted(base);
        if (!pc_settings && !achievements)
            return;
        const uint32_t count = Load32(base, screen + 4);
        if (count == 0 || count + 2 >= kMaxRows)
            return;
        // Where the rows go: Options, after its last text row (CREDITS); pause, after OPTIONS
        // (action 2): ACHIEVEMENTS, then PC SETTINGS.
        int source = -1;
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t row = rows + i * kRowSize;
            if (Load32(base, row + 332) == kAction || Load32(base, row + 332) == kAchievementsAction)
                return; // already there
            if (!IsTextRow(base, row))
                continue;
            if (id == kOptionsScreen || Load32(base, row + 332) == 2)
                source = int(i);
        }
        static uint32_t pc_text = 0, achievements_text = 0;
        if (source < 0 || Text(base, kText, pc_text) == 0 || Text(base, kAchievementsText, achievements_text) == 0)
        {
            LOG_PATCH(WARN, "PC Settings rows: screen %u has no row to copy; left as it is", id);
            return;
        }
        if (achievements)
        {
            InsertAfter(base, screen, rows, uint32_t(source), kAchievementsAction, achievements_text);
            LOG_PATCH(INFO, "PC Settings rows: pause menu row %u added (\"%s\")", source + 1, kAchievementsText);
            ++source;
        }
        if (pc_settings)
        {
            const uint32_t from = rows + uint32_t(source) * kRowSize;
            const uint32_t row = InsertAfter(base, screen, rows, uint32_t(source), kAction, pc_text);
            if (id == kOptionsScreen)
            {
                // The line's two ends name each other (PLAYER STATS <-> CREDITS): CREDITS now
                // leads to the new row, and the new row back to where CREDITS led.
                const uint32_t right = Load32(base, from + 440);
                Store32(base, from + 440, kAction);
                Store32(base, row + 436, Load32(base, from + 332));
                Store32(base, row + 440, right);
                for (uint32_t i = 0; i < count + 1; ++i)
                {
                    const uint32_t r = rows + i * kRowSize;
                    if (Load32(base, r + 332) == right && Load32(base, r + 436) == Load32(base, from + 332))
                        Store32(base, r + 436, kAction);
                }
            }
            LOG_PATCH(INFO, "PC Settings rows: %s row %d added (\"%s\")", id == kOptionsScreen ? "Options" : "pause menu",
                      source + 1, kText);
        }
        WriteIdTable(base, screen, rows);
    }
}

PPC_FUNC(sub_820C50B8)
{
    const uint32_t screen = ctx.r3.u32, row = ctx.r4.u32;
    const uint32_t action = row != 0 ? Load32(base, row + 332) : 0, id = screen != 0 ? Load32(base, screen) : 0;
    if (action == kAction && (id == kOptionsScreen || id == kPauseScreen) && Enabled(base))
    {
        LOG_PATCH(INFO, "PC Settings rows: PC SETTINGS selected; opening PC Settings");
        Port::PcSettings::RequestOpen();
        ctx.r3.u64 = 1;
        return;
    }
    if (action == kAchievementsAction && id == kPauseScreen && AchievementsWanted(base))
    {
        const bool shown = Port::AchievementList::OpenForTitle(nullptr);
        LOG_PATCH(INFO, "PC Settings rows: ACHIEVEMENTS selected; %s",
                  shown ? "achievement list open" : "list not available");
        ctx.r3.u64 = 1;
        return;
    }
    __imp__sub_820C50B8(ctx, base);
}
