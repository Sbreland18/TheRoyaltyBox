// Big Bumpin': the main menu without its "Xbox Live" and "LEADERBOARD" rows (CLAUDE.md "Clean
// Multiplayer Menu"; graphics.ini HideLiveMenuEntries, effective while SystemLinkOffline is on).
// Both rows only lead to sign-in and LIVE screens in this port.
//
// The menu is data: the scene package d:\Packages\w_frontend_fetm.xen (204800 bytes, read whole
// by one NtReadFile at offset 0 whose completion APC is the package streamer's, 8212F721 with
// context 8212A9E8). Its layout (offsets in the disc file):
//   0x00000  header: 7833A44E, the stream's offset 0x1000, then block numbers of the pak tables
//            (0x2F: file names "w_frontend.fetm", "FilenameTable.pak.sys"; 0x30: the directory).
//   0x30020  directory entry of the stream: 00000001 D86EEC94 0002D4BB; the last word is its
//            size: the stream ends at 0x1000 + 0x2D4BB = 0x2E4BB, after its closing `07 "end"`.
//   0x01000  the stream: tagged values, 01 b (byte), 05 xxxxxxxx (u32), 06 xxxxxxxx (float),
//            07 text 00 (string), big-endian. A scene node record is
//              07 type, 07 name, 07 entity class, then the class hash (05 x4, the hash words of
//              the class's static descriptor: CMenuItemAccessLiveString 3F163EC5 / 0 / C3D9AF0E /
//              60FCBD22) and the entity's fields, then 07 C<class> and the transform (01 01, then
//              06 x, 06 y, 06 z, 06 scale x3, ...), and last 01 a 01 n: n = the number of child
//              records that follow it (a = n on nodes with children, 0x40 on leaves).
//            The menu screen os_03_MainMenu (overlayset, class FrontEndMenu) at 0x1497 - 1 ends with
//            01 10 01 10 (0x15E8): its 16 children, the rows (refpoint, one stringoverlay child
//            each, 01 01 01 01) and the cursor and dot textures. Rows and text positions (y of
//            the row's stringoverlay; every row's own transform is -300, 0, 200):
//              0x015EC strItemLocalGame_MainMenu    SINGLE PLAYER  y 147.5 @ 0x017BB
//              0x038A2 strItemLocalMulti_MainMenu   MULTIPLAYER    y 128.5 @ 0x03A73
//              0x02386 strItemXboxLiveGame 001      Xbox Live      y 110.0 @ 0x02523  (to 0x02630)
//              0x018C3 strItemLeaderBoard           LEADERBOARD    y  90.0 @ 0x01A6C  (to 0x01B6F)
//              0x01B6F strItemAchievements          ACHIEVEMENTS   y  70.0 @ 0x01D1A
//              0x01E1E strItemHelpAndOptions        OPTIONS        y  48.5 @ 0x01FC4
//              0x020C7 strItemLaunchCharCreator     CREATE CHAR.   y  27.5 @ 0x02280
//            A row's entity fields start (after the class hash and a count byte, 01 16 or 01 22)
//            with five name hashes: one more reference, then the rows Up, Down, Left and Right
//            of it (Left and Right name the row itself). The menu's cursor step sub_82577A78
//            (current row at +660) asks the current row for the next one (lwz r11,180(r11) /
//            bctrl) and moves to it with no null check (lwz r11,0(r31) / lwz r11,156(r11) /
//            bctrl), so a link to a missing row is fatal. Name hashes: SINGLE PLAYER 871B394A,
//            MULTIPLAYER 9AB437FF, Xbox Live 0B35D4CB, LEADERBOARD CEA9A618, ACHIEVEMENTS
//            A26325DB, OPTIONS 8A440154, CREATE CHARACTER 8B852996; the two links that name the
//            removed rows: MULTIPLAYER's Down @ 0x03900 (0B35D4CB) and ACHIEVEMENTS' Up @ 0x01BC4
//            (CEA9A618).
//
// The patch (a read filter, runtime/kernel/vfs.h): when that read returns the whole file and its
// FNV-1a 64 hash is the disc's, it removes the two row records with their text (0x018C3-0x01B6F,
// 0x02386-0x02630) from the stream, links MULTIPLAYER and ACHIEVEMENTS to each other (Down / Up),
// lowers os_03_MainMenu's child count to 14, moves ACHIEVEMENTS,
// OPTIONS and CREATE CHARACTER up into the freed places (y 110, 90, 70), moves the rest of the
// stream down, clears the freed bytes at its end and lowers the directory's size word. So the menu
// is built, drawn and navigated with five rows. Any other contents: nothing changes, a LOG_PATCH
// warning is written.
#include "log.h"
#include "menu_rows.h"
#include "port_config.h"
#include "vfs.h"

#include <cctype>
#include <cstring>
#include <string>

namespace
{
    constexpr const char* kFileName = "w_frontend_fetm.xen";
    constexpr uint32_t kFileSize = 204800;
    constexpr uint64_t kFileHash = 0x398E138CF553A31Dull; // FNV-1a 64 of the disc file

    constexpr uint32_t kStreamStart = 0x1000;
    constexpr uint32_t kSizeWord = 0x30028;
    constexpr uint32_t kStreamSize = 0x2D4BB;
    constexpr uint32_t kStreamEndLimit = 0x2F000; // the file name table (block 0x2F) starts here
    constexpr uint32_t kMenuChildCounts = 0x15E8; // 01 10 01 10
    constexpr uint8_t kMenuChildren = 16;

    struct Cut
    {
        uint32_t begin, end;
        const char* name;
    };
    constexpr Cut kCuts[] = {{0x02386, 0x02630, "Xbox Live"}, {0x018C3, 0x01B6F, "LEADERBOARD"}}; // highest first

    struct Move
    {
        uint32_t y_offset;
        float from, to;
    };
    constexpr Move kMoves[] = {{0x01D1A, 70.0f, 110.0f}, {0x01FC4, 48.5f, 90.0f}, {0x02280, 27.5f, 70.0f}};

    struct Relink
    {
        uint32_t offset, from, to;
        const char* what;
    };
    constexpr uint32_t kMultiplayer = 0x9AB437FF, kAchievements = 0xA26325DB, kXboxLive = 0x0B35D4CB,
                       kLeaderboard = 0xCEA9A618;
    constexpr Relink kRelinks[] = {{0x03900, kXboxLive, kAchievements, "MULTIPLAYER down"},
                                   {0x01BC4, kLeaderboard, kMultiplayer, "ACHIEVEMENTS up"}};

    uint64_t Fnv1a64(const uint8_t* data, uint32_t size)
    {
        uint64_t h = 0xCBF29CE484222325ull;
        for (uint32_t i = 0; i < size; ++i)
            h = (h ^ data[i]) * 0x100000001B3ull;
        return h;
    }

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

    float LoadFloat(const uint8_t* p)
    {
        const uint32_t v = Load32(p);
        float f;
        std::memcpy(&f, &v, 4);
        return f;
    }

    void StoreFloat(uint8_t* p, float f)
    {
        uint32_t v;
        std::memcpy(&v, &f, 4);
        Store32(p, v);
    }

    bool IsMenuPackage(const std::string& path)
    {
        const size_t n = std::strlen(kFileName);
        if (path.size() < n + 1)
            return false;
        const char sep = path[path.size() - n - 1];
        if (sep != '\\' && sep != '/')
            return false;
        for (size_t i = 0; i < n; ++i)
            if (std::tolower(static_cast<unsigned char>(path[path.size() - n + i])) != kFileName[i])
                return false;
        return true;
    }

    bool Enabled()
    {
        static const bool enabled = [] {
            const Port::Config& c = Port::Config::Get();
            const bool on = c.hide_live_menu_entries && c.system_link_offline;
            if (!on)
                LOG_PATCH(INFO, "Live menu rows: off (HideLiveMenuEntries %s, SystemLinkOffline %s)",
                          c.hide_live_menu_entries ? "on" : "off", c.system_link_offline ? "on" : "off");
            return on;
        }();
        return enabled;
    }

    uint32_t HideRows(uint8_t* data, uint32_t end);

    void Filter(const std::string& guest_path, uint64_t offset, uint8_t* data, uint32_t size)
    {
        if (!IsMenuPackage(guest_path))
            return;
        const bool live = Enabled(), pc_settings = BbMenuRows::PcSettingsRowWanted();
        if (!live && !pc_settings)
            return;
        if (offset != 0 || size != kFileSize)
        {
            LOG_PATCH(WARN, "Live menu rows: %s read @%llu len %u, not whole; menus left as they are", guest_path.c_str(),
                      static_cast<unsigned long long>(offset), size);
            return;
        }
        if (const uint64_t hash = Fnv1a64(data, size); hash != kFileHash)
        {
            LOG_PATCH(WARN, "Live menu rows: %s hash %016llX, expected %016llX; menus left as they are", guest_path.c_str(),
                      static_cast<unsigned long long>(hash), static_cast<unsigned long long>(kFileHash));
            return;
        }
        // The hash fixes every byte; these checks only document what the offsets hold.
        if (Load32(data + kSizeWord) != kStreamSize || data[kMenuChildCounts + 1] != kMenuChildren ||
            data[kMenuChildCounts + 3] != kMenuChildren || std::memcmp(data + kCuts[0].begin, "\x07refpoint", 9) != 0 ||
            std::memcmp(data + kCuts[1].begin, "\x07refpoint", 9) != 0)
        {
            LOG_PATCH(WARN, "Live menu rows: unexpected layout; main menu left as it is");
            return;
        }
        for (const Move& m : kMoves)
            if (LoadFloat(data + m.y_offset) != m.from)
            {
                LOG_PATCH(WARN, "Live menu rows: unexpected row position @%05X; main menu left as it is", m.y_offset);
                return;
            }

        for (const Relink& r : kRelinks)
            if (Load32(data + r.offset) != r.from)
            {
                LOG_PATCH(WARN, "Live menu rows: unexpected %s link @%05X; main menu left as it is", r.what, r.offset);
                return;
            }

        uint32_t end = kStreamStart + kStreamSize;
        if (live)
            end = HideRows(data, end);
        if (pc_settings)
            end = BbMenuRows::AddPcSettingsRow(data, end, kStreamEndLimit);
        Store32(data + kSizeWord, end - kStreamStart);
    }

    // Removes the two rows (the stream ends at `end`); returns the stream's new end.
    uint32_t HideRows(uint8_t* data, uint32_t end)
    {
        for (const Move& m : kMoves)
            StoreFloat(data + m.y_offset, m.to);
        for (const Relink& r : kRelinks)
            Store32(data + r.offset, r.to);
        const uint8_t children = uint8_t(kMenuChildren - std::size(kCuts));
        data[kMenuChildCounts + 1] = children;
        data[kMenuChildCounts + 3] = children;
        for (const Cut& c : kCuts)
        {
            const uint32_t length = c.end - c.begin;
            std::memmove(data + c.begin, data + c.end, end - c.end);
            end -= length;
            std::memset(data + end, 0, length);
            LOG_PATCH(INFO, "Live menu rows: main menu row %s removed (%u bytes)", c.name, length);
        }
        return end;
    }

    [[maybe_unused]] const bool g_registered = (Vfs::AddReadFilter(Filter), true);
}
