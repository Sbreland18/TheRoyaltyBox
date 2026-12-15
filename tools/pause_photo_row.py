"""Build the Photo Mode row edits for the pause menu (patches/pause_menu.cpp).

Usage: python -I tools/pause_photo_row.py <interface/common.bndl> [patched-code-movie-out]

Reads the pause menu's two GFX movies inside the player's own interface\\common.bndl (the art,
with the menu sprite, and the code, class CPauseMenu), checks the pieces the row edits against
the hashes of the known copy, assembles the new tags and ActionScript 2, and prints the edits as
C++ tables (patches/pause_photo_row.inc). With a second argument it also writes the edited code
movie, for a disassembly check. No game data is stored in the repository: the tables hold only
the port's own tags and bytecode and the offsets where they go.

This Scaleform build has no createTextField or TextFormat, so the row is made the way the menu
makes its own rows: by the menu sprite's timeline, one frame per selected row. The pieces:
  art     the menu sprite (424): rebuilt at run time (patches/pause_menu.cpp, RebuildArt; here
          edit_art, for the check copy), since it moves the game's own tags. Tags written with
          the long header for a short body get the short one; the bytes that frees take the
          port's tags (art_new_tags): the row's blood splat menuFX10, its text field photo_txf
          (a copy of the Achievements row's, 70 units lower), a frame script that sets the text,
          a new frame 'photo' (the row selected: white text, Achievements unselected) after
          'exit', and the removal of both where the sprite removes the rows.
  pool    the code's constant pool: entry 48 (only ever traced) becomes createEmptyMovieClip,
          entry 51 the tooltip key, entry 245 (traced) the row text.
  init    CPauseMenu.Init: four dead console branches and the "Done Setting up the menu" trace
          hold the new code, reached from the PC alive (SP_ALIVE_PC) branch: the row's frame
          label ('photo', focus 10) and tooltip, and an empty clip whose onEnterFrame does on
          arrival at the row what the other row frames' scripts do (ShowHideMenuOptions, which
          animates the blood splats, and the hover sound) and keeps the row's text.
  splat   BloodSplatAnimate: its loop over menuFX2..menuFX7 runs to menuFX10.
  keys    HandleKeyDown: Up / Down pass through the new row; A on it calls Global.PlaySound with
          the tooltip key, which the port answers by starting Photo Mode.
The bullseye follows by itself: the menu moves it to m_mcMenu[label + '_txf'], so photo_txf.
"""
import struct
import sys

MOVIE = 0xD457AD
ART = 0x87FF3A

POOL = 0x03BB39
INIT = 0x03CD34
SPLAT = 0x03DDA1
KEYS = 0x03EC70

# Pool entries replaced (index: (old text, new text)); each run keeps its total length.
NEW_POOL = {  # index: (old text, new text); None is padded to keep the run's length
    48: ("Done Setting up the menu. Mode = ", "createEmptyMovieClip"),
    49: (" Dead = ", ""),
    50: (" Platform = ", ""),
    51: (" and finally pauseMenuMode = ", None),  # the tooltip key, '_' padded
    245: (" and MC inst. 1 is : ", None),  # the row text, ' ' padded
}
ROW_TEXT = "Photo Mode"
TOOLTIP_KEY = "#IDS_PHOTO_MODE_TIP"

C = {}  # constant name -> pool index, filled from the pool


def fnv1a(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


# ---- a small AVM1 assembler -------------------------------------------------------------

class Reg:
    def __init__(self, n):
        self.n = n


class Const:
    def __init__(self, name):
        self.name = name


def push(*values):
    body = b""
    for v in values:
        if isinstance(v, Reg):
            body += bytes([4, v.n])
        elif isinstance(v, Const):
            i = C[v.name]
            body += bytes([8, i]) if i < 256 else bytes([9]) + struct.pack("<H", i)
        elif isinstance(v, bool):
            body += bytes([5, 1 if v else 0])
        elif isinstance(v, int):
            body += bytes([7]) + struct.pack("<i", v)
        elif isinstance(v, str):
            body += bytes([0]) + v.encode("latin1") + b"\0"
        else:
            raise TypeError(v)
    return bytes([0x96]) + struct.pack("<H", len(body)) + body


def op(name):
    return bytes([{"Pop": 0x17, "Not": 0x12, "Add2": 0x47, "Multiply": 0x0C, "Equals2": 0x49,
                   "GetMember": 0x4E, "SetMember": 0x4F, "CallMethod": 0x52,
                   "PushDuplicate": 0x4C}[name]])


def store(n):
    return bytes([0x87, 1, 0, n])


def branch(code, at, target):
    """Jump (0x99) or If (0x9D) at movie offset `at` to movie offset `target`."""
    return bytes([code]) + struct.pack("<Hh", 2, target - (at + 5))


def function2(body, registers, flags):
    """An anonymous DefineFunction2 with no parameters."""
    header = b"\0" + struct.pack("<HBH", 0, registers, flags) + struct.pack("<H", len(body))
    return bytes([0x8E]) + struct.pack("<H", len(header)) + header + body


# ---- the movie -------------------------------------------------------------------------

def read_movie(path):
    d = open(path, "rb").read()
    if d[MOVIE:MOVIE + 3] != b"GFX":
        sys.exit("no GFX movie at 0x%X: not the known common.bndl" % MOVIE)
    length = struct.unpack("<I", d[MOVIE + 4:MOVIE + 8])[0]
    return d, bytearray(d[MOVIE:MOVIE + length])


def function_end(m, at):
    assert m[at] == 0x8E
    length = struct.unpack("<H", m[at + 1:at + 3])[0]
    code_size = struct.unpack("<H", m[at + 3 + length - 2:at + 3 + length])[0]
    return at + 3 + length + code_size


def pieces(m):
    pool_end = POOL + 3 + struct.unpack("<H", m[POOL + 1:POOL + 3])[0]
    return {"pool": (POOL, pool_end), "init": (INIT, function_end(m, INIT)),
            "splat": (SPLAT, function_end(m, SPLAT)), "keys": (KEYS, function_end(m, KEYS))}


KNOWN = {  # FNV-1a 64 of each piece in the owner's copy
    "pool": None, "init": None, "splat": None, "keys": None,
}


def read_pool(m):
    count = struct.unpack("<H", m[POOL + 3:POOL + 5])[0]
    entries, p = [], POOL + 5
    for _ in range(count):
        e = m.index(b"\0", p)
        entries.append((p, m[p:e].decode("latin1")))
        p = e + 1
    return entries


def edit_pool(m):
    entries = read_pool(m)
    for i, (p, s) in enumerate(entries):
        C.setdefault(s, i)
    for run in ((48, 52), (245, 246)):
        start = entries[run[0]][0]
        total = sum(len(entries[i][1]) + 1 for i in range(*run))
        new = []
        for i in range(*run):
            old, text = NEW_POOL[i]
            assert entries[i][1] == old, (i, entries[i][1])
            new.append(text)
        pad = total - sum(len(t) + 1 for t in new if t is not None) - 1
        base, fill = (TOOLTIP_KEY, "_") if run[0] == 48 else (ROW_TEXT, " ")
        new = [base + fill * (pad - len(base)) if t is None else t for t in new]
        blob = b"".join(t.encode("latin1") + b"\0" for t in new)
        assert len(blob) == total
        m[start:start + total] = blob
        for i, t in zip(range(*run), new):
            C[t] = i


class Placer:
    """Packs instructions into the dead regions, chaining them with jumps."""

    def __init__(self, m, regions, done):
        self.m, self.regions, self.done = m, list(regions), done
        self.at, self.end = self.regions.pop(0)

    def put(self, code, labels=None):
        while self.at + len(code) + 5 > self.end:
            nxt, nend = self.regions.pop(0)
            self.m[self.at:self.at + 5] = branch(0x99, self.at, nxt)
            self.fill(self.at + 5, self.end)
            self.at, self.end = nxt, nend
        assert self.at + len(code) + 5 <= self.end, "instruction does not fit a region"
        self.m[self.at:self.at + len(code)] = code
        self.at += len(code)

    def fill(self, a, b):
        self.m[a:b] = b"\x17" * (b - a)  # Pop: never reached, but decodable

    def finish(self):
        self.m[self.at:self.at + 5] = branch(0x99, self.at, self.done)
        self.fill(self.at + 5, self.end)
        for a, b in self.regions:
            self.fill(a, b)


def on_enter_frame():
    """The ticker's onEnterFrame (r1 = this, a clip in m_mcMenu, with player = the CPauseMenu).
    The row's frame ('photo', added by the art edit) has only the text script, so when the
    focus moves to the row this runs what the row frames' scripts run (ShowHideMenuOptions,
    which animates the blood splats, and the hover sound), and every frame it gives the row's
    field (a copy of the Achievements row's) its text."""
    r1, r3 = Reg(1), Reg(3)
    body = b""
    # m_mcMenu.photo_txf.text = the row text
    body += push(r1, Const("m_mcMenu")) + op("GetMember") + push("photo_txf") + op("GetMember")
    body += push(Const("text"), Const(ROW_TEXT_PADDED)) + op("SetMember")
    # r3 = player.m_nFocusIndex; unless it equals this.f: this.f = r3, then the frame work
    body += push(r1, Const("player")) + op("GetMember") + push(Const("m_nFocusIndex")) + op("GetMember") + store(3) + op("Pop")
    # (the other row frames' own scripts do it on the way back: a second call would deselect)
    row = push(0, r1, Const("player")) + op("GetMember") + push(Const("ShowHideMenuOptions")) + op("CallMethod") + op("Pop")
    row += push("menu_hover", 1, "_root") + bytes([0x1C]) + push(Const("player")) + op("GetMember")
    row += push(Const("objMonolithGlobal")) + op("GetMember") + push(Const("PlaySound")) + op("CallMethod") + op("Pop")
    work = push(r1, "f", r3) + op("SetMember")
    work += push(r3, 10) + op("Equals2") + op("Not") + bytes([0x9D]) + struct.pack("<Hh", 2, len(row)) + row
    body += push(r3, r1, "f") + op("GetMember") + op("Equals2") + bytes([0x9D]) + struct.pack("<Hh", 2, len(work)) + work
    return function2(body, 4, 0x0001 | 0x0008 | 0x0020)  # preload this; no arguments / super


def edit_init(m):
    r0, r1, r3 = Reg(0), Reg(1), Reg(3)
    # Branch sources: the SP_ALIVE_PC branch's end, and the joins that skipped the trace.
    assert m[0x03CFEE] == 0x99 and m[0x03CF4E] == 0x99 and m[0x03D0CD] == 0x99
    assert m[0x03D18F] == 0x96  # Push r1, 'm_nFocusIndex', 2: after the trace
    regions = [(0x03CFF3, 0x03D049), (0x03CE14, 0x03CE6E), (0x03CEF8, 0x03CF4E), (0x03D0D2, 0x03D18F)]
    m[0x03CFEE:0x03CFF3] = branch(0x99, 0x03CFEE, regions[0][0])
    m[0x03CF4E:0x03CF53] = branch(0x99, 0x03CF4E, 0x03D18F)
    m[0x03D0CD:0x03D0D2] = branch(0x99, 0x03D0CD, 0x03D18F)
    p = Placer(m, regions, 0x03D18F)
    # labels[10] = 'photo' (the row's frame, added by the art edit); LabelsArray[10] = tooltip
    p.put(push(r3, 10, "photo") + op("SetMember"))
    p.put(push(r1, Const("LabelsArray")) + op("GetMember") + push(10, Const(TOOLTIP_KEY_PADDED)) + op("SetMember"))
    # r0 = m_mcMenu.createEmptyMovieClip('photoRow', 1002): the ticker
    p.put(push(1002, "photoRow", 2, r1, Const("m_mcMenu")) + op("GetMember"))
    p.put(push(Const("createEmptyMovieClip")) + op("CallMethod") + store(0) + op("Pop"))
    # r0.player = this; r0.m_mcMenu = m_mcMenu; r0.onEnterFrame = function...
    p.put(push(r0, Const("player"), r1) + op("SetMember"))
    p.put(push(r0, Const("m_mcMenu"), r1, Const("m_mcMenu")) + op("GetMember") + op("SetMember"))
    p.put(push(r0, Const("onEnterFrame")) + on_enter_frame() + op("SetMember"))
    p.finish()


def edit_splat(m):
    # Push r2, 8 / Less2: the loop bound
    at = 0x03DDB9
    assert m[at:at + 10] == push(Reg(2), 8)
    m[at:at + 10] = push(Reg(2), 11)


def set_focus_value(m, at, old, new):
    # Push r1, 'm_nFocusIndex', old
    code = push(Reg(1), Const("m_nFocusIndex"), old)
    assert m[at:at + len(code)] == code, hex(at)
    m[at:at + len(code)] = push(Reg(1), Const("m_nFocusIndex"), new)


def retarget(m, at, old, new):
    assert m[at:at + 5] == branch(m[at], at, old), hex(at)
    m[at:at + 5] = branch(m[at], at, new)


def edit_keys(m):
    # Up (38): Resume (focus 2) wraps to the new row (was Achievements, 7); the new row (10,
    # the switch's default) goes to Achievements (the Down handler's "focus = 7").
    set_focus_value(m, 0x03F404, 7, 10)
    retarget(m, 0x03F32E, 0x03F6E4, 0x03EFD8)
    # Down (40): Achievements (7) goes to the new row (was Resume, 2); the new row goes to
    # Resume (the Down handler's "focus = 2").
    set_focus_value(m, 0x03F0F4, 2, 10)
    retarget(m, 0x03ED5D, 0x03F1E2, 0x03EFEA)
    # A on the new row: _root.player.objMonolithGlobal.PlaySound(<the tooltip key>), which the
    # port's PlaySound hook answers by starting Photo Mode. (Global.Exit cannot carry a mark: its
    # ActionScript wrapper passes no arguments to the native.) It sits in four console-only mode
    # tests of the Up handler, two runs of 32 bytes: SP_ALIVE_CONSOLE + FC_ALIVE_CONSOLE, and
    # SP_DEAD_CONSOLE + FC_DEAD_CONSOLE (the live FC_DEAD_PC test between them is kept).
    runs = [(0x03F3AF, 0x03F3CF, ("SP_ALIVE_CONSOLE", "FC_ALIVE_CONSOLE")),
            (0x03F3DF, 0x03F3FF, ("SP_DEAD_CONSOLE", "FC_DEAD_CONSOLE"))]
    for at, end, names in runs:
        assert m[at:at + 9] == push(Reg(0), Reg(1), Const(names[0])), names
        assert m[at + 16:at + 25] == push(Reg(0), Reg(1), Const(names[1])), names
    (a0, e0, _), (a1, e1, _) = runs
    snippet = a0 + 5
    first = push(Const(TOOLTIP_KEY_PADDED), 1, Reg(2), Const("player")) + op("GetMember")
    first += push(Const("objMonolithGlobal")) + op("GetMember")
    first = branch(0x99, a0, e0) + first
    first += branch(0x99, a0 + len(first), a1 + 5)
    second = branch(0x99, a1, e1) + push(Const("PlaySound")) + op("CallMethod") + op("Pop")
    second += branch(0x99, a1 + len(second), 0x0406F0)
    for (at, end, _), code in zip(runs, (first, second)):
        assert len(code) <= end - at
        m[at:at + len(code)] = code
        m[at + len(code):end] = b"\x17" * (end - at - len(code))
    retarget(m, 0x04020B, 0x0406F0, snippet)


class Bits:
    def __init__(self):
        self.bits = []

    def put(self, value, n):
        self.bits += [(value >> (n - 1 - i)) & 1 for i in range(n)]

    def bytes(self):
        b = self.bits + [0] * (-len(self.bits) % 8)
        return bytes(int("".join(map(str, b[i:i + 8])), 2) for i in range(0, len(b), 8))


def tag(code, body):
    if len(body) < 0x3F:
        return struct.pack("<H", (code << 6) | len(body)) + body
    return struct.pack("<HI", (code << 6) | 0x3F, len(body)) + body


def place_tag(depth, character, x, y, name, ratio, nbits, alpha0=False):
    """A PlaceObject2: character, translate-only matrix, (with alpha0, a colour transform with
    alpha x0, as the sprite's own frame 1 places the blood splats), ratio and name."""
    matrix = Bits()
    matrix.put(0, 1)  # no scale
    matrix.put(0, 1)  # no rotate
    matrix.put(nbits, 5)
    matrix.put(round(x * 20) & ((1 << nbits) - 1), nbits)
    matrix.put(round(y * 20) & ((1 << nbits) - 1), nbits)
    body = bytes([0x3E if alpha0 else 0x36]) + struct.pack("<HH", depth, character) + matrix.bytes()
    if alpha0:
        cx = Bits()
        cx.put(0, 1)  # no add terms
        cx.put(1, 1)  # multiply terms
        cx.put(10, 4)
        for v in (256, 256, 256, 0):
            cx.put(v, 10)
        body += cx.bytes()
    body += struct.pack("<H", ratio) + name.encode("latin1") + b"\0"
    return tag(26, body)


# The menu sprite (424) in the art movie: from its DefineSprite tag to the ShowFrame that ends
# its last frame, 11 ('upgrades'). Frames count from 0; frame 1 is 'paused', 4-9 the rows'.
ART_FRAMES = (0x1281C, 0x138FD)


def art_new_tags():
    """The port's own tags.
    frame 1 ('paused', where the sprite places menuFX2-7): the row's blood splat (character
      178) at the free depth 90, one row (70) below menuFX7, named menuFX10, placed as they are
      (alpha x0).
    frame 4 ('resume', the first row frame): the splat's colour transform reset, as frame 4
      does for menuFX2-7; the row's text field, a copy of the Achievements row's (character
      185, #cccccc) one row lower, named photo_txf; a frame script that sets its text.
    a new frame 'photo' after 9 ('exit'): the same script, exit_txf as an unselected row
      (character 299, as in frame 4) and photo_txf as the selected one (character 322, frame
      9's white exit_txf).
    frame 10 ('forensics', which removes the rows): the removal of the field and the splat."""
    # a frame script that gives the field its text before the frame is drawn (the ticker does it
    # too, for the frames that are passed through)
    script = push("photo_txf") + bytes([0x1C]) + push("text", ROW_TEXT) + op("SetMember") + b"\0"
    frame1 = place_tag(90, 178, 160.8, 420.05 + 70, "menuFX10", 1, 31, alpha0=True)
    frame4 = tag(26, bytes([0x09]) + struct.pack("<H", 90) + bytes([0x04]))
    frame4 += place_tag(97, 185, 184.5, 494.45 + 70, "photo_txf", 4, 31)
    photo = tag(43, b"photo\0")
    photo += tag(28, struct.pack("<H", 96)) + place_tag(96, 299, 184.5, 494.45, "exit_txf", 10, 31)
    photo += tag(28, struct.pack("<H", 97)) + place_tag(97, 322, 184.5, 494.45 + 70, "photo_txf", 10, 31)
    removes = tag(28, struct.pack("<H", 97)) + tag(28, struct.pack("<H", 90))
    used = len(frame1) + len(frame4) + len(photo) + len(removes) + 2 * (len(script) + 2) + 2
    text = tag(12, script + b"\0" * (-used % 4))  # past End: the total a multiple of 4
    frame4 += text
    photo += text + tag(1, b"")
    return frame1, frame4, photo, removes


def edit_art(a):
    """The same rebuild as patches/pause_menu.cpp (RebuildArt), for the check copy."""
    start, end = ART_FRAMES
    assert struct.unpack("<HIHH", a[start:start + 10]) == ((39 << 6) | 0x3F, 0x10DD, 424, 12)
    tags, p, frame = [], start + 10, 0
    while p < end:
        h = struct.unpack("<H", a[p:p + 2])[0]
        code, length, q = h >> 6, h & 0x3F, p + 2
        if length == 0x3F:
            length = struct.unpack("<I", a[q:q + 4])[0]
            q += 4
        tags.append((frame, code, a[q:q + length], a[p:q + length]))
        frame += code == 1
        p = q + length
    assert p == end and tags[-1][1] == 1 and frame == 12, "frames 0-11 of the menu sprite"
    exit1 = [i for i, t in enumerate(tags) if t[0] == 1 and t[1] == 26 and t[2].endswith(b"exit_txf\0")]
    exit4 = [i for i, t in enumerate(tags) if t[0] == 4 and t[1] == 26 and t[2].endswith(b"exit_txf\0")]
    show9 = [i for i, t in enumerate(tags) if t[0] == 9 and t[1] == 1]
    rm10 = [i for i, t in enumerate(tags) if t[0] == 10 and t[1] == 28 and t[2] == struct.pack("<H", 163)]
    assert len(exit1) == 1 and len(exit4) == 1 and len(show9) == 1 and len(rm10) == 1
    frame1, frame4, photo, removes = art_new_tags()
    need = len(frame1) + len(frame4) + len(photo) + len(removes)
    out = a[start:start + 8] + struct.pack("<H", 13)  # one frame more
    for i, (frame, code, body, raw) in enumerate(tags):
        if len(raw) == len(body) + 6 and len(body) < 0x3F and need > 0:
            raw = tag(code, body)
            need -= 4
        out += raw
        if i == exit1[0]:
            out += frame1
        if i == exit4[0]:
            out += frame4
        if i == show9[0]:
            out += photo
        if i == rm10[0]:
            out += removes
    assert need == 0 and len(out) == end - start, (need, len(out), end - start)
    a[start:end] = out


def cpp_piece(name, orig, new, start, end):
    """One piece as a C++ initializer: anchor, length, hash, then its edits."""
    runs, i = [], start
    while i < end:
        if orig[i] == new[i]:
            i += 1
            continue
        j = i
        while j < end and (orig[j] != new[j] or (j + 1 < end and orig[j + 1] != new[j + 1])):
            j += 1
        runs.append((i - start, bytes(new[i:j])))
        i = j
    def hexes(data):
        return ", ".join("0x%02X" % b for b in data)
    lines = ["    // %s: movie 0x%06X, %d edit(s) of %d byte(s)" % (name, start, len(runs), sum(len(d) for _, d in runs))]
    for k, (off, data) in enumerate(runs):
        lines.append("    constexpr uint8_t k%sEdit%d[] = {%s};" % (name.capitalize(), k, hexes(data)))
    lines.append("    constexpr Edit k%sEdits[] = {%s};" % (name.capitalize(), ", ".join(
        "{0x%X, k%sEdit%d, sizeof(k%sEdit%d)}" % (off, name.capitalize(), k, name.capitalize(), k) for k, (off, _) in enumerate(runs))))
    lines.append("    constexpr Piece k%s = {\"%s\", {%s}, 0x%X, 0x%016Xull, k%sEdits, %d};" % (
        name.capitalize(), name, hexes(orig[start:start + 32]), end - start, fnv1a(orig[start:end]), name.capitalize(), len(runs)))
    return "\n".join(lines)


def main():
    d, m = read_movie(sys.argv[1])
    art_length = struct.unpack("<I", d[ART + 4:ART + 8])[0]
    assert d[ART:ART + 3] == b"GFX"
    art = bytearray(d[ART:ART + art_length])
    art_orig = bytes(art)
    # The Achievements row's edit comes first (patches/pause_menu.cpp, PatchInit): Init's four
    # platform tests compare with 2. The init piece is hashed with it made.
    for at in (0x6E, 0x156, 0x256, 0x32C):
        assert m[INIT + at:INIT + at + 8] == bytes([0x96, 5, 0, 7, 1, 0, 0, 0])
        m[INIT + at + 4] = 2
    orig = bytes(m)
    ranges = pieces(m)
    a0, a1 = ART_FRAMES
    print("// art   art movie 0x%06X-0x%06X (%d bytes) FNV-1a 0x%016X" % (a0, a1, a1 - a0, fnv1a(art_orig[a0:a1])))
    assert d.count(art_orig[a0:a0 + 32]) == 1, "anchor not unique: art"
    for k, (a, b) in ranges.items():
        print("// %-5s movie 0x%06X-0x%06X (%d bytes) FNV-1a 0x%016X" % (k, a, b, b - a, fnv1a(orig[a:b])))
        assert d.count(orig[a:a + 32]) == 1 or k == "init", "anchor not unique: " + k
    global ROW_TEXT_PADDED, TOOLTIP_KEY_PADDED
    edit_pool(m)
    ROW_TEXT_PADDED = [s for s in C if s.startswith(ROW_TEXT)][0]
    TOOLTIP_KEY_PADDED = [s for s in C if s.startswith(TOOLTIP_KEY)][0]
    edit_art(art)
    edit_init(m)
    edit_splat(m)
    edit_keys(m)
    # The art piece moves the game's own tags, so the port rebuilds it at run time
    # (patches/pause_menu.cpp, RebuildArt): the tables hold only its hash and the new tag.
    frame1, frame4, photo, removes = art_new_tags()
    print("    // art: movie 0x%06X, rebuilt at run time; the port's tags (frames 1 and 4, frame 'photo', frame 10):" % a0)
    for name, data in (("kArtFrame1Tags", frame1), ("kArtFrame4Tags", frame4), ("kArtPhotoFrame", photo), ("kArtFrame10Tags", removes)):
        print("    constexpr uint8_t %s[] = {%s};" % (name, ", ".join("0x%02X" % b for b in data)))
    print("    constexpr uint64_t kArtRebuiltHash = 0x%016Xull; // the rebuilt piece" % fnv1a(art[a0:a1]))
    print("    constexpr Piece kArt = {\"art\", {%s}, 0x%X, 0x%016Xull, nullptr, 0};" % (
        ", ".join("0x%02X" % b for b in art_orig[a0:a0 + 32]), a1 - a0, fnv1a(art_orig[a0:a1])))
    for k, (a, b) in ranges.items():
        print(cpp_piece(k, orig, m, a, b))
    print("    // The tooltip key: the row's tooltip, and the mark its A press sends through PlaySound.")
    print('    constexpr char kPhotoTooltipKey[] = "%s";' % TOOLTIP_KEY_PADDED)
    if len(sys.argv) > 2:
        open(sys.argv[2], "wb").write(bytes(m))


if __name__ == "__main__":
    main()
