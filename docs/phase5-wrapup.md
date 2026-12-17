# Phase 5 wrap-up so far (2026-12-17)

This page lists each CLAUDE.md §9 item for each title, its state after round 59, and where to
find it. Phase 5 is not complete: the open items are listed at the end.

The details are in:

* [phase5-lights.md](phase5-lights.md): lights, geometry, the sun, path tracing, DXR 1.2,
  settings (rounds 56-59).
* [phase5-photo-markers-neural.md](phase5-photo-markers-neural.md): Photo Mode, GPU markers,
  neural rendering, micromaps, the menu rows (round 59).

Some code comments point to `docs/phase5-rt.md`, which is not in the repository.

**State key:**

* **done:** implemented and checked in that game.
* **partial:** some of it is done; see the note.
* **shared:** the shared runtime provides it, but it was not checked per game.
* **open:** not done.

All timings are on one RTX 5090 at 21:9. AMD, Intel and Steam Deck paths were not run on
hardware.

## Items × titles

| Item | bigbumpin | pocketbikeracer | sneakking | Where |
|---|---|---|---|---|
| Lights first (`--rt-view lights`) | done (directional + point; spot lights not seen) | done | done (sun + points; spot lights not seen) | phase5-lights.md, rounds 56-57 |
| Geometry: per-frame BLAS, static cache, masks | done (cache keeps 20%) | done (9%) | done (52-72%, round 58) | phase5-lights.md |
| RtShadows, RtAo, RtReflections, RtGi | done | done | done | phase5-lights.md, round 57 |
| The sun in the RT passes | done | done | done | phase5-lights.md, rounds 57-58 |
| Soft sun shadows (SIGMA) | done | done | done; off-screen casters (the gate's canopy) are missing for every shadow mode | phase5-lights.md, rounds 59-60 |
| ReSTIR GI, path tracing, RtBounces | done | done | done | phase5-lights.md, round 58 |
| ReSTIR DI | open | open | open | |
| NRD ReBLUR / SIGMA, DLSS Ray Reconstruction | done | done | done | phase5-lights.md |
| FSR Ray Regeneration (RX 9000) | shared: no AMD GPU here | shared | shared | |
| DXR 1.2 SER / OMM measured, off by default | done | done | done (whole-triangle OMM; per-texel scoped) | phase5-lights.md round 58, phase5-photo-markers-neural.md |
| NRC: measured, out of presets | done (+1.0 ms) | done (+0.6 ms) | done (+0.9 ms) | phase5-photo-markers-neural.md |
| NTC `.ntc` + BC7 (D3D12, Vulkan) | shared | shared | done (one texture, both backends) | phase5-photo-markers-neural.md |
| SM 6.10 LinAlg: compile, gated self-test | done: compiles; driver has no tier | done | done | phase5-photo-markers-neural.md |
| Photo Mode: frozen world, audio, HUD, DOF | done (frame clock held) | done (keeps drawing while frozen) | done (frame clock held; "Missions" hides) | phase5-photo-markers-neural.md, round 60 |
| Photo Mode: free camera, FOV | done | open: the track keeps the player's view (round 60 notes) | done | phase5-photo-markers-neural.md, round 60 |
| GPU debug markers (D3D12) | done for RT; a few game uploads at start | done for RT | done for RT | phase5-photo-markers-neural.md |
| GPU debug markers (Vulkan) | open | open | open | |
| Tiers, presets, `--simulate-gpu` | shared | shared | shared | `graphics_preset.cpp` |
| PC Settings rows for every feature | done | done | done | phase5-lights.md, round 58 |
| Ray Tracing page from Options and pause menu | done: opens | done: opens | done: opens | phase5-photo-markers-neural.md |
| Every setting toggled live from both menus | open | open | open | |
| DLSS 5: own-files slot only | shared | shared | shared | `dlss5_slot.cpp` |

## Open items

* Pocketbike Racer's free camera: the level renderer's camera source (round 60 notes).
* Off-screen shadow casters, for example Sneak King's canopy at the forest gate.
* Per-texel opacity micromaps (scope in phase5-photo-markers-neural.md).
* ReSTIR DI for Big Bumpin's arenas.
* The marker log on Vulkan. The few game uploads at a frame's start on D3D12.
* Toggling each Phase 5 setting live from the Options and pause menus in all three games.
* Spot lights in Big Bumpin' and Sneak King: find a scene that has one.
