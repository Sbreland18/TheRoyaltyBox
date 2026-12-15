# Phase 2 wrap-up: first frame (2026-12-15)

| Item | bigbumpin | pocketbikeracer | sneakking | Where |
| :--- | :--- | :--- | :--- | :--- |
| Windowed runner, title window/icon/log | `Big Bumpin'`, `bigbumpin.log` | `Pocketbike Racer`, `pocketbikeracer.log` | `Sneak King`, `sneakking.log` | `runtime/game_main.cpp`, `runtime/kernel/runner.cpp` |
| Title screen (D3D12) | marquee + Press START | attract video + logo | title screen after the intro movie | `<game>_title_screen_renders` |
| First arena / race / level (D3D12) | The Broiler, Last Man Standing | night car-park race | logging camp | `<game>_level_renders` |
| Vulkan parity | arena (also Ice Box), 0 errors | race, 0 errors | intro, title, level, 0 errors | `<game>_level_renders_vulkan` |
| Movies | intro + transition videos | attract video | legal, idents, intro | |
| Shader prebuild | no shader library: translated on first draw, 0 failures | same | same | `--prebuild-shaders` |
| Render ctests | 3 pass | 3 pass | 3 pass | `runtime/bk_runtime.cmake` |

Details, causes and commits: `docs/phase2-first-frame.md`.

## Not done

* Sneak King particle quads (computed vfetch index) are skipped (`docs/open-items.md`).
* Big Bumpin' Create Character needs a second executable (exit code 6).
* HDR render targets are kept as 8_8_8_8; signed texture components are sampled as unsigned;
  point size is dropped (`docs/open-items.md`, "From Phase 2").
* Aspect ratio: 1280x720 pillarboxed until the Phase 4 widescreen hooks.
* Frame rate: the titles' own 30 Hz limiter (Phase 4 unlock and fixed-tick audit).

## Questions for the owner

* Big Bumpin' Create Character is a separate program on the disc. Should Phase 3 recompile it
  as a fourth target, so the menu item works? The alternative is to hide the item.
