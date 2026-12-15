"""A small AVM1 (ActionScript 2 bytecode) toolkit for the port's menu edits.

Decodes a run of actions into a tree (functions and With blocks keep their bodies; If / Jump
keep their target as an item, not an offset), lets a caller remove or insert items, and encodes
the tree again with every branch offset, function code size and block size recomputed.

Every encoded byte keeps its provenance: copied from the original at a known offset, or new (a
recomputed number, or the port's own code). `ops()` turns that into copy / literal operations,
so the C++ side can rebuild the same bytes from the player's own movie without the repository
holding any of the game's bytes (patches/menu_mouse.cpp, RebuildSpan).

Also an assembler with labels (`Asm`) for the port's own code.
"""
import struct

BRANCH = (0x99, 0x9D)  # Jump, If
STATEMENT_END = {0x17, 0x4F, 0x1D, 0x26, 0x9D, 0x99, 0x3E, 0x3C, 0x00}  # Pop, SetMember, SetVariable, Trace, If, Jump, Return, DefineLocal


class Item:
    """One action. kind: 'act' (copied as is), 'br' (If / Jump, target = Item or END),
    'fn' (DefineFunction / DefineFunction2, body = list), 'with' (body = list), 'new' (port
    bytes, never branched into from the original)."""

    def __init__(self, kind, op, data=b"", orig=None):
        self.kind, self.op, self.data, self.orig = kind, op, data, orig
        self.target = None
        self.body = None


END = Item("end", -1)  # a branch to the end of its list


def decode(m, p, end):
    """Decode actions from p to end (exclusive, or an End action) into a list of Items."""
    items, at = [], {}
    while p < end:
        op = m[p]
        if op < 0x80:
            it = Item("act", op, b"", p)
            at[p] = it
            items.append(it)
            p += 1
            if op == 0:
                break
            continue
        length = struct.unpack("<H", m[p + 1:p + 3])[0]
        data = bytes(m[p + 3:p + 3 + length])
        if op in BRANCH:
            it = Item("br", op, data, p)
            it.offset = p + 5 + struct.unpack("<h", data)[0]
            q = p + 3 + length
        elif op in (0x8E, 0x9B):
            size = struct.unpack("<H", data[-2:])[0]
            it = Item("fn", op, data, p)
            q = p + 3 + length
            it.body = decode(m, q, q + size)
            q += size
        elif op == 0x94:
            size = struct.unpack("<H", data)[0]
            it = Item("with", op, data, p)
            q = p + 3 + length
            it.body = decode(m, q, q + size)
            q += size
        elif op in (0x8F, 0x8A, 0x8D):
            raise ValueError("Try / WaitForFrame at 0x%X: not handled" % p)
        else:
            it = Item("act", op, data, p)
            q = p + 3 + length
        at[p] = it
        items.append(it)
        p = q
    for it in items:
        if it.kind == "br":
            if it.offset == p or (it.offset not in at and it.offset >= p):
                it.target = END
            else:
                it.target = at[it.offset]
    return items


def size(it):
    if it.kind == "act":
        return 1 if it.op < 0x80 else 3 + len(it.data)
    if it.kind == "new":
        return len(it.data)
    if it.kind == "seg":
        return sum(n if kind == "copy" else len(n) for kind, _, n in it.segs)
    if it.kind == "br":
        return 5
    return 3 + len(it.data) + sum(size(x) for x in it.body)


class Out:
    """Encoded bytes with their provenance: ('orig', offset) or ('lit', None) per byte."""

    def __init__(self):
        self.data = bytearray()
        self.src = []

    def copy(self, m, off, n):
        self.data += m[off:off + n]
        self.src += [off + i for i in range(n)]

    def lit(self, b):
        self.data += b
        self.src += [None] * len(b)


def encode(items, m, out):
    pos, start = {}, len(out.data)
    p = start
    for it in items:
        pos[id(it)] = p
        p += size(it)
    end = p
    for it in items:
        if it.kind == "act":
            out.copy(m, it.orig, size(it))
        elif it.kind == "new":
            out.lit(it.data)
        elif it.kind == "seg":
            for kind, off, n in it.segs:
                if kind == "copy":
                    out.copy(m, off, n)
                else:
                    out.lit(n)
        elif it.kind == "br":
            here = pos[id(it)]
            target = end if it.target is END else pos[id(it.target)]
            if it.orig is not None:
                out.copy(m, it.orig, 3)
            else:
                out.lit(bytes([it.op, 2, 0]))
            out.lit(struct.pack("<h", target - (here + 5)))
        else:  # fn / with: header copied, the size recomputed
            body = sum(size(x) for x in it.body)
            if it.orig is not None:
                out.copy(m, it.orig, 3 + len(it.data) - 2)
            else:
                out.lit(bytes([it.op]) + struct.pack("<H", len(it.data)) + it.data[:-2])
            out.lit(struct.pack("<H", body))
            encode(it.body, m, out)
    return out


def ops(out, literals):
    """Copy / literal operations that rebuild out.data from the original: a list of
    (kind, a, b): kind 0 copies original [a, b), kind 1 takes literals[a:b]."""
    result, i, n = [], 0, len(out.src)
    while i < n:
        s = out.src[i]
        j = i + 1
        if s is None:
            while j < n and out.src[j] is None:
                j += 1
            a = len(literals)
            literals += out.data[i:j]
            result.append((1, a, len(literals)))
        else:
            while j < n and out.src[j] == s + (j - i):
                j += 1
            result.append((0, s, s + (j - i)))
        i = j
    return result


def extend_pool(item, m, extra):
    """The ConstantPool item with strings appended (indexes of the old ones unchanged)."""
    assert item.kind == "act" and item.op == 0x88
    count = struct.unpack("<H", item.data[:2])[0]
    tail = b"".join(s.encode("latin1") + b"\0" for s in extra)
    new = Item("seg", 0x88)
    new.segs = [("lit", None, bytes([0x88]) + struct.pack("<HH", len(item.data) + len(tail), count + len(extra))),
                ("copy", item.orig + 5, len(item.data) - 2), ("lit", None, tail)]
    return new


# ---- trace removal ----------------------------------------------------------------------

def pushed(data):
    """How many values a Push action pushes."""
    q = n = 0
    while q < len(data):
        t = data[q]
        q += 1
        n += 1
        if t == 0:
            q = data.index(b"\0", q) + 1
        elif t in (4, 5, 8):
            q += 1
        elif t in (1, 7):
            q += 4
        elif t == 6:
            q += 8
        elif t == 9:
            q += 2
        elif t in (2, 3):
            pass
        else:
            raise ValueError("push type %d" % t)
    return n


# value-only actions (stack change): GetVariable, GetMember, Add2, StringAdd, Add, Subtract, Multiply,
# Divide, Equals2, Less2, Greater, StrictEquals, Not, TypeOf, ToNumber, ToString, GetProperty
PURE = {0x1C: 0, 0x4E: -1, 0x47: -1, 0x21: -1, 0x0A: -1, 0x0B: -1, 0x0C: -1, 0x0D: -1, 0x49: -1, 0x48: -1,
        0x67: -1, 0x66: -1, 0x12: 0, 0x44: 0, 0x4A: 0, 0x4B: 0, 0x22: -1}


def targets(items, into):
    for it in items:
        if it.kind == "br" and it.target is not END:
            into.add(id(it.target))
        if it.body is not None:
            targets(it.body, into)
    return into


def remove_traces(items):
    """Remove `trace(<expression>)` statements whose expression only reads values (pushes,
    variable and member reads, string additions). Branches into a removed statement are moved
    to the item after it. Returns the bytes freed (recursively)."""
    freed = 0
    hit = targets(items, set())
    keep, i, boundary = [], 0, True
    moved = {}  # id(removed first item) -> removed run, to retarget
    while i < len(items):
        it = items[i]
        if boundary and it.kind == "act" and it.op == 0x96:
            depth, j, ok = 0, i, False
            while j < len(items):
                x = items[j]
                if x.kind != "act":
                    break
                if j > i and id(x) in hit:
                    break
                if x.op == 0x96:
                    depth += pushed(x.data)
                elif x.op in PURE:
                    depth += PURE[x.op]
                elif x.op == 0x26:
                    ok = depth == 1
                    break
                else:
                    break
                j += 1
            if ok:
                run = items[i:j + 1]
                freed += sum(size(x) for x in run)
                moved[id(run[0])] = len(keep)  # branches to it go to what follows
                i = j + 1
                boundary = True
                continue
        if it.body is not None:
            freed += remove_traces(it.body)
        keep.append(it)
        boundary = (it.kind in ("br", "fn")) or (it.kind == "act" and it.op in STATEMENT_END)
        i += 1
    # retarget
    for it in keep:
        if it.kind == "br" and it.target is not END and id(it.target) in moved:
            k = moved[id(it.target)]
            it.target = keep[k] if k < len(keep) else END
    items[:] = keep
    return freed


# ---- the port's own code ----------------------------------------------------------------

class Reg:
    def __init__(self, n):
        self.n = n


UNDEF, NULL = object(), object()
LITERALS = {}  # string literals pushed since the last reset (name: count), to choose pool entries


def push(pool, *values):
    body = b""
    for v in values:
        if v is UNDEF:
            body += b"\x03"
        elif v is NULL:
            body += b"\x02"
        elif isinstance(v, Reg):
            body += bytes([4, v.n])
        elif isinstance(v, bool):
            body += bytes([5, 1 if v else 0])
        elif isinstance(v, int):
            body += bytes([7]) + struct.pack("<i", v)
        elif isinstance(v, str):
            i = pool.get(v)
            if i is None:
                body += b"\0" + v.encode("latin1") + b"\0"
                LITERALS[v] = LITERALS.get(v, 0) + 1
            else:
                body += bytes([8, i]) if i < 256 else b"\x09" + struct.pack("<H", i)
        else:
            raise TypeError(v)
    return bytes([0x96]) + struct.pack("<H", len(body)) + body


OPS = {"Pop": 0x17, "Not": 0x12, "Add2": 0x47, "Subtract": 0x0B, "Multiply": 0x0C, "Equals2": 0x49,
       "Less2": 0x48, "GetMember": 0x4E, "SetMember": 0x4F, "CallMethod": 0x52, "GetVariable": 0x1C,
       "NewObject": 0x40, "InitObject": 0x43, "Enumerate2": 0x55, "GetTime": 0x34, "Increment": 0x50, "Decrement": 0x51,
       "Return": 0x3E, "Trace": 0x26, "End": 0x00}


class Asm:
    """Assembler with labels: statements, If / Jump to labels, nested anonymous functions."""

    def __init__(self, pool):
        self.pool = pool
        self.code = []  # bytes, ("br", op, label), ("label", name)

    def push(self, *v):
        self.code.append(push(self.pool, *v))
        return self

    def op(self, *names):
        for n in names:
            self.code.append(bytes([OPS[n]]))
        return self

    def store(self, r):
        self.code.append(bytes([0x87, 1, 0, r]))
        return self

    def label(self, name):
        self.code.append(("label", name))
        return self

    def jump(self, name):
        self.code.append(("br", 0x99, name))
        return self

    def if_(self, name):
        self.code.append(("br", 0x9D, name))
        return self

    def function(self, body, registers, flags, params=()):
        """Push an anonymous DefineFunction2 whose body is another Asm."""
        b = body.bytes()
        header = b"\0" + struct.pack("<HBH", len(params), registers, flags)
        for reg, name in params:
            header += bytes([reg]) + name.encode("latin1") + b"\0"
        header += struct.pack("<H", len(b))
        self.code.append(bytes([0x8E]) + struct.pack("<H", len(header)) + header + b)
        return self

    def bytes(self):
        at, p = {}, 0
        for c in self.code:
            if isinstance(c, tuple):
                if c[0] == "label":
                    at[c[1]] = p
                else:
                    p += 5
            else:
                p += len(c)
        out, p = b"", 0
        for c in self.code:
            if isinstance(c, tuple):
                if c[0] == "br":
                    out += bytes([c[1], 2, 0]) + struct.pack("<h", at[c[2]] - (p + 5))
                    p += 5
            else:
                out += c
                p += len(c)
        return out
