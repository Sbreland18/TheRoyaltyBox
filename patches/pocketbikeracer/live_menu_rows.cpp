// Pocketbike Racer: the main menu without its Xbox LIVE and LEADERBOARDS rows (CLAUDE.md "Clean
// Multiplayer Menu"; graphics.ini HideLiveMenuEntries, effective while SystemLinkOffline is on).
// Both rows only lead to the sign-in prompt in this port: XBOX LIVE calls the privilege check
// sub_820F2120 and LEADERBOARDS waits for a signed-in LIVE profile.
//
// How the menu is built (every address and instruction below is this title's own).
//   sub_820CA668 (screen id in r3) builds each front-end screen once: a 384-byte screen
//   (stw r30,0(r31): the id at +0; the row count at +4, the row array at +8), whose rows its
//   parser sub_820CA100 writes into a stack buffer; then the array is allocated and copied, and
//   sub_820C8080 lays the screen out:
//     820CA700  38A10050  addi r5,r1,80          the row buffer
//     820CA704  7FE3FB78  mr r3,r31              the screen
//     820CA708  4BFFF9F9  bl 0x820ca100          parse its definition
//     820CA70C  817F0004  lwz r11,4(r31)         count; then mulli r3,r11,488 / bl 0x8210ee08,
//                                                stw r3,8(r31), the copy (bl 0x8210ee50) and
//                                                bl 0x820c8080
//   sub_820CA100 adds a row for each row token at loc_820CA480 (it also calls itself for an
//   included definition, so only the call from 820CA708 sees the whole screen):
//     820CA480  7D7DF050  subf r11,r29,r30       r30 = buffer + count * 488
//     820CA484  394001E8  li r10,488
//     ...       7F88E378 7CEB53D6 7FC6F378 7F65DB78 7FA4EB78 7F83E378
//     820CA4A0  4BFFED69  bl 0x820c9208          parse one 488-byte row record
//     820CA4A4  817C0004  lwz r11,4(r28) / addi r11,r11,1 / stw r11,4(r28)   count + 1
//   The main menu is screen 13 (the current screen *0x826B927C on the main menu: id 13, 7 rows).
//   Its rows, in order, with the action id at +332 that the activate handler sub_820B3DA8 switches
//   on (lwz r11,332(r26) / cmpwi cr6,r11,1 ... ; case 2: bl 0x820f2120) and the string id at +20:
//     0 SINGLE PLAYER 1 / 0x1B0   1 XBOX LIVE 2 / 0x11D      2 MULTIPLAYER 3 / 0x186
//     3 LEADERBOARDS 4 / 0x1BB    4 ACHIEVEMENTS 5 / 0x1AF   5 OPTIONS 6 / 0xEE
//     6 CREATE CHARACTER 7 / 0x23A
//
//   The row parser sub_820C9208 (r7 = the row's index, r8 = the screen, saved in r28) keeps an
//   action id -> row index table in the screen:
//     820C9E88  816100E0  lwz r11,224(r1)        the action id token
//     820C9E8C  394B0020  addi r10,r11,32
//     820C9E90  554A103A  rlwinm r10,r10,2,0,29
//     820C9E94  917F014C  stw r11,332(r31)       row + 332 = action id
//     820C9E98  81610474  lwz r11,1140(r1)       the row index
//     820C9E9C  7D6AE12E  stwx r11,r10,r28       screen + 128 + 4 * id = index
//   (On the main menu: screen[32+1..32+7] = 0..6.) The cursor step sub_820C52A8 first takes the
//   current row's explicit neighbour for the direction, an action id at +436 left, +440 right,
//   +444 / +448 up / down (-1, none, on every main-menu row), and the row the table names:
//     820C53B4  396B006D  addi r11,r11,109       109 + direction
//     820C53B8  556B103A  rlwinm r11,r11,2,0,29
//     820C53BC  7D6BD02E  lwzx r11,r11,r26       the neighbour's id
//     820C53D8  396B0020  addi r11,r11,32
//     820C53DC  8156927C  lwz r10,-28036(r22)    the current screen
//     820C53E0  556B103A  rlwinm r11,r11,2,0,29
//     820C53E4  7D6B502E  lwzx r11,r11,r10
//     820C53E8  7F0BD800  cmpw cr6,r11,r27       this candidate?
//     820C53EC  419A0328  beq cr6,0x820c5714     take it
//   With none it picks the nearest row in that direction by the rows' rectangles (+176 / +184 /
//   +192), a row on the other side counting as one screen width further (the wrap).
//
// The patch: after the outermost sub_820CA100 call returns to 820CA70C for screen 13, the two
// records are removed from the buffer (the rows after them move down) and the count is lowered,
// before the copy and the layout, so the menu is laid out, drawn and navigated as five rows:
// SINGLE PLAYER / MULTIPLAYER / OPTIONS and ACHIEVEMENTS / CREATE CHARACTER. The id table is
// written again for the moved rows. On the Xbox 360 Left and Right wrap inside a line (Right on
// OPTIONS: SINGLE PLAYER); with five rows the nearest-row search would go from OPTIONS to
// ACHIEVEMENTS instead (its right edge, 559, is one pixel left of SINGLE PLAYER's, 560), so each
// line's two ends get each other as explicit Left / Right neighbours. The screens are built once,
// at the first front-end start, so the setting applies at the next start.
// Hash gate: the instruction words above are compared first; on any difference nothing changes
// and a LOG_PATCH warning is written.
#include "log.h"
#include "menu_rows.h"
#include "port_config.h"

#include <ppc_recomp_shared.h>

#include <cstring>

extern "C" void __imp__sub_820CA100(PPCContext& ctx, uint8_t* base);

namespace
{
    constexpr uint32_t kRowSize = 488;
    constexpr uint32_t kMainMenuScreen = 13;
    constexpr uint32_t kOuterReturn = 0x820CA70C;
    constexpr uint32_t kIdTable = 128; // screen + 128 + 4 * action id: that row's index
    constexpr uint32_t kIdTableSize = 64; // to the end of the 384-byte screen
    constexpr uint32_t kNoNeighbour = 0xFFFFFFFF;

    struct CodeWords
    {
        uint32_t address;
        uint32_t words[13];
        uint32_t count;
    };
    constexpr CodeWords kExpected[] = {
        {0x820CA700, {0x38A10050, 0x7FE3FB78, 0x4BFFF9F9, 0x817F0004}, 4},
        {0x820CA480,
         {0x7D7DF050, 0x394001E8, 0x7F88E378, 0x7CEB53D6, 0x7FC6F378, 0x7F65DB78, 0x7FA4EB78, 0x7F83E378, 0x4BFFED69,
          0x817C0004, 0x396B0001, 0x917C0004, 0x48000164},
         13},
        {0x820C9E88, {0x816100E0, 0x394B0020, 0x554A103A, 0x917F014C, 0x81610474, 0x7D6AE12E}, 6},
        {0x820C53B4, {0x396B006D, 0x556B103A, 0x7D6BD02E}, 3},
        {0x820C53D8, {0x396B0020, 0x8156927C, 0x556B103A, 0x7D6B502E, 0x7F0BD800, 0x419A0328}, 6},
    };

    // A row to hide: its action id (+332) and string id (+20) must both match.
    struct HiddenRow
    {
        uint32_t action;
        uint32_t string_id;
        const char* name;
    };
    constexpr HiddenRow kHidden[] = {{2, 0x11D, "XBOX LIVE"}, {4, 0x1BB, "LEADERBOARDS"}};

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

    bool CodeMatches(const uint8_t* base)
    {
        for (const CodeWords& c : kExpected)
            for (uint32_t i = 0; i < c.count; ++i)
            {
                const uint32_t got = Load32(base, c.address + 4 * i);
                if (got != c.words[i])
                {
                    LOG_PATCH(WARN, "Live menu rows: code at %08X is %08X, expected %08X; main menu left as it is",
                              c.address + 4 * i, got, c.words[i]);
                    return false;
                }
            }
        return true;
    }

    bool Enabled(const uint8_t* base)
    {
        static const bool enabled = [base] {
            const Port::Config& c = Port::Config::Get();
            if (!c.hide_live_menu_entries || !c.system_link_offline)
            {
                LOG_PATCH(INFO, "Live menu rows: off (HideLiveMenuEntries %s, SystemLinkOffline %s)",
                          c.hide_live_menu_entries ? "on" : "off", c.system_link_offline ? "on" : "off");
                return false;
            }
            return CodeMatches(base);
        }();
        return enabled;
    }

    void HideRows(uint8_t* base, uint32_t screen, uint32_t rows)
    {
        uint32_t count = Load32(base, screen + 4);
        if (count == 0 || count > 50)
            return;
        uint32_t removed = 0;
        for (uint32_t i = 0; i < count;)
        {
            const uint32_t row = rows + i * kRowSize;
            const uint32_t action = Load32(base, row + 332);
            const uint32_t string_id = Load32(base, row + 20);
            const HiddenRow* hide = nullptr;
            for (const HiddenRow& h : kHidden)
                if (h.action == action && h.string_id == string_id)
                    hide = &h;
            if (!hide)
            {
                ++i;
                continue;
            }
            std::memmove(base + row, base + row + kRowSize, size_t(count - i - 1) * kRowSize);
            --count;
            ++removed;
            LOG_PATCH(INFO, "Live menu rows: main menu row %u (%s) hidden", i + removed - 1, hide->name);
        }
        if (removed != std::size(kHidden))
            LOG_PATCH(WARN, "Live menu rows: %u of %u rows found on the main menu", removed, uint32_t(std::size(kHidden)));
        Store32(base, screen + 4, count);
        if (removed == 0)
            return;

        // The action id -> row index table, which the explicit neighbours go through, written
        // again for the moved rows; a hidden row's id falls back to row 0, the table's default.
        for (const HiddenRow& h : kHidden)
            Store32(base, screen + kIdTable + 4 * h.action, 0);
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t action = Load32(base, rows + i * kRowSize + 332);
            if (action < kIdTableSize)
                Store32(base, screen + kIdTable + 4 * action, i);
        }

        // Left and Right wrap inside a line on the Xbox 360 (Right on OPTIONS: SINGLE PLAYER).
        // Without the two rows the nearest-row search reaches the other line first, so each
        // line's ends get explicit neighbours (action ids at +436 left and +440 right).
        for (uint32_t line = 1; line <= 4; ++line)
        {
            int first = -1, last = -1;
            for (uint32_t i = 0; i < count; ++i)
                if (Load32(base, rows + i * kRowSize + 404) == line)
                {
                    if (first < 0)
                        first = int(i);
                    last = int(i);
                }
            if (first < 0 || first == last)
                continue;
            const uint32_t first_row = rows + uint32_t(first) * kRowSize, last_row = rows + uint32_t(last) * kRowSize;
            if (Load32(base, first_row + 436) == kNoNeighbour)
                Store32(base, first_row + 436, Load32(base, last_row + 332));
            if (Load32(base, last_row + 440) == kNoNeighbour)
                Store32(base, last_row + 440, Load32(base, first_row + 332));
        }
    }
}

PPC_FUNC(sub_820CA100)
{
    const uint32_t screen = ctx.r3.u32;
    const uint32_t rows = ctx.r5.u32;
    const bool outer = uint32_t(ctx.lr) == kOuterReturn;
    __imp__sub_820CA100(ctx, base);
    if (outer && Load32(base, screen) == kMainMenuScreen && Enabled(base))
        HideRows(base, screen, rows);
    if (outer)
        PbrMenuRows::AddPcSettingsRow(base, screen, rows);
}
