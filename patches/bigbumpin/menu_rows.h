// Big Bumpin': the front-end package's menu edits (live_menu_rows.cpp, pc_settings_rows.cpp),
// made by one read filter on d:\Packages\w_frontend_fetm.xen after its FNV-1a 64 hash is checked.
#pragma once

#include <cstdint>

namespace BbMenuRows
{
    // graphics.ini PcSettingsInOptions, and the title's code is as expected.
    bool PcSettingsRowWanted();
    // Adds the PC SETTINGS row to the Options screen of the package's stream, which ends at
    // `end` (it may grow to `limit`); returns the stream's new end. Rows removed before the
    // Options screen are allowed for: the screen is found by its record.
    uint32_t AddPcSettingsRow(uint8_t* data, uint32_t end, uint32_t limit);
}
