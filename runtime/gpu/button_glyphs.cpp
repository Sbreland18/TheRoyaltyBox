#include "button_glyphs.h"

#include "log.h"

#define XXH_INLINE_ALL
#include <xxhash.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>

namespace
{
    uint32_t Be32(const uint8_t* p)
    {
        return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    }

    // The package's images and what each is.
    struct Source
    {
        const char* file;
        ButtonGlyphs::Kind kind;
    };
    constexpr Source kSources[] = {
        {"A.png", ButtonGlyphs::Kind::FaceA},           {"B.png", ButtonGlyphs::Kind::FaceB},
        {"X.png", ButtonGlyphs::Kind::FaceX},           {"Y.png", ButtonGlyphs::Kind::FaceY},
        {"B_Bright_Halo.png", ButtonGlyphs::Kind::HaloB}, {"X_Bright_Halo.png", ButtonGlyphs::Kind::HaloX},
        {"RT_in.png", ButtonGlyphs::Kind::Trigger},     {"RT_out.png", ButtonGlyphs::Kind::Trigger},
    };

    // Linear-ish working colour (the texels' own encoding; only shapes and tones are changed).
    struct Px
    {
        float r = 0, g = 0, b = 0, a = 0;
    };
    float Luma(const Px& p)
    {
        return 0.299f * p.r + 0.587f * p.g + 0.114f * p.b;
    }
    float Saturation(const Px& p)
    {
        const float mx = std::max({p.r, p.g, p.b}), mn = std::min({p.r, p.g, p.b});
        return mx > 0.0f ? (mx - mn) / mx : 0.0f;
    }

    struct Canvas
    {
        uint32_t w, h;
        std::vector<Px> px;
        Px& at(int x, int y) { return px[size_t(y) * w + size_t(x)]; }
        const Px& at(int x, int y) const { return px[size_t(y) * w + size_t(x)]; }
    };
    Canvas FromTexels(uint32_t w, uint32_t h, const uint8_t* t) // B, G, R, A
    {
        Canvas c{w, h, std::vector<Px>(size_t(w) * h)};
        for (size_t i = 0; i < c.px.size(); i++)
            c.px[i] = {t[i * 4 + 2] / 255.0f, t[i * 4 + 1] / 255.0f, t[i * 4 + 0] / 255.0f, t[i * 4 + 3] / 255.0f};
        return c;
    }
    std::vector<uint8_t> ToTexels(const Canvas& c)
    {
        std::vector<uint8_t> t(c.px.size() * 4);
        auto q = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        for (size_t i = 0; i < c.px.size(); i++)
        {
            t[i * 4 + 0] = q(c.px[i].b);
            t[i * 4 + 1] = q(c.px[i].g);
            t[i * 4 + 2] = q(c.px[i].r);
            t[i * 4 + 3] = q(c.px[i].a);
        }
        return t;
    }

    // Shapes: distance from a point to a stroke's centre line.
    struct V2
    {
        float x, y;
    };
    float SegmentDistance(V2 p, V2 a, V2 b)
    {
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
        return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
    }
    // An arc of centre c and radius r from angle a0 to a1 (degrees, y up, a0 > a1: clockwise).
    float ArcDistance(V2 p, V2 c, float r, float a0, float a1)
    {
        const float rad = 3.14159265f / 180.0f;
        float a = std::atan2(-(p.y - c.y), p.x - c.x) / rad;
        while (a < a1)
            a += 360.0f;
        if (a <= a0)
            return std::fabs(std::hypot(p.x - c.x, p.y - c.y) - r);
        const V2 e0{c.x + r * std::cos(a0 * rad), c.y - r * std::sin(a0 * rad)};
        const V2 e1{c.x + r * std::cos(a1 * rad), c.y - r * std::sin(a1 * rad)};
        return std::min(std::hypot(p.x - e0.x, p.y - e0.y), std::hypot(p.x - e1.x, p.y - e1.y));
    }

    // Draws a stroked shape (distance function in pixels) in `fill` with a black outline, the
    // way the title's letters are drawn; 4 x 4 samples a pixel. Only within `limit` of centre
    // (pixels; 0 = anywhere).
    template <typename Distance>
    void Stroke(Canvas& c, Distance distance, float half_width, float outline, Px fill, V2 centre = {}, float limit = 0.0f)
    {
        for (int y = 0; y < int(c.h); y++)
            for (int x = 0; x < int(c.w); x++)
            {
                if (limit > 0.0f && std::hypot(x + 0.5f - centre.x, y + 0.5f - centre.y) > limit)
                    continue;
                float in_fill = 0, in_outline = 0;
                for (int sy = 0; sy < 4; sy++)
                    for (int sx = 0; sx < 4; sx++)
                    {
                        const float d = distance(V2{x + (sx + 0.5f) / 4.0f, y + (sy + 0.5f) / 4.0f});
                        in_fill += d < half_width ? 1.0f : 0.0f;
                        in_outline += d < half_width + outline ? 1.0f : 0.0f;
                    }
                in_fill /= 16.0f, in_outline /= 16.0f;
                if (in_outline <= 0.0f)
                    continue;
                Px& p = c.at(x, y);
                const float black = in_outline - in_fill, keep = 1.0f - in_outline;
                p.r = p.r * keep + fill.r * in_fill + 0.02f * black;
                p.g = p.g * keep + fill.g * in_fill + 0.02f * black;
                p.b = p.b * keep + fill.b * in_fill + 0.02f * black;
                p.a = std::max(p.a, in_outline);
            }
    }

    // The symbols' colours, as the DualShock / DualSense face buttons have them.
    Px SymbolColour(ButtonGlyphs::Kind kind)
    {
        switch (kind)
        {
        case ButtonGlyphs::Kind::FaceA: return {0.48f, 0.64f, 0.96f, 1}; // cross
        case ButtonGlyphs::Kind::FaceB:
        case ButtonGlyphs::Kind::HaloB: return {0.96f, 0.34f, 0.36f, 1}; // circle
        case ButtonGlyphs::Kind::FaceX:
        case ButtonGlyphs::Kind::HaloX: return {0.94f, 0.47f, 0.84f, 1}; // square
        default: return {0.27f, 0.84f, 0.64f, 1};                      // triangle
        }
    }

    // A ball (face or halo): graphite with the ball's own shading, the letter painted out, the
    // symbol drawn in its place, a glow around it recoloured.
    void Ball(Canvas& c, ButtonGlyphs::Kind kind)
    {
        // The coloured pixels (ball, and a halo's glow; not the grey drop shadow) give the centre.
        int x0 = int(c.w), y0 = int(c.h), x1 = -1, y1 = -1;
        std::vector<float> lums;
        for (int y = 0; y < int(c.h); y++)
            for (int x = 0; x < int(c.w); x++)
            {
                const Px& p = c.at(x, y);
                if (p.a > 0.8f && Saturation(p) > 0.35f && std::max({p.r, p.g, p.b}) > 0.35f)
                {
                    x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
                    lums.push_back(Luma(p));
                }
            }
        if (x1 < 0)
            return;
        const V2 centre{(x0 + x1 + 1) * 0.5f, (y0 + y1 + 1) * 0.5f};
        const float half = std::max(x1 - x0 + 1, y1 - y0 + 1) * 0.5f;
        std::sort(lums.begin(), lums.end());
        const float reference = std::max(lums[lums.size() * 9 / 10], 0.05f);
        // The ball's edge. A face ball (on a transparent field with a drop shadow) ends at its
        // outermost opaque ring. A halo's ball sits in an opaque glow: its edge is its dark rim,
        // the outermost ring that is nearly black, failing that the darkest ring.
        const bool halo = kind == ButtonGlyphs::Kind::HaloB || kind == ButtonGlyphs::Kind::HaloX;
        float radius = half, darkest = 1e9f, rim = 0.0f, opaque = 0.0f;
        for (float r = 0.45f * half; r <= 1.15f * half; r += 0.25f)
        {
            float sum = 0;
            int n = 0, all = 0;
            for (int y = 0; y < int(c.h); y++)
                for (int x = 0; x < int(c.w); x++)
                    if (std::fabs(std::hypot(x + 0.5f - centre.x, y + 0.5f - centre.y) - r) < 0.5f)
                    {
                        all++;
                        if (c.at(x, y).a > 0.5f)
                            sum += Luma(c.at(x, y)), n++;
                    }
            if (all == 0 || n * 10 < all * 9)
                continue;
            opaque = r;
            const float mean = sum / float(n);
            if (mean < darkest)
                darkest = mean, radius = r;
            if (mean < 0.3f * reference)
                rim = r;
        }
        if (!halo && opaque > 0.0f)
            radius = opaque;
        else if (rim > 0.0f)
            radius = rim;
        const float inner = radius - 1.5f;
        auto dist = [&](int x, int y) { return std::hypot(x + 0.5f - centre.x, y + 0.5f - centre.y); };
        // The letter: dark, inside the rim, grown by a pixel for its soft edge.
        std::vector<uint8_t> letter(c.px.size(), 0);
        for (int y = 0; y < int(c.h); y++)
            for (int x = 0; x < int(c.w); x++)
                if (dist(x, y) < inner && Luma(c.at(x, y)) < 0.4f * reference)
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                        {
                            const int u = x + dx, v = y + dy;
                            if (u >= 0 && v >= 0 && u < int(c.w) && v < int(c.h) && dist(u, v) < inner)
                                letter[size_t(v) * c.w + u] = 1;
                        }
        // The ball's tone (brightness relative to its colour), the letter's pixels given the
        // mean tone of the rest of their row.
        std::vector<float> tone(c.px.size(), 0.0f);
        for (int y = 0; y < int(c.h); y++)
        {
            float sum = 0;
            int n = 0;
            for (int x = 0; x < int(c.w); x++)
                if (dist(x, y) < inner && !letter[size_t(y) * c.w + x])
                    sum += Luma(c.at(x, y)) / reference, n++;
            const float row = n > 0 ? sum / float(n) : 0.6f;
            for (int x = 0; x < int(c.w); x++)
                tone[size_t(y) * c.w + x] = letter[size_t(y) * c.w + x] ? row : Luma(c.at(x, y)) / reference;
        }
        const Px colour = SymbolColour(kind);
        const float cmax = std::max({colour.r, colour.g, colour.b});
        for (int y = 0; y < int(c.h); y++)
            for (int x = 0; x < int(c.w); x++)
            {
                Px& p = c.at(x, y);
                const size_t i = size_t(y) * c.w + x;
                if (dist(x, y) <= radius + 1.0f)
                {
                    // Graphite: dark, with the ball's gloss kept as lighter grey.
                    const float t = std::max(tone[i], 0.0f);
                    const float g = std::clamp(0.06f + 0.42f * std::pow(t, 1.4f), 0.0f, 0.95f);
                    p.r = g, p.g = g, p.b = std::min(g * 1.06f, 1.0f);
                }
                else
                {
                    // Outside: a glow takes the symbol's colour (a grey shadow stays grey).
                    const float v = std::max({p.r, p.g, p.b}), s = Saturation(p);
                    p.r = v * (1 - s) + v * colour.r / cmax * s;
                    p.g = v * (1 - s) + v * colour.g / cmax * s;
                    p.b = v * (1 - s) + v * colour.b / cmax * s;
                }
            }
        // The symbol, in units of the ball's radius.
        const float R = radius, hw = 0.12f * R, outline = 1.3f;
        auto local = [&](V2 p) { return V2{(p.x - centre.x) / R, (p.y - centre.y) / R}; };
        switch (kind)
        {
        case ButtonGlyphs::Kind::FaceA: // cross
            Stroke(c, [&](V2 p) {
                const V2 q = local(p);
                return std::min(SegmentDistance(q, {-0.4f, -0.4f}, {0.4f, 0.4f}), SegmentDistance(q, {-0.4f, 0.4f}, {0.4f, -0.4f})) * R;
            }, hw, outline, colour, centre, inner);
            break;
        case ButtonGlyphs::Kind::FaceB:
        case ButtonGlyphs::Kind::HaloB: // circle
            Stroke(c, [&](V2 p) {
                const V2 q = local(p);
                return std::fabs(std::hypot(q.x, q.y) - 0.42f) * R;
            }, hw, outline, colour, centre, inner);
            break;
        case ButtonGlyphs::Kind::FaceX:
        case ButtonGlyphs::Kind::HaloX: // square
            Stroke(c, [&](V2 p) {
                const V2 q = local(p);
                const float s = 0.37f;
                const V2 k[4] = {{-s, -s}, {s, -s}, {s, s}, {-s, s}};
                float d = 1e9f;
                for (int e = 0; e < 4; e++)
                    d = std::min(d, SegmentDistance(q, k[e], k[(e + 1) % 4]));
                return d * R;
            }, hw, outline, colour, centre, inner);
            break;
        default: // triangle, its centre a little low so that it sits in the ball's middle
            Stroke(c, [&](V2 p) {
                const V2 q = local(p);
                const float r = 0.5f, oy = 0.08f;
                const V2 k[3] = {{0.0f, -r + oy}, {r * 0.866f, r * 0.5f + oy}, {-r * 0.866f, r * 0.5f + oy}};
                float d = 1e9f;
                for (int e = 0; e < 3; e++)
                    d = std::min(d, SegmentDistance(q, k[e], k[(e + 1) % 3]));
                return d * R;
            }, hw, outline, colour, centre, inner);
            break;
        }
    }

    // The trigger: "RT" -> "R2". The image is 64 x 64 with the T right of the R (columns from
    // 42 at the top bar, 46 below it, rows 11 to 38); its white and black pixels there are
    // cleared (the trigger's own tan shows between the letters and is kept), then a 2 is drawn
    // in the same lettering. Positions scale with the image.
    void Trigger(Canvas& c)
    {
        const float s = c.w / 64.0f;
        for (int y = 0; y < int(c.h); y++)
            for (int x = 0; x < int(c.w); x++)
            {
                const float fx = x / s, fy = y / s;
                if (fy < 11.0f || fy > 38.5f || fx < (fy < 18.0f ? 42.0f : 46.0f))
                    continue;
                Px& p = c.at(x, y);
                const bool tan = Saturation(p) > 0.12f && Luma(p) > 0.2f && Luma(p) < 0.9f;
                if (!tan)
                    p = {};
            }
        const V2 arc_c{53.5f * s, 19.5f * s};
        const float arc_r = 6.0f * s;
        const float rad = 3.14159265f / 180.0f;
        const V2 arc_end{arc_c.x + arc_r * std::cos(-35.0f * rad), arc_c.y + arc_r * std::sin(35.0f * rad)};
        const V2 foot{46.8f * s, 33.5f * s}, base_end{61.0f * s, 33.5f * s};
        Stroke(c, [&](V2 p) {
            return std::min({ArcDistance(p, arc_c, arc_r, 165.0f, -35.0f), SegmentDistance(p, arc_end, foot),
                             SegmentDistance(p, foot, base_end)});
        }, 2.6f * s, 1.6f * s, Px{0.97f, 0.97f, 0.97f, 1});
    }
}

bool ButtonGlyphs::DecodePng(const std::vector<uint8_t>& file, uint32_t& width, uint32_t& height, std::vector<uint8_t>& rgba,
                             std::string& error)
{
    static constexpr uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (file.size() < 33 || std::memcmp(file.data(), kSignature, 8) != 0 || std::memcmp(file.data() + 12, "IHDR", 4) != 0)
        return error = "not a PNG", false;
    width = Be32(&file[16]), height = Be32(&file[20]);
    if (file[24] != 8 || file[25] != 6 || file[28] != 0 || width == 0 || height == 0 || width > 4096 || height > 4096)
        return error = "not an 8-bit RGBA PNG without interlacing", false;
    std::vector<uint8_t> idat;
    for (size_t p = 8; p + 12 <= file.size();)
    {
        const uint32_t length = Be32(&file[p]);
        if (p + 12 + size_t(length) > file.size())
            return error = "truncated chunk", false;
        if (std::memcmp(&file[p + 4], "IDAT", 4) == 0)
            idat.insert(idat.end(), file.begin() + ptrdiff_t(p + 8), file.begin() + ptrdiff_t(p + 8 + length));
        p += 12 + size_t(length);
    }
    const size_t stride = size_t(width) * 4;
    std::vector<uint8_t> raw(height * (stride + 1));
    uLongf raw_size = uLongf(raw.size());
    if (uncompress(raw.data(), &raw_size, idat.data(), uLong(idat.size())) != Z_OK || raw_size != raw.size())
        return error = "image data does not inflate to the image's size", false;
    rgba.assign(height * stride, 0);
    for (uint32_t y = 0; y < height; y++)
    {
        const uint8_t filter = raw[y * (stride + 1)];
        const uint8_t* in = &raw[y * (stride + 1) + 1];
        uint8_t* out = &rgba[y * stride];
        const uint8_t* up = y > 0 ? out - stride : nullptr;
        for (size_t i = 0; i < stride; i++)
        {
            const int a = i >= 4 ? out[i - 4] : 0, b = up != nullptr ? up[i] : 0, c = (i >= 4 && up != nullptr) ? up[i - 4] : 0;
            int v = in[i];
            switch (filter)
            {
            case 0: break;
            case 1: v += a; break;
            case 2: v += b; break;
            case 3: v += (a + b) / 2; break;
            case 4:
            {
                const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                break;
            }
            default: return error = "unknown row filter", false;
            }
            out[i] = uint8_t(v);
        }
    }
    return true;
}

bool ButtonGlyphs::ReadPackage(const std::vector<uint8_t>& file, std::unordered_map<std::string, std::vector<uint8_t>>& out,
                               std::string& error)
{
    if (file.size() < 22 || std::memcmp(file.data(), "XUIZ", 4) != 0)
        return error = "not an XUIZ package", false;
    const uint32_t directory_size = Be32(&file[16]);
    const uint32_t count = uint32_t(file[20]) << 8 | file[21];
    const size_t base = 0x16 + size_t(directory_size);
    size_t p = 22;
    for (uint32_t i = 0; i < count; i++)
    {
        if (p + 9 > file.size())
            return error = "truncated directory", false;
        const uint32_t size = Be32(&file[p]), offset = Be32(&file[p + 4]);
        const uint8_t length = file[p + 8];
        if (p + 9 + 2 * size_t(length) > file.size())
            return error = "truncated directory", false;
        std::string name;
        for (uint8_t k = 0; k < length; k++)
            name.push_back(char(file[p + 9 + 2 * k + 1])); // UTF-16BE; the names are ASCII
        p += 9 + 2 * size_t(length);
        if (base + offset + size > file.size())
            return error = "a file runs past the package's end", false;
        out[name].assign(file.begin() + ptrdiff_t(base + offset), file.begin() + ptrdiff_t(base + offset + size));
    }
    return true;
}

bool ButtonGlyphs::Load(const std::filesystem::path& package)
{
    std::ifstream in(package, std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::unordered_map<std::string, std::vector<uint8_t>> files;
    std::string error;
    if (file.empty() || !ReadPackage(file, files, error))
    {
        LOG_GPU(WARN, "Button prompts: %s could not be read (%s); only the prompts listed in button_glyphs.cpp are replaced", package.string().c_str(),
                file.empty() ? "no file" : error.c_str());
        return false;
    }
    int found = 0;
    for (const Source& s : kSources)
    {
        const auto it = files.find(s.file);
        uint32_t w = 0, h = 0;
        std::vector<uint8_t> rgba;
        if (it == files.end() || !DecodePng(it->second, w, h, rgba, error))
        {
            LOG_GPU(WARN, "Button prompts: %s %s", s.file, it == files.end() ? "is not in the package" : error.c_str());
            continue;
        }
        for (size_t i = 0; i < rgba.size(); i += 4)
            std::swap(rgba[i], rgba[i + 2]); // as XUI uploads it: B, G, R, A
        m_by_hash[{XXH3_64bits(rgba.data(), rgba.size()), w << 16 | h}] = s.kind;
        found++;
    }
    LOG_GPU(INFO, "Button prompts: %d of %zu images found in %s", found, std::size(kSources), package.filename().string().c_str());
    return found > 0;
}

bool ButtonGlyphs::Match(uint32_t width, uint32_t height, uint64_t hash, Kind& kind) const
{
    const auto it = m_by_hash.find({hash, width << 16 | height});
    if (it == m_by_hash.end())
        return false;
    kind = it->second;
    return true;
}

const MaterialOverrides::Image& ButtonGlyphs::PlayStation(Kind kind, Rhi::Format format, uint32_t width, uint32_t height,
                                                         const uint8_t* texels)
{
    const Key key{XXH3_64bits(texels, size_t(width) * height * 4), width << 16 | height};
    auto it = m_made.find(key);
    if (it == m_made.end())
    {
        Image made = Generate(kind, width, height, texels);
        MaterialOverrides::Image image;
        image.format = format;
        image.width = width, image.height = height;
        image.row_pitch = width * 4;
        image.data = std::move(made.texels);
        it = m_made.emplace(key, std::move(image)).first;
        LOG_GPU(INFO, "Button prompts: PlayStation %s drawn (%ux%u)", Name(kind), width, height);
    }
    return it->second;
}

ButtonGlyphs::Image ButtonGlyphs::Generate(Kind kind, uint32_t width, uint32_t height, const uint8_t* texels)
{
    Canvas c = FromTexels(width, height, texels);
    if (kind == Kind::Trigger)
        Trigger(c);
    else
        Ball(c, kind);
    return {width, height, ToTexels(c)};
}

namespace
{
    // How each game draws its prompt balls.
    enum class Style
    {
        BigBumpin,  // 64 x 64: a glossy ball filling the texture, black rim, black-outlined letter
        SneakKing,  // 64 x 64: a 42-pixel glossy ball with two highlight dots, embossed letter
        Pocketbike  // 32 x 32: a flat ball, black rim, white letter
    };
    struct Known
    {
        uint64_t identity; // MaterialOverrides::Identity of the upload (the --dump-textures name)
        uint32_t width, height;
        ButtonGlyphs::Kind kind;
        Style style;
    };
    constexpr Known kKnown[] = {
        {0x617EE7FFDC2A476Full, 64, 64, ButtonGlyphs::Kind::FaceA, Style::BigBumpin},  // DXT3
        {0x4FD9B68F70F421AEull, 64, 64, ButtonGlyphs::Kind::FaceB, Style::BigBumpin},  // DXT3
        {0x3045F5830DF861DEull, 64, 64, ButtonGlyphs::Kind::FaceX, Style::BigBumpin},  // DXT3
        {0x3CA1BEA9CD7F4138ull, 64, 64, ButtonGlyphs::Kind::FaceA, Style::SneakKing},  // DXT3
        {0xCEDA16F531DD7EBCull, 64, 64, ButtonGlyphs::Kind::FaceB, Style::SneakKing},  // DXT3
        {0xB32AB032281C803Full, 32, 32, ButtonGlyphs::Kind::FaceA, Style::Pocketbike}, // DXT5
        {0x8B168E0B14DF72F9ull, 32, 32, ButtonGlyphs::Kind::FaceB, Style::Pocketbike}, // DXT5
        // Round 65, read from the games' packages (button_y, hud_button_y, hud_button_x, and
        // button_lb / rb / lt / rt of Big Bumpin's online lobby): same identities as uploaded.
        {0xAF72D6B6288E31CCull, 64, 64, ButtonGlyphs::Kind::FaceY, Style::BigBumpin},  // DXT3
        {0xF365DC9FC61C9D90ull, 64, 64, ButtonGlyphs::Kind::FaceY, Style::SneakKing},  // DXT3
        {0x5B9385BE14185212ull, 64, 64, ButtonGlyphs::Kind::FaceX, Style::SneakKing},  // DXT3
        {0x42677416691AE0C8ull, 64, 32, ButtonGlyphs::Kind::ShoulderL, Style::BigBumpin}, // DXT3
        {0x99F63A85DF98496Cull, 64, 32, ButtonGlyphs::Kind::ShoulderR, Style::BigBumpin}, // DXT3
        {0xB9CA8CF5DDA33E80ull, 32, 64, ButtonGlyphs::Kind::TriggerL, Style::BigBumpin},  // DXT3
        {0x45A9F3F46397A7E2ull, 32, 64, ButtonGlyphs::Kind::TriggerR, Style::BigBumpin},  // DXT3
        // Round 66: Pocketbike Racer's FrontEnd\IMAGES\X.TDX and Y.TDX, read with WadExtract.
        {0x74643B3ED49C1D0Eull, 32, 32, ButtonGlyphs::Kind::FaceX, Style::Pocketbike}, // DXT5
        {0x2614B48A8FA8155Dull, 32, 32, ButtonGlyphs::Kind::FaceY, Style::Pocketbike}, // DXT5
    };
    const Known* FindKnown(uint64_t identity, uint32_t width, uint32_t height)
    {
        for (const Known& k : kKnown)
            if (k.identity == identity && k.width == width && k.height == height)
                return &k;
        return nullptr;
    }

    // Distance (pixels) to the symbol's centre line: centre c, ball radius r.
    float SymbolDistance(ButtonGlyphs::Kind kind, V2 p, V2 c, float r)
    {
        switch (kind)
        {
        case ButtonGlyphs::Kind::FaceA: // cross
        {
            const float s = 0.40f * r;
            return std::min(SegmentDistance(p, {c.x - s, c.y - s}, {c.x + s, c.y + s}),
                            SegmentDistance(p, {c.x - s, c.y + s}, {c.x + s, c.y - s}));
        }
        case ButtonGlyphs::Kind::FaceB: // circle
        case ButtonGlyphs::Kind::HaloB:
            return std::fabs(std::hypot(p.x - c.x, p.y - c.y) - 0.42f * r);
        case ButtonGlyphs::Kind::FaceX: // square
        case ButtonGlyphs::Kind::HaloX:
        {
            const float s = 0.38f * r;
            const V2 a{c.x - s, c.y - s}, b{c.x + s, c.y - s}, d{c.x + s, c.y + s}, e{c.x - s, c.y + s};
            return std::min({SegmentDistance(p, a, b), SegmentDistance(p, b, d), SegmentDistance(p, d, e), SegmentDistance(p, e, a)});
        }
        default: // triangle
        {
            const float s = 0.50f * r, dy = 0.08f * r;
            const V2 t{c.x, c.y - s + dy}, l{c.x - 0.866f * s, c.y + 0.5f * s + dy}, rr{c.x + 0.866f * s, c.y + 0.5f * s + dy};
            return std::min({SegmentDistance(p, t, l), SegmentDistance(p, l, rr), SegmentDistance(p, rr, t)});
        }
        }
    }

    // A ball drawn from nothing: graphite (dark, as the PlayStation pads' face buttons), the
    // game's rim and gloss, and the symbol in its colour.
    Canvas DrawBall(ButtonGlyphs::Kind kind, Style style, uint32_t w, uint32_t h)
    {
        Canvas c{w, h, std::vector<Px>(size_t(w) * h)};
        const V2 centre{w / 2.0f, h / 2.0f};
        const float radius = style == Style::SneakKing ? 21.0f : w / 2.0f - 0.5f;
        const float rim = style == Style::Pocketbike ? 1.4f : style == Style::SneakKing ? 1.5f : 2.2f;
        const bool gloss = style != Style::Pocketbike;
        for (int y = 0; y < int(h); y++)
            for (int x = 0; x < int(w); x++)
            {
                float cover = 0, body = 0;
                for (int sy = 0; sy < 4; sy++)
                    for (int sx = 0; sx < 4; sx++)
                    {
                        const float d = std::hypot(x + (sx + 0.5f) / 4.0f - centre.x, y + (sy + 0.5f) / 4.0f - centre.y);
                        cover += d < radius ? 1.0f : 0.0f;
                        body += d < radius - rim ? 1.0f : 0.0f;
                    }
                cover /= 16.0f, body /= 16.0f;
                if (cover <= 0.0f)
                    continue;
                // Body tone: lit from the top left, darker towards the bottom right.
                const float u = (x + 0.5f - centre.x) / radius, v = (y + 0.5f - centre.y) / radius;
                float tone = 0.22f;
                if (gloss)
                {
                    tone = 0.30f - 0.14f * (0.6f * v + 0.4f * u);
                    const float spec = std::exp(-((u + 0.30f) * (u + 0.30f) / 0.10f + (v + 0.45f) * (v + 0.45f) / 0.035f));
                    tone += 0.45f * spec;
                    if (style == Style::SneakKing)
                        for (const V2 dot : {V2{0.45f, 0.38f}, V2{0.22f, 0.62f}})
                            tone += 0.75f * std::exp(-((u - dot.x) * (u - dot.x) + (v - dot.y) * (v - dot.y)) / 0.006f);
                }
                Px& p = c.at(x, y);
                const float t = std::clamp(tone, 0.0f, 1.0f) * body;
                p = {t, t, t * 1.04f, cover};
            }
        Px colour = SymbolColour(kind);
        const float half_width = (style == Style::Pocketbike ? 0.12f : 0.10f) * radius;
        const float outline = style == Style::BigBumpin ? 0.07f * radius : 0.0f;
        Stroke(c, [&](V2 p) { return SymbolDistance(kind, p, centre, radius); }, half_width, outline, colour, centre, radius - rim);
        return c;
    }
} // namespace

namespace
{
    // Lettering for the shoulder and trigger tabs: L, R, 1 and 2 as strokes in a cell `w` wide
    // and `h` tall at `o` (distance in pixels to the nearest stroke).
    float LetterDistance(char ch, V2 p, V2 o, float w, float h)
    {
        auto at = [&](float u, float v) { return V2{o.x + u * w, o.y + v * h}; };
        switch (ch)
        {
        case 'L':
            return std::min(SegmentDistance(p, at(0, 0), at(0, 1)), SegmentDistance(p, at(0, 1), at(1, 1)));
        case 'R':
        {
            const float r = 0.25f * h;
            const V2 c{o.x + w - r, o.y + r};
            return std::min({SegmentDistance(p, at(0, 1), at(0, 0)), SegmentDistance(p, at(0, 0), {c.x, o.y}),
                             ArcDistance(p, c, r, 90.0f, -90.0f), SegmentDistance(p, {c.x, o.y + 2 * r}, at(0, 0.5f)),
                             SegmentDistance(p, at(0.45f, 0.5f), at(1, 1))});
        }
        case '1':
            return std::min(SegmentDistance(p, at(0.6f, 0), at(0.6f, 1)), SegmentDistance(p, at(0.6f, 0), at(0.1f, 0.25f)));
        default: // '2'
        {
            const float r = 0.5f * w;
            const V2 c{o.x + r, o.y + r};
            const float rad = 3.14159265f / 180.0f;
            const V2 e{c.x + r * std::cos(-30.0f * rad), c.y + r * std::sin(30.0f * rad)};
            return std::min({ArcDistance(p, c, r, 160.0f, -30.0f), SegmentDistance(p, e, at(0, 1)), SegmentDistance(p, at(0, 1), at(1, 1))});
        }
        }
    }

    // A shoulder (L1 / R1, wide) or trigger (L2 / R2, tall) tab drawn from nothing in Big
    // Bumpin's lobby style: a white rounded tab with a black rim and black lettering.
    Canvas DrawTab(ButtonGlyphs::Kind kind, uint32_t w, uint32_t h)
    {
        Canvas c{w, h, std::vector<Px>(size_t(w) * h)};
        const float rim = 2.0f, corner = std::min(w, h) * 0.38f;
        const V2 half{w / 2.0f - 1.0f, h / 2.0f - 1.0f}, centre{w / 2.0f, h / 2.0f};
        auto box = [&](V2 p) {
            const float qx = std::fabs(p.x - centre.x) - (half.x - corner), qy = std::fabs(p.y - centre.y) - (half.y - corner);
            return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - corner;
        };
        for (int y = 0; y < int(h); y++)
            for (int x = 0; x < int(w); x++)
            {
                float cover = 0, body = 0;
                for (int sy = 0; sy < 4; sy++)
                    for (int sx = 0; sx < 4; sx++)
                    {
                        const float d = box(V2{x + (sx + 0.5f) / 4.0f, y + (sy + 0.5f) / 4.0f});
                        cover += d < 0.0f ? 1.0f : 0.0f;
                        body += d < -rim ? 1.0f : 0.0f;
                    }
                cover /= 16.0f, body /= 16.0f;
                if (cover > 0.0f)
                {
                    const float t = 0.97f * body + 0.02f * (1.0f - body);
                    c.at(x, y) = {t, t, t, cover};
                }
            }
        const bool left = kind == ButtonGlyphs::Kind::ShoulderL || kind == ButtonGlyphs::Kind::TriggerL;
        const bool trigger = kind == ButtonGlyphs::Kind::TriggerL || kind == ButtonGlyphs::Kind::TriggerR;
        // Two characters: side by side on a wide tab, one above the other on a tall one.
        const float cw = trigger ? w * 0.34f : h * 0.30f, ch = trigger ? h * 0.20f : h * 0.42f;
        const float gap = trigger ? h * 0.10f : w * 0.10f;
        const V2 first = trigger ? V2{centre.x - cw / 2, centre.y - ch - gap / 2} : V2{centre.x - cw - gap / 2, centre.y - ch / 2};
        const V2 second = trigger ? V2{first.x, centre.y + gap / 2} : V2{centre.x + gap / 2, first.y};
        const char letter = left ? 'L' : 'R', digit = trigger ? '2' : '1';
        Stroke(c, [&](V2 p) { return std::min(LetterDistance(letter, p, first, cw, ch), LetterDistance(digit, p, second, cw, ch)); },
               std::max(1.2f, std::min(w, h) * 0.055f), 0.0f, Px{0.02f, 0.02f, 0.02f, 1});
        return c;
    }
    bool IsTab(ButtonGlyphs::Kind kind)
    {
        return kind == ButtonGlyphs::Kind::ShoulderL || kind == ButtonGlyphs::Kind::ShoulderR || kind == ButtonGlyphs::Kind::TriggerL ||
               kind == ButtonGlyphs::Kind::TriggerR;
    }
} // namespace

bool ButtonGlyphs::MatchKnown(uint64_t identity, uint32_t width, uint32_t height, Kind& kind)
{
    const ::Known* k = FindKnown(identity, width, height);
    if (k == nullptr)
        return false;
    kind = k->kind;
    return true;
}

ButtonGlyphs::Image ButtonGlyphs::DrawKnown(uint64_t identity, Kind kind, uint32_t width, uint32_t height)
{
    const ::Known* k = FindKnown(identity, width, height);
    if (IsTab(kind))
        return {width, height, ToTexels(DrawTab(kind, width, height))};
    return {width, height, ToTexels(DrawBall(kind, k != nullptr ? k->style : Style::BigBumpin, width, height))};
}

const MaterialOverrides::Image& ButtonGlyphs::Known(uint64_t identity, Kind kind, uint32_t width, uint32_t height)
{
    auto it = m_known.find(identity);
    if (it == m_known.end())
    {
        Image made = DrawKnown(identity, kind, width, height);
        for (size_t i = 0; i < made.texels.size(); i += 4)
            std::swap(made.texels[i], made.texels[i + 2]); // B, G, R, A -> R, G, B, A
        MaterialOverrides::Image image;
        image.format = Rhi::Format::R8G8B8A8_UNORM;
        image.width = width, image.height = height;
        image.row_pitch = width * 4;
        image.data = std::move(made.texels);
        it = m_known.emplace(identity, std::move(image)).first;
        LOG_GPU(INFO, "Button prompts: PlayStation %s drawn (%ux%u, %s)", Name(kind), width, height,
                MaterialOverrides::IdentityText(identity).c_str());
    }
    return it->second;
}

const char* ButtonGlyphs::Name(Kind kind)
{
    switch (kind)
    {
    case Kind::FaceA: return "cross (A)";
    case Kind::FaceB: return "circle (B)";
    case Kind::FaceX: return "square (X)";
    case Kind::FaceY: return "triangle (Y)";
    case Kind::HaloB: return "circle, focused (B)";
    case Kind::HaloX: return "square, focused (X)";
    case Kind::ShoulderL: return "L1 (LB)";
    case Kind::ShoulderR: return "R1 (RB)";
    case Kind::TriggerL: return "L2 (LT)";
    default: return "R2 (RT)";
    }
}
