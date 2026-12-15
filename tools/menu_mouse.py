"""Build the mouse edits for the game's Scaleform menus (patches/menu_mouse.cpp).

Usage: python -I tools/menu_mouse.py <interface/common.bndl> > patches/menu_mouse.inc

The menus (main menu, pause, Options and their pages, the multiplayer screens) are classes
derived from Control.CMenu (the Unlockables and Achievements lists: Control.CListBoxStack) in two
code movies of the player's own interface\\common.bndl: the
front end's and the in-game player's. None of them has mouse code. This adds one routine to each
movie, shared by every menu class, and changes nothing else in the game's code:

Each piece is a top-level statement `_global.<name> = function ...` (or the install itself),
run once when the class tag holding it is defined:

  __MU     wraps Control.CMenu.prototype.UpdateFocus (the original kept in __UF). Every menu
           calls it when its focus moves, and the screens on show call it every frame (directly
           or through super): the menu is stamped with the time (getTimer) in __f, its clip
           m_mcMenu and the Single Player screen's difficulty list (difficultyMenu_Ref) are
           marked with the menu (__mm), and the last caller has the keys (_global.__mt). The
           marks are made again every frame, so a screen whose clips the timeline rebuilds
           (the screens after the main menu) is found as well as the first one.
  __MF     the tick, onEnterFrame of an empty clip on _root: trace(MARKER), or trace(CLICK) while
           the cursor is on a row (_global.__mh), answered by patches/scaleform_log.cpp, not
           logged. In the front end it reports every frame (no gameplay there: screens that are
           not menus, the Unlockables list, keep the cursor free); in game only while the clip
           of the menu with the keys is visible (the pause menu, not the HUD). The port frees
           the cursor while the reports come; a left press handed to a movie followed by a
           CLICK report is A for the player.
  onMouseMove  (on _global, a Mouse listener; also its onMouseDown) the entity under the cursor
           (Mouse.getTopMostEntity() with gfxExtensions on) and its first ancestor marked by a
           menu stamped in the last 200 ms, passing through (hitTestDisable, undone at the end)
           anything else: a screen dimmer, a covered screen, a row's highlight splat.
  __MR     the row: the first name between the entity and the marked clip that contains one of
           the menu's frame labels ('Main_Options_MC' and 'options', 'photo_txf' and 'photo');
           a menu of one row needs none; else __MK. The focus goes there through the menu's own
           HandleKeyDown with Up / Down (38 / 40), so each menu does its own highlight and sound.
           The Single Player screen choosing a difficulty keeps its focus in m_CurDiffSelected
           over m_DifficultyFrames instead of m_nFocusIndex over m_FrameLabels.
  __MK     an unnamed row's index: how many rows are above it among its visible siblings with
           text, each text counted once (some menus draw every row twice, a shadow under it):
           the Options page tabs, the Extras rows, the difficulty list's Normal row; and a pause
           tab's, the tab names left of the cursor.
  __MX     screens whose A goes elsewhere, before __MR: the Options screen (the tabs' clip, the
           parent of each page's) holds the keys for its tabs (generalFocus MAIN_MENU) or for a
           page; a page row hovered while the tabs have them is entered with the screen's own A
           (13), a tab hovered while a page has them gets them back with the page's B (27), so
           the click goes to the row under the cursor. In game, a tab of the pause menu (the
           entity's parent is its menuTabs strip) sets __mh to the strip and gives the pause
           menu __MW as its own HandleKeyDown. In the front end, a list box goes to __ML. An
           unnamed text with a named text above it (__MN) is that one's row.
  __MN     a slider's caption on an Options page: the nearest named text above an unnamed one
           among its siblings (the slider's value text); the rows of a menu whose rows are all
           unnamed (the Options tabs) have no named siblings, so they keep their own place.
  __MW     (in game) the pause menu's HandleKeyDown while the cursor is on its tab strip: the A of
           a click (__md, set by __MD) goes to the tab under the cursor with the menu's own Left /
           Right (LB / RB): Left until Combos (focus 0, which no Game Paused row has), then Left
           once more for Game Paused, or Right to the tab, with the tab sound (Global.PlaySound
           through _root.player) muted on the way and played once. Every other key, the pad's A,
           and A anywhere else, is the menu's own.
  __MD     (in game) onMouseDown: sets __md (every A clears it), then the hover.
  __MS     (front end) wraps Control.CListBoxStack.prototype.FillFields (the original in __FF),
           which every move and fill of a list box runs: each field clip is marked with the list
           (__mm) and its place (__li); the list's stamp is for good (its fields go with it).
  __ML     (front end) a list box's row: the field's place after the first one shown; the
           list's index goes there with its own Up / Down (not while the Unlockables picture is
           up: any key closes it).
  install  gfxExtensions = true; Mouse.addListener(_global); onMouseDown = onMouseMove; the
           UpdateFocus and FillFields wrappers; the tick's clip. It runs in a tag after
           Control.CMenu's and after __MU's, __MF's, __MS's and onMouseMove's; the others are
           looked up when used.

Right click (B), the wheel (Up / Down) and the cursor are the port's (runtime/input).
MENU_MOUSE_DEBUG=1 adds traces of the entity, the menu and the row; 3 traces an unnamed row's
siblings (in game); 4 traces every UpdateFocus caller; 6 the row each entity gives (in game) (for
finding how a new screen is built; not for release; the front end has no room for 1).

The routine needs room: the pieces go into class tags that lose their trace(...) statements
(debug output, not shown), removed with every branch, function size and block size recomputed
(tools/avm1.py); build() packs the pieces into the tags that have room (a backtracking search; not the tags of classes both movies define:
whichever movie loads first defines them, and the other's copy never runs),
each before its tag's End. The tag keeps its length, so nothing else moves. A tag that spans the
archive's 64 KB chunks is edited in its last chunk only: its statements there lose their traces
and the pieces go in before the End or before the target of the class's guard (`if` the class is
not defined yet), whichever comes first; the bytes before the chunk are checked to stay the same
and the span starts at the chunk (split_at, suffix). No game data is stored: the tables are copy / literal operations over the
player's own bytes (the literals are the port's code and recomputed numbers), checked by hashes
before and after (patches/menu_mouse.cpp, RebuildSpan).
"""
import os
import re
import struct
import sys

sys.path.insert(0, __file__.rsplit("\\", 1)[0].rsplit("/", 1)[0])
import avm1  # noqa: E402
from avm1 import Asm, Reg, UNDEF, NULL  # noqa: E402

CHUNK = 0x10000  # the archive reader hands the bundle out in 64 KB chunks

# (name, movie offset in common.bndl, class whose DoInitAction tag hosts the routine)
TARGETS = [("front end", 0x11AF588), ("in-game", 0xD457AD)]
# tags other edits change (patches/pause_menu.cpp, multiplayer_menu.cpp, pc_settings_menu.cpp)
EXCLUDE_CLASSES = ["CPauseMenu", "CMultiMenu"]
EXCLUDE_NAMES = [b"\0m_menuFrameLabels\0"]  # the options root class (PC Settings row)

MARKER = "#PORT_MENU_MOUSE"
CLICK = "#PORT_MENU_CLICK"
FRONT_END = False  # building the front end's routine (its tick reports every frame: see routine)
DEBUG = int(os.environ.get("MENU_MOUSE_DEBUG", "0"))  # trace()s in the hover routine, to test
DEPTH = 1048000  # the tick clip's depth in the menu clip (createEmptyMovieClip's highest range)




def fnv1a(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def tags(m, p, end):
    out = []
    while p < end:
        h = struct.unpack("<H", m[p:p + 2])[0]
        code, length, q = h >> 6, h & 0x3F, p + 2
        if length == 0x3F:
            length = struct.unpack("<I", m[q:q + 4])[0]
            q += 4
        out.append((code, p, q, length))
        p = q + length
        if code == 0:
            break
    return out


def movie_tags(m):
    nbits = m[8] >> 3
    return tags(m, 8 + (5 + 4 * nbits + 7) // 8 + 4, len(m))


def class_tag(m, name):
    """The DoInitAction tag that defines _global.<name> (its code starts, after the constant
    pool, with `Push '_global'; GetVariable; Push '<name>'`)."""
    for code, p, q, length in movie_tags(m):
        if code != 59:
            continue
        items = avm1.decode(m, q + 2, q + length)
        pool = read_pool(m, q + 2)
        if not pool or len(items) < 4 or items[0].op != 0x88:
            continue
        first, third = items[1], items[3]
        if first.op == 0x96 and third.op == 0x96 and third.data in (b"\x08" + bytes([pool.index(name)]) if name in pool else b"-",):
            return p, q, length
    raise SystemExit("class %s: no DoInitAction tag" % name)


def read_pool(code, p):
    if code[p] != 0x88:
        return None
    n = struct.unpack("<H", code[p + 3:p + 5])[0]
    return [s.decode("latin1") for s in code[p + 5:].split(b"\0")[:n]]


# ---- the routine ------------------------------------------------------------------------

def routine(pool, piece):
    """The bytes of one piece of the routine (see the module docstring), a top-level statement."""
    P = {s: i for i, s in enumerate(pool)}
    r1, r2, r3, r4, r5, r6, r7, r8, r9, r10 = (Reg(i) for i in range(1, 11))

    def g(a, name):  # push _global.<name>
        a.push("_global").op("GetVariable").push(name).op("GetMember")

    def setg(a, name, *value):  # _global.<name> = value (pushed)
        a.push("_global").op("GetVariable").push(name, *value).op("SetMember")

    # the string literals each piece pushes (avm1.LITERALS) are counted for that piece alone
    base = dict(avm1.LITERALS)
    avm1.LITERALS.clear()
    lits = {}

    def mark(name):
        lits[name] = dict(avm1.LITERALS)
        avm1.LITERALS.clear()

    def count(name):
        for d in (base, lits.get(name, {})):
            for k_, n_ in d.items():
                avm1.LITERALS[k_] = avm1.LITERALS.get(k_, 0) + n_

    def cmenu_proto(a):  # push Control.CMenu.prototype
        a.push("_global").op("GetVariable").push("Control").op("GetMember").push("CMenu").op("GetMember")
        a.push("prototype").op("GetMember")

    # UpdateFocus wrapper (this r1, arguments r2): every menu calls Control.CMenu's UpdateFocus
    # when its focus moves, and the screens on show call it every frame: the menu is stamped
    # with the time (getTimer), and its clip (and the Single Player screen's difficulty list) marked
    # with the menu; the last caller has the keys
    u = Asm(P)
    setg(u, "__mt", r1)
    u.push(r1, "__f").op("GetTime", "SetMember")
    if DEBUG == 4:
        u.push("UF ", r1, "m_szClassName").op("GetMember", "Add2").push(" ", r1, "m_mcMenu").op("GetMember").push("_visible").op("GetMember", "Add2", "Add2", "Trace")
    u.push(r1, "m_mcMenu").op("GetMember").push("__mm", r1).op("SetMember")
    if FRONT_END:
        u.push(r1, "difficultyMenu_Ref").op("GetMember").push("__mm", r1).op("SetMember")
    u.push(r2, r1, 2)
    g(u, "__UF")
    u.push("apply").op("CallMethod", "Return")

    mark("__MU")

    # tick (onEnterFrame of the port's empty clip on _root; _root r2): while the menu with the
    # keys is visible, tells the port a menu is up
    t = Asm(P)
    if FRONT_END:
        t.jump("report")
    g(t, "__mt")
    t.store(3).push(UNDEF).op("Equals2").if_("ret")
    t.push(r3, "m_mcMenu").op("GetMember").store(3).push("_visible").op("GetMember", "Not").if_("ret")
    t.push(r3, "_parent").op("GetMember").push("_visible").op("GetMember", "Not").if_("ret")
    # the cursor on a row (hover set __mh) is reported with the other marker: after a left
    # press, the port presses A
    t.label("report")
    g(t, "__mh")
    t.op("Not").if_("plain")
    t.push(CLICK).jump("say")
    t.label("plain")
    t.push(MARKER)
    t.label("say")
    t.op("Trace")  # the player's trace() goes to its log hook (patches/scaleform_log.cpp)
    t.label("ret")

    mark("__MF")

    # hover (Mouse.onMouseMove; also run by the click): the entity under the cursor and its
    # first ancestor marked with a menu that called UpdateFocus in the last frames (a screen on
    # show); art of anything else (a screen dimmer, a covered screen) is passed through. On
    # the way up, the first name containing one of the menu's frame labels is the row (a menu
    # of one row needs no name); the focus goes there with the menu's own Up / Down.
    # _global.__mh = the row's menu (undefined when there is none).
    h = Asm(P)
    setg(h, "__mh", UNDEF)
    h.push(0, "Array").op("NewObject").store(9).op("Pop")  # r9: the entities passed through
    h.label("top")
    h.push(0, "Mouse").op("GetVariable").push("getTopMostEntity").op("CallMethod").store(2).store(3)
    if DEBUG == 1:
        h.op("Trace")
    else:
        h.op("Pop")
    h.push(r2, UNDEF).op("Equals2").if_("ret")
    h.label("up")  # r3 climbs to a marked clip; a hidden clip on the way hides the entity
    h.push(r3, UNDEF).op("Equals2").if_("hide")
    h.push(r3, "_visible").op("GetMember", "Not").if_("hide")
    h.push(r3, "__mm").op("GetMember").store(4).push(UNDEF).op("Equals2", "Not").if_("menu")
    h.label("climb")
    h.push(r3, "_parent").op("GetMember").store(3).op("Pop").jump("up")
    h.label("menu")  # a menu on show (stamped in the last 200 ms), else climb on
    h.push(r4, "__f").op("GetMember").push(200).op("Add2", "GetTime", "Less2").if_("climb")
    if DEBUG == 1:
        h.push("in ", r4, "m_szClassName").op("GetMember", "Add2", "Trace")
    # the row (__MR): true when the entity is to be passed through
    h.push(r3, r2, r4, 3)
    g(h, "__MR")
    h.push(UNDEF).op("CallMethod").if_("hide")
    h.jump("ret")
    h.label("hide")
    h.push(r2, "hitTestDisable", True).op("SetMember")
    h.push(r2, 1, r9, "push").op("CallMethod", "Pop").jump("top")

    mark("onMouseMove")

    # row (__MR: menu r1, entity r2, marked clip r3): r4 the menu's labels, r5 the name of its
    # focus (the Single Player screen choosing a difficulty moves its own m_CurDiffSelected over
    # m_DifficultyFrames); on the way up from the entity, the first name containing a label is
    # row r7 (a menu of one row needs no name); the focus goes there with the menu's own Up /
    # Down and _global.__mh = the menu. Returns true for art that is not a row.
    w = Asm(P)
    w.push(r3, r2, r1, 3)
    g(w, "__MX")
    w.push(UNDEF).op("CallMethod").if_("ret")
    w.push(r2).store(9).op("Pop")
    w.push(r1, "m_FrameLabels").op("GetMember").store(4).op("Pop")
    w.push("m_nFocusIndex").store(5).op("Pop")
    if FRONT_END:
        w.push(r1, "m_bChoosingDifficulty").op("GetMember", "Not").if_("lbl")
        w.push(r1, "m_DifficultyFrames").op("GetMember").store(4).op("Pop")
        w.push("m_CurDiffSelected").store(5).op("Pop")
        w.label("lbl")
    w.push(0).store(7).op("Pop")
    w.push(r4, "length").op("GetMember").store(6).push(2).op("Less2").if_("row")  # one row
    # rows are found by their text: other art in a menu (a row's highlight, which reaches over
    # the row above) is passed through
    w.push(r2, "text").op("GetMember").push(UNDEF).op("Equals2").if_("pass")
    w.label("name")  # r2 climbs from the entity to the marked clip
    w.push(r2, r3).op("Equals2").if_("rank")
    w.push(0, r2, "_name").op("GetMember").push("toLowerCase").op("CallMethod").store(8).op("Pop")
    w.push(0).store(7).op("Pop")
    w.label("lab")
    w.push(r7, r6).op("Less2", "Not").if_("next")
    w.push(r4, r7).op("GetMember").push(1, r8, "indexOf").op("CallMethod")  # the labels are lower case
    w.push(0).op("Less2", "Not").if_("row")
    w.push(r7).op("Increment").store(7).op("Pop").jump("lab")
    w.label("next")
    w.push(r2, "_parent").op("GetMember").store(2).op("Pop").jump("name")
    # no name: the row is the entity's rank from the top among its visible siblings with text
    w.label("rank")
    w.push(r9, "text").op("GetMember").push(r9, "_y").op("GetMember").push("_y", r9, "_parent").op("GetMember").push(4)
    g(w, "__MK")
    w.push(UNDEF).op("CallMethod").store(7).push(r6).op("Less2").if_("row")
    w.jump("ret")
    w.label("pass")
    w.push(True).op("Return")
    w.label("row")  # row r7: move the focus there (at most one pass over the rows)
    if DEBUG == 1 or (DEBUG == 6 and not FRONT_END):
        w.push(r9, "_name").op("GetMember").push(" row ", r7).op("Add2", "Add2", "Trace")
    setg(w, "__mh", r1)
    w.label("mv")
    w.push(r1, r5).op("GetMember").store(8).push(r7).op("Equals2").if_("ret")
    w.push(r6).op("Decrement").store(6).push(0).op("Less2").if_("ret")
    w.push(38).push(r8, r7).op("Less2", "Not").if_("key")
    w.op("Pop").push(40)
    w.label("key")
    w.push(1, r1, "HandleKeyDown").op("CallMethod", "Pop").jump("mv")
    w.label("ret")
    w.push(False).op("Return")

    h.label("ret")  # what was passed through takes the mouse again
    h.push(0, r9, "pop").op("CallMethod").store(2).push(UNDEF).op("Equals2").if_("end")
    h.push(r2, "hitTestDisable", False).op("SetMember").jump("ret")
    h.label("end")

    mark("__MR")

    # rank (__MK: clip r1, field r2, value r3, text r4): how many of the clip's visible children
    # with text, other than text r4, have field r2 below r3, a text counted once (menus draw
    # some rows twice, a shadow under the text): a row's rank from the top among its siblings
    # (_y), a pause tab's from the left (_x)
    k = Asm(P)
    k.push(0).store(5).op("Pop")
    k.push(0, "Object").op("NewObject").store(6).push(r4, True).op("SetMember")
    k.push(r1).op("Enumerate2")
    k.label("en")
    k.store(7).push(NULL).op("Equals2").if_("ret")
    if DEBUG == 3 and not FRONT_END:
        k.push(r1, r7).op("GetMember").store(7).push("_name").op("GetMember")
        for f in ("_x", "_y", "text"):
            k.push(" " + f + "=").op("Add2").push(r7, f).op("GetMember", "Add2")
        k.op("Trace")
    k.push(r1, r7).op("GetMember").store(7).push("text").op("GetMember").store(4).push(UNDEF).op("Equals2").if_("en")
    k.push(r6, r4).op("GetMember").if_("en")  # a text counted already
    k.push(r7, "_visible").op("GetMember", "Not").if_("en")
    k.push(r7, r2).op("GetMember").push(r3).op("Less2", "Not").if_("en")
    k.push(r6, r4, True).op("SetMember")
    if DEBUG == 1:
        k.push(r7, "_name").op("GetMember").push(" above").op("Add2", "Trace")
    k.push(r5).op("Increment").store(5).op("Pop").jump("en")
    k.label("ret")
    k.push(r5).op("Return")

    mark("__MK")

    # screens whose A goes elsewhere (__MX: menu r1, entity r2, marked clip r3; the Options
    # screen r4 is the tabs' clip, the parent of a page's): a tab of the
    # pause menu (the entity's parent is its menuTabs strip) is the menu's row for the click
    # (__MW), its focus left alone (true: no other row); on the Options screen (the parent of a
    # page's clip, with the tabs' g_Menu), a page row with the tabs holding the keys is entered
    # first, with the screen's own A (as the tab's A would), so the page has the keys; a tab
    # with a page holding them, the page's B (which leaves the page) gives them to the tabs
    x = Asm(P)
    if FRONT_END:  # a list box (__ML)
        x.push(r1, "m_Fields").op("GetMember").push(UNDEF).op("Equals2").if_("menu")
        x.push(r3, r1, 2)
        g(x, "__ML")
        x.push(UNDEF).op("CallMethod", "Return")
        x.label("menu")
    x.push(r2, 1)  # a caption: its value text is the row (__MN)
    g(x, "__MN")
    x.push(UNDEF).op("CallMethod").store(4).op("Not").if_("nc")
    x.push(r3, r4, r1, 3)
    g(x, "__MR")
    x.push(UNDEF).op("CallMethod", "Pop").jump("ret")
    x.label("nc")
    if not FRONT_END:
        x.push(r2, "_parent").op("GetMember").push("_name").op("GetMember").push("menuTabs").op("Equals2", "Not").if_("opt")
        x.push(r1, "HandleKeyDown")
        g(x, "__MW")
        x.op("SetMember")
        setg(x, "__mh", r2)
        x.push(True).op("Return")
        x.label("opt")
    x.push(r3).store(4).push("g_Menu").op("GetMember").push(UNDEF).op("Equals2", "Not").if_("scr")  # the tabs' clip is the screen
    x.push(r3, "_parent").op("GetMember").store(4).op("Pop")
    x.label("scr")
    x.push(r4, "g_Menu").op("GetMember").store(3).push(UNDEF).op("Equals2").if_("no")
    x.push(r4, "generalFocus").op("GetMember").push(r4, "MAIN_MENU").op("GetMember").op("Equals2").store(2).op("Pop")
    x.push(r3, r1).op("Equals2").if_("tabs")
    x.push(r2).op("Not").if_("no")
    x.push(13).jump("key")
    x.label("tabs")  # a tab with a page holding the keys: the page's B gives them back
    x.push(r2).if_("no")
    x.push(27)
    x.label("key")
    x.push(1, r4, "HandleKeyDown").op("CallMethod", "Pop")
    x.label("no")
    x.push(False).op("Return")
    x.label("ret")
    x.push(True).op("Return")

    mark("__MX")

    # a slider's caption on an Options page (__MN: entity r1): an unnamed text stands for the
    # nearest named text above it among its siblings (the slider's value), returned; an unnamed
    # row's siblings are unnamed (the Options tabs), so none is found
    n = Asm(P)
    n.push("inst", 1, r1, "_name").op("GetMember").push("indexOf").op("CallMethod").if_("fin")
    n.push(r1, "_parent").op("GetMember").store(2).op("Enumerate2")
    n.label("en")
    n.store(3).push(NULL).op("Equals2").if_("fin")
    n.push(r2, r3).op("GetMember").store(3).push("text").op("GetMember", "Not").if_("en")
    n.push("inst", 1, r3, "_name").op("GetMember").push("indexOf").op("CallMethod", "Not").if_("en")
    n.push(r3, "_y").op("GetMember").push(r1, "_y").op("GetMember").op("Less2", "Not").if_("en")  # above
    n.push(r3, "_y").op("GetMember").push(r4, "_y").op("GetMember").op("Less2").if_("en")
    n.push(r3).store(4).op("Pop").jump("en")
    n.label("fin")
    n.push(r4).op("Return")

    mark("__MN")


    # list boxes (front end: Control.CListBoxStack, the Unlockables and Achievements lists, not
    # CMenu menus). Their FillFields (every move and fill) goes through __MS (this r1, arguments
    # r2), which marks each field clip with the list and its place (__li); the list's stamp is
    # for good (its fields go with it). __ML (list r1, field clip r2): the list's index goes to
    # the field's row with the list's own Up / Down, unless the Unlockables picture is up (a key
    # would close it); true (no other row).
    ms = Asm(P)
    ms.push(r2, r1, 2)
    g(ms, "__FF")
    ms.push("apply").op("CallMethod", "Pop")
    ms.push(r1, "__f", 999999999).op("SetMember")
    ms.push(r1, "m_Fields").op("GetMember").store(3).op("Pop")
    ms.push(0, r3, "GetNumElements").op("CallMethod").store(4).op("Pop")
    ms.label("el")
    ms.push(r4).op("Decrement").store(4).push(0).op("Less2").if_("ret")
    ms.push(r4, 1, r3, "GetElement").op("CallMethod").store(5).push("__mm", r1).op("SetMember")
    ms.push(r5, "__li", r4).op("SetMember").jump("el")
    ms.label("ret")

    mark("__MS")

    ml = Asm(P)
    ml.push("CUnlockablesMenu").op("GetVariable").push("m_bIsFullscreen").op("GetMember").if_("done")
    ml.push(r1, "m_nFirstDisplayed").op("GetMember").push(r2, "__li").op("GetMember").op("Add2").store(3).op("Pop")
    setg(ml, "__mh", r1)
    ml.push(64).store(4).op("Pop")
    ml.label("mv")
    ml.push(r1, "m_nIndex").op("GetMember").store(5).push(r3).op("Equals2").if_("done")
    ml.push(r4).op("Decrement").store(4).push(0).op("Less2").if_("done")
    ml.push(38).push(r5, r3).op("Less2", "Not").if_("key")
    ml.op("Pop").push(40)
    ml.label("key")
    ml.push(1, r1, "HandleKeyDown").op("CallMethod", "Pop").jump("mv")
    ml.label("done")
    ml.push(True).op("Return")

    mark("__ML")

    # A in the pause menu (this r1, arguments r2, key r3) with the cursor on its tab strip
    # (r5) and no confirm box: the tab is r3 - 1, r3 the tab names left of the cursor; Left (LB)
    # until Combos (focus 0, a focus no Game Paused row has), then Left once more for Game
    # Paused, or Right (RB) to the tab. Anything else goes to the menu's own HandleKeyDown.
    v = Asm(P)
    v.push(r3, 13).op("Equals2", "Not").if_("plain")
    # only the A of a click (__MD sets __md; every A clears it), not the pad's
    g(v, "__md")
    setg(v, "__md", False)
    v.op("Not").if_("plain")
    v.push(r1, "m_bIsConfirmBoxEnabled").op("GetMember").if_("plain")
    g(v, "__mh")
    v.store(5).push("_parent").op("GetMember").push("_name").op("GetMember").push("menuTabs").op("Equals2", "Not").if_("plain")
    v.push(r5, "_parent").op("GetMember").store(5).op("Pop")
    v.push(UNDEF, r5, "_xmouse").op("GetMember").push("_x", r5, 4)
    g(v, "__MK")
    v.push(UNDEF).op("CallMethod").store(3).op("Pop")
    # the menu's tab sound is muted on the way (Global.PlaySound, through _root.player), and
    # played once at the end
    v.push("_root").op("GetVariable").push("player").op("GetMember").push("objMonolithGlobal").op("GetMember").store(7)
    v.push("PlaySound").op("GetMember").store(8).op("Pop")
    v.push(r7, "PlaySound", UNDEF).op("SetMember")
    v.push(8).store(6).op("Pop")
    v.label("lf")
    v.push(r1, "m_nFocusIndex").op("GetMember").push(0).op("Equals2").if_("at")
    v.push(r6).op("Decrement").store(6).push(0).op("Less2").if_("at")
    v.push(37).jump("key")
    v.label("at")
    v.push(r3, 2).op("Less2", "Not").if_("rt")
    v.push(37, 1, r1, "HandleKeyDown").op("CallMethod", "Pop").jump("done")
    v.label("rt")
    v.push(r3).op("Decrement").store(3).push(2).op("Less2").if_("done")
    v.push(39, 1, r1, "HandleKeyDown").op("CallMethod", "Pop").jump("rt")
    v.label("key")
    v.push(1, r1, "HandleKeyDown").op("CallMethod", "Pop").jump("lf")
    v.label("done")
    v.push(r7, "PlaySound", r8).op("SetMember")
    v.push("menu_right_left", 1, r7, "PlaySound").op("CallMethod", "Pop")
    v.push(True).op("Return")
    v.label("plain")
    v.push(r2, r1, 2, r1, "__proto__").op("GetMember").push("HandleKeyDown").op("GetMember").push("apply").op("CallMethod", "Return")

    mark("__MW")

    md = Asm(P)
    setg(md, "__md", True)
    md.push(0, "_global").op("GetVariable").push("onMouseMove").op("CallMethod", "Pop")

    mark("__MD")


    pieces = {
        "__MN": (n, 5, 0x0002 | 0x0008 | 0x0020, ((1, "e"),)),
        "__MX": (x, 4, 0x0002 | 0x0008 | 0x0020, ((1, "m"), (2, "e"), (3, "c"))),
        "__MD": (md, 1, 0x0002 | 0x0008 | 0x0020, ()),
        "__MS": (ms, 5, 0x0001 | 0x0004 | 0x0020, ()),
        "__ML": (ml, 5, 0x0002 | 0x0008 | 0x0020, ((1, "m"), (2, "c"))),
        "__MW": (v, 9, 0x0001 | 0x0004 | 0x0020, ((3, "key"),)),
        "__MK": (k, 8, 0x0002 | 0x0008 | 0x0020, ((1, "p"), (2, "f"), (3, "v"), (4, "t"))),
        "onMouseMove": (h, 10, 0x0002 | 0x0008 | 0x0020, ()),
        "__MF": (t, 4, 0x0001 | 0x0008 | 0x0020 | 0x0040, ()),
        "__MR": (w, 10, 0x0002 | 0x0008 | 0x0020, ((1, "m"), (2, "e"), (3, "c"))),
        "__MU": (u, 3, 0x0001 | 0x0004 | 0x0020, ()),
    }
    if piece in pieces:
        count(piece)
        body, regs, flags, params = pieces[piece]
        a = Asm(P)
        a.push("_global").op("GetVariable").push(piece).function(body, regs, flags, params).op("SetMember")
        return a.bytes()

    count("install")
    # install: run once, in a tag after Control.CMenu's and after __MF's and __MU's
    a = Asm(P)
    setg(a, "gfxExtensions", True)
    # _global listens to the mouse: its onMouseMove / onMouseDown are the hover and the click,
    # looked up at each event (so their tags may come in any order)
    a.push("_global").op("GetVariable").push(1, "Mouse").op("GetVariable").push("addListener").op("CallMethod", "Pop")
    # a press runs the hover too (a screen may have changed under a still cursor)
    a.push("_global").op("GetVariable").push("onMouseDown")
    g(a, "onMouseMove" if FRONT_END else "__MD")  # in game, __MD stamps the press for __MW
    a.op("SetMember")
    # Control.CMenu.prototype.UpdateFocus goes through __MU
    a.push("_global").op("GetVariable").push("__UF")
    cmenu_proto(a)
    a.store(0).push("UpdateFocus").op("GetMember", "SetMember")
    a.push(Reg(0), "UpdateFocus")
    g(a, "__MU")
    a.op("SetMember")
    if FRONT_END:  # Control.CListBoxStack.prototype.FillFields goes through __MS
        a.push("_global").op("GetVariable").push("__FF", "_global").op("GetVariable").push("Control").op("GetMember")
        a.push("CListBoxStack").op("GetMember").push("prototype").op("GetMember").store(0).push("FillFields").op("GetMember", "SetMember")
        a.push(Reg(0), "FillFields")
        g(a, "__MS")
        a.op("SetMember")
    # the tick: _root.createEmptyMovieClip('__mx', DEPTH).onEnterFrame = __MF
    a.push(DEPTH, "__mx", 2, "_root").op("GetVariable").push("createEmptyMovieClip").op("CallMethod")
    a.push("onEnterFrame")
    g(a, "__MF")
    a.op("SetMember")
    return a.bytes()


PIECES = ["onMouseMove", "__MR", "__MK", "__MX", "__MN", "__MF", "__MU", "install"]


def pieces_of():
    """The pieces of the movie being built: the pause menu's tabs (__MW) are in the in-game one."""
    return PIECES + (["__MS", "__ML"] if FRONT_END else ["__MW", "__MD"])
ORDERED = {"__MF", "__MU", "__MS", "__MD", "onMouseMove"}  # read by install when it runs: in its tag or an earlier one


def pad(n):
    """n bytes of statements that do nothing."""
    if n == 0:
        return b""
    if n >= 6:
        s = "_" * (n - 6)
        return b"\x96" + struct.pack("<H", len(s) + 2) + b"\0" + s.encode() + b"\0" + b"\x17"
    return b"\x17" * n  # Pop at the tag's end, on an empty stack


def defines(m, q, length):
    """The name a class tag defines (`_global.<name>` right after its constant pool), or None."""
    pool = read_pool(m, q + 2)
    if not pool:
        return None
    p = q + 2 + 3 + struct.unpack("<H", m[q + 3:q + 5])[0]
    for ref in range(3):  # Push '_global'; GetVariable; Push <name>
        if m[p] != 0x96:
            return None
        n = struct.unpack("<H", m[p + 1:p + 3])[0]
        if ref == 2 and n == 2 and m[p + 3] == 8:
            return pool[m[p + 4]]
        if ref == 2 and n == 3 and m[p + 3] == 9:
            return pool[struct.unpack("<H", m[p + 4:p + 6])[0]]
        p += 3 + n if ref != 1 else 0
        if ref == 0:
            p += 1 if m[p] == 0x1C else 0
    return None


def split_at(movie_off, p, q, length):
    """Where a tag that spans chunks is edited from: the start of its last chunk (movie offset),
    or None for a tag inside one chunk."""
    last = (movie_off + q + length - 1) // CHUNK
    return None if (movie_off + p) // CHUNK == last else last * CHUNK - movie_off


def suffix(items, split):
    """The top-level items that may change, [first, last): from the first one at or after split
    (all of them for None) to the End or, for a tag that spans chunks, to the first one a branch
    from before split goes to (a class's `if (_global.X == undefined)` guard, or a Jump only that
    guard reaches), which keeps its place; the port's code goes in before last. None when such a branch goes into a function."""
    if split is None:
        return 0, len(items) - 1
    first = next((i for i, it in enumerate(items) if it.orig is not None and it.orig >= split), len(items) - 1)

    def walk(lst):
        for it in lst:
            yield it
            if it.body:
                yield from walk(it.body)
    top = {id(it): i for i, it in enumerate(items)}

    def guard(it):  # the guard's If, or a Jump only it reaches (jumped over by the statement before)
        j = top.get(id(it), 99)
        if it.op == 0x9D:
            return j <= 12
        return (it.op == 0x99 and 0 < j < len(items) - 1 and items[j - 1].kind == "br" and items[j - 1].op == 0x99
                and items[j - 1].target is items[j + 1]
                and any(x.kind == "br" and x.op == 0x9D and x.target is it for x in items[:13]))
    last = len(items) - 1
    for it in walk(items[:first]):
        if it.kind == "br" and it.target is not avm1.END:
            i = top.get(id(it.target))
            if i is None:
                if it.target in list(walk(items[first:])):
                    return None
            elif i >= first:  # only a class's guard: an If among the first statements to the last items
                if not guard(it) or i < len(items) - 3:
                    return None
                last = min(last, i)
    return first, last


def candidates(m, movie_off):
    """DoInitAction tags that other edits leave alone, with the bytes their trace statements
    free: (offset, header end, length, freed, after Control.CMenu, split). A tag that spans the
    archive's chunks is edited in its last chunk only (split): the statements there lose their
    traces, and build_tag checks the bytes before split stay as they are."""
    cmenu = m.find(b"::CMenu\0")
    out = []
    for code, p, q, length in movie_tags(m):
        if code != 59:
            continue
        split = split_at(movie_off, p, q, length)
        body = bytes(m[q:q + length])
        if any(x in body for x in EXCLUDE_NAMES) or defines(m, q, length) in EXCLUDE_CLASSES:
            continue
        try:
            items = avm1.decode(m, q + 2, q + length)
            span = suffix(items, split)
            if span is None:
                continue
            freed = avm1.remove_traces(items[span[0]:span[1]])
        except ValueError:
            continue
        if freed > 40 and items[0].op == 0x88:
            out.append((p, q, length, freed, p > cmenu, split))
    return out


def build_tag(m, p, q, tlen, names_of, split=None):
    """The tag at p with its traces removed and the pieces in names_of before its End; for a
    tag that spans chunks (split), only the part from split on changes (the constant pool, at
    the tag's start, too stays as it is): None when that does not hold."""
    start, end = q + 2, q + tlen
    items = avm1.decode(m, start, end)
    assert items[-1].kind == "act" and items[-1].op == 0, "no End"
    pool = read_pool(m, start)
    first, last = suffix(items, split)
    tail = items[first:last]
    freed = avm1.remove_traces(tail)
    items[first:last] = tail
    last = first + len(tail)
    # names pushed more than once join the tag's constant pool when that is shorter
    avm1.LITERALS.clear()
    for piece in names_of:
        routine(pool, piece)
    ref = 2 if len(pool) < 256 else 3
    names = []
    for s, uses in sorted(avm1.LITERALS.items(), key=lambda x: -x[1]):
        if split is not None:
            break
        if len(pool) + len(names) >= 256:
            ref = 3
        if len(s) + 1 + ref * uses < (len(s) + 2) * uses:
            names.append(s)
    old_pool = items[0]
    items[0] = avm1.extend_pool(old_pool, m, names)
    freed -= avm1.size(items[0]) - avm1.size(old_pool)
    code = b"".join(routine(pool + names, piece) for piece in names_of)
    if len(code) > freed:
        return None
    items.insert(last, avm1.Item("new", -1, code + pad(freed - len(code))))
    out = avm1.Out()
    out.copy(m, p, start - p)  # tag header + sprite id
    try:
        avm1.encode(items, m, out)
    except KeyError:  # a branch into a removed trace from before split
        return None
    assert len(out.data) == end - p, (len(out.data), end - p)
    check = avm1.decode(out.data, start - p, len(out.data))  # decodes again
    assert check[-1].op == 0
    if split is not None and bytes(out.data[:split - p]) != bytes(m[p:split]):
        return None
    return out, len(code), freed


def classes(bndl, off):
    """The classes a movie's DoInitAction tags define."""
    length = struct.unpack("<I", bndl[off + 4:off + 8])[0]
    m = bndl[off:off + length]
    return {defines(m, q, l) for code, p, q, l in movie_tags(m) if code == 59}


def build(bndl, name, movie_off):
    global FRONT_END
    FRONT_END = name == "front end"
    """Pack the pieces into the movie's tags: install in a tag after Control.CMenu's, the
    functions in that tag or earlier ones. Returns [(tag offset, end, out, code, freed, pieces)]."""
    length = struct.unpack("<I", bndl[movie_off + 4:movie_off + 8])[0]
    m = bytearray(bndl[movie_off:movie_off + length])
    if bytes(m[:3]) != b"GFX" or b"::CMenu\0" not in m:
        raise SystemExit("%s: no GFX movie with Control.CMenu at 0x%X" % (name, movie_off))
    # a class the other movie defines too is defined once, by the movie loaded first (both test
    # _global for it): its tag's code does not run in the other movie (the in-game copy of
    # PlayerEventsImpl held __MU, and the pause menu lost UpdateFocus)
    shared = set.intersection(*(classes(bndl, off) for _, off in TARGETS))
    cands = [c for c in candidates(m, movie_off) if defines(m, c[1], c[2]) not in shared]
    by_offset = {c[0]: c for c in cands}

    def fits(p, pieces):
        c = by_offset[p]
        return build_tag(m, c[0], c[1], c[2], pieces, c[5]) is not None

    # install goes in a tag after Control.CMenu's and after (or with, last) every ordered piece:
    # try each such tag, then place the pieces biggest first, backtracking over the tags (biggest
    # room first) that still take them
    funcs = sorted((x for x in pieces_of() if x != "install"), key=lambda x: -len(routine([], x)))

    def place(trial, i, host):
        if i == len(funcs):
            return trial
        piece = funcs[i]
        for c in sorted((c for c in cands if c[0] <= host or piece not in ORDERED), key=lambda c: -c[3]):
            pieces = [piece] + trial.get(c[0], [])  # install stays last
            if fits(c[0], pieces):
                done = place({**trial, c[0]: pieces}, i + 1, host)
                if done:
                    return done
        return None

    plan = None
    for host in sorted((c for c in cands if c[4]), key=lambda c: -c[3]):
        if fits(host[0], ["install"]):
            plan = place({host[0]: ["install"]}, 0, host[0])
            if plan:
                break
    if plan is None:
        raise SystemExit("%s: the routine does not fit the freed space" % name)
    result = []
    for p, pieces in sorted(plan.items()):
        c = next(c for c in cands if c[0] == p)
        out, code, freed = build_tag(m, c[0], c[1], c[2], pieces, c[5])
        if c[5] is not None:  # the span starts at the chunk's start
            cut = c[5] - p
            rest = avm1.Out()
            rest.data, rest.src = out.data[cut:], out.src[cut:]
            assert all(x is None or x >= c[5] for x in rest.src)
            out, p = rest, c[5]
        result.append((m, p, c[1] + c[2], out, code, freed, pieces))
    return result


def cpp(name, ident, m, p, end, out, code, freed, movie_off):
    lit, lit_ops, pos = bytearray(), [], 0
    for kind, a, b in avm1.ops(out, []):
        n = b - a
        if kind == 0:
            lit_ops.append((0, a - p, b - p))
        else:
            lit_ops.append((1, len(lit), len(lit) + n))
            lit += out.data[pos:pos + n]
        pos += n
    orig = bytes(m[p:end])
    lines = []
    lines.append("    // %s (movie at common.bndl+0x%X): the %s tag at movie +0x%X, %d bytes;" % (name, movie_off, ident, p, end - p))
    lines.append("    // %d bytes of trace statements removed, the routine %d bytes, padding %d." % (freed, code, freed - code))
    lines.append("    constexpr uint8_t k%sLiterals[] = {" % ident)
    for i in range(0, len(lit), 24):
        lines.append("        " + ", ".join("0x%02X" % x for x in lit[i:i + 24]) + ",")
    lines.append("    };")
    lines.append("    constexpr SpanOp k%sOps[] = {" % ident)
    for kind, a, b in lit_ops:
        lines.append("        {%d, 0x%X, 0x%X}," % (kind, a, b))
    lines.append("    };")
    lines.append("    constexpr Span k%s = {\"%s\", {%s}, %d, 0x%016XULL, 0x%016XULL, k%sOps, std::size(k%sOps), k%sLiterals, sizeof(k%sLiterals)};" % (
        ident, name, ", ".join("0x%02X" % x for x in orig[:32]), end - p, fnv1a(orig), fnv1a(bytes(out.data)),
        ident, ident, ident, ident))
    return "\n".join(lines)


def main():
    bndl = open(sys.argv[1], "rb").read()
    print("// Generated by tools/menu_mouse.py from the owner's interface\\common.bndl: the mouse routine for the")
    print("// game's menus (patches/menu_mouse.cpp). Copy / literal operations over the player's own bytes; the")
    print("// literals are the port's code and recomputed sizes and offsets. Anchors are the spans' first 32 bytes.")
    spans = []
    for name, off in TARGETS:
        for m, p, end, out, code, freed, pieces in build(bndl, name, off):
            ident = "".join(w.capitalize() for w in re.split(r"[^A-Za-z]+", name)) + "%X" % p
            print(cpp("%s: %s" % (name, " ".join(pieces)), ident, m, p, end, out, code, freed, off))
            spans.append("&k" + ident)
            sys.stderr.write("%s: %s in the tag at +0x%X (%d bytes): %d of %d freed bytes\n" % (name, " ".join(pieces), p, end - p, code, freed))
    print("    constexpr const Span* kSpans[] = {%s};" % ", ".join(spans))


if __name__ == "__main__":
    main()
