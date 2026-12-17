# Phase 7 wrap-up so far (2026-12-17, rounds 65-67)

This page lists each CLAUDE.md §11 item for each title, its state after round 65, and where to
find it. It also covers the items carried from earlier phases that round 65 closed. Phase 7 is
not complete: what is left is listed at the end.

The launcher details are in [phase7-launcher-review.md](phase7-launcher-review.md) (rounds
60-64). The carried items are in [open-items.md](open-items.md), "Closed in round 65".

**State key:**

* **done:** implemented and checked for that game.
* **partial:** some of it is done; see the note.
* **shared:** the launcher does it the same way for every game, and it was checked once.
* **open:** not done.

The launcher items were checked on Windows 11 only, in scratch folders (`--local-appdata`,
`--shortcut-dir`, a scratch `shortcuts.vdf`). Nothing was installed into the owner's own Start
Menu, Desktop or Steam.

## Launcher items × titles

| Item | bigbumpin | pocketbikeracer | sneakking | Where |
|---|---|---|---|---|
| Intake: copies recognised by default.xex, 1, 2 or 3 titles | done | done | done (rebuilt image at 0) | review, round 62 |
| Build pipeline per title / Build All Owned | done | done | done | review, round 62 |
| Combo Tray cards, status pills, Play | done | done | done | review, round 62 |
| Royal Gamerscore (12 achievements, 200 G each) | done | done | done | review, round 63 |
| Have It Your Way settings pages, trilogy sync | done | done | done | review, round 63 |
| Per-game mods, load order, active-mods at launch | done | done | done | review, round 63 |
| Old shared mods moved to their game | shared | shared | shared | review, round 64 |
| Add to Steam (launcher entry and per-game entries) | done (scratch vdf) | done (scratch vdf) | done (scratch vdf) | review, round 63 |
| Install / Run Portable / Uninstall (keep or remove) | shared | shared | shared | review, round 64 |
| Profiles shared across the trilogy | shared | shared | shared | review, round 64 |
| Save All Logs (launcher + each game's log) | done | done | done | review, round 64 |
| Updates: Stable / Nightly, read-only for a dev checkout | shared | shared | shared | review, round 64 |
| Web download page (`launcher/web/`) | done (tile) | done (tile) | done (tile) | review, round 64 |
| Launcher version 0.1.0 (Cargo, About, download page) | shared | shared | shared | round 67, below |
| Windows release package + SHA256SUMS (local, scratch) | shared | shared | shared | below |
| Linux `.AppImage` of the launcher | shared | shared | shared | cloud container, round 67 |
| Linux builder building a game | open | open | open | not run on Linux yet |
| Tag `v0.1.0`, publish | open | open | open | the owner's step |

## Carried items × titles (round 65)

| Item | bigbumpin | pocketbikeracer | sneakking | Note |
|---|---|---|---|---|
| Vulkan read-back inside a frame | done (Create Character picture = D3D12, max diff 1/255) | shared | shared | `VulkanDevice::SplitFrame` |
| King Games ident length | done: not a bug | done: not a bug | done: not a bug | one file in all three games: video 5.338 s, sound to about 5.5 s, then silence to 7.574 s |
| Company idents skippable | already skips | kept unskippable: no button changes them | already skips | the game's splash screens have no button action |
| PlayStation Y | done | done (round 66, `WadExtract`) | done | identities read from the game files |
| PlayStation X | done (before) | done (round 66) | done (online screens only) | |
| PlayStation LB / RB / LT / RT | done (online lobby only, hidden offline) | none in the game | none in the game | drawn as L1 / R1 / L2 / R2 tabs |

## How the round 65 prompt identities were found

No screen the scripts reach shows Y, LB, RB, LT or RT, so the identities were taken from the
games' own packages. In the `.xen` files a 64 x 64 DXT3 texture is linear, 16-bit swapped,
with a row pitch of 32 blocks, 4 KB aligned. Reading it that way and hashing it the way the
runtime hashes an upload (`MaterialOverrides::Identity`) reproduces the identities
`--dump-textures` gave for the seven known prompts. Those are Big Bumpin' A, B and X from
`w_SaveLoad.xen`, and Sneak King A and B from `L_KingMe_World.xen`. The new ones were read the
same way:

* Big Bumpin' Y: `w_SaveLoad.xen`.
* LB, RB (64 x 32) and LT, RT (32 x 64): `w_OnlineLobby.xen`.
* Sneak King Y: `L_KingMe_World.xen`, the same texture as in `Xbox360Online.xen`.
* Sneak King X: `Xbox360Online.xen`.

Only identities, sizes and formats are in the code. The drawings are made by the runtime, and
`ButtonGlyphsTest` checks them. `BK_GLYPH_KNOWN_PREVIEW=<dir>` writes the drawings out for
viewing.

## Pocketbike Racer's data files (round 66)

`WadExtract <wad> list|extract <dir>|verify [FILTER]` reads `data360.wad` and `dataXB1.wad`
read-only. Both verify completely. The X and Y prompt identities came from
`DATA/FRONTEND/IMAGES/X.TDX` and `Y.TDX`. The same reading of `A.TDX` and `B.TDX` reproduces the
identities seen in game. The front-end scripts are readable now, too. They show that the
company idents have no skip action, and the mods layer can name the files they replace.

## PC Settings rows on screen (round 66)

Every page of the PC Settings panel was stepped through on screen, opened from the options menu and
from the pause menu of all three games (six runs, controller only, with screenshots of each scroll
position and of each page's last rows). All rows appear in all six, including "Off-screen foliage"
on the Ray Tracing page. With the scratch settings (no traced effect on) it shows as unavailable, with
the reason "Needs a ray-traced effect on". Pocketbike Racer's pause menu now reads RESUME / OPTIONS /
ACHIEVEMENTS / PC SETTINGS / MAIN MENU, so scripted routes need one more RIGHT than in round 59.

## Version 0.1.0 (round 67)

The launcher is version 0.1.0, the first release. That version is set in `launcher/Cargo.toml`
and `Cargo.lock` (changed with cargo). The About screen and the launcher log read it from Cargo.
The download page states it (`<span id="version">`), and a cargo test fails if the page and
Cargo.toml disagree. The AppImage script's comment names v0.1.0 too.

The stable package was rebuilt in a scratch folder at this version, and `sha256sum -c SHA256SUMS`
passed. The packaged exe was started once from scratch folders, with scratch shortcut and data
folders. It logged "BK Trilogy launcher 0.1.0 started", and its About screen reads v0.1.0.

## Linux AppImage (round 67)

`BKTrilogyLauncher-x86_64.AppImage` was built in the coordinator's cloud Linux container, not on
this PC. It used appimagetool 1.9.1, pinned by SHA-256 in `tools/fetch_sdks.py` (main 5fd7da6;
the owner approved that download). It was then started under Xvfb as the smoke test. The cloud
container is the only place it was run.

## Release package (round 65)

`py -I launcher/tools/package.py --channel stable --out <scratch>` builds the launcher
(`cargo build --release --locked`) and writes this to `<scratch>/stable/`:

* `BKTrilogyLauncher.exe`;
* `THIRD-PARTY-LICENSES.txt` (318 crates);
* `CHANGELOG.txt`;
* `SHA256SUMS`.

It also copies `<scratch>/web/` with that channel's sums. `sha256sum -c` passes, and the
release exe starts and draws its first page from a scratch data folder.

The games are not in the package. Each game's executable holds code recompiled from the
player's own disc, so the launcher builds it on the player's PC. That makes the launcher the
whole Windows download. Nothing was tagged, uploaded or signed.

## Not done

* Linux: the launcher's `.AppImage` was built and started (see "Linux AppImage" above), but no
  game has been built through the builder's Linux path. There is no Linux machine, WSL or Steam
  Deck here with a disc.
* `v0.1.0`: no tag, release, upload or signing. These wait for the owner.
* The new prompt identities were checked against the package data and in the unit test, not on
  screen. Big Bumpin's LB / RB / LT / RT appear only in the hidden online lobby. A screen with
  Big Bumpin' or Sneak King Y was not reached by a script.
* Sneak King's stick prompts (`hud_button_lstick` / `rstick`) keep the Xbox image.
* The Phase 5 and earlier open items in open-items.md, apart from those closed in round 65.

## Questions for the owner

1. The round 65, 66 and 67 commits are local on `phase5` (you chose "Not yet" for the round 65
   one). Push them to `origin/phase5` when you are ready?
2. Is a launcher-only Windows package the release you want? The games are built on each
   player's PC from their own discs.
3. Tag and publish `v0.1.0` (the GitHub release, the download page, any signing) stay your step.
