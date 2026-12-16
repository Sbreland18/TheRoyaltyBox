# Phase 3 wrap-up: playable (2026-12-16)

| Item | bigbumpin | pocketbikeracer | sneakking | Where |
| :--- | :--- | :--- | :--- | :--- |
| Input from the manual, KB+M + pad | done | done | done (stick-click keys fixed) | `runtime/input/default_bindings_*.inc` |
| Local multiplayer pad slots | "Press START to join", no hang | same | N/A | |
| XMA audio | 23 contexts | effects are PCM | 42 contexts | `patches/<game>/xma_apu.cpp` |
| Music player (XMP) | not used | race soundtrack plays | not used | `runtime/kernel/xmp_music.cpp` |
| Spatial / dynamic range / focus mute | done | done | done | `runtime/audio/` |
| Saves + backups | custom characters reload | profile setting reloads | CONTINUE GAME | `kernel_xam_content.cpp` |
| `/mods/` | whole packages | loose files win over the WAD | whole packages | `vfs.cpp` |
| Stub audit | 0 hit | 0 hit | 0 hit | both CharacterTools 0 hit |
| System Link LAN | N/A: none in the game | N/A: none in the game | N/A | |
| Dead LIVE rows removed | done | done | N/A | `patches/<game>/live_menu_rows.cpp` |
| Native AI in offline lobbies | N/A (no System Link; PBR has AI players) | N/A | N/A | |
| Create Character | recompiled, saves and loads | recompiled | N/A | `tools/<disc>_chartool/` |
| Stable through opening levels | 15 min, flat memory | 15 min, flat memory | 15 min, flat memory | |
| Builds / tests | Windows full + host 0 warnings, ctest 36/36; Linux host 15/15 | | | |

Details: `docs/phase3-playable.md`.

## Not done

* Create Character thumbnail on Vulkan (needs a read-back that waits inside a frame).
* King Games ident ends early; PBR company idents not skippable; long-movie A/V sync unmeasured.
* Profile-settings saves (Sneak King, Pocketbike Racer) have no rolling backups.

## Questions for the owner

* CLAUDE.md §0.2 lists offline System Link for Big Bumpin' and Pocketbike Racer, but neither
  game has System Link (local split-screen only). Should the spec drop those rows, or do you
  know of a mode we missed?
