// lzx_decoder.h and game_archive.h, type-9 members (no game data needed). The test writes its own
// small LZX streams with a minimal encoder, wraps them the way the title's archives do (frames,
// chunk words, 'X' padding, a stored chunk), packs them in a made-up RATL archive and reads them
// back. What the streams cover: the E8 header bit, a verbatim block whose trees are sent through
// the pretree, literals, a match with extra bits, a repeated-offset match after the offsets
// moved, uncompressed blocks (1-16 bits of alignment, the repeated offsets, an odd size with no
// pad byte), a state reset per chunk, and bad input failing cleanly. Exit code 0 on success.

#include "game_archive.h"
#include "lzx_decoder.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    int g_failures = 0;
    void Expect(bool ok, const char* what)
    {
        std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok)
            g_failures++;
    }

    // Bits most significant first, into 16-bit little-endian words.
    class BitWriter
    {
    public:
        void Put(uint32_t value, int n)
        {
            for (int i = n - 1; i >= 0; --i)
            {
                m_word = uint16_t(m_word << 1 | ((value >> i) & 1));
                if (++m_count == 16)
                    FlushWord();
            }
        }
        // Pad to the next 16-bit boundary with zeros; a whole word when already on one (the
        // uncompressed block's 1-16 bits).
        void AlignForBytes()
        {
            Put(0, 16 - m_count);
        }
        void Finish()
        {
            if (m_count != 0)
                Put(0, 16 - m_count);
        }
        std::vector<uint8_t> bytes;

    private:
        void FlushWord()
        {
            bytes.push_back(uint8_t(m_word));
            bytes.push_back(uint8_t(m_word >> 8));
            m_word = 0;
            m_count = 0;
        }
        uint16_t m_word = 0;
        int m_count = 0;
    };

    void PutLe32(std::vector<uint8_t>& out, uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            out.push_back(uint8_t(v >> (8 * i)));
    }
    void PutBe16(std::vector<uint8_t>& out, uint32_t v)
    {
        out.push_back(uint8_t(v >> 8));
        out.push_back(uint8_t(v));
    }
    void PutBe32(std::vector<uint8_t>& out, uint32_t v)
    {
        PutBe16(out, v >> 16);
        PutBe16(out, v & 0xFFFF);
    }
    void PutBe64(std::vector<uint8_t>& out, uint64_t v)
    {
        PutBe32(out, uint32_t(v >> 32));
        PutBe32(out, uint32_t(v));
    }

    // Tree lengths through a pretree whose 20 codes are all 5 bits (code = symbol): each length
    // is sent as z = (previous - length) mod 17, previous being 0 in a fresh stream.
    void PutLengths(BitWriter& w, const std::vector<int>& lengths)
    {
        for (int i = 0; i < 20; ++i)
            w.Put(5, 4);
        for (int len : lengths)
            w.Put(uint32_t((17 - len) % 17), 5);
    }

    // "ababababab": literals 'a' 'b', a match at slot 4 (offset 2 + 1 extra bit = 2, length 3),
    // then slot 0 (the repeated offset, now 2) for 5 bytes. Main codes: 2 bits each for 'a',
    // 'b', 259 (slot 0, length 5) and 289 (slot 4, length 3), canonical order 00 01 10 11.
    std::vector<uint8_t> VerbatimFrame()
    {
        BitWriter w;
        w.Put(0, 1);  // no E8 translation
        w.Put(1, 3);  // verbatim block
        w.Put(10, 24);
        std::vector<int> main(256 + 34 * 8, 0);
        main['a'] = main['b'] = main[259] = main[289] = 2;
        PutLengths(w, std::vector<int>(main.begin(), main.begin() + 256));
        PutLengths(w, std::vector<int>(main.begin() + 256, main.end()));
        PutLengths(w, std::vector<int>(249, 0)); // no length tree
        w.Put(0, 2);                              // 'a'
        w.Put(1, 2);                              // 'b'
        w.Put(3, 2);                              // 289: slot 4, length 3
        w.Put(0, 1);                              //   extra bit 0: offset 4 - 2 + 0 = 2
        w.Put(2, 2);                              // 259: slot 0 (R0 = 2), length 5
        w.Finish();
        return w.bytes;
    }

    // Two uncompressed blocks: "Hello" (odd, no pad byte follows) and "!!".
    std::vector<uint8_t> UncompressedFrame()
    {
        BitWriter w;
        w.Put(0, 1);
        w.Put(3, 3);
        w.Put(5, 24);
        w.AlignForBytes();
        std::vector<uint8_t> out = w.bytes;
        PutLe32(out, 1);
        PutLe32(out, 1);
        PutLe32(out, 1);
        for (char c : std::string("Hello"))
            out.push_back(uint8_t(c));
        BitWriter w2;
        w2.Put(3, 3);
        w2.Put(2, 24);
        w2.AlignForBytes();
        out.insert(out.end(), w2.bytes.begin(), w2.bytes.end());
        PutLe32(out, 7);
        PutLe32(out, 8);
        PutLe32(out, 9);
        out.push_back('!');
        out.push_back('!');
        return out;
    }

    // One XMemDecompress call's bytes: a frame with the 0xFF header (output size given).
    std::vector<uint8_t> Call(const std::vector<uint8_t>& frame, uint32_t out_size)
    {
        std::vector<uint8_t> out{0xFF};
        PutBe16(out, out_size);
        PutBe16(out, uint32_t(frame.size()));
        out.insert(out.end(), frame.begin(), frame.end());
        return out;
    }

    // A chunk word, its bytes and the 'X' padding.
    void PutChunk(std::vector<uint8_t>& member, const std::vector<uint8_t>& bytes, bool stored)
    {
        PutBe32(member, stored ? 0xF0000000u | uint32_t(bytes.size()) : uint32_t(bytes.size()));
        member.insert(member.end(), bytes.begin(), bytes.end());
        while (member.size() % 4 != 0)
            member.push_back('X');
    }
}

int main()
{
    std::string error;
    const std::string verbatim_text = "ababababab";
    {
        Lzx::Decoder decoder(17);
        std::vector<uint8_t> out;
        const std::vector<uint8_t> call = Call(VerbatimFrame(), 10);
        const bool ok = Lzx::DecompressCall(decoder, call.data(), call.size(), out, error);
        Expect(ok && std::string(out.begin(), out.end()) == verbatim_text,
               "verbatim block: literals, extra-bit match, repeated offset");
        if (!ok)
            std::printf("      %s\n", error.c_str());
    }
    {
        Lzx::Decoder decoder(17);
        std::vector<uint8_t> out;
        const std::vector<uint8_t> call = Call(UncompressedFrame(), 7);
        const bool ok = Lzx::DecompressCall(decoder, call.data(), call.size(), out, error);
        Expect(ok && std::string(out.begin(), out.end()) == "Hello!!",
               "uncompressed blocks: alignment, offsets, odd size without a pad byte");
        if (!ok)
            std::printf("      %s\n", error.c_str());
    }

    // A member: an LZX chunk, a stored chunk, another LZX chunk (a fresh stream, with its own
    // E8 bit), as the title's archives lay them out.
    std::vector<uint8_t> member;
    PutChunk(member, Call(VerbatimFrame(), 10), false);
    const std::string stored_text = "stored chunk";
    PutChunk(member, std::vector<uint8_t>(stored_text.begin(), stored_text.end()), true);
    PutChunk(member, Call(UncompressedFrame(), 7), false);
    const std::string member_text = verbatim_text + stored_text + "Hello!!";
    {
        std::vector<uint8_t> out;
        const bool ok = Lzx::DecompressMember(member.data(), member.size(), member_text.size(), out, error);
        Expect(ok && std::string(out.begin(), out.end()) == member_text,
               "member: chunk words, 'X' padding, stored chunk, reset per chunk");
        if (!ok)
            std::printf("      %s\n", error.c_str());
    }
    {
        std::vector<uint8_t> bad = member;
        bad[0] = 0x7F; // a chunk word that is neither a size nor a stored chunk
        std::vector<uint8_t> out;
        Expect(!Lzx::DecompressMember(bad.data(), bad.size(), member_text.size(), out, error),
               "bad chunk word fails");
        std::vector<uint8_t> truncated(member.begin(), member.begin() + 12);
        Expect(!Lzx::DecompressMember(truncated.data(), truncated.size(), member_text.size(), out, error),
               "truncated member fails");
        std::vector<uint8_t> garbage(64, 0xA5);
        Lzx::Decoder decoder(17);
        Expect(!decoder.DecodeFrame(garbage.data(), garbage.size(), 32768, out, error), "garbage frame fails");
    }

    // A made-up RATL v3 archive with that member as type 9 and a stored member as type 0.
    namespace fs = std::filesystem;
    const fs::path path = fs::temp_directory_path() / "condemned2_lzx_test.Arch02";
    {
        const std::string strings = std::string("\0", 1) + "folder" + std::string("\0", 1) + "packed.bin" +
                                    std::string("\0", 1) + "plain.txt" + std::string("\0", 1);
        const uint32_t folder_name = 1, packed_name = 8, plain_name = 19;
        const std::string plain = "plain member";
        std::vector<uint8_t> a;
        a.insert(a.end(), {'R', 'A', 'T', 'L'});
        PutBe32(a, 3);
        PutBe32(a, uint32_t(strings.size()));
        PutBe32(a, 1); // folders
        PutBe32(a, 2); // files
        a.resize(48, 0);
        a.insert(a.end(), strings.begin(), strings.end());
        const uint64_t data_at = a.size() + 2 * 32 + 16;
        PutBe32(a, packed_name);
        PutBe64(a, data_at);
        PutBe64(a, member.size());
        PutBe64(a, member_text.size());
        PutBe32(a, 9);
        PutBe32(a, plain_name);
        PutBe64(a, data_at + member.size());
        PutBe64(a, plain.size());
        PutBe64(a, plain.size());
        PutBe32(a, 0);
        PutBe32(a, folder_name);
        PutBe32(a, 0);
        PutBe32(a, 0);
        PutBe32(a, 2);
        a.insert(a.end(), member.begin(), member.end());
        a.insert(a.end(), plain.begin(), plain.end());
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(a.data()), std::streamsize(a.size()));

        std::vector<GameArchive::Entry> entries;
        const bool listed = GameArchive::List(path, entries);
        Expect(listed && entries.size() == 2 && entries[0].path == "folder\\packed.bin" &&
                   entries[0].compression == 9 && entries[1].compression == 0,
               "archive lists the members and their compression");
        std::vector<uint8_t> out;
        Expect(listed && entries.size() == 2 && GameArchive::Read(path, entries[0], out) &&
                   std::string(out.begin(), out.end()) == member_text,
               "archive reads a type-9 member");
        Expect(listed && entries.size() == 2 && GameArchive::Read(path, entries[1], out) &&
                   std::string(out.begin(), out.end()) == plain,
               "archive reads a stored member");
    }
    std::error_code ec;
    fs::remove(path, ec);

    std::printf("%s\n", g_failures == 0 ? "PASS" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
