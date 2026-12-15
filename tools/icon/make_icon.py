"""Draws the BK Trilogy port's icons (original art) and writes every form of them.

    py -I tools/icon/make_icon.py

Four icons, each drawn here from simple geometry on a rounded tile; nothing is taken from the
games, their publishers or any restaurant brand (no logos, no disc art, no proprietary fonts):
  bktrilogy        the unified launcher: a gold three-point crown over three coloured dots
                   (one per game) on a warm red tile
  bigbumpin        Big Bumpin': a round orange bumper car with a black bumper ring, on teal
  pocketbikeracer  Pocketbike Racer: two wheels joined by a low frame and a speed stripe, on blue
  sneakking        Sneak King: a small gold crown over two tiptoe footprints, on dusk purple

Writes (all committed; re-run after changing a design):
  tools/icon/<name>.ico                   16, 20, 24, 32, 40, 48, 64, 128 (DIB) and 256 (PNG)
  tools/icon/<name>-256.png               launcher / AppImage icons and docs
  launcher/web/favicon.png                the launcher emblem, 64x64, the download page's favicon
  runtime/gpu/window_icon_<name>.inc      64x64 RGBA for SDL_SetWindowIcon, one per game (+ host-only)
Standard library only.
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

GOLD = (0xF2, 0xB8, 0x2B)
GOLD_DARK = (0xB9, 0x82, 0x12)
INK = (0x1B, 0x16, 0x14)
CREAM = (0xFF, 0xF1, 0xD6)

TILE_RADIUS = 0.18


def rounded_rect(x, y, x0, y0, x1, y1, r):
    cx = min(max(x, x0 + r), x1 - r)
    cy = min(max(y, y0 + r), y1 - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r and x0 <= x <= x1 and y0 <= y <= y1


def circle(x, y, cx, cy, r):
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def ring(x, y, cx, cy, r_out, r_in):
    d = (x - cx) ** 2 + (y - cy) ** 2
    return r_in * r_in <= d <= r_out * r_out


def ellipse(x, y, cx, cy, rx, ry, angle=0.0):
    c, s = math.cos(angle), math.sin(angle)
    dx, dy = x - cx, y - cy
    u, v = dx * c + dy * s, -dx * s + dy * c
    return (u / rx) ** 2 + (v / ry) ** 2 <= 1.0


def polygon(x, y, pts):
    inside = False
    j = len(pts) - 1
    for i in range(len(pts)):
        xi, yi = pts[i]
        xj, yj = pts[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            inside = not inside
        j = i
    return inside


def crown(x, y, cx, top, w, h):
    """A plain three-point crown: a band and three triangular points with round tips."""
    l, r, base = cx - w / 2, cx + w / 2, top + h
    band_top = top + h * 0.62
    pts = [(l, base), (l, top + h * 0.18), (cx - w * 0.25, band_top - h * 0.12), (cx, top),
           (cx + w * 0.25, band_top - h * 0.12), (r, top + h * 0.18), (r, base)]
    if polygon(x, y, pts):
        return GOLD_DARK if y >= band_top else GOLD
    for tx, ty in ((l, top + h * 0.18), (cx, top), (r, top + h * 0.18)):
        if circle(x, y, tx, ty, w * 0.07):
            return GOLD
    return None


def tile(x, y, inner, outer):
    if not rounded_rect(x, y, 0.0, 0.0, 1.0, 1.0, TILE_RADIUS):
        return None
    t = min(1.0, math.hypot(x - 0.5, y - 0.42) / 0.75)
    return tuple(int(inner[i] + (outer[i] - inner[i]) * t) for i in range(3))


def draw_bktrilogy(x, y):
    c = crown(x, y, 0.5, 0.22, 0.56, 0.36)
    if c:
        return c
    for cx, col in ((0.30, (0x2B, 0xB3, 0xA8)), (0.50, (0x3C, 0x7D, 0xE0)), (0.70, (0x8E, 0x5B, 0xD6))):
        if circle(x, y, cx, 0.74, 0.075):
            return col
        if circle(x, y, cx, 0.74, 0.095):
            return CREAM
    return tile(x, y, (0xD9, 0x3A, 0x2B), (0x8A, 0x1C, 0x14))


def draw_bigbumpin(x, y):
    if ring(x, y, 0.5, 0.56, 0.34, 0.27):
        return INK
    if circle(x, y, 0.5, 0.56, 0.27):
        if circle(x, y, 0.5, 0.47, 0.10):  # seat
            return CREAM
        if rounded_rect(x, y, 0.47, 0.20, 0.53, 0.40, 0.02):  # the pole
            return INK
        return (0xFF, 0x7A, 0x1A)
    if rounded_rect(x, y, 0.47, 0.10, 0.53, 0.30, 0.02):  # pole above the car
        return INK
    if circle(x, y, 0.5, 0.10, 0.045):
        return GOLD
    return tile(x, y, (0x22, 0xB5, 0xA6), (0x0C, 0x5E, 0x58))


def draw_pocketbikeracer(x, y):
    for cx in (0.27, 0.73):
        if ring(x, y, cx, 0.66, 0.16, 0.11):
            return INK
        if circle(x, y, cx, 0.66, 0.04):
            return GOLD
    frame = [(0.27, 0.66), (0.42, 0.44), (0.66, 0.44), (0.73, 0.66), (0.66, 0.66), (0.62, 0.52), (0.45, 0.52), (0.32, 0.68)]
    if polygon(x, y, frame):
        return (0xF2, 0x3B, 0x2E)
    if rounded_rect(x, y, 0.40, 0.36, 0.60, 0.44, 0.03):  # seat
        return INK
    for i, yy in enumerate((0.30, 0.38, 0.46)):
        if rounded_rect(x, y, 0.06 + 0.03 * i, yy - 0.018, 0.30 - 0.03 * i, yy + 0.018, 0.018):
            return CREAM
    return tile(x, y, (0x3C, 0x8C, 0xF0), (0x14, 0x3E, 0x8C))


def draw_sneakking(x, y):
    c = crown(x, y, 0.5, 0.16, 0.42, 0.27)
    if c:
        return c
    for cx, cy, a in ((0.38, 0.72, -0.25), (0.62, 0.60, 0.25)):
        if ellipse(x, y, cx, cy, 0.065, 0.11, a):
            return CREAM
        for k, (ox, oy) in enumerate(((-0.05, -0.15), (-0.01, -0.17), (0.03, -0.16), (0.06, -0.13))):
            if circle(x, y, cx + ox + (0.02 if a > 0 else -0.02), cy + oy, 0.022 - 0.002 * k):
                return CREAM
    return tile(x, y, (0x6E, 0x4B, 0xC2), (0x2A, 0x17, 0x52))


ICONS = {
    'bktrilogy': draw_bktrilogy,
    'bigbumpin': draw_bigbumpin,
    'pocketbikeracer': draw_pocketbikeracer,
    'sneakking': draw_sneakking,
}


def render(draw, size, ss=4):
    rows = []
    for py in range(size):
        row = bytearray()
        for px in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    c = draw((px + (sx + 0.5) / ss) / size, (py + (sy + 0.5) / ss) / size)
                    if c:
                        acc[0] += c[0]; acc[1] += c[1]; acc[2] += c[2]; acc[3] += 1
            n = acc[3]
            if n:
                row += bytes((acc[0] // n, acc[1] // n, acc[2] // n, 255 * n // (ss * ss)))
            else:
                row += b'\0\0\0\0'
        rows.append(bytes(row))
    return rows


def png(rows, size):
    raw = b''.join(b'\0' + r for r in rows)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xFFFFFFFF)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def dib(rows, size):
    """A classic icon entry (32-bit BGRA DIB plus AND mask), which every Windows API reads."""
    header = struct.pack('<IiiHHIIiiII', 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    xor = b''.join(bytes(b for i in range(0, len(r), 4) for b in (r[i + 2], r[i + 1], r[i], r[i + 3])) for r in reversed(rows))
    stride = ((size + 31) // 32) * 4
    mask = b''
    for r in reversed(rows):
        bits = bytearray(stride)
        for x in range(size):
            if r[x * 4 + 3] == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bytes(bits)
    return header + xor + mask


def ico(images):
    header = struct.pack('<HHH', 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries, data = b'', b''
    for size, blob in images:
        dim = 0 if size >= 256 else size
        entries += struct.pack('<BBBBHHII', dim, dim, 0, 0, 1, 32, len(blob), offset + len(data))
        data += blob
    return header + entries + data



def write_inc(path, game, rows):
    pixels = b''.join(rows)
    lines = [f'// Generated by tools/icon/make_icon.py: the {game} window icon, 64x64 RGBA (row-major, top first).',
             '// Original art; regenerate rather than edit.',
             'static constexpr int kWindowIconSize = 64;',
             'static constexpr unsigned char kWindowIconPixels[64 * 64 * 4] = {']
    for i in range(0, len(pixels), 24):
        lines.append('    ' + ','.join(str(b) for b in pixels[i:i + 24]) + ',')
    lines.append('};')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')


def main():
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    for name, draw in ICONS.items():
        rendered = {s: render(draw, s) for s in sizes}
        pngs = [(s, png(rendered[s], s)) for s in sizes]
        # PNG only for 256 (as Windows' own icons do); DIB below, for older readers such as GDI+.
        entries = [(s, blob if s >= 256 else dib(rendered[s], s)) for s, blob in pngs]
        with open(os.path.join(HERE, f'{name}.ico'), 'wb') as f:
            f.write(ico(entries))
        with open(os.path.join(HERE, f'{name}-256.png'), 'wb') as f:
            f.write(dict(pngs)[256])
        if name == 'bktrilogy':
            with open(os.path.join(REPO, 'launcher', 'web', 'favicon.png'), 'wb') as f:
                f.write(dict(pngs)[64])
        # bktrilogy's is the host-only build's (no game) window icon.
        write_inc(os.path.join(REPO, 'runtime', 'gpu', f'window_icon_{name}.inc'), name, rendered[64])
        print('wrote', name)


if __name__ == '__main__':
    main()
