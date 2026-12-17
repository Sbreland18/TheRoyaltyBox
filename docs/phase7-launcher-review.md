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
