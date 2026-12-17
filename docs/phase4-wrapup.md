# Phase 4 wrap-up (2026-12-16)

This page lists each CLAUDE.md §8 and §0.2 item for each title, its state, and where to find
it. Details are in [phase4-pc-features.md](phase4-pc-features.md) and
[phase4-scene-buffers.md](phase4-scene-buffers.md).

**State key:**

* **done:** implemented and checked in that game.
* **shared:** the shared runtime provides it, and the row is in PC Settings, but it was not
  checked again per game in Phase 4.
* **partial:** some of it is done; see the note.
* **N/A:** does not apply to that game.

## Items × titles

| Item | bigbumpin | pocketbikeracer | sneakking | Where |
|---|---|---|---|---|
| §0.2.1 Offline System Link | N/A (no System Link) | N/A (no System Link) | N/A | phase3-playable.md |
| §0.2.2 Clean multiplayer menu | done | done | N/A | phase3-playable.md, `live_menu_rows.cpp` |
| §0.2.3 AI bots in lobbies | N/A | N/A (offline AI players exist) | N/A | phase3-wrapup.md |
| §0.2.4 Controls page (main + pause) | done (PC Settings > Controls, game labels) | done | done | c2eafea, `pc_settings.cpp` |
| §0.2.5 Achievements row + list | done (own pause row) | done (pause row added, 25a99f1) | done (own pause row) | phase3-playable.md, phase4-pc-features.md |
| §0.2.6 Mouse in port menus | done (checked in the panel) | done (tab click, hover, right click) | shared | c2eafea |
| §0.2.7 / §8 Unlocked frame rate, default on | done | done | done | `frame_rate.cpp` per game |
| §8 Fixed-tick audit | partial: round timer, fade fixed (f0b91ab); knockback not measured | partial: AI lap messages; bike handling and lap clock not measured | partial: opening camera, NPC movement; stealth meter and flourish needle not measured | phase4-pc-features.md |
| §0.2.8 / §8 Aspect ratio auto, Hor+ / Vert+ | done | done | done | `widescreen.cpp` per game |
| §8 Split-screen viewports | done (one shared view) | done (21:9, 16:10, 16:9) | N/A | fd7207b |
| §8 16:9 movies, black menu sides | done | not needed | done | c613922 |
| §0.2.9 HDR10, borderless, VRR, background fps, focus pause | shared; VRR / tearing logged (70ec166) | shared | shared | `presenter.cpp`, 10c7b07 |
| §0.2.10 PC Settings from main + pause menu | done | done | done | phase4-pc-features.md |
| §0.2.11 Every setting has a row | done (greyed with a reason where not hooked) | done | done | c2eafea |
| §0.2.12 Photo Mode | shared | shared | shared | `photo_mode.cpp` |
| §8 Shader prebuild | shared (`--prebuild-shaders`) | shared | shared | phase2-wrapup.md |
| §8 Effect toggles | done (bloom, DOF) | done (glow as Bloom; no DOF) | rows greyed: the setter is never called in play | 3267d3a |
| §8 Achievements: XDBF / SPA, json, pop-ups | shared (Phase 3) | shared | shared | `achievements*.cpp` |
| §8 Scene buffers, jitter, upscalers | done (Quality modes) | partial (native anti-aliasing only) | done (native: HUD in bands) | phase4-scene-buffers.md |
| §8 Frame generation, paused on menus | done | done | done | phase4-scene-buffers.md |
| §8 Ring-write wake | done | done | done | 6296dda |
| §8 Draw translation profile | done (arena) | done (grid start) | not profiled | c163dd4 |
| §8 Colourblind filters | shared | shared | shared | `presenter.cpp` |
| §8 PlayStation prompts | done: A, B, X | done: A, B | done: A, B | `button_glyphs.*` (round 55) |
| §8 Subtitle size | N/A (no subtitles) | N/A | N/A | 3267d3a |
| §8 Hold / toggle | not needed | not needed | done (SneakMode) | a151ce6 |

## Not done

* **Pocketbike Racer upscaling below native.** The HUD is drawn into each band before the scene
  is complete. At the render size the HUD would be drawn small, upscaled, and cut at the band
  edges, so the upscalers run at native anti-aliasing.
* **Pocketbike Racer HUD mask.** The HUD comes before the bloom and composite, so no copy taken
  there is the final picture without the HUD.
* **Frame generation on transition frames.** A frame between a menu and play can still be
  doubled for one 10 s sample.
* **Prompts:**
  * No Y, LB, RB, LT or RT texture was uploaded on the menus, matches, races, levels or pause
    menus. Those images exist in the packages (Big Bumpin' `button_y` / `button_lb` …, Sneak
    King `hud_button_y`, `ui_y_button`), but they have no fingerprint yet.
  * Sneak King's in-level prompts (`hud_button_*`) were not seen on the routes.
  * The prompts in the Create Character programs were not checked.
* **Big Bumpin' knockback** was not measured locked against unlocked, and neither were the other
  §8 audit items marked partial above.
* **Draw translation:** Sneak King was not profiled. The Pocketbike Racer grid start is about
  40 fps, limited by hashing the guest vertex and index data.

## Questions for the owner

1. Should Pocketbike Racer stay at native anti-aliasing for its upscalers? The alternative is
   lower render modes with the HUD drawn at the render size, which is smaller and softer.
2. Where in each game are the Y, shoulder and trigger prompts shown? Naming a screen lets me add
   their fingerprints.
3. Should I measure Big Bumpin's knockback with a real controller, or with scripted collisions?
   (Scripted collisions are hard to repeat exactly.)
