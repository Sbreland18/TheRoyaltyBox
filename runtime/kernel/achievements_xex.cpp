// Achievements::Load: the title's XDBF from the loaded XEX (see achievements.h). Apart from
// achievements.cpp so that file builds without guest memory (achievements_test.cpp).
#include "achievements.h"

#include "guest_memory.h"
#include "log.h"
#include "port_config.h"
#include "vfs.h"

#include <cstdio>

namespace Achievements
{
    namespace
    {
        // Condemned 2 (534507EF): achievements earned only in multiplayer, by their own text in
        // the XDBF's English strings (name | locked description): 10 Brick Wall "MP - Block it
        // away!", 15 Collector "Scan the MP goodies...", 17 Defender "MP Defense...", 26 Just
        // The Facts "MP Crime Scene Goodness", 29 Magellan "Explore all maps more than once!"
        // (the maps of the title's Game World context: the multiplayer maps), 30 A La Mode
        // "You've tasted each Multiplayer mode 5 times.", 31 MP Overachiever "Win a Deathmatch
        // game...", 33 Punch Drunk "MP - Duke of Queensbury Rules Only", 34 Restraint... Not
        // "Win Crime Scene games as SCU...", 35 Rush Champ "...in Bum Rush", 36 Serial Killer
        // "...in MP", 37 SKX "...Other players with the serial killer achievement", 39 Survivor
        // King "Bum Rush Survivor...", 42 Sidekick "...in Crime Scene mode". Online play is not
        // implemented (Phase 3), so these cannot be earned; the list says so.
        constexpr uint16_t kCondemned2Multiplayer[] = {10, 15, 17, 26, 29, 30, 31, 33, 34, 35, 36, 37, 39, 42};
    }

    void Load()
    {
        const uint32_t title_id = GuestMemory::TitleId();
        char name[16];
        snprintf(name, sizeof(name), "%08X", title_id);
        uint32_t address = 0, size = 0;
        if (title_id == 0 || !GuestMemory::FindXexResource(name, address, size) || address == 0)
        {
            LOG_KERNEL(WARN, "Achievements: the XEX has no \"%s\" resource (XDBF); none will unlock", name);
            return;
        }
        std::vector<Info> list;
        std::string error;
        // The XDBF string table of the language the game is told (graphics.ini Language; XDBF
        // language ids are XLanguage values), else English (1).
        const uint8_t* xdbf = GuestMemory::GuestToHost<const uint8_t>(address);
        const uint32_t language = Port::Config::Get().language;
        if (language != 1 && !ParseXdbf(xdbf, size, language, list, error))
        {
            LOG_KERNEL(INFO, "Achievements: no XDBF strings for language %u (%s); English instead", language, error.c_str());
            list.clear();
        }
        if (list.empty() && !ParseXdbf(xdbf, size, 1, list, error))
        {
            LOG_KERNEL(ERROR, "Achievements: XDBF at %08X (%u bytes) not read: %s", address, size, error.c_str());
            return;
        }
        if (title_id == 0x534507EF)
            for (Info& a : list)
                for (const uint16_t id : kCondemned2Multiplayer)
                    a.multiplayer = a.multiplayer || a.id == id;
        uint32_t total = 0;
        size_t icons = 0;
        for (const Info& a : list)
            total += a.gamerscore, icons += a.image_png.empty() ? 0 : 1;
        const size_t count = list.size();
        const auto file = Vfs::SaveDirectory() / "profile" / name / "achievements.json";
        LoadFrom(std::move(list), file, title_id);
        size_t earned = 0;
        for (const Info& a : List())
            earned += UnlockTime(a.id) != 0 ? 1 : 0;
        LOG_KERNEL(INFO, "Achievements: %zu in the title's XDBF (%u Gamerscore, %zu with icons; %u G reachable offline); %zu earned on this profile (%s)",
                   count, total, icons, OfflineGamerscore(), earned, file.string().c_str());
    }

}
