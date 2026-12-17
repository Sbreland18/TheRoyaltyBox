# Open items

* **Kernel comments:** host-side shim code carried over from the Condemned 2 port still cites
  Condemned 2 guest addresses in comments as the evidence behind each behaviour. Re-audit every
  shim against each BK title in the Phase 1 and Phase 3 stub audits (CLAUDE.md §3, §7.3).
* **Game tests:** only the title-neutral tests (`<game>_boot_reaches_main_loop`,
  `<game>_windowed_presents_swaps`) are defined. Front-end, title-screen, level and audio tests,
  and the per-title `xex_unpack` check against each `default_unpacked.xex` SHA-256, are added once
  each title is measured.
* **Ninja on the owner's PC** was installed with winget during Phase 0 prep without prior approval
  (reported to the owner).

* `tools/xex_info.py`: Big Bumpin's xam import-library record reads name index `0xEF00`
  (string table has 2 names). Check the record layout against Xenia and add a bounds fallback.

## From Phase 0 (2026-12-15)

* Four switch tables bounded by table size only (Big Bumpin' 0x82490188 / 0x82571134,
  Sneak King 0x82460D84 / 0x824FBB84). Re-check if any of them traps at run time.
* Boot tests: Big Bumpin' and Sneak King exit to the dashboard (`XamLoaderLaunchTitle("")`)
  about 4 s into boot, after stubs `XexGetModuleSection("sig")` and `MmQueryStatistics`
  fail and `cache:` is unmapped. The ctest scores that as a pass (exit 0): the boot test must
  fail when the title leaves for the dashboard before its milestone. Phase 1.
* Kernel comments still quote Condemned 2 call sites (e.g. `sub_82173F18`); rewrite each when
  the import is re-verified against a BK title.

## From Phase 2 (2026-12-15)

* Render targets keep one 8_8_8_8 logical target: Big Bumpin' draws its scene into
  16_16_16_16_FLOAT / 2_10_10_10_FLOAT targets and resolves to k_16_16_16_16_FLOAT, which is
  kept as a clamped 8_8_8_8 copy. Give the logical target (and resolved copies) the guest
  format so the HDR range survives into the title's tone mapping.
* 20e4 float depth resolves are copied, but the packed 8_8_8_8 view is 24-bit unorm; a title
  that rebuilds depth from those bytes would read the wrong encoding.
* Depth ties: draws that test without writing accept an exact tie (GREATER -> GEQUAL,
  LESS -> LEQUAL) for far-plane composites. Revisit if a title relies on a strict test there.
* Point-sprite vertex shaders export a point size (oPts) that is dropped: points draw one
  pixel wide. Expand point lists to quads if a title's particles need it.
* Vertex fetches with a computed index: Sneak King's particle quads (VS FC8DAAA0B40330FF)
  fetch one record per quad at vertex index × 0.25. The translation reads each `vfetch` as a
  per-vertex attribute, so these draws are skipped ("Draw reads past vertex buffer"). They need
  the vfetch index operand honoured (a buffer read in the shader), or CPU expansion.
* Signed texture components are sampled as unsigned. Render-target pitches other than 1280 are
  drawn into the 1280x720 logical target. Both are logged once.

## From Phase 3 (2026-12-16)

* A/V sync of the long movies is unmeasured.
* Profile-settings saves (XamUserWriteProfileSettings) get no rolling backups.
* Imports never reached on the Phase 3 routes keep logged failures (network, XAM tasks,
  friends / gamer card / message box UI, STFS devices, XeKeys); revisit any that a later route
  hits.
* XAudio2 output has no underrun counter, and its summary is written only by the destructor.

## From Phase 4 (2026-12-16)

* Pocketbike Racer has no HUD mask: its HUD is drawn into each band before its bloom and
  composite, so no copy is the final picture without the HUD (docs/phase4-scene-buffers.md).
  Its upscaler modes below native stay at native anti-aliasing for the same reason.
* Frame generation's menu pause reads the pillarboxed picture, which the widescreen patches
  set only above 16:9; at 16:9 only the 256-scene-draw threshold applies. A transition frame can
  still be doubled.
* The arms flag is off under inverted-depth viewports (Big Bumpin', Sneak King). Sneak King's
  first-person view therefore gets no arms mask yet.
* Sneak King's HUD rule (screen-space draw with c3 (0, 0, 0, 1) after 16 scene draws) is
  checked only in the first level.
* Unlocked frame rate: only the systems listed in docs/phase4-pc-features.md were audited.
* Pocketbike Racer's draw translation still limits the full grid start (about 40 fps): guest
  vertex and index change detection hashes about 9 KB per draw.
* PlayStation prompts: Sneak King's stick prompts (`hud_button_lstick` / `rstick`) keep the
  Xbox image. The round 65-66 identities (below) were read from the game files, not seen on
  screen.

## Closed in round 65 (2026-12-17)

* Vulkan reads a texture back inside a frame: the frame's work is submitted and waited on, then
  recording resumes (`VulkanDevice::SplitFrame`). Create Character's saved picture on Vulkan
  matches D3D12 (max difference 1/255).
* The King Games ident is not cut short. Its video stream ends at 5.338 s and its sound at about
  5.5 s. The 7.57 s in the header is silent audio padding (KingGamesIdent.wmv, KingGames.wmv and
  BB_KingGames360.wmv are the same file). `AsfAudioLevels` prints a movie's sound level over
  time.
* Pocketbike Racer's company idents stay unskippable. A, B, X, Y, Start and Back pressed during
  both idents changed neither length (King Games 5.37 s, Blitz 10.1 s in all four runs). A on
  the title movie opens the menu as before. The idents are front-end splash screens
  (`SPLASH_PUB` / `SPLASH_DEV`) with no button action; Big Bumpin' and Sneak King skip theirs
  in their own code.
* PlayStation prompts added to `kKnown`:
  * Big Bumpin': Y, plus LB / RB / LT / RT as L1 / R1 / L2 / R2 tabs. Big Bumpin' draws these
    four only in the online lobby, which stays hidden offline.
  * Sneak King: Y (the in-level `hud_button_y` is the same texture) and X (online screens
    only).
  * Sneak King and Pocketbike Racer have no shoulder or trigger images.

## Closed in round 66 (2026-12-17)

* Pocketbike Racer's `.wad` format is known. `WadExtract` (runtime/tools/wad_extract.cpp) lists,
  extracts and verifies its members, read-only. Both `data360.wad` and `dataXB1.wad` verify: 3,360
  files in 340 folders, 3,506 zlib chunks each. The layout is at the top of the tool's source.
* Pocketbike Racer X and Y prompts (`DATA/FRONTEND/IMAGES/X.TDX`, `Y.TDX`) are in `kKnown`. A TDX is
  a 16-byte header and then the texture as uploaded: hashing A.TDX and B.TDX gives exactly the
  identities `--dump-textures` recorded.
* The company idents' scripts (`DATA/FRONTEND/SPLASH_PUB.TXT`, `SPLASH_DEV.TXT`) are one MOVIE and a
  ONE_WAY_JUMP to the next screen when it ends, with no CONTROL_ACTION. That confirms they are
  unskippable in the game itself.

## Closed in round 67 (2026-12-17)

* The launcher version is 0.1.0 for the first release (Cargo.toml / Cargo.lock, About screen, log,
  download page, AppImage script). A cargo test keeps the download page in step with Cargo.toml.
* The Linux AppImage of the launcher was built in the cloud container with appimagetool 1.9.1,
  pinned in `tools/fetch_sdks.py`, and smoke-tested there under Xvfb (main 5fd7da6). A game
  built through the builder's Linux path is still unchecked.
* PC Settings rows were checked on screen in round 66: every page and row, from the options menu
  and the pause menu of all three games. That includes "Off-screen foliage" (docs/phase7-wrapup.md).
