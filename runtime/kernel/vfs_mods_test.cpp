// vfs.h, /mods/ loose files (CLAUDE.md §7.3): <mods>\<archive path> replaces the disc's loose
// Game folder file of that path and any disc file of the same path; other files and the save
// folder are untouched. Builds a made-up disc and mods folder in a temporary directory (no game
// data needed). The archive side (patches/mods_archive.cpp) asks Vfs::HasModFile and opens
// game:\<path>, which is the case checked last. Exit code 0 on success.

#include "vfs.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace
{
    namespace fs = std::filesystem;
    int g_failures = 0;
    void Expect(bool ok, const char* what)
    {
        std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok)
            g_failures++;
    }
    void Touch(const fs::path& file)
    {
        fs::create_directories(file.parent_path());
        std::ofstream(file) << "x";
    }
    bool Same(const fs::path& a, const fs::path& b)
    {
        std::error_code ec;
        return fs::equivalent(a, b, ec);
    }
}

int main()
{
    const fs::path root = fs::temp_directory_path() / "condemned2_vfs_mods_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path disc = root / "disc", mods = root / "mods", save = root / "save";
    Touch(disc / "Game" / "interface" / "menu" / "movies" / "esrb.vid");
    Touch(disc / "Game" / "interface" / "menu" / "movies" / "wbglogo2.vid");
    Touch(disc / "autoexec.cfg");
    Touch(mods / "interface" / "menu" / "movies" / "esrb.vid");
    Touch(mods / "fx" / "tracertest.fxp");
    Touch(mods / "autoexec.cfg");
    fs::create_directories(save);

    Vfs::SetGameDirectory(disc);
    Vfs::SetSaveDirectory(save);
    Vfs::SetModsDirectory(mods);

    fs::path host;
    Expect(Vfs::Resolve("d:\\Game\\interface\\menu\\movies\\esrb.vid", host) &&
               Same(host, mods / "interface" / "menu" / "movies" / "esrb.vid"),
           "d:\\Game\\<path> takes <mods>\\<path>");
    Expect(Vfs::Resolve("d:\\GAME\\Interface\\Menu\\Movies\\ESRB.vid", host) &&
               Same(host, mods / "interface" / "menu" / "movies" / "esrb.vid"),
           "case-insensitive");
    Expect(Vfs::Resolve("d:\\Game\\interface\\menu\\movies\\wbglogo2.vid", host) &&
               Same(host, disc / "Game" / "interface" / "menu" / "movies" / "wbglogo2.vid"),
           "a file without a mod stays on the disc");
    Expect(Vfs::Resolve("game:\\autoexec.cfg", host) && Same(host, mods / "autoexec.cfg"),
           "a disc file of the same path is replaced");
    Expect(Vfs::HasModFile("fx\\tracertest.fxp") && Vfs::HasModFile("fx/tracertest.fxp"),
           "HasModFile finds an archive path ('\\' or '/')");
    Expect(!Vfs::HasModFile("fx\\world.fxp") && !Vfs::HasModFile(""), "HasModFile: no file, no match");
    Expect(Vfs::Resolve("game:\\fx\\tracertest.fxp", host) && Same(host, mods / "fx" / "tracertest.fxp"),
           "the hook's game:\\<path> opens the mod file");
    bool writable = true;
    Expect(Vfs::Resolve("d:\\Save\\checkpoint.sav", host, &writable) && writable &&
               host.parent_path() == save,
           "saves are not redirected");

    Vfs::SetModsDirectory({});
    Expect(Vfs::Resolve("game:\\autoexec.cfg", host) && Same(host, disc / "autoexec.cfg") &&
               !Vfs::HasModFile("fx\\tracertest.fxp"),
           "no mods folder: the disc");

    fs::remove_all(root, ec);
    std::printf("%s\n", g_failures == 0 ? "PASS" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
