// wad_extract: lists, extracts and verifies the members of Pocketbike Racer's data360.wad /
// dataXB1.wad (read-only; extract into build\ or a scratch folder, never into the repository).
//
//   WadExtract <wad> list [FILTER]
//   WadExtract <wad> extract <OUT_DIR> [FILTER]
//   WadExtract <wad> verify [FILTER]
//
// FILTER is a case-insensitive substring of the member's path (e.g. FRONTEND/IMAGES/).
//
// The layout, worked out in round 66 from the file itself (all little-endian):
//   u32 magic 0x02001234, u32 (66), u32 name_bytes, then name_bytes of NUL-terminated names.
//   u32 files, u32 folders, u32 chunks, then chunks x u32: the file offset of each chunk.
//   The folder tree, pre-order, 16 bytes a record: u32 name (offset into the names), u32 count,
//   u32 kind, u32 0. A folder has kind < 0x01000000: its low bits are its number of
//   subfolders, `count` its number of files; its subfolders come first, then its files. A file
//   has kind = parts << 24 | first chunk: `parts` consecutive chunks make it, and `count` is
//   their compressed size.
//   A chunk is u32 inflated size, then one zlib stream (none when the size is 0) (the game links zlib 1.2.2,
//   "z_WADFile.c"); a file is its chunks' output, in order.

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    struct Member
    {
        std::string path;
        uint32_t first_chunk = 0, parts = 0, packed = 0;
    };

    class Wad
    {
    public:
        bool Open(const std::filesystem::path& path, std::string& error)
        {
            m_in.open(path, std::ios::binary);
            if (!m_in)
                return error = "cannot open the file", false;
            m_in.seekg(0, std::ios::end);
            m_size = uint64_t(m_in.tellg());
            std::vector<uint8_t> head;
            if (!Read(0, 12, head) || Le32(&head[0]) != 0x02001234u)
                return error = "not a Pocketbike Racer wad (magic)", false;
            const uint32_t name_bytes = Le32(&head[8]);
            std::vector<uint8_t> counts;
            if (!Read(12, name_bytes, m_names) || !Read(12 + uint64_t(name_bytes), 12, counts))
                return error = "truncated header", false;
            const uint32_t files = Le32(&counts[0]), folders = Le32(&counts[4]), chunks = Le32(&counts[8]);
            uint64_t p = 12 + uint64_t(name_bytes) + 12;
            std::vector<uint8_t> table;
            if (chunks > 1000000 || !Read(p, uint64_t(chunks) * 4, table))
                return error = "bad chunk table", false;
            m_chunks.resize(chunks);
            for (uint32_t i = 0; i < chunks; i++)
                m_chunks[i] = Le32(&table[size_t(i) * 4]);
            p += uint64_t(chunks) * 4;
            const uint64_t records = uint64_t(files) + folders;
            if (records > 1000000 || !Read(p, records * 16, m_tree))
                return error = "bad folder tree", false;
            m_cursor = 0;
            if (!Walk("", error, 0))
                return false;
            if (m_cursor != m_tree.size() || m_members.size() != files)
                return error = "folder tree does not match the header's counts", false;
            return true;
        }
        const std::vector<Member>& Members() const { return m_members; }

        // The member's bytes, or false with `error`.
        bool Inflate(const Member& m, std::vector<uint8_t>& out, std::string& error)
        {
            out.clear();
            for (uint32_t k = 0; k < m.parts; k++)
            {
                const uint32_t index = m.first_chunk + k;
                if (index >= m_chunks.size())
                    return error = "chunk index out of range", false;
                const uint64_t start = m_chunks[index];
                // A chunk ends where the next chunk in the file starts (or at the end of the file).
                uint64_t end = m_size;
                for (uint32_t c : m_chunks)
                    if (c > start && c < end)
                        end = c;
                std::vector<uint8_t> raw;
                if (end - start < 4 || !Read(start, end - start, raw))
                    return error = "chunk out of the file", false;
                const uint32_t inflated = Le32(raw.data());
                if (inflated == 0)
                    continue; // an empty member: the size alone, no stream (the shaders' MOTHER.TXT)
                const size_t at = out.size();
                out.resize(at + inflated);
                uLongf got = 0;
                // The stream may be followed by padding; inflate stops at its end.
                z_stream z{};
                z.next_in = raw.data() + 4;
                z.avail_in = uInt(raw.size() - 4);
                z.next_out = out.data() + at;
                z.avail_out = uInt(inflated);
                if (inflateInit(&z) != Z_OK)
                    return error = "zlib init failed", false;
                const int r = inflate(&z, Z_FINISH);
                got = z.total_out;
                inflateEnd(&z);
                if (r != Z_STREAM_END || got != inflated)
                    return error = "chunk " + std::to_string(index) + " does not inflate to its size", false;
            }
            return true;
        }

    private:
        static uint32_t Le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
        bool Read(uint64_t at, uint64_t n, std::vector<uint8_t>& out)
        {
            if (at + n > m_size)
                return false;
            out.resize(size_t(n));
            m_in.clear();
            m_in.seekg(std::streamoff(at));
            return bool(m_in.read(reinterpret_cast<char*>(out.data()), std::streamsize(n)));
        }
        std::string Name(uint32_t offset) const
        {
            if (offset >= m_names.size())
                return "?";
            const auto* s = reinterpret_cast<const char*>(m_names.data() + offset);
            return std::string(s, strnlen(s, m_names.size() - offset));
        }
        bool Next(uint32_t (&r)[4])
        {
            if (m_cursor + 16 > m_tree.size())
                return false;
            for (int i = 0; i < 4; i++)
                r[i] = Le32(&m_tree[m_cursor + size_t(i) * 4]);
            m_cursor += 16;
            return true;
        }
        bool Walk(const std::string& parent, std::string& error, int depth)
        {
            uint32_t r[4];
            if (depth > 64 || !Next(r) || (r[2] >> 24) != 0)
                return error = "bad folder record", false;
            const std::string folder = parent + Name(r[0]) + "/";
            for (uint32_t i = 0; i < (r[2] & 0xFFFFFFu); i++)
                if (!Walk(folder, error, depth + 1))
                    return false;
            for (uint32_t i = 0; i < r[1]; i++)
            {
                uint32_t f[4];
                if (!Next(f) || (f[2] >> 24) == 0)
                    return error = "bad file record", false;
                m_members.push_back({folder + Name(f[0]), f[2] & 0xFFFFFFu, f[2] >> 24, f[1]});
            }
            return true;
        }

        std::ifstream m_in;
        uint64_t m_size = 0;
        std::vector<uint8_t> m_names, m_tree;
        std::vector<uint32_t> m_chunks;
        size_t m_cursor = 0;
        std::vector<Member> m_members;
    };

    bool Matches(const std::string& path, const std::string& filter)
    {
        if (filter.empty())
            return true;
        auto lower = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            return s;
        };
        return lower(path).find(lower(filter)) != std::string::npos;
    }
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: WadExtract <wad> list [FILTER]\n"
                             "       WadExtract <wad> extract <OUT_DIR> [FILTER]\n"
                             "       WadExtract <wad> verify [FILTER]\n");
        return 2;
    }
    Wad wad;
    std::string error;
    if (!wad.Open(argv[1], error))
    {
        std::fprintf(stderr, "%s: %s\n", argv[1], error.c_str());
        return 1;
    }
    const std::string mode = argv[2];
    const bool extract = mode == "extract";
    if (extract && argc < 4)
        return 2;
    const std::string filter = argc > (extract ? 4 : 3) ? argv[extract ? 4 : 3] : "";
    size_t shown = 0, failed = 0;
    uint64_t bytes = 0;
    std::vector<uint8_t> data;
    for (const Member& m : wad.Members())
    {
        if (!Matches(m.path, filter))
            continue;
        shown++;
        if (mode == "list")
        {
            std::printf("%10u %u %s\n", m.packed, m.parts, m.path.c_str());
            continue;
        }
        if (!wad.Inflate(m, data, error))
        {
            std::fprintf(stderr, "%s: %s\n", m.path.c_str(), error.c_str());
            failed++;
            continue;
        }
        bytes += data.size();
        if (extract)
        {
            const std::filesystem::path out = std::filesystem::path(argv[3]) / m.path;
            std::filesystem::create_directories(out.parent_path());
            std::ofstream(out, std::ios::binary).write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
        }
    }
    std::printf("%zu members%s, %llu bytes inflated, %zu failed\n", shown, filter.empty() ? "" : " matched",
                static_cast<unsigned long long>(bytes), failed);
    return failed == 0 ? 0 : 1;
}
