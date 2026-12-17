// button_glyphs.h: PNG decoding, XUIZ package reading, and the PlayStation versions drawn from a
// stand-in ball (no game data needed). Exit code 0 on success.
//
// With BK_GLYPH_PREVIEW=<assets.xzp>;<folder> set, it also draws the PlayStation versions
// of the package's own images and writes them to the folder as DDS (development: to look at
// them; nothing is written otherwise).

#include "button_glyphs.h"
#include "material_overrides.h"

#include <zlib.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <tuple>
#include <string>

namespace
{
    int g_failures = 0;
    void Expect(bool ok, const char* what)
    {
        std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok)
            g_failures++;
    }

    void Put32(std::vector<uint8_t>& v, uint32_t x)
    {
        for (int s = 24; s >= 0; s -= 8)
            v.push_back(uint8_t(x >> s));
    }
    // An 8-bit RGBA PNG of the given pixels: rows with filter 1 (sub) in one stored deflate
    // block (the build has zlib's inflate only). Chunk CRCs are not checked by the decoder.
    std::vector<uint8_t> MakePng(uint32_t w, uint32_t h, const std::vector<uint8_t>& rgba)
    {
        std::vector<uint8_t> raw;
        for (uint32_t y = 0; y < h; y++)
        {
            raw.push_back(1);
            for (uint32_t i = 0; i < w * 4; i++)
                raw.push_back(uint8_t(rgba[y * w * 4 + i] - (i >= 4 ? rgba[y * w * 4 + i - 4] : 0)));
        }
        std::vector<uint8_t> z = {0x78, 0x01, 0x01, uint8_t(raw.size()), uint8_t(raw.size() >> 8), uint8_t(~raw.size()),
                                  uint8_t(~raw.size() >> 8)};
        z.insert(z.end(), raw.begin(), raw.end());
        Put32(z, uint32_t(adler32(adler32(0, nullptr, 0), raw.data(), uInt(raw.size()))));
        std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
        auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
            Put32(png, uint32_t(data.size()));
            png.insert(png.end(), type, type + 4);
            png.insert(png.end(), data.begin(), data.end());
            Put32(png, 0);
        };
        std::vector<uint8_t> ihdr;
        Put32(ihdr, w), Put32(ihdr, h);
        ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
        chunk("IHDR", ihdr);
        chunk("IDAT", z);
        chunk("IEND", {});
        return png;
    }

    // A stand-in for the title's ball: a 40 x 40 green disc of radius 16 with a dark rim and a
    // black bar across its middle for the letter. Upload layout (B, G, R, A).
    std::vector<uint8_t> StandInBall()
    {
        std::vector<uint8_t> t(40 * 40 * 4, 0);
        for (int y = 0; y < 40; y++)
            for (int x = 0; x < 40; x++)
            {
                const float d = std::hypot(x + 0.5f - 20.0f, y + 0.5f - 20.0f);
                uint8_t* p = &t[(y * 40 + x) * 4];
                if (d > 17.0f)
                    continue;
                p[3] = 255;
                if (d > 15.5f)
                    continue; // rim: black
                p[1] = uint8_t(150 + y * 2), p[0] = 30, p[2] = 40;
                if (std::abs(y - 20) < 3 && std::abs(x - 20) < 8)
                    p[0] = p[1] = p[2] = 5; // the letter
            }
        return t;
    }
}

int main()
{
    {
        std::vector<uint8_t> rgba(3 * 2 * 4);
        for (size_t i = 0; i < rgba.size(); i++)
            rgba[i] = uint8_t(i * 37 + 11);
        uint32_t w = 0, h = 0;
        std::vector<uint8_t> out;
        std::string error;
        Expect(ButtonGlyphs::DecodePng(MakePng(3, 2, rgba), w, h, out, error) && w == 3 && h == 2 && out == rgba,
               "PNG: 3x2 RGBA decoded exactly");
        std::vector<uint8_t> bad = MakePng(3, 2, rgba);
        bad[25] = 2; // RGB
        Expect(!ButtonGlyphs::DecodePng(bad, w, h, out, error), "PNG: not RGBA refused");
        Expect(!ButtonGlyphs::DecodePng({1, 2, 3}, w, h, out, error), "PNG: not a PNG refused");
    }
    {
        // XUIZ: two files, each followed by a trailer its size does not include.
        std::vector<uint8_t> dir = {0, 2}, body;
        auto add = [&](const std::string& name, const std::vector<uint8_t>& data) {
            Put32(dir, uint32_t(data.size()));
            Put32(dir, uint32_t(body.size()));
            dir.push_back(uint8_t(name.size()));
            for (char ch : name)
                dir.push_back(0), dir.push_back(uint8_t(ch));
            body.insert(body.end(), data.begin(), data.end());
            body.insert(body.end(), 9, 0xEE); // trailer
        };
        add("A.png", {1, 2, 3});
        add("skin.xur", {4, 5});
        std::vector<uint8_t> file = {'X', 'U', 'I', 'Z'};
        Put32(file, 1), Put32(file, uint32_t(22 + dir.size() - 2 + body.size())), Put32(file, 1), Put32(file, uint32_t(dir.size() - 2));
        file.insert(file.end(), dir.begin(), dir.end());
        file.insert(file.end(), body.begin(), body.end());
        std::unordered_map<std::string, std::vector<uint8_t>> files;
        std::string error;
        Expect(ButtonGlyphs::ReadPackage(file, files, error) && files.size() == 2 && files["A.png"] == std::vector<uint8_t>{1, 2, 3} &&
                   files["skin.xur"] == std::vector<uint8_t>{4, 5},
               "XUIZ: files read without their trailers");
        file.resize(30);
        files.clear();
        Expect(!ButtonGlyphs::ReadPackage(file, files, error), "XUIZ: truncated package refused");
    }
    {
        const std::vector<uint8_t> ball = StandInBall();
        const ButtonGlyphs::Image ps = ButtonGlyphs::Generate(ButtonGlyphs::Kind::FaceA, 40, 40, ball.data());
        Expect(ps.width == 40 && ps.height == 40 && ps.texels.size() == ball.size(), "ball: same size");
        // Off the symbol (inside the ball, near the top): graphite, no longer green.
        const uint8_t* top = &ps.texels[(8 * 40 + 20) * 4];
        Expect(std::abs(int(top[1]) - int(top[2])) < 12 && std::abs(int(top[0]) - int(top[2])) < 20, "ball: grey where it was green");
        // On the cross's arm (up and left of the middle): the cross's blue (B > R in the
        // upload layout B, G, R).
        const uint8_t* arm = &ps.texels[(14 * 40 + 14) * 4];
        Expect(arm[0] > arm[2] + 60, "ball: the cross in blue");
        // Outside the ball: untouched.
        Expect(ps.texels[0] == 0 && ps.texels[3] == 0, "ball: transparent corner kept");
        const ButtonGlyphs::Image circle = ButtonGlyphs::Generate(ButtonGlyphs::Kind::FaceB, 40, 40, ball.data());
        const uint8_t* ring = &circle.texels[(20 * 40 + 13) * 4]; // radius 0.42 R left of the middle
        Expect(ring[2] > ring[0] + 60, "ball: the circle in red");
    }
    {
        // The prompts of Big Bumpin', Sneak King and Pocketbike Racer (drawn from nothing).
        ButtonGlyphs::Kind kind;
        Expect(ButtonGlyphs::MatchKnown(0x617EE7FFDC2A476Full, 64, 64, kind) && kind == ButtonGlyphs::Kind::FaceA, "known: Big Bumpin' A");
        Expect(!ButtonGlyphs::MatchKnown(0x617EE7FFDC2A476Full, 32, 32, kind), "known: size checked");
        Expect(ButtonGlyphs::MatchKnown(0x8B168E0B14DF72F9ull, 32, 32, kind) && kind == ButtonGlyphs::Kind::FaceB, "known: Pocketbike Racer B");
        const ButtonGlyphs::Image a = ButtonGlyphs::DrawKnown(0x617EE7FFDC2A476Full, ButtonGlyphs::Kind::FaceA, 64, 64);
        Expect(a.texels.size() == 64 * 64 * 4 && a.texels[3] == 0, "known: transparent corner");
        const uint8_t* arm = &a.texels[(20 * 64 + 20) * 4]; // up and left of the middle, on the cross
        Expect(arm[0] > arm[2] + 60 && arm[3] == 255, "known: the cross in blue");
        const ButtonGlyphs::Image sk = ButtonGlyphs::DrawKnown(0xCEDA16F531DD7EBCull, ButtonGlyphs::Kind::FaceB, 64, 64);
        Expect(sk.texels[(32 * 64 + 6) * 4 + 3] == 0, "known: Sneak King's ball is 21 pixels across the middle");
        const uint8_t* ring = &sk.texels[(32 * 64 + 23) * 4]; // 0.42 R left of the middle
        Expect(ring[2] > ring[0] + 60, "known: the circle in red");
        // Round 65: Y balls, Sneak King's X, Big Bumpin's shoulder and trigger tabs.
        Expect(ButtonGlyphs::MatchKnown(0xAF72D6B6288E31CCull, 64, 64, kind) && kind == ButtonGlyphs::Kind::FaceY, "known: Big Bumpin' Y");
        Expect(ButtonGlyphs::MatchKnown(0xF365DC9FC61C9D90ull, 64, 64, kind) && kind == ButtonGlyphs::Kind::FaceY, "known: Sneak King Y");
        Expect(ButtonGlyphs::MatchKnown(0x42677416691AE0C8ull, 64, 32, kind) && kind == ButtonGlyphs::Kind::ShoulderL, "known: Big Bumpin' LB");
        Expect(ButtonGlyphs::MatchKnown(0x45A9F3F46397A7E2ull, 32, 64, kind) && kind == ButtonGlyphs::Kind::TriggerR, "known: Big Bumpin' RT");
        Expect(ButtonGlyphs::MatchKnown(0x2614B48A8FA8155Dull, 32, 32, kind) && kind == ButtonGlyphs::Kind::FaceY, "known: Pocketbike Racer Y");
        const ButtonGlyphs::Image y = ButtonGlyphs::DrawKnown(0xAF72D6B6288E31CCull, ButtonGlyphs::Kind::FaceY, 64, 64);
        const uint8_t* side = &y.texels[(size_t(32 + 8) * 64 + 32 + 14) * 4]; // the triangle's lower right side
        bool green = false;
        for (int dy = -3; dy <= 3 && !green; dy++)
            for (int dx = -3; dx <= 3 && !green; dx++)
            {
                const uint8_t* q = side + (dy * 64 + dx) * 4;
                green = q[1] > q[2] + 60 && q[1] > 120;
            }
        Expect(green, "known: the triangle in green");
        const ButtonGlyphs::Image lb = ButtonGlyphs::DrawKnown(0x42677416691AE0C8ull, ButtonGlyphs::Kind::ShoulderL, 64, 32);
        Expect(lb.texels.size() == 64 * 32 * 4 && lb.texels[3] == 0, "known: tab corner transparent");
        Expect(lb.texels[(16 * 64 + 4) * 4 + 3] == 255 && lb.texels[(16 * 64 + 4) * 4] > 200, "known: tab body white");
        int dark = 0;
        for (size_t i = 0; i < lb.texels.size(); i += 4)
            dark += lb.texels[i + 3] == 255 && lb.texels[i] < 40 ? 1 : 0;
        Expect(dark > 120, "known: tab lettering drawn");
        if (const char* out = std::getenv("BK_GLYPH_KNOWN_PREVIEW"))
        {
            const std::tuple<uint64_t, ButtonGlyphs::Kind, uint32_t, uint32_t, const char*> shown[] = {
                {0x617EE7FFDC2A476Full, ButtonGlyphs::Kind::FaceA, 64, 64, "bb_a"},     {0x4FD9B68F70F421AEull, ButtonGlyphs::Kind::FaceB, 64, 64, "bb_b"},
                {0x3045F5830DF861DEull, ButtonGlyphs::Kind::FaceX, 64, 64, "bb_x"},     {0xAF72D6B6288E31CCull, ButtonGlyphs::Kind::FaceY, 64, 64, "bb_y"},
                {0x42677416691AE0C8ull, ButtonGlyphs::Kind::ShoulderL, 64, 32, "bb_lb"}, {0x99F63A85DF98496Cull, ButtonGlyphs::Kind::ShoulderR, 64, 32, "bb_rb"},
                {0xB9CA8CF5DDA33E80ull, ButtonGlyphs::Kind::TriggerL, 32, 64, "bb_lt"},  {0x45A9F3F46397A7E2ull, ButtonGlyphs::Kind::TriggerR, 32, 64, "bb_rt"},
                {0x3CA1BEA9CD7F4138ull, ButtonGlyphs::Kind::FaceA, 64, 64, "sk_a"},     {0xCEDA16F531DD7EBCull, ButtonGlyphs::Kind::FaceB, 64, 64, "sk_b"},
                {0x5B9385BE14185212ull, ButtonGlyphs::Kind::FaceX, 64, 64, "sk_x"},     {0xF365DC9FC61C9D90ull, ButtonGlyphs::Kind::FaceY, 64, 64, "sk_y"},
                {0xB32AB032281C803Full, ButtonGlyphs::Kind::FaceA, 32, 32, "pbr_a"},    {0x8B168E0B14DF72F9ull, ButtonGlyphs::Kind::FaceB, 32, 32, "pbr_b"},
                {0x74643B3ED49C1D0Eull, ButtonGlyphs::Kind::FaceX, 32, 32, "pbr_x"},    {0x2614B48A8FA8155Dull, ButtonGlyphs::Kind::FaceY, 32, 32, "pbr_y"}};
            for (const auto& [id, k, w, h, name] : shown)
            {
                ButtonGlyphs::Image im = ButtonGlyphs::DrawKnown(id, k, w, h);
                for (size_t i = 0; i < im.texels.size(); i += 4)
                    std::swap(im.texels[i], im.texels[i + 2]);
                const std::vector<uint8_t> dds = MaterialOverrides::WriteDds(Rhi::Format::R8G8B8A8_UNORM, w, h, im.texels.data(), im.texels.size());
                std::ofstream(std::string(out) + "/" + name + ".dds", std::ios::binary).write(reinterpret_cast<const char*>(dds.data()), std::streamsize(dds.size()));
            }
        }
    }
    if (const char* preview = std::getenv("BK_GLYPH_PREVIEW"))
    {
        const std::string s = preview;
        const size_t split = s.find(';');
        std::ifstream in(s.substr(0, split), std::ios::binary);
        const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::unordered_map<std::string, std::vector<uint8_t>> files;
        std::string error;
        if (ButtonGlyphs::ReadPackage(file, files, error))
        {
            const std::pair<const char*, ButtonGlyphs::Kind> items[] = {
                {"A.png", ButtonGlyphs::Kind::FaceA}, {"B.png", ButtonGlyphs::Kind::FaceB}, {"X.png", ButtonGlyphs::Kind::FaceX},
                {"Y.png", ButtonGlyphs::Kind::FaceY}, {"B_Bright_Halo.png", ButtonGlyphs::Kind::HaloB},
                {"X_Bright_Halo.png", ButtonGlyphs::Kind::HaloX}, {"RT_in.png", ButtonGlyphs::Kind::Trigger}};
            for (const auto& [name, kind] : items)
            {
                uint32_t w = 0, h = 0;
                std::vector<uint8_t> rgba;
                if (!ButtonGlyphs::DecodePng(files[name], w, h, rgba, error))
                    continue;
                for (size_t i = 0; i < rgba.size(); i += 4)
                    std::swap(rgba[i], rgba[i + 2]);
                ButtonGlyphs::Image ps = ButtonGlyphs::Generate(kind, w, h, rgba.data());
                for (size_t i = 0; i < ps.texels.size(); i += 4)
                    std::swap(ps.texels[i], ps.texels[i + 2]); // back to R, G, B, A for viewing
                const std::vector<uint8_t> dds =
                    MaterialOverrides::WriteDds(Rhi::Format::R8G8B8A8_UNORM, w, h, ps.texels.data(), ps.texels.size());
                std::ofstream(s.substr(split + 1) + "/ps_" + name + ".dds", std::ios::binary)
                    .write(reinterpret_cast<const char*>(dds.data()), std::streamsize(dds.size()));
            }
            std::printf("preview written to %s\n", s.substr(split + 1).c_str());
        }
    }
    std::printf("%s\n", g_failures == 0 ? "button glyphs: all passed" : "button glyphs: FAILED");
    return g_failures == 0 ? 0 : 1;
}
