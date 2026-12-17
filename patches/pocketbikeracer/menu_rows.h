// Pocketbike Racer: the front-end screens' row edits (live_menu_rows.cpp, pc_settings_rows.cpp),
// applied where live_menu_rows.cpp's sub_820CA100 hook sees a screen's rows before they are
// copied and laid out.
#pragma once

#include <cstdint>

namespace PbrMenuRows
{
    // The outermost parse of a screen's rows returned: `screen` (its id at +0, the row count at
    // +4) and its row buffer `rows` (488-byte records).
    void AddPcSettingsRow(uint8_t* base, uint32_t screen, uint32_t rows);
}
