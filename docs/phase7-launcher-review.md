# Phase 7 groundwork: what `launcher/` does today (2026-12-17, round 60)

A read-through only; nothing in `launcher/` changed. The launcher came with the Condemned 2
port, and most of it still assumes that one game.

## What is there

Rust with a Slint window (`ui/app.slint`, 697 lines), 5,586 lines in all. Its three intake
steps and tools:

* **Step 2, Locate Evidence (`evidence.rs`).** Finds the player's copy: a GOD package, a disc
  image (`.iso`, the bare game partition or a full disc), or an extracted folder with
  `default.xex`.
  * It reads the files straight out of the package or image, and checks them against
    `manifest.rs`.
  * The search lists only folders whose `default.xex` has Condemned 2's size.
  * The messages name Condemned 2 ("title 534507EF, the retail release").
* **Step 3, Reconstruct (`pipeline.rs`, `step3.rs`).** Eight resumable steps, each logged:
  1. Pre-flight: finds the tools (never installs them) and checks disk room.
  2. Game files.
  3. `tools/xex_unpack.py`, then a SHA-256 check of `default_unpacked.xex`.
  4. XenonRecomp.
  5. Recompile the PowerPC code.
  6. CMake.
  7. Ninja.
  8. Shader prep (`--prebuild-shaders`).
* **Setup and profiles (`setup.rs`, `setup_ui.rs`).** Install or portable, per-profile
  `--config-dir`, `--save-dir` and `--mods-dir`, and shortcuts.
* **Other features:**
  * Steam shortcut (`steam.rs`).
  * Mods (`mods.rs`, `modules.rs`).
  * Updates (`updates.rs`).
  * Diagnostics and a log zip (`diag.rs`, `logs.rs`).
  * Sounds and film grain.
  * A headless build (`--build-headless`), and test switches for each screen.
* **Packaging:** `tools/package.py`, and an AppImage script for Linux.

## What is Condemned 2's, or one title's, today

| Where | Today | For the three titles |
|---|---|---|
| `manifest.rs` | `FILES` is empty (the Condemned 2 list was removed); one `XEX` name | One list per title, from docs/phase0.md and each disc's `manifest.tsv` (sizes and hashes only) |
| `pipeline.rs` `UNPACKED_XEX_SHA256` | Condemned 2's `default_unpacked.xex` hash | Per title: BB `ADB3AECD…`, PBR `F2FED398…`, SK `8BD6C04D…` (docs/phase0.md) |
| `pipeline.rs` `DEFAULT_GAME` | `sneakking`, one title per build | Each title the player's copies cover: 1, 2 or all 3 |
| `pipeline.rs` `game_exe()` | `runtime/Condemned2.exe` | `BigBumpinRecomp`, `PocketbikeRacerRecomp`, `SneakKingRecomp` |
| `evidence.rs` | Condemned 2's title and xex size; a disc image at least the manifest's total size | Recognise each title by its `default.xex` (title ID and hash). Accept the game partition at 0x18300000 (BB, PBR) or at 0 (SK's rebuilt image). |
| `logs.rs` | `Condemned2-logs-*.zip`, `Condemned2-crash.dmp` | A name per title, or one shared name |
| `main.rs`, the UI text | "The Condemned 2 launcher"; `docs/phase7-launcher.md` (does not exist) | The unified launcher's name and per-title screens |
| Profiles, the Steam shortcut, `--launch` | One game | A title choice for each profile and shortcut |

## Suggested order for Phase 7

1. Per-title manifests and xex hashes (facts only), then evidence that names which of the
   three a copy is.
2. The pipeline's title list: steps 3 to 8 run per title, sharing one XenonRecomp build.
3. Executables, profiles, shortcuts and log names per title, then the window's title picker.

## Round 62: the three-game hub (started)

The Condemned 2 branding, names and single-game manifest are gone from `launcher/`. In their
place:

* **Manifest** (`manifest.rs`, `manifest_files.rs`):
  * three titles: id, name, title ID, CMake switch;
  * their executables: default.xex, plus CharacterTool.xex on Big Bumpin' and Pocketbike Racer,
    each with its `<stem>_unpacked.xex` SHA-256;
  * 406 dump files (path, size, SHA-256). `launcher/tools/make_manifest.py` writes them from
    each disc's `build/phase0_report/<title>_manifest.tsv`. These are facts only: names, sizes
    and hashes.
* **Intake** (`evidence.rs`, `step2.rs`, the "Add Discs" page):
  * Each copy found is named by its default.xex: the size picks the title, the SHA-256
    confirms it. Anything else is listed as "Not one of the three".
  * Each title is verified on its own and remembered as `Evidence.<title>` in launcher.ini, so
    1, 2 or all 3 titles can be added.
  * Checked in place on the owner's PC: the three extracted folders and the three disc images
    all pass (the hybrid discs at 0x18300000, Sneak King's rebuilt image at 0).
* **Pipeline** (`pipeline.rs`, "Now Serving"): builds any chosen titles in one shared build
  folder.
  * `source/<title>/game`, each executable unpacked and hash-checked.
  * XenonRecomp once, then `recomp/<exe>/generated` per executable, each with its own
    `config_<exe>.toml`.
  * CMake with `BK_SOURCE_ROOT`, `BK_RECOMP_ROOT`, and `BK_BUILD_<TITLE>` on for every title
    recompiled there.
  * One compile, then shader prep per title.
  * Disk room: 6 GB plus 5 GB a title.
* **Per-title runs:**
  * `<Target>Recomp` per title;
  * each title's own `<profile>/<title>/config` and `saves`;
  * `--launch --game <id>` and repeatable `--build-headless`.
* **The Combo Tray** (`ui/app.slint`, `step3.rs`):
  * three cards with the procedural icons from `tools/icon/`;
  * status pills: Needs Dump, Ready to Build, Building..., Ready to Play;
  * Build, Play and Add Disc / Dump per card, plus Build All Owned;
  * the header takes the selected game's colours.
* **Theme:** the "Flame-Broiled & Royal Crown" palette (with Light Diner Tray and High Contrast
  toggles), system fonts only (Bahnschrift, Consolas).
* **Renamed:** the Steam entry, shortcuts, logs zip, update remote, web page and AppImage entry
  are now BK Trilogy's.

Round 63 finished these (below).

## Round 63: Gamerscore, Have It Your Way, per-game mods, Steam entries

* **Royal Gamerscore** (`achievements.rs`, `step3.rs`):
  * For each built title, the launcher reads the achievement list from the XDBF resource of
    its unpacked default.xex (uncompressed or basic-compressed). It reads the active
    profile's unlocks from `<profile>/<title>/saves/profile/<TITLEID>/achievements.json`.
  * Each title has 12 achievements and 200 G, checked on the owner's three xex files.
  * The bar on the Combo Tray adds up the built games: G earned, achievements earned, games
    built.
  * Each card shows its own count. A click opens that game's list: name, description, G, and
    the date of each one earned.
* **Have It Your Way** (`settings.rs`, page 5):
  * A sub-tab per game, covering Preset, Rendering tier, Display, Ray & Path Tracing,
    Upscalers and Audio.
  * Values are written to the game's own `graphics.ini` / `audio.ini` in the active profile.
    The line is replaced in place, or added at the end; comments and other keys are kept.
  * "Sync Graphics & Display Across Trilogy" (launcher.ini `SyncSettings`): when turned on,
    it copies the shown game's choices to every built game. While it is on, every change goes
    to all of them.
* **Mods & Tools** (page 6):
  * Mod sub-tabs for bigbumpin / pocketbikeracer / sneakking. Each game has its own library,
    `<data>/games/<title>/mods`, and its own load order, `<profile>/<title>/mods.txt`.
  * At launch, each game's `active-mods` is assembled under `<profile>/<title>/`.
  * Files dropped on the window go to the shown game.
  * Drag a row's ≡ handle to set the load order, or use the arrows; the first mod wins.
  * The upscaler modules sit on one row.
* **Add to Steam:**
  * Tick the launcher entry and/or each built game, kept as launcher.ini `Steam.launcher` /
    `Steam.<title>`.
  * A game's entry is "<Name> (BK Trilogy)". It runs the launcher with
    `--launch --game <title>`, and uses the game's own emblem, written to `<data>/icons/`.
  * Each entry gets its own app id. An entry of the same name is replaced, not duplicated.
  * Tested only on a scratch `shortcuts.vdf` (`--steam-vdf`, `--add-to-steam MS`). The second
    run replaced the entries, and kept the old list as a backup.
* **Look and sound:**
  * Reduced Motion, High Contrast and Light Diner Tray are now kept in launcher.ini.
  * Page changes ring a synthesised diner counter-bell; presses make a soft click. Both mute
    with "UI sounds".
  * The About screen keeps the fan-made disclaimer and AboutSlint.
* **Not moved:** an older data folder's shared `<data>/mods` library is not moved into the
  per-game libraries. Add those mods again on the game they are for.

## Round 64: install, logs, updates, download page, mod migration

* **Install and profiles:**
  * Install (per user, no admin) puts the launcher in `%LOCALAPPDATA%\BKTrilogyLauncher`, with
    Start Menu and Desktop shortcuts. Run Portable keeps everything beside the exe. Profiles
    are shared across the trilogy (`profiles\<name>\<title>\`).
  * Uninstall removes the shortcuts, builds, logs, trash, Steam icons and source. "Keep
    profiles & mods" keeps the profiles, saves, the per-game mod libraries (`games\`) and
    launcher.ini; otherwise they go too.
  * A new install makes `games\`, not the old shared `mods\`.
  * Run in scratch roots (`--local-appdata`, `--shortcut-dir`): install → uninstall
    (keep) → reinstall (kept data still there) → uninstall (remove). The folder was gone
    afterwards.
* **Save All Logs:**
  * The zip now holds the launcher's own log (`logs\launcher.log`: start, builds, launches,
    installs, Steam, mod moves).
  * It also holds every game's own log beside its exe (`games/<title>.log`), crash dumps,
    and each profile's per-title settings and `mods.txt`. Never saves.
  * `--save-logs MS --logs-to FILE` is a test switch.
* **Updates:**
  * For the launcher's own clone, nothing changes: it fetches, then lists the changelog, and
    Update checks out the exact commit. A developer checkout is now only asked: `git
    ls-remote` for the highest `v*` tag (version order, peeled commits) or the Nightly branch
    (launcher.ini `NightlyBranch`, default `main`).
  * Nothing is fetched into a developer checkout. Its changelog is listed only when it
    already has the commits.
  * There are no binary downloads and no tags or releases.
* **Download page** (`launcher/web/`): a tile for each of the three games in its launcher
  accent, with its procedural emblem.
  * Kept from before: OS-aware buttons, Stable / Nightly, the bring-your-own-copies notice,
    and unsigned-binary guidance.
  * New: a SHA256SUMS link per channel, and a Linux / Steam Deck section with
    `libxkbcommon-x11` package commands. Built, not hosted.
* **Old mods** (`migrate.rs`):
  * Mods in an older install's shared `<data>\mods` are offered on the Mods & Tools page.
  * Each one's game is guessed from files only one title's dump has, then from top folders
    only one title has, then from its name. Otherwise the player picks.
  * "Move all guessed" moves them in the active profile's old load order. Each mod keeps its
    active state per profile, and a name already taken gets a number.
