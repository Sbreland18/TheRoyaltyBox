# CLAUDE.md — Burger King Trilogy Native PC Port (`BKTrilogyRecomp`: Big Bumpin', Pocketbike Racer & Sneak King)

> **How to use this file.** This is the master engineering specification for porting the three 2006
> Burger King / Blitz Games Xbox 360 titles—**Big Bumpin'** (`bigbumpin`), **Pocketbike Racer**
> (`pocketbikeracer`), and **Sneak King** (`sneakking`)—to native x86-64 PC using static recompilation,
> path tracing, a shared host runtime, and **one unified Burger King / game-themed launcher**.
>
> Environment placeholders resolved (2026-12-15, by owner): previous port repo = `Sbreland18/Condemned2-port`;
> recompiler fork base branch = `condemned2`; this project's GitHub repo = `Sbreland18/TheRoyaltyBox`. Sections marked **⚠ RE-VERIFY** list engine- or title-specific behavior that must
> be verified fresh against each title's dump and disassembly.
>
> **Reuse rule (including across the trilogy).** Host-side runtime code from previous ports—and across
> all three titles in this repository—carries over. **Guest-side facts do not.** Even though all three
> games were built by Blitz Games in 2006 on the same engine lineage (BlitzWare), addresses, struct
> layouts, hashes, archive layouts, shader containers, light lists, and UI internals from one title
> show *where to look* in the other two—they are **never** values to reuse without verification.

---

## 0. Owner Preferences & Standing Decisions (Read First)

Treat these as standing rules across all phases unless the owner explicitly changes them.

### 0.1 How to Work
* **Keep moving between phases.** Finish a phase across all three titles (using the Lead-Title-Then-Parity
  cadence in §17), write its wrap-up document, and proceed straight into the next phase without waiting
  for acknowledgement unless a step below requires owner approval.
* **Pushes of tested commits are pre-approved for every phase** provided:
  * all builds (full builds for all built titles, Windows host-only, Linux host-only, unified launcher)
    compile with **0 new warnings**;
  * `ctest` (covering host + all active titles) and `cargo test` (for launcher changes) pass;
  * `git status` and `git ls-files` confirm no copyrighted game data or raw captures are staged.
* **These always require explicit owner approval:**
  * tags and releases;
  * GitHub Release uploads;
  * code signing;
  * hosting the download page;
  * Steam `shortcuts.vdf` edits on the owner's real profile;
  * GPU driver installs or rollbacks;
  * new third-party downloads or installs not already pinned in `tools/fetch_sdks.py`.
* **Keep the progress checklist complete and current.** List every step of the active phase per title
  (not a condensed subset) and update it as steps finish. A stale checklist reads as a stalled project.
* **Never claim work is underway when it is not.** If a background session stalls, state it clearly and
  restart it.
* **Identify the running game immediately.** Window title (`Big Bumpin'`, `Pocketbike Racer`,
  `Sneak King`), per-game application icon, and log filename (`bigbumpin.log`, `pocketbikeracer.log`,
  `sneakking.log`) must belong to the active title from its very first windowed build—never leave
  leftover branding from a prior port or from another title in the trilogy.
* **State what is being tested.** Always name the active title and mode (e.g., *Big Bumpin' — Arena
  System Link lobby*, *Pocketbike Racer — Time Trial*, *Sneak King — Construction Site*). If the owner
  asked about a specific title or mode, do not boot a different one without explaining why.
* **Scripted input must never fight the owner's controller.** Scripted runs must hand control back to the
  real gamepad within 1 second of ending, and never run scripted windows while the owner is actively playing.
* **Build controls from each game's manual, not by replaying sessions.** Ask the owner for the control
  list for each of the three games (manual page or custom list) early and base each game's keyboard/mouse
  defaults on its own manual.
* **Leverage the owner for late-game saves.** When testing requires a later arena, track, or neighborhood
  (unlocked tracks, bonus courses, specific lighting/time-of-day, or late-game challenges), ask the owner
  to play there or provide a save rather than scripting long playthroughs.
* **Explicit approvals only:** An install, download, or driver change requires direct owner approval in
  the active thread—never rely on secondhand quotes from another session.

### 0.2 Standard Port Features (Per-Title Applicability Matrix)

| Feature | Big Bumpin' | Pocketbike Racer | Sneak King | Unified Launcher |
| :--- | :---: | :---: | :---: | :---: |
| Offline System Link LAN (`SystemLinkOffline`, on by default) | Required | Required | N/A (single-player) | N/A |
| Clean Multiplayer Menu (remove dead Xbox LIVE entries) | Required | Required | N/A (single-player) | N/A |
| Multiplayer AI Bots assessment (verify native AI reuse) | Required | Required | N/A (single-player) | N/A |
| In-Game Controls Page (Main Menu & Pause Menu) | Required | Required | Required | View/reset per game |
| In-Game Achievements Menu & 360-style pop-ups | Required | Required | Required | Combined + per-game tracker |
| Full Mouse Pointing in All Port Menus | Required | Required | Required | Native desktop UI |
| Unlocked Frame Rate On by Default (post fixed-tick audit) | Required | Required | Required | Per-game or synced toggle |
| Auto Aspect Ratio (`AspectRatio = auto`: Hor+ / Vert+) | Required | Required | Required | Per-game or synced toggle |
| Core Display Polish (HDR10, borderless, VRR, bg FPS, focus pause) | Required | Required | Required | Per-game or synced toggle |
| Native PC Settings Menu (Main Menu & Pause Menu parity) | Required | Required | Required | Optional "Have It Your Way" preset sync |
| Photo Mode (`F9` / `Back + RS`) | Required | Required | Required | Screenshot gallery folder shortcut |
| One-Click Local Builder, Mods, Profiles, Add to Steam | Built by hub | Built by hub | Built by hub | Single unified `.exe` + `.AppImage` |

Feature rules (apply across all required titles):
1. **Offline Multiplayer (`bigbumpin`, `pocketbikeracer`):** System Link runs on a loopback virtual LAN
   inside the PC (`SystemLinkOffline`, **on by default**) so matches/races can be hosted solo. Nothing
   leaves the PC (no `ws2_32` import). **Not applicable to `sneakking`** (verify in Phase 0/3 that
   Sneak King has no multiplayer menu; stub any Xbox LIVE leaderboard/presence calls cleanly so no screen
   hangs).
2. **Clean Multiplayer Menu (`bigbumpin`, `pocketbikeracer`):** Remove dead Xbox LIVE entries from the
   multiplayer menu so players cannot hit dead ends; leave **"System Link (offline)"** (and local
   split-screen) as primary entries. Toggling `SystemLinkOffline` off restores the original menu. Apply
   UI edits in memory and gate them by hash.
3. **Multiplayer AI Bots (`bigbumpin`, `pocketbikeracer`):** Check whether each game's native AI
   opponents (AI bumper cars / AI pocketbike racers) can populate offline System Link lobbies. If not
   natively wireable without major new AI work, scope it separately and ask the owner before investing.
4. **In-Game Controls Page (all 3 titles):** Built into each game's own UI, reachable from both the main
   menu Options **and** the pause (Start) menu. Supports two bindings per action, plus `MouseAim` /
   camera mouse control (where applicable), `MouseSensitivity`, `InvertY`, and gamepad options.
5. **In-Game Achievements Menu (all 3 titles):**
   * An **Achievements** row in the pause menu (and main menu if space permits) in each title.
   * Opens a styled achievement list matching that title's UI aesthetic.
   * Closing the list returns focus to the Achievements row (`F4` / `Escape` / `B` / right-click).
   * Persisted in each game's `achievements.json` and aggregated live by the unified launcher's
     **Royal Gamerscore** panel.
6. **Full Mouse Pointing in All Port Menus (all 3 titles):** In PC Settings, Controls, and Achievements:
   * hovering highlights/selects a row;
   * clicking a value or binding slot modifies it;
   * clicking a tab switches pages;
   * mouse wheel and keyboard/gamepad navigation remain fully functional.
7. **Unlocked Frame Rate On by Default (all 3 titles):** Complete each game's fixed-tick timing audit
   first (§8)—paying special attention to physics, collision impulses (*Big Bumpin'*), kart/bike handling
   and lap timers (*Pocketbike Racer*), and stealth detection / flourish minigame gauges (*Sneak King*).
8. **Auto Aspect Ratio by Default (`AspectRatio = auto`, all 3 titles):** Hor+ for ultrawide (>16:9),
   Vert+ for 16:10.
9. **Core Display Polish (all 3 titles):** HDR10, borderless fullscreen, VRR / tearing, background FPS
   cap, and pause on focus loss are all mandatory—track each as its own checklist item per game.
10. **Native PC Settings Menu (Main Menu & Pause Menu, all 3 titles):** Integrated into each game's UI
    and reachable from **both the main menu (Options) and the in-game pause (Start) menu**, with
    dedicated pages for:
    * Display
    * Graphics (with a **Preset** row at the top)
    * **Ray Tracing**
    * Effects
    * Audio
    * Controls
    * Achievements
11. **No Hidden `.ini`-Only Features (Main Menu & Pause Menu Parity, all 3 titles):** Every
    player-toggleable PC setting added in any phase—**especially every Phase 5 feature** (Ray Tracing,
    ReSTIR GI, Path Tracing, Bounce Count, Denoisers, DXR 1.2 SER/OMM, NRC, NTC, SM 6.10 LinAlg, DLSS 5,
    etc.)—**must get its own dedicated option in the PC Settings menu accessible from both the main menu
    and the pause menu in all three titles in the same phase that implements it.** An `.ini` key alone
    does not count. Two kinds of rows are shown greyed out with a one-line reason (never hidden):
    * features unsupported by the current GPU or graphics backend;
    * child settings whose parent toggle is off.
    A phase is **not complete** until every new setting is exposed and verified in both the main menu
    and the pause menu of all three games.
12. **Photo Mode (`F9` / `Back + RS`, all 3 titles):** Free camera, frozen world, FOV and DOF controls,
    HUD toggle, and paused audio.
13. **Unified One-Click Local Builder & Burger King-Themed Launcher:** Builds any 1, 2, or all 3 titles
    from the owner's dumps on Windows (`.exe`) and Linux (`.AppImage`), manages per-game and shared
    profiles/mods/achievements, and includes **Add to Steam** (for the unified launcher and/or individual
    games).
14. **First Release Tagged `v0.1.0`:** Build the Windows `.exe`, Linux `.AppImage`, and a combined
    `SHA256SUMS` from the same tagged commit for the owner to publish and host.

### 0.3 Owner Hardware & Environment
* **Dev PC:** Windows 11 with an NVIDIA RTX 5090. Working copy at `C:\Users\sbrel\Documents\BKTrilogyRecomp`.
* **Linux / Steam Deck Testing:** No local Linux PC, WSL, or Steam Deck on the dev machine. Linux builds,
  host-only tests, and AppImage packaging run in a cloud container (Ubuntu 24.04).
* **Workflow Split:** On-PC sessions handle Windows builds, GPU/RT captures, and live verification across
  the three games; cloud sessions handle Linux builds, AppImage packaging, and static reviews.

### 0.4 Owner-Supplied Controls (2026-12-15; basis for per-game default bindings)

**Sneak King**
| Xbox 360 | Action |
| :--- | :--- |
| Left stick / D-pad | Move the Burger King |
| Right stick | Move camera |
| R button | Adjust camera zoom level |
| A | Surprise, flourish, accept |
| Y | Hide/unhide, special action |
| RT | Sneak (Free Play), run (Challenge Mode) |
| L button | First-person view |
| Start | Pause menu |

**Pocketbike Racer**
| Xbox 360 | Action |
| :--- | :--- |
| RT | Accelerate |
| LT | Brake / reverse |
| Left stick | Steer |
| A | Powerslide (tap/hold on turns) |
| B | Boost (uses cone energy) |
| X | Use gadget / item |
| Y | Taunt |
| LB / RB | Cycle gadgets up / down |
| D-pad | Toggle camera positions / look around |
| Start | Pause |

**Big Bumpin'** (partial list; verify the rest against the game itself, never guess)
| Xbox 360 | Action |
| :--- | :--- |
| Left stick / D-pad | Steer and move bumper car |
| A | Accelerate / boost |
| B | Horn / taunt |

---

## 1. Project Overview & Target Architecture

* **Project Goal:** A unified native x86-64 PC port suite (`BKTrilogyRecomp`) for the three 2006 Burger
  King / Blitz Games Xbox 360 titles using static recompilation (zero runtime CPU emulation):
  1. **Big Bumpin'** (`bigbumpin`) — Arena bumper-car party game (local + offline System Link multiplayer).
  2. **Pocketbike Racer** (`pocketbikeracer`) — Arcade pocketbike racer (local + offline System Link multiplayer).
  3. **Sneak King** (`sneakking`) — Third-person stealth food-delivery comedy (single-player).
* **Shared Engine & Modular Monorepo Architecture:**
  * One shared host runtime (`BKRuntime`: kernel shims, GPU RHI, RT/PT/Neural pipeline, audio, input,
    achievements, port-drawn menus).
  * Three independent static-recompilation targets (`BigBumpinRecomp`, `PocketbikeRacerRecomp`,
    `SneakKingRecomp`) plus three headless runners (`*Headless`), selectable independently at CMake
    configure time (`-DBK_BUILD_BIGBUMPIN`, `-DBK_BUILD_POCKETBIKERACER`, `-DBK_BUILD_SNEAKKING`) so
    players who own 1, 2, or all 3 discs only need to supply and compile the titles they own.
  * One unified, Burger King / trilogy-themed Rust + Slint desktop launcher & local builder
    (`BKTrilogyLauncher`).
* **Modern Feature Set (Applied Across All Three Titles):**
  * **Rendering Backends:** Direct3D 12 and Vulkan behind a single RHI, HDR10, unlocked frame rate,
    ultrawide (Hor+), and true 16:10 (Vert+).
  * **Upscaling & Latency:** NVIDIA DLSS (SR, DLAA, RR, FG / Multi-FG up to 6x), AMD FSR (SR, FG, Ray
    Regeneration), Intel XeSS (SR, FG), Dynamic Resolution Scaling (DRS), and NVIDIA Reflex / AMD
    Anti-Lag 2 / Intel XeLL.
  * **Ray Tracing & Path Tracing:** Hybrid RT (shadows, AO, reflections, GI), ReSTIR GI, multi-bounce
    path tracing, and DXR 1.2 (SER, OMM).
  * **Neural Rendering:** Neural Radiance Caching (NRC), Neural Texture Compression (NTC), SM 6.10 Linear
    Algebra (LinAlg), and an own-files DLSS 5 slot.
  * **In-Game Extras:** Photo Mode, Xbox 360-style achievement pop-ups and in-game list, and a native PC
    Settings menu (accessible from both the main menu and pause menu) with a Controls page.
  * **Platforms & Unified Launcher:** Windows, Linux / Steam Deck support, and a Burger King / game-themed
    Rust + Slint local builder/launcher (`.exe` + `.AppImage`).
* **Source Artifacts (⚠ Hybrid Original Xbox + Xbox 360 Discs):**
  * The owner's legally obtained dumps of `Big Bumpin'`, `Pocketbike Racer`, and/or `Sneak King` (GOD
    container, `.iso`, or extracted Xbox 360 `default.xex` + game data, plus any Title Update `.xexp` if
    one exists).
  * **Critical Disc Note:** Retail copies of all three Burger King titles were pressed as **hybrid
    Original Xbox / Xbox 360 discs** containing both an Original Xbox partition (`default.xbe`) and an
    Xbox 360 partition (`default.xex`). Phase 0 extraction and the launcher intake **must** locate and
    extract the **Xbox 360 GDF partition** (never the Original Xbox partition).
  * **Title IDs, Media IDs, GOD folder names, file lists, sizes, and SHA-256 hashes for all 3 titles:
    TBD in Phase 0.** Read directly from each title's XEX header and dump; record in `docs/phase0.md`
    for the unified launcher's per-game verification manifest.
* **Core Toolchain** *(re-check for newer releases at project start and record in `docs/third-party-licenses.md`)*:
  * **Build:** CMake 3.20+ (**3.30+ required when building NRD**), Ninja, Clang 18+ (`clang-cl` +
    `lld-link` on Windows; `clang++` on Linux), C++20/23, MSVC headers/libs + Windows SDK from VS Build
    Tools. **Never use MSVC `cl.exe` for `/recomp/`.**
  * **CPU Translation:** `XenonRecomp` / `XenonAnalyse` — fork `Sbreland18/XenonRecomp`. Branch
    `bk-trilogy` from `condemned2` (which already carries the fixes in §12.1).
  * **Shader Translation:** `XenosRecomp` — fork `Sbreland18/XenosRecomp`. Branch `bk-trilogy` from
    `condemned2` (legacy + native container readers, bare-microcode containers, runtime loop
    constants, depth exports, and shader-library prebuild).
  * **Graphics:** Direct3D 12 (Agility SDK 1.621.0+, DXC for SM 6.10, DXR 1.2) and **Vulkan from day one**
    (Vulkan-Headers, `volk`, VMA).
  * **Platform:** SDL3 (static submodule), XAudio2 on Windows / SDL audio elsewhere, FFmpeg (libavcodec
    WMA Pro / XMA decode only, LGPL), zlib, Dear ImGui.
  * **Upscaler / Latency / RT SDKs:** NVIDIA Streamline, AMD FidelityFX SDK, Intel XeSS SDK, AMD
    Anti-Lag 2 SDK, NVIDIA NRD, NVIDIA NRC SDK, LibNTC, DirectStorage. All fetched by `tools/fetch_sdks.py`
    into git-ignored folders, pinned by version and SHA-256.
  * **Launcher:** Rust (pinned in `launcher/rust-toolchain.toml`, per-user rustup, no admin), Slint
    (Royalty-free Desktop License 2.0, `AboutSlint` on the About screen), `Cargo.lock` committed.
  * **Linux Packaging:** `appimagetool` pinned to a numbered GitHub release (e.g., `1.9.1`), never `continuous`.
* **References:**
  * *UnleashedRecomp* (kernel shims, PPC context, RHI).
  * **Xenia** (ground truth for `xboxkrnl` / `xam` behavior, GPU registers, XMA, PM4 packets, return codes).
  * `Sbreland18/Condemned2-port` (reusable host runtime, §3).
  * **Longshot Launcher** (desktop launcher / local builder architecture).

---

## 2. Prime Directives (Non-Negotiable)

* **Never manually edit `/recomp/`.** All fixes go in `/patches/<game>/` hooks,
  `tools/<game>/config.toml`, `tools/<game>/switch_tables.toml`, or the recompiler fork.
* **Never hallucinate memory addresses, struct layouts, or kernel ordinals—and never copy guest facts
  between the three BK titles.** Verify every guest address, ordinal, and offset against **that specific
  game's** disassembly, `ppc_func_mapping.cpp`, or runtime logs. Quote the target game's own PowerPC
  instructions above every hook.
* **No silent stubs—and no stubs that "succeed" without filling outputs.**
  * Unimplemented imports log their name, ordinal, `r3`–`r8`, and `ctx.lr`.
  * A success-returning stub must populate every output parameter the caller reads; otherwise return
    Xenia's exact failure code.
  * Intentional no-ops must carry `// VERIFIED_NOOP:` explaining why.
* **Preserve baseline rasterization.** `/runtime/rt/` stays strictly decoupled from `/runtime/gpu/`.
  Every RT/neural feature is **off by default** behind its own `graphics.ini` key; a raster-only run must
  log zero BLAS, TLAS, NRD, or NRC work.
* **Respect the RHI boundary.** D3D12 calls stay in `/runtime/gpu/d3d12/`; Vulkan calls stay in
  `/runtime/gpu/vulkan/`.
* **Never distribute copyrighted game assets or trademarked brand assets.** Keep git-ignored: `source/`,
  `*.xex`, `*.xbe`, `*.xexp`, `*.iso`, `Data####`, game archives, movies, `recomp/*/generated/`, edited
  UI packages, mods built from game data, and raw captures (`build/`). Verify `git status` and
  `git ls-files` before every push.
* **Original assets only.** Icons, launcher artwork, Burger King / diner-inspired motifs, UI sounds, and
  banners are 100% original procedural or freshly authored assets (e.g., `tools/icon/make_icon.py`).
  **Never** embed official Burger King trademarks/logos, extracted disc art, or proprietary fonts in the
  repository or launcher binaries.
* **Ask before new downloads, installs, or external actions** (see §0.1). Nothing installed may require
  admin rights.
* **Scratch folders for every test run.** Always pass scratch `--config-dir`, `--save-dir`, and
  `--mods-dir` paths during automated tests. Never touch the owner's real profile, Start Menu, or Steam
  shortcuts unless the owner is explicitly running that test.

---

## 3. Starting Point: What Carries Over

Bootstrap the repository by copying `Sbreland18/Condemned2-port` **without** `patches/`, `recomp/generated/`,
`source/`, `docs/`, game-specific `tools/` data (`config.toml`, `switch_tables.toml`), and the launcher's
single-game file manifest. Refactor CMake targets into one shared `BKRuntime` library plus three
per-title executable targets (`BigBumpin*`, `PocketbikeRacer*`, `SneakKing*`). Generate original icons
(one unified launcher emblem + three distinct per-game icons) and set each title's window title before
its first windowed run.

| Area | Status for `BKTrilogyRecomp` (3 Titles) |
| :--- | :--- |
| Guest memory, PPC context, runner, crash handler, logging, host OS layer (Windows + POSIX) | **Reuse as-is** in shared `BKRuntime` |
| `xboxkrnl` / `xam` shims, `imports.cpp` | **Reuse, re-audit per title.** Generate per-game `import_table.inc` (or unioned table verified against all 3 XEXes) via `tools/gen_import_stubs.py`; run full stub audit on all 3 games (§7.3) |
| Offline networking (`kernel_net.cpp`: loopback virtual LAN, XNet / session calls) | **Reuse** for `bigbumpin` & `pocketbikeracer`; re-derive each title's multiplayer menu patch (`sneakking` = single-player N/A, clean stubs if any XNet imports exist) |
| VFS (case-insensitive, per-component joins on all OSes), saves, rolling backups, `/mods/` layer | **Reuse**; isolate per-title save/mod roots; re-verify BlitzWare device paths and save container layouts per game |
| Clean-room LZX (`XMemDecompress`) / zlib archive decoders | **Reuse** if BlitzWare uses compatible compression; add BlitzWare archive reader if custom (verify across all 3 titles) |
| PM4 command processor, eDRAM, resolves, predicated tiling, MSAA clear scaling, no-EXEC VS skip, GPU kick on ring write | **Reuse, re-verify** against each game's render passes and formats |
| RHI, D3D12, Vulkan (present wait), presenter, HDR10, pipeline caches, shader prebuild | **Reuse as-is**; per-title shader/pipeline cache files |
| Upscalers, frame generation, Reflex / Anti-Lag 2 / XeLL, DRS, presets, capability tiers, perf overlay | **Reuse as-is**; scene inputs (camera, HUD-less color) are derived per game |
| Scene buffers, element masks, camera capture | **Re-derive per game** (camera hook & HUD boundary for each of the 3 titles) |
| RT scene, lights, denoisers, NRC, LinAlg, NTC, material overrides, DirectStorage | **Reuse code**; **re-derive per game** light capture and shadow/reflection hooks |
| XMA/XMA2 decoder (kernel + APU MMIO register path), spatial audio, dynamic range, focus mute | **Reuse, re-verify** early-2006 XDK XMA/XAudio register path, sample rates, and channel layouts across all 3 titles |
| Input layer, bindings, glyphs, mouse aim | **Reuse input layer**; **re-derive per game** bindings from each title's manual and camera/steering hooks |
| Achievements (XDBF parse, store, pop-up, in-game list, pause-menu row) | **Reuse**; re-derive per-title menu entry hooks; aggregate all 3 stores in the unified launcher |
| PC Settings / Controls / Achievements menus (port-drawn in each game's style) | **Reuse host UI**; re-derive BlitzWare UI entry points for Main Menu & Pause Menu per game |
| Frame rate, widescreen, effect toggles, Photo Mode, focus pause, multiplayer menu | **Re-derive every hook per game**; reuse shared host-side logic |
| Analysis tools (`find_missed_tables.py`, `find_split_functions.py`, `switch_report.py`, `find_helpers.py`, `xref_addr.py`, `show_code.py`, `xex_info.py`, `god2iso.py`, `gdf_extract.py`, `bbuf.py`) | **Reuse**; extend `god2iso.py` / `gdf_extract.py` to detect the Xbox 360 partition offset on hybrid Xbox/Xbox 360 discs |
| `tools/xex_unpack.py` (pure-Python XEX decrypt/decompress, byte-identical to XexTool) | **Reuse as-is** (works on Windows and Linux without XexTool) |
| `tools/fetch_sdks.py` (Linux-safe zip paths, per-SDK error summary, skips Windows-only on Linux) | **Reuse as-is** |
| Launcher (`/launcher/`) | **Extend to 3-game unified hub**; Burger King / game-themed UI, 3-title manifest + SHA-256s, independent 1/2/3-game intake & builder, shared/per-game settings, unified achievements, original icons |

---

## 4. Repository Structure

* **`/tools/`:**
  * `XenonRecomp/` and `XenosRecomp/` submodules (branch `bk-trilogy`).
  * `fetch_sdks.py`, `god2iso.py`, `gdf_extract.py` (with hybrid-disc Xbox 360 partition detection),
    `xex_unpack.py`, analysis scripts, `gen_import_stubs.py`, `build_vulkan_layers.py`, `recomp.ps1`
    (accepts `-Game bigbumpin|pocketbikeracer|sneakking|all`).
  * `bigbumpin/` (`config.toml`, `switch_tables.toml`).
  * `pocketbikeracer/` (`config.toml`, `switch_tables.toml`).
  * `sneakking/` (`config.toml`, `switch_tables.toml`).
  * `icon/` (`make_icon.py` generating original procedural icons for the unified launcher and each title).
* **`/recomp/`:**
  * `bigbumpin/` (`CMakeLists.txt`; `generated/` git-ignored & **read-only**).
  * `pocketbikeracer/` (`CMakeLists.txt`; `generated/` git-ignored & **read-only**).
  * `sneakking/` (`CMakeLists.txt`; `generated/` git-ignored & **read-only**).
* **`/runtime/` (compiled once into shared `BKRuntime`):**
  * `kernel/` (`xboxkrnl`/`xam` shims, 4 GB guest memory, threads, VFS, saves, XMA, offline LAN,
    achievements, pause/clock stop, `port_config`, headless & windowed runner frameworks).
  * `gpu/` (RHI, PM4 processor, eDRAM, `d3d12/`, `vulkan/`, presenter, HDR, upscalers, frame generation,
    element masks, scene buffers, overlay, presets, caps, port-drawn menus).
  * `rt/` (BLAS/TLAS, lights, RT passes, ReSTIR, path tracing, denoisers, NRC, LinAlg, NTC, OMM, SER).
  * `audio/`, `input/`, `thirdparty/`.
* **`/patches/`:**
  * `blitzware_common/` (host-side helpers shared across BlitzWare titles—**no hardcoded guest addresses**).
  * `bigbumpin/` (one file per feature; headers quote *Big Bumpin'*'s PPC instructions).
  * `pocketbikeracer/` (one file per feature; headers quote *Pocketbike Racer*'s PPC instructions).
  * `sneakking/` (one file per feature; headers quote *Sneak King*'s PPC instructions).
* **`/source/` (git-ignored):**
  * `bigbumpin/`, `pocketbikeracer/`, `sneakking/` (owner's extracted dumps & unpacked XEXes).
* **`/mods/` (git-ignored user content; runtime isolated per title):**
  * `<mods-root>/bigbumpin/`, `<mods-root>/pocketbikeracer/`, `<mods-root>/sneakking/`.
* **`/launcher/`:** Unified Burger King-themed Rust + Slint launcher (`BKTrilogyLauncher`),
  `packaging/linux/make-appimage.sh`, `web/` download page.
* **`/docs/`:** `phase0.md`, `phaseN-*.md`, `phaseN-wrapup.md`, `open-items.md`, `recomp-status.md`
  (tracking all 3 titles), `project-notes.md`, `third-party-licenses.md`.

---

## 5. Build & Verification Commands

```bash
python tools/fetch_sdks.py                                # Pinned SDKs; Windows-only skipped on Linux
powershell tools/recomp.ps1 -Game all                     # Or: bigbumpin | pocketbikeracer | sneakking

# Windows (vcvars64.bat loaded, LLVM first on PATH)
# Full build (enable all 3 or any subset the user has extracted)
cmake -B build/main -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBK_BUILD_BIGBUMPIN=ON -DBK_BUILD_POCKETBIKERACER=ON -DBK_BUILD_SNEAKKING=ON
cmake --build build/main --parallel

# Windows host-only build (compiles shared BKRuntime + host tests with zero game dumps)
cmake -B build/host -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBK_HOST_ONLY=ON
cmake --build build/host --parallel

# Linux (Ubuntu 24.04: clang 18; cmake 3.28 builds everything except NRD, which requires cmake >= 3.30)
git submodule update --init --recursive
sudo apt install libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev \
  libxtst-dev libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev libasound2-dev libpulse-dev \
  libpipewire-0.3-dev libdrm-dev libgbm-dev libegl-dev libgl-dev libudev-dev libdbus-1-dev libvulkan-dev
cmake -B /tmp/bktrilogy-host -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBK_HOST_ONLY=ON
cmake --build /tmp/bktrilogy-host --parallel

ctest --test-dir build/main --output-on-failure           # Per-title game-data tests exit 77 if source/<game>/ absent

cd launcher && cargo build --release --locked && cargo test --release --locked
APPIMAGETOOL=/path/to/appimagetool sh launcher/packaging/linux/make-appimage.sh   # Honours CARGO_TARGET_DIR
```

* `XenonRecomp` joins config paths **as text**—always use relative paths in `tools/<game>/config.toml`.
* Keep build paths short (the launcher enforces a 110-character limit so object paths stay under 250).
* After editing a recomp PCH header, reconfigure or touch `cmake_pch.hxx` so CMake does not reuse a stale PCH.
* **Run the Linux host-only build in the cloud at every phase** (§10), using `/tmp/...` outside the repo.
* **Linux launcher runtime dependency:** `libxkbcommon-x11` (`libxkbcommon-x11-0` on Debian/Ubuntu);
  Slint's `winit` backend panics at startup without it.

---

## 6. Phase 0 — Extraction & Static Recompilation (All 3 Titles)

* **Pipeline (run independently for `bigbumpin`, `pocketbikeracer`, and `sneakking`):**
  1. Inspect dump format (GOD package, hybrid `.iso`, or pre-extracted folder).
  2. **Hybrid Disc Partition Check:** For `.iso` / raw disc dumps, verify the Xbox 360 GDF volume header
     offset so `gdf_extract.py` extracts the Xbox 360 partition (`default.xex`), **not** the Original
     Xbox partition (`default.xbe`). Document exact partition offsets for all three discs in `docs/phase0.md`.
  3. Apply any Title Update `.xexp` patch only if one exists and is pinned in Phase 0 (unlikely for these
     2006 promo titles—verify and record).
  4. Decrypt/decompress each title's `default.xex` using `tools/xex_unpack.py` (cross-platform) or
     `XexTool -e u -c u` into `source/<game>/default_unpacked.xex`.
* **Record in `docs/phase0.md` (one complete section per title):**
  * Sizes and SHA-256 of every dump file, base `default.xex`, and `default_unpacked.xex`.
  * Title ID, Media ID, version, build timestamp, load address, entry point, image size, TLS slots, stack size.
  * Import libraries with record counts and versions, XDK static libraries, and disc contents.
  * **Cross-Title Comparison Table:** Compare XDK version, BlitzWare archive structure, shader container
    format, audio codec, movie codec, UI middleware, and achievement (XDBF/SPA) counts across all 3 games.
* **Early Checks (⚠ RE-VERIFY per title):**
  * **Early 2006 XDK & Middleware:** Verify exact 2006 XDK build, D3D9/Xenos version, `XAudio` vs.
    `XAudio2`, `XMA` vs. `XMA2`, movie codec (Bink, WMV9, etc.), UI middleware (custom BlitzWare UI vs.
    XUI), and archive format.
  * **Unoptimised & Exception Code:** Check for unoptimised functions without `.pdata` (e.g., zlib) and
    exception-flagged functions (`__C_specific_handler` scope tables); add `invalid_instructions` in each
    game's `config.toml` as needed.
* **Static Analysis Burn-Down (all 3 titles):** Run `XenonAnalyse` → `tools/<game>/switch_tables.toml`,
  then iterate analysis scripts for **each** game until every count hits **0**: unsupported instructions,
  switch errors, missed jump tables, split functions, and `// ERROR` lines.
* **Done When:** `XenonRecomp` exits 0 with all-zero error counts for all 3 titles, `BigBumpinRecomp`,
  `PocketbikeRacerRecomp`, and `SneakKingRecomp` all build with 0 errors / 0 warnings, and both Windows
  and Linux host-only builds + `ctest` pass. Log per-title counts in `docs/recomp-status.md`.

---

## 7. Phases 1–3 — Boot, First Frame, Playable

### 7.1 Headless Boot (Phase 1)
* **Runners:** `BigBumpinHeadless`, `PocketbikeRacerHeadless`, `SneakKingHeadless` (`[xex] --log --timeout`).
  Exit codes: `2` crash, `3` unmapped indirect call (range-check calls outside code so calling `0` exits
  `3`, not a crash), `4` watchdog, `5` bugcheck.
* **Usual Blockers:** Virtual/physical allocators writing out-params; critical sections (incl. spin-count);
  semaphores, mutants, timers, multi-object waits, `KeResumeThread`, `NtDuplicateObject`; per-thread TLS
  (**PCR + 0 must point to a valid per-thread TLS block**); `KeQueryPerformanceFrequency` = host TSC rate;
  VFS & `NtQueryDirectoryFile`; `ExCreateThread` flag `0x80`; `KeTimeStampBundle`; Vd\* + null GPU handling
  `COND_WRITE`, `REG_RMW`, `REG_TO_MEM`, `EVENT_WRITE(_EXT)`, `WAIT_REG_MEM`, bin mask/select; 60 Hz vblank.
* **Known Traps:**
  * `VdSwap` must populate every dword reserved by the caller.
  * Predicated-tiling packets execute only when `(bin_mask & bin_select) != 0`.
  * `VdIsHSIOTrainingSucceeded` must return `1`.
  * `XamNotifyCreateListener` must return a real listener handle (returning `0` kills service/LIVE threads).
* **Tests (all 3 titles):** `<game>_boot_reaches_main_loop`, `<game>_boot_reaches_front_end`.

### 7.2 First Frame (Phase 2)
* **Setup:** Windowed SDL3 runners (`BigBumpinRecomp`, `PocketbikeRacerRecomp`, `SneakKingRecomp`) with
  title-specific window titles, icons, and logs; D3D12 **and** Vulkan (**debug new BlitzWare render
  passes on D3D12 first, then verify Vulkan parity per milestone**, 0 validation messages); swap packet
  (`PM4_XE_SWAP`); scissored tiles; resolves at true tiled base; depth resolves packed as D24S8.
* **Shaders (⚠ RE-VERIFY per title):** Early-2006 XDK titles commonly use legacy shader containers
  (`0x102A0E0x`) or bare microcode (`IM_LOAD`)—verify for each of the 3 titles. Prebuild from each game's
  shader library if present (target: 0 failed variants per title).
* **Universal Xenos Register Traps:** `PA_CL_VTE_CNTL.vtx_w0_fmt`; `VGT_INDX_OFFSET`; `tex_coord_denorm`;
  alpha blend `*_COLOR` → `*_ALPHA`; stencil via `RB_DEPTHCONTROL` / `RB_STENCILREFMASK`; runtime loop
  constants (`i16`–`i31`).
* **Rendering Traps:**
  * **eDRAM clears through different MSAA views** of the same rows must be scaled by sample pitch.
  * **Skip vertex shaders with no control-flow `EXEC`** (they emit nothing and waste a pipeline).
  * Prove every rendering hypothesis with draw/resolve dumps before patching.
* **Tests (all 3 titles):** `<game>_windowed_presents_swaps`, `<game>_title_screen_renders`,
  `<game>_level_renders`, and `<game>_level_renders_vulkan` (`--check-frame`, `--check-min-colours`,
  `--check-min-lit`).

### 7.3 Playable (Phase 3)
* **Input (Per-Title Manual Controls):** SDL3 input merged into user 0 (KB+M + gamepad); separate
  `bindings.ini` per title.
  * **Defaults come from each game's manual** (ask the owner early for all 3 control sheets).
  * Audit title-specific mechanics:
    * **Big Bumpin':** Arena steering, boost/bash, powerup use, camera, local multiplayer pad assignment.
    * **Pocketbike Racer:** Accelerate/brake/drift, trick/weapon buttons, look-behind, local split-screen.
    * **Sneak King:** 3rd-person camera (with smooth mouse camera delta preserving native pitch limits),
      sneak/crouch, hiding-spot entry/exit, and the **flourish / surprise delivery timing gauge**.
* **Audio:** Drive XMA/XMA2 through **both** kernel calls and **APU MMIO registers** (`patches/xma_apu.cpp`).
  Wrap each XMA frame as a WMA Pro packet for FFmpeg. Enable spatial output, dynamic-range presets, and
  mute on focus loss. **⚠ RE-VERIFY** early-2006 `XAudio` vs. `XAudio2`, `XMA` vs. `XMA2`, sample rates,
  channel layouts, and intro/cutscene movie codecs across all 3 titles.
* **Saves & `/mods/`:** Isolated portable save folders (`saves/<game>/`) with rolling backups. Hook each
  game's BlitzWare archive lookup so `<mods>/<game>/<path>` overrides packaged files (**⚠ RE-VERIFY**
  archive format and compression per title).
* **Stub Audit:** Run every title from boot through menus, gameplay, and (for `bigbumpin` &
  `pocketbikeracer`) a hosted offline match until **0 stubs** are hit across the trilogy.
* **Multiplayer (`bigbumpin` & `pocketbikeracer` only):** Implement offline System Link LAN (§0.2.1),
  clean dead Xbox LIVE entries from each game's multiplayer menu (§0.2.2), and assess wiring native AI
  opponents into offline lobbies (§0.2.3). For `sneakking`, confirm no multiplayer flow exists and ensure
  any Xbox LIVE presence/leaderboard calls fail cleanly without hangs.

---

## 8. Phase 4 — PC Modernization & QoL (All 3 Titles)

* **Unlocked Frame Rate (On by Default, per title):** Locate each game's frame limiter and GPU swap
  interval. Expose `UnlockFrameRate`, `FrameRateLimit`, `VSync`. **Audit fixed ticks per game:**
  * *Big Bumpin':* Bumper-car impulse/knockback physics, arena hazard timers, round countdowns, AI pacing.
  * *Pocketbike Racer:* Bike acceleration/top speed, drift physics, lap clocks, weapon cooldowns, rubber-banding.
  * *Sneak King:* NPC patrol routes/vision cones, stealth meter fill/drain, flourish minigame needle speed,
    challenge timers, animation/cutscene timing.
* **Widescreen (`AspectRatio = auto`, all 3 titles):** Hor+ above 16:9, Vert+ at 16:10. Center UI, clip
  HUD layers/minigame overlays to their stage scissor so off-screen elements do not leak at 21:9, and
  check split-screen viewports in *Big Bumpin'* and *Pocketbike Racer*.
* **Display (all 3 titles):** HDR10 with calibration page, borderless fullscreen, VRR/tearing, background
  FPS cap, pause on focus loss.
* **Native Menus (Main Menu & Pause Menu, all 3 titles):** PC Settings (Display / Graphics / Ray Tracing /
  Effects / Audio / Controls / Achievements) reachable from **both the main menu Options and the in-game
  pause menu**, including the Controls page (§0.2.4), pause-menu Achievements row (§0.2.5), and full mouse
  pointing (§0.2.6). Every PC setting added in Phase 4 must have a live row in both menus in all 3 games.
  **⚠ RE-VERIFY** BlitzWare UI hooks per title.
* **Shader Prebuild:** `--prebuild-shaders` per title (0 failed variants across all 3 games).
* **Effect Toggles:** Only expose toggles for post-processing effects each specific title actually
  implements (e.g., bloom, motion blur, DOF, camera shake, speed lines, vignette).
* **Achievements (Per-Title + Unified):** Parse XDBF/SPA from each title's `default.xex` (icons, titles,
  descriptions, gamerscore); persist `<save-dir>/achievements.json` via temp-file-and-rename; Xbox
  360-style themed pop-up + in-game list. Flag any online-only achievements in `docs/phase4-*.md`.
* **Scene Buffers, Jitter, Upscalers, DRS, Low Latency, Frame Gen:** Reuse host pipeline; derive per-game
  camera/projection hooks from each title's matrices; pause Frame Generation on 2D menus/loading screens.
* **Performance:** Wake the command processor on ring writes; profile draw translation in busiest scenes
  (4-car arena chaos, full-grid race start, crowded neighborhood hub).
* **Accessibility:** Colorblind filters, Xbox/PlayStation button prompts, subtitle sizing (where
  hookable), and hold-vs-toggle only for actions that exist (e.g., sneak/crouch in *Sneak King*,
  accelerate/drift where sensible—verified with a real controller).

---

## 9. Phase 5 — Ray Tracing, Path Tracing & Neural Rendering (All 3 Titles)

* **Lights First (per title):** Capture every light type from each title's disassembly/GPU (carnival/neon
  arena lights in *Big Bumpin'*, stadium/streetlights & headlights in *Pocketbike Racer*, sun/porch/lamp
  lights in *Sneak King*) and prove them with `--rt-view lights` before enabling any RT pass. Determine
  baked vs. dynamic lights per game.
* **Geometry:** Per-frame BLAS + static geometry cache; instance masks (opaque, alpha-tested foliage/fences,
  cached world, emissive/neon/character highlights if separable); verify alignment against the raster frame
  in each game.
* **Hybrid RT & Path Tracing:** `RtShadows`, `RtAo`, `RtReflections` (metallic bumper cars, chrome bike
  parts, puddles/windows), `RtGi`, then **ReSTIR GI** and multi-bounce **path tracing** (`RtPathTracing`,
  `RtBounces`). Add ReSTIR DI where scenes have dense dynamic lighting (e.g., *Big Bumpin'* arenas).
* **Denoisers:** NRD ReBLUR / SIGMA, DLSS Ray Reconstruction (with albedo, roughness, hit-distance guides;
  **no blur before RR**), and FSR Ray Regeneration on RX 9000. Verify zero haze with native-res upscalers.
* **DXR 1.2:** Measure SER and OMM performance on real scenes (especially alpha-tested bushes/foliage in
  *Sneak King*); keep off by default unless they measurably help.
* **Neural Rendering:**
  * **NRC:** Verify full-speed inference; keep out of default presets unless it visibly improves the image.
  * **NTC:** `.ntc` overrides + BC7 re-encode; report backend support honestly.
  * **SM 6.10 LinAlg:** Compile and gate self-test. Running requires a supporting driver (record rollback
    path and get owner approval before any driver change).
* **Photo Mode (§0.2.12, all 3 titles):** Camera, character/vehicle, and HUD hooks (`F9` / `Back + RS`).
  If a hook is missing, refuse cleanly with a log line rather than freezing the game.
* **GPU Debug Markers:** Verify zero unmarked GPU work outside `PIXScopedEvent` / `vkCmdBeginDebugUtilsLabelEXT`.
* **Capability Tiers & Presets:** Auto / Ultra / High / Medium / Low / Steam Deck / Custom + `--simulate-gpu`.
* **PC Settings Ray Tracing Page — Main Menu & Pause Menu (§0.2.11):** Every Phase 5 feature (`RtShadows`,
  `RtAo`, `RtReflections`, `RtGi`, `RtRestir`, `RtPathTracing`, `RtBounces`, Denoiser / Ray Reconstruction /
  Ray Regeneration, DXR 1.2 `RtSer` / `OpacityMicromaps`, `NRC`, `NTC` / `NeuralTexturesBc7`, SM 6.10
  LinAlg, and DLSS 5 status) **must have its own dedicated row in the PC Settings menu, accessible from
  both the main menu and the in-game pause menu in all three titles**. Grey out unsupported or
  parent-disabled rows with a clear one-line reason; never leave any Phase 5 feature as `.ini`-only. Test
  toggling each setting live from both menus in all 3 games before marking Phase 5 complete.
* **DLSS 5:** Own-files `dlss5\` slot only; never guess an unpublished API.

---

## 10. Phase 6 — Linux & Steam Deck

* **Cross-Platform XEX Unpacker:** Maintain `tools/xex_unpack.py` with a `ctest` verifying byte-identical
  output against `XexTool` across all three titles.
* **Linux Host-Only Build in the Cloud (Every Phase):** Report distro, Clang/CMake versions, SDK STATUS
  lines, 0 warnings, `ctest` results, and `-Wall -Wextra` first-party cleanliness.
* **Known Linux Pitfalls to Avoid:**
  * Guest paths with `\` separators: split per component and resolve case-insensitively off Windows.
  * Zip entries with `\` in fetched SDK archives.
  * NRD's CMake 3.30 floor: detect CMake version and skip NRD cleanly with a status message if older.
  * `dxc-linux` `.so` lookup: use an `LD_LIBRARY_PATH` wrapper if `$ORIGIN/../lib` RPATH fails.
* **Vulkan & POSIX Runtime:** Present-wait pacing (`VK_KHR_present_id` / `present_wait`), SDL audio,
  `memfd` guest memory, POSIX signal crash handler, and HDR10 when offered by the compositor.
* **Steam Deck Preset:** Auto-selected on Deck APU for all 3 titles (Vulkan, 16:10, 60 fps, no RT; native
  1280x800 if pinned upscaler SDKs are Windows-only).

---

## 11. Phase 7 — Unified Burger King-Themed Launcher, Local Builder & Installer

### 11.1 Theme & Visual Direction (100% Original Assets, System Fonts Only)
Design `BKTrilogyLauncher` around a playful, crisp **retro-2006 royal fast-food diner & game-collection**
theme inspired by the three titles—using **original procedural/vector artwork and system fonts only**
(never ship trademarked Burger King logos, proprietary fonts, or extracted disc assets):

* **Signature Palette ("Flame-Broiled & Royal Crown"):**
  * **Dark Grill Mode (Default):** Charcoal Grill `#1B1310` canvas, Warm Toasted Bun `#2A1E18` cards,
    Flame Red `#D62300` primary CTA, Royal Crown Gold `#F2A900` accents & achievement badges, Sesame
    Cream `#F7EFE4` primary text, Lettuce/Pickle Green `#2E9E47` verified/ready pills, Royal Blue `#1E56C5`
    secondary badges.
  * **Light Diner Tray Mode (Optional Toggle):** Warm Tray Paper `#F7EFE4` canvas, Crisp White `#FFFFFF`
    cards, Deep Espresso `#261812` text, Flame Red & Royal Gold accents.
* **Dynamic Per-Game Accent Shifting:** Selecting a game card on the **Combo Tray** shifts the hero
  header gradient, accent bar, and procedural emblem:
  * **Big Bumpin':** Carnival Bumper Arena — neon crimson/electric cyan sparks, hazard-stripe trim,
    stylized original bumper-car silhouette.
  * **Pocketbike Racer:** Mini-Moto Circuit — checkered flag trim, racing orange/gold accent, stylized
    original pocketbike + tachometer progress gauge.
  * **Sneak King:** Midnight Stealth — regal midnight-navy & crown-gold spotlight beam, stylized original
    golden crown & bush-silhouette motif.
* **Themed Copy & Micro-Interactions:**
  * **Home View ("The Combo Tray"):** Three prominent game cards (*Big Bumpin'*, *Pocketbike Racer*,
    *Sneak King*) showing status pills (`Ready to Play`, `Needs Dump`, `Ready to Build`, `Building...`),
    Play / Build buttons, playtime, and per-game achievement progress.
  * **Royal Gamerscore Bar:** Combined achievement progress across all installed titles plus click-through
    to each game's full achievement list (populated once built/played).
  * **Settings View ("Have It Your Way"):** Configure Display, Graphics, RT/Path Tracing, Audio, and
    Upscalers **per game** OR toggle **"Sync Graphics & Display Across Trilogy"** to push one preset to
    all built titles at once.
  * **Build Queue ("Now Serving"):** Visual step-by-step build pipeline with cancel support, live log
    drawer, and clean status notes.
  * **Accessibility & Audio:** Mandatory **Reduced Motion / High Contrast** toggle (disables subtle
    flame/scanline/grain animations and maximizes contrast), plus muteable procedurally synthesized retro
    arcade/diner chime UI sounds.
  * **Icons (`tools/icon/make_icon.py`):** Four distinct procedural icons—one unified golden-crown-and-gamepad
    emblem for the launcher, plus distinct icons for *Big Bumpin'*, *Pocketbike Racer*, and *Sneak King*.
  * **About Screen:** Includes `AboutSlint` (Slint Royalty-free Desktop License 2.0), third-party licenses,
    and a clear "unofficial fan-made static recompilation—bring your own copies" disclaimer.

### 11.2 Unified 3-Game Intake & Local Builder Workflow
1. **Hardware Diagnostic:** D3D12 / DXR / capability tier on Windows; Vulkan 1.3 + ray queries on Linux (`ash`).
2. **Flexible 1-, 2-, or 3-Game Dump Intake:**
   * Auto-scan `Downloads` / `Desktop` / `Documents` and auto-identify which of the three games each dump
     belongs to (GOD package, hybrid `.iso`, or extracted folder).
   * **Never require all three dumps:** A user with only *Sneak King* (or any pair) can build and play
     immediately; missing titles stay cleanly parked as `Add Disc / Dump` cards on the Combo Tray.
   * Handle hybrid Original Xbox / Xbox 360 `.iso` files automatically (targeting the Xbox 360 partition).
   * Verify every detected title against its Phase 0 SHA-256 manifest and check measured free disk space
     (scaling the requirement to the number of selected games).
3. **Build & Launch Pipeline (Per-Game or "Build All Owned"):**
   * Pre-flight → extract Xbox 360 partition → unpack (`xex_unpack.py`) → build `XenonRecomp` (once) →
     recompile selected title(s) → configure CMake with `-DBK_BUILD_<GAME>=ON` → compile shared
     `BKRuntime` (once) + selected game binary(ies) → shader prep (each step with progress bar, status
     note, log, and cancel button).
   * Launching any title passes isolated `--game-dir`, `--config-dir`, `--save-dir`, and `--mods-dir`
     paths for that title.

### 11.3 Platform Features & Release
* **Install & Profiles:** Per-user Install (no admin, shortcuts) or Run Portable; clean Uninstall (keep
  or remove profiles/saves); Profiles switcher (shared across the trilogy so each player profile has its
  own save set for all 3 games); opt-in upscaler modules; shared DLSS 5 own-files slot.
* **Mods Tab:** Per-game drag-and-drop mod manager with load order (`bigbumpin`, `pocketbikeracer`,
  `sneakking` sub-tabs).
* **Add to Steam:** Steam closed, `shortcuts.vdf` backed up. Offer choice of adding **BK Trilogy Launcher**
  (one entry) and/or **individual direct-launch entries** for each built game with custom procedural artwork.
* **Diagnostics & Updates:** Save All Logs (`.zip` covering launcher + all 3 games); Stable (`v*`) /
  Nightly updates; Linux local builder (`clang`, CMake, Ninja, `python3`).
* **Web Download Page (`launcher/web/`):** Burger King / trilogy-themed download page with OS-aware
  buttons, `SHA256SUMS`, unsigned-binary guidance, "bring your own copies (supports 1, 2, or all 3
  discs)" notice, and Linux `libxkbcommon-x11` requirement note.
* **Release (`v0.1.0`, Owner-Approved):** Build Windows `.exe` and Linux `.AppImage` from the **same
  tagged commit**, generate one combined `SHA256SUMS`, smoke-test the AppImage under `Xvfb`, and hand
  off to the owner to publish.

---

## 12. Lessons Learned From Prior Ports

### 12.1 Recompiler
* **Fork Fixes (already on `condemned2`):** Skip zero `.pdata` entries; `bso`/`bns`/`bsolr`/`bnslr`;
  VMX integer ops, `stfsu`, `mulhd(u)`; analyzer follows known jump tables; `bdzlr`/`bdnzlr` treated as
  conditional returns; unoptimised code and exception scope table handling. Prefer generic fork fixes
  over per-function config entries (especially valuable when one fix helps all 3 BlitzWare executables).
* **VMX Byte Order:** VMX registers are stored byte-reversed; packs and octet shifts require care.

### 12.2 Kernel & Runtime
* **Stubs:** Success-returning stubs that leave outputs unwritten corrupt memory far from the call—use
  `--watch ADDR`. `RtlNtStatusToDosError` must be real.
* **Clean Exit:** Exit with `TerminateProcess` (`Kernel::EndProcess`), never `ExitProcess`, to avoid DLL
  detach crashes (DLSS, validation layers) while guest threads are alive. Flush caches in an exit hook.
* **Atomic Persistence:** Flush logs per line; write `.ini` files whole; write JSON stores via
  temp-file-and-rename.
* **Null Pointers:** Leaving guest page 0 mapped hides null-pointer dereferences; consider unmapping it.

### 12.3 GPU
* **Check Registers First:** Most black or smeared geometry stems from register misreads—cross-check
  Xenia's `registers.h` before blaming translated shaders.
* **Diagnostic Flags First:** Build `--trace-draws`, `--show-resolve`, `--show-draw`, and `--shader-dump` early.
* **D3D12 Debug Layer:** Match optimized clear values (ID 820); use `CheckFeatureSupport1` under Agility SDK (ID 989).
* **Streamline Queue:** FSR / XeSS frame generation require the native command queue (`slGetNativeInterface`)
  when Streamline is loaded.

### 12.4 Process
* **Scripted Input:** Repeat runs if disturbed; always return control to the real pad when finished.
  `keybd_event` arrow keys require `KEYEVENTF_EXTENDEDKEY`.
* **Measure Before Building:** Profile before adding DirectStorage, SER, or NRC to default presets.
* **No Guessing:** Never guess unpublished APIs (DLSS 5) or controls a game does not have.
* **Cloud Network Limits:** Cloud containers may block GitHub archive URLs or vendor CDNs. Use `git fetch`
  of pinned commits for local tests; never fake archive checksums with `git archive`.

---

## 13. C++ & Guest Memory Conventions

* **Endianness:** Use `be<T>` / `PPC_LOAD_*` / `PPC_STORE_*`. Never dereference raw native pointers into
  guest memory.
* **Pointers:** Translate via `GuestToHost<T>(addr)` and check for `0`. Never store 64-bit host pointers
  in guest structs—use `uint32_t` handle tables.
* **Structs:** `#pragma pack(push, 1)` (or matching `alignas`) + `static_assert(sizeof(...) == N)` for
  all guest-mirroring structs.
* **Resources:** RAII (`std::unique_ptr`, `ComPtr`, Vulkan wrappers) for all host resources.
* **Naming:** Host code uses `PascalCase` types/functions, `snake_case` locals, and `m_` members. Kernel
  shims match exact Xbox 360 symbol names.

---

## 14. Patching, Graphics & Debugging Standards

* **Hooks:** Use `PPC_HOOK(0x82XXXXXX, Name)` or mid-function hooks in `tools/<game>/config.toml`; quote
  **that specific game's** original PowerPC instructions and reason; log once under `LOG_PATCH`; back
  every player-facing enhancement with an `.ini` key **and** a PC Settings row accessible from both the
  main menu and the pause menu.
* **UI Edits:** In-memory UI edits must be hash-gated per title and cleanly restored when disabled.
* **Markers & Shaders:** Wrap every pass/dispatch in GPU debug markers; never hand-edit translated
  shaders; register every new pipeline with the startup cache.
* **RT Validation:** Verify camera jitter, previous-frame transforms, and masks via `--scene-view` and
  `--rt-view` before tuning lighting or denoisers for each title.
* **Logging & Crashes:** Use `LOG_KERNEL/GPU/RT/AUDIO/PATCH` × `TRACE/INFO/WARN/ERROR`. On crash, capture
  title name, guest address, `ctx.lr`, function, registers, and preceding imports; fix root causes, never
  null-check band-aids.
* **Standard Runner Flags (supported by all 3 runners):**
  * Memory: `--dump`, `--watch`, `--trace-call`;
  * Exits: `--exit-after-swaps`, `--exit-on-open`;
  * Input/Draws: `--press`, `--trace-draws`, `--show-resolve`, `--show-draw`, `--shader-dump`;
  * Checks: `--check-frame`, `--check-min-colours`, `--check-min-lit`, `--check-audio`;
  * Views: `--scene-view`, `--rt-view`, `--jitter`;
  * GPU: `--gpu-validation`, `--simulate-gpu`, `--caps`, `--prebuild-shaders`;
  * Output: `--capture-output`, `--fg-generated-only`, `--mute`;
  * Folders: `--config-dir`, `--save-dir`, `--mods-dir`, `--game-dir`.

---

## 15. Engine & Trilogy Risk Register (⚠ RE-VERIFY Per Title)

| Area | Expected 2006 BlitzWare Pattern | What to Verify Across `bigbumpin` / `pocketbikeracer` / `sneakking` |
| :--- | :--- | :--- |
| Disc Layout | Hybrid Original Xbox + Xbox 360 disc | Exact Xbox 360 GDF partition offset on all 3 retail discs; avoid Xbox 1 `.xbe` partition |
| XDK / Imports | Early 2006 XDK (late-2006 retail release) | Exact XDK version per title; `XAudio` vs. `XAudio2`; early `xam`/Live ordinals |
| Shader Containers | Legacy `0x102A0E0x` or bare microcode | Container format per title; whether BlitzWare ships a prebuildable shader library |
| UI Middleware | Custom BlitzWare UI or early XUI | How Main Menu Options and Pause Menu are constructed in each game; clean PC Settings injection |
| Archives | BlitzWare custom pack / zlib | Container format, compression, path hashing, and `/mods/<game>/` override hook per title |
| Render Passes | 720p, 2x–4x MSAA, 2–3 tile predicated tiling | Resolution, MSAA, split-screen tiles (`bigbumpin`, `pocketbikeracer`), forward vs. deferred, post chain |
| Lighting | Dynamic arena/track lights + baked world lights | Light types per game; dynamic vs. baked ratio; ReSTIR DI value in *Big Bumpin'* arenas |
| Frame Limiter | 30/60 Hz `VBlank` / fixed-step simulation | Limiter location; bumper physics (*Big Bumpin'*), bike speed/lap timers (*Pocketbike*), stealth/flourish timers (*Sneak King*) |
| Audio | Early XMA (kernel API and/or APU MMIO) | Codec, register path, sample rates, 5.1 vs. stereo, voiceover/announcer streams |
| Movies | Bink (`.bik`) or WMV9 | Intro/promo video codec, decoder threads, A/V sync |
| Multiplayer | `bigbumpin` & `pocketbikeracer` have LIVE/Link; `sneakking` is SP | Offline System Link LAN, LIVE menu cleanup, native AI bot wiring (`bigbumpin`, `pocketbikeracer`); confirm SP-only on `sneakking` |
| Achievements | Embedded XDBF/SPA in each `default.xex` | Exact count, gamerscore, icons, and any online-only achievements per game |
| Input | Diverse per title (arena, racing, stealth) | Manual bindings per game; mouse camera in *Sneak King*; flourish QTE/gauge; split-screen multi-pad support |

---

## 16. Open Items & Stretch Goals (Try When Hardware Allows)

* **Linux / Steam Deck:** Live runs of all 3 titles on Linux and Steam Deck hardware, Linux upscalers,
  Vulkan frame generation, HDR on Linux, and macOS (MoltenVK transform-feedback workaround).
* **Hardware & Drivers:** SM 6.10 LinAlg self-test (supporting driver); AMD-only paths (Anti-Lag 2, FSR 4,
  Ray Regeneration); Intel-only paths (XeSS on XMX, XeLL).
* **Rendering:** NTC on Vulkan and non-NVIDIA GPUs; per-tile eDRAM model; draws through mismatched MSAA
  views; depth-resolve stencil byte.
* **Gameplay & Multiplayer:** Two-instance System Link joining (`XNetQosLookup` + shared local LAN) for
  *Big Bumpin'* and *Pocketbike Racer*, guest C++ exception dispatch to `catch` blocks, and offline AI
  bots if native AI is not trivially wireable.
* **Accessibility & Tooling:** Subtitle sizing, hold-vs-toggle, WPA profiling of draw translation,
  `fetch_sdks.py` git-fetch fallback, code signing, and download-page hosting.

---

## 17. Phased Roadmap (Lead-Title-Then-Parity Cadence)

Work one phase at a time; write each phase's wrap-up page covering all three titles, then proceed
straight to the next phase (§0.1). Within Phases 1–5, crack BlitzWare's engine pattern on one **lead
title** first (default: *Sneak King* for single-player boot/rendering/stealth, or *Big Bumpin'* for
multiplayer), then immediately bring the other two titles to full parity before closing the phase.

0. **Tooling & Extraction (All 3 Titles):** All 3 dumps verified (Xbox 360 partition extracted cleanly from
   hybrid discs) and hashed, fork branches created, all-zero analysis counts across all 3 games, clean
   static libraries, Windows + Linux host-only builds and `ctest` passing.
1. **Headless Boot (All 3 Titles):** Main loop and front end reached in all 3 games; boot `ctest`s passing.
2. **First Frame (All 3 Titles):** Title screen and first playable arena/track/level rendering on D3D12
   and Vulkan in all 3 games (debugged on D3D12 first, Vulkan parity verified per milestone); render
   `ctest`s passing.
3. **Playable (All 3 Titles):** Manual-based input per game, XMA audio + spatial, isolated saves &
   `/mods/`, complete zero-stub audit across all 3 games, offline System Link LAN + clean multiplayer
   menus for *Big Bumpin'* and *Pocketbike Racer*, stable through opening levels/arenas/tracks.
4. **PC Modernization & QoL (All 3 Titles):** §8, including unlocked FPS fixed-tick audits, widescreen,
   native PC Settings / Controls / Achievements menus (accessible from both main menu and pause menu) and
   mouse pointing in all 3 titles.
5. **RT, Path Tracing & Neural Rendering (All 3 Titles):** §9, including live PC Settings options for
   every Phase 5 feature in both the main menu and pause menu of all 3 games, plus Photo Mode.
6. **Linux & Steam Deck:** §10 across shared runtime + all 3 titles.
7. **Unified Burger King-Themed Launcher & Release:** §11, culminating in `v0.1.0` (`.exe` + `.AppImage` +
   `SHA256SUMS`) for the owner.

---

## 18. Documentation & Working Protocol

* **Phase Notes (`docs/phaseN-*.md`):** For each milestone, record per title *what it does*, *how*
  (guest functions + quoted instructions), **Verified** (exact command, log lines, numbers, hardware),
  and **Limits**.
* **Wrap-Ups (`docs/phaseN-wrapup.md`):** Item × Title (`bigbumpin` / `pocketbikeracer` / `sneakking` /
  `launcher`) → state → location table, "Not done" list with reasons, and questions for the owner.
* **Project Docs:** `docs/open-items.md`, `docs/third-party-licenses.md` (every SDK/crate/tool with
  version, SHA-256, and license), and `docs/project-notes.md` (local toolchain paths, fork remotes,
  driver rollbacks).
* **Commits:** Scoped to one phase/milestone and named accordingly.

---

## 19. Definition of Done

1. Clang `RelWithDebInfo` builds with **zero new warnings** across:
   * the full build (all enabled game targets: `BigBumpinRecomp`, `PocketbikeRacerRecomp`, `SneakKingRecomp`);
   * the Windows host-only build (`-DBK_HOST_ONLY=ON`);
   * the Linux host-only build (`-DBK_HOST_ONLY=ON`);
   * the unified launcher (`cargo build` with zero warnings).
2. All `ctest` suites pass across host + all 3 titles (plus `cargo test` for launcher changes).
3. Changes are scoped to a single milestone/phase.
4. Every player-facing PC setting added in the phase (especially Phase 5 RT/PT/neural features) has its
   own live option in the PC Settings menu accessible from **both the main menu and the pause menu in all
   three titles**, verified in-game.
5. Concrete verification is recorded per title: exact command, log lines, test result, and for GPU work
   a capture from a named scene on named hardware with `--gpu-validation` showing zero new messages.
6. Every guest address added was verified in **that specific game's** own disassembly or logs—never
   assumed from another title in the trilogy.
7. Nothing copyrighted (game data, hybrid disc images, trademarked brand art, proprietary fonts) is
   staged, and no raw captures are tracked in git.