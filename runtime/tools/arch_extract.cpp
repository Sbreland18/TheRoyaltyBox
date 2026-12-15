// arch_extract: lists and extracts the members of the title's .Arch02 archives (read-only).
//
//   ArchExtract <archive> list [FILTER]
//   ArchExtract <archive> extract <OUT_DIR> [FILTER]
//   ArchExtract <archive> verify [FILTER]
//
// FILTER is a case-insensitive substring of the member path. `extract` writes
// <OUT_DIR>\<member path>; keep OUT_DIR under build\ (git-ignored: extracted files are game
// data). `verify` decodes every matching member and reports failures. Exit code 0 when every
// matching member decoded.

#include "game_archive.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    std::string Lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return s;
    }

    int Usage()
    {
        std::fprintf(stderr, "usage: ArchExtract <archive> list [FILTER]\n"
                             "       ArchExtract <archive> extract <OUT_DIR> [FILTER]\n"
                             "       ArchExtract <archive> verify [FILTER]\n");
        return 1;
    }
}

int main(int argc, char** argv)
{
    if (argc < 3)
        return Usage();
    const std::filesystem::path archive = argv[1];
    const std::string mode = argv[2];
    std::filesystem::path out_dir;
    int next = 3;
    if (mode == "extract")
    {
        if (argc < 4)
            return Usage();
        out_dir = argv[3];
        next = 4;
    }
    else if (mode != "list" && mode != "verify")
        return Usage();
    const std::string filter = argc > next ? Lower(argv[next]) : std::string();

    std::vector<GameArchive::Entry> entries;
    if (!GameArchive::List(archive, entries))
    {
        std::fprintf(stderr, "%s: not a readable archive\n", archive.string().c_str());
        return 1;
    }

    size_t matched = 0, failed = 0;
    uint64_t bytes = 0;
    const auto start = std::chrono::steady_clock::now();
    for (const GameArchive::Entry& e : entries)
    {
        if (!filter.empty() && Lower(e.path).find(filter) == std::string::npos)
            continue;
        ++matched;
        if (mode == "list")
        {
            std::printf("%12llu %12llu  type %u  %s\n", (unsigned long long)e.size, (unsigned long long)e.stored,
                        e.compression, e.path.c_str());
            continue;
        }
        std::vector<uint8_t> data;
        if (!GameArchive::Read(archive, e, data))
        {
            std::printf("FAIL %s\n", e.path.c_str());
            ++failed;
            continue;
        }
        bytes += data.size();
        if (mode == "extract")
        {
            std::string relative = e.path;
            std::replace(relative.begin(), relative.end(), '\\', '/');
            const std::filesystem::path file = out_dir / std::filesystem::path(relative);
            std::error_code ec;
            std::filesystem::create_directories(file.parent_path(), ec);
            std::ofstream out(file, std::ios::binary);
            out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
            if (!out)
            {
                std::printf("FAIL (write) %s\n", file.string().c_str());
                ++failed;
            }
        }
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%zu members matched, %zu failed", matched, failed);
    if (mode != "list")
        std::printf(", %.1f MB decoded in %.1f s", double(bytes) / 1048576.0, seconds);
    std::printf("\n");
    return failed == 0 ? 0 : 1;
}
