# Phase 5: Photo Mode, GPU markers, neural rendering, micromaps (2026-12-17)

These are the round 59 notes. Every measurement is at 21:9 (1696x720) on the RTX 5090. Each
game ran its scripted route: a Big Bumpin' match, Sneak King's first level, and a Pocketbike
Racer race. The sun's soft shadows are in [phase5-lights.md](phase5-lights.md), "Round 59".

## Photo Mode (8255a56)

* **No camera hook in any game.** `photo_mode.cpp` came from the Condemned 2 port. There, the
  title's camera setup calls `Port::Photo::ResolveCamera`. None of the three games calls it.
* **What happened before:** F9 froze the world and waited for a free camera that never came.
  The HUD and depth of field controls did nothing in that state.
* **What happens now:** with no hook, Photo Mode keeps the player's view. It logs:
  `Photo Mode: on (world frozen, audio paused); this game's camera is not hooked yet, so the
  view stays the player's (no free camera or field of view; HUD and depth of field work)`.
  * The first move, turn, roll or zoom input logs once that the free camera and field of
    view are not hooked in this game yet.
* **Checked in all three games** with F9, then Y (HUD), X (depth of field), RB (zoom), and
  Back + RS to leave:
  * The game clocks stop and restart after 18.0 s.
  * The render-driver audio holds at its callback and resumes at the same one.
  * The HUD toggle and depth of field log, and depth of field blurs the frame.
* **HUD:** the HUD is also hidden in a band's overlay drawn before its resolve. Before this
  change it was hidden only after the scene's resolve.
  * Pocketbike Racer: the HUD goes.
  * Sneak King: the minimap goes; the "Missions 0/20" text stays.
  * Pocketbike Racer draws no new frames while frozen (the panel shows the last one). A toggle
    made after entering is therefore not seen until the game draws again.
* **Frozen world:** Sneak King's King changed pose between two shots 3 s apart while frozen.
  Some animation runs on a clock that the stopped clocks do not cover.
* **Scripted runs:** the free camera's keys now also take `--host-key Hold:` keys, as the
  bindings do.
* **To do (round 60 below):** a free-camera hook per game, in each title's camera setup.

### Round 60: the free camera, and the frozen world

* **Big Bumpin' and Sneak King: free camera.** The engine's view setter hook (the scene
  camera's, `patches/blitzware_common/engine_scene_camera.cpp`) now hands each unmirrored
  perspective view to `Port::Photo::ResolveRowView`. That is `ResolveCamera` for a D3D-style
  view matrix.
  * The scene's view (the full-screen viewport) is the main one. The passes that share its
    eye follow it.
  * The field of view scales `_11` and `_22` of the scene's projection. They go back at the
    next scene view if the title has not rewritten them.
  * The title's camera update reads the view back. So the view the title set is put back at
    the start of each frame, in the frame clock hook (`RestoreView`), before that update runs.
  * The frame's main view is now always the free camera's. The title's own camera may move a
    little while frozen; before, a drift past 0.5 units let the player's view through.
  * Checked with F9, W held 1.5 s, the mouse moved 400 px, = four times, Y (HUD), B (leave).
    The view moves, turns and zooms. The HUD hides and comes back. On leaving, the view is
    the player's again.
* **Big Bumpin' and Sneak King: a frozen world.** The engine's frame clock (BB `sub_82451408`,
  SK `sub_82421CA0`) times each frame with mftb through its own path, so the stopped game
  clocks did not stop it. That is why the King kept changing pose.
  * While Photo Mode is on, the clock's frame steps are zeroed after it runs, and its running
    totals are put back (`FramePacing::FreezeSteps`).
  * The six stores are named per title and checked in the clock's code once, as a gate.
  * The King and the cars now hold still across shots 3 s apart.
* **Sneak King: the "Missions" text** now hides with the HUD. It is each band's first HUD
  draw. The HUD check ran before that draw started the band's overlay, so it was always
  drawn.
* **Pocketbike Racer draws while frozen.** Its frame timer `sub_82143998` waits for the game
  time to move. That time is the kernel millisecond tick less a start, and it stops with the
  game clocks. So the timer spun, no frame was drawn, and the port re-presented the last one.
  * The timer has a held state of its own: with +56 of its block 0x825C7A00 set, it stores a
    zero step and does not wait. Photo Mode sets that word for the call (hash-gated).
  * Frames now go on at about 120 fps while frozen, and the HUD and depth of field toggles
    show at once.
* **Pocketbike Racer: no free camera yet (round 60; done in round 61, below).** Replacing the
  view between `SetView` and `SetProjection` in `sub_821D00E0` moved only the objects (the tyre
  stacks); the track and the buildings kept the player's view.

### Round 61: Pocketbike Racer's free camera

* **Where the level takes its camera.** `sub_821D00E0(world_view r3, camera r4)` is called
  once per object. Its r3 is the object's world-view, a 4x3 its caller built with the camera's
  view. The function multiplies it by the camera's projection (+284) and writes the product to
  vertex shader constant c4 (`sub_821BF718(4, ...)`). The level's draws use c4 alone. The
  objects drawn through effects instead get the world (the world-view times the camera's
  inverse view, at `[camera+56]+32`) and SetView's copy of the view (`camera+8`, also a 4x3).
* **The hook** (`patches/pocketbikeracer/scene_camera.cpp`, hash-gated). For each perspective
  call in Photo Mode, the free camera's view is written into the camera for that call:
  * the world-view becomes world × free view;
  * the camera's view, inverse view and (with the zoom) projection become the free camera's;
  * all of them are put back once the call returns.
  * The water reflection's camera (up +y in this y-down world) gets the free view mirrored in
    the water's plane.
* **World scale.** This world is in metres. `Port::Photo::SetWorldScale(0.0254)` scales the
  free camera's speed (to about 4 m/s) and its reach from the player.
* **Checked** with F9, W held 1.5 s, the mouse moved 400 px, = four times, Y and B. The
  track, the buildings, the sky and the objects all move, turn and zoom together. The HUD
  hides and comes back, and on leaving, the view is the race camera's again.

## GPU debug markers (62ab7b4)

* **The marker log:** set the environment variable `BK_GPU_MARKER_LOG=1` (D3D12 only). The
  device counts every draw, dispatch, clear, copy, upload and acceleration-structure build.
  * Every 1,800 frames it logs the counts, how many ran outside any debug marker, and the
    outermost markers' names, cut at their first digit.
  * The first of each kind outside a marker is logged with the name of the marker before it.
  * It also turns on the per-draw markers, as a capture tool does. No capture tool is
    installed on this PC, so this log stands in for a PIX capture.
* **First run (all RT effects on, DLSS Ray Reconstruction):**
  * Ray tracing: uploads ran outside markers after "RT: scene BLAS" and "RT: scene TLAS". They
    were the hit table, the opacity micromap draws, the static cache's ranges and the debug
    view's lights.
  * The game's own work: texture and vertex uploads, the clears after resolves, and
    snapshot copies, between the per-draw markers.
* **After the fixes:**

  | Game | 1,800-frame windows | Windows with work outside a marker | Outside, in those windows |
  |---|---|---|---|
  | Big Bumpin' | 5 | 2 (the first; the one where ray tracing starts) | 6, 20 |
  | Sneak King | 13 | 2 (the first; one in the menus) | 3, 1 |
  | Pocketbike Racer | 7 | 2 (the first; the one where ray tracing starts) | 3, 4 |

  * Ray-traced work: none outside a marker, in all three games.
  * What remains is a handful of uploads at a frame's start and clears after a draw, in the
    first frame and when a level starts. A new resolve target's first clear is one of them. It
    has a marker since this run, which was not re-run.
  * With markers off (no capture tool, no log), the per-draw "Draw" markers are not recorded.
    Everything still sits inside the device's own "Frame" PIX event.
* **Vulkan:** not checked this round.

## Neural rendering

### Neural Radiance Cache

`RtNrc = on` with 4-bounce path tracing, DLSS Ray Reconstruction on. Mean GPU ms over each run's
last 8 s (`--frame-log`):

| Game | Path tracing | With NRC |
|---|---|---|
| Big Bumpin' | 2.50 | 3.51 |
| Sneak King | 2.27 | 3.16 |
| Pocketbike Racer | 1.95 | 2.59 |

* NRC 0.16 initialises its network and logs "queried and trained" every 600 frames.
* The pictures with and without it look alike in these three scenes: `round59_nrc.png`. The
  cache costs 0.6-1.0 ms.
* It stays out of the presets, as CLAUDE.md §9 asks unless it visibly helps.

### Neural Texture Compression

* **The texture:** a 256x256 DXT1 texture from Sneak King's first level, identity
  `0265E07A9790B51A`. It was dumped with `--dump-textures`, saved as 32-bit RGBA, and packed
  with `ntc_pack --verify`.
* **ntc_pack:** 3.75 bits per texel, a 51,424-byte file, packed in 7.1 s on CUDA.
  * PSNR against the original: 46.69 dB with LibNTC on CUDA, 46.74 dB with the game's D3D12
    decoder. The two decodes differ by at most 3 of 255.
  * The game's BC7 encoding: 50.51 dB against its decode, 64 KB in video memory instead of
    256 KB.
* **In the game** (`mods\materials\<identity>.ntc`, NeuralTextures and NeuralTexturesBc7 on):

  | Backend | Decoder and BC7 encoder ready | Decoded when first used | BC7 |
  |---|---|---|---|
  | D3D12 | 2,274 ms after start | 107.0 ms | 50.5 dB |
  | Vulkan | 2,755 ms after start | 172.5 ms | 50.5 dB |

* The test file was removed from the mods folder afterwards. The dump and the packed file stay
  in `%TEMP%\bk_phase3\r59` on this PC.

### SM 6.10 LinAlg

* The self-test's layer compiles for `cs_6_10` (2,872 bytes of DXIL).
* The driver reports shader model 6.9 and LinAlg tier 0, so the self-test does not run and the
  LinAlg features stay off. The log says why.
* Running it needs a driver with SM 6.10. I made no driver change.

## Per-texel opacity micromaps: scoped, not built

* **What there is:** the micromap array holds four whole-triangle states (subdivision level
  0), shared by every triangle. Sneak King's 22,823 "unknown" foliage triangles still run the
  any-hit test (round 58).
* **D3D12 takes no texture:** its micromap builder takes micro-triangle states, not a
  texture. The states must be baked first. NVIDIA's OMM SDK does that from textures, but it is
  not on this PC.
* **What it takes:**
  1. One micromap per alpha-tested triangle at a fixed subdivision level, for example level
     3 (64 micro-triangles, 16 bytes each in the 4-state format).
  2. The bake shader writing each micro-triangle's state from the alpha texture, in the
     micromap's micro-triangle order.
  3. A micromap array built on the GPU each time the alpha-tested BLAS is rebuilt (every
     frame), with its histogram counts known on the CPU.
  4. Index buffers linking each triangle to its own micromap.
* **Size:** about 370 KB of states a frame for Sneak King at level 3, plus the build.
* **Expected gain:** at most the any-hit cost of the foliage. Whole-triangle micromaps
  measured 0.1-0.15 ms slower.
* It is a few days' work. It is left for a later round.

## PC SETTINGS rows in the games' menus

Each game was run to its Options menu and its pause menu. The PC SETTINGS row was selected
there, then RB was pressed twice to reach the Ray Tracing page.

| Game | Options | Pause menu |
|---|---|---|
| Big Bumpin' | AUDIO / CREDITS / PC SETTINGS: opens | RESUME GAME / ACHIEVEMENTS / PC SETTINGS / QUIT GAME: opens |
| Sneak King | Help & Options, PC SETTINGS under GAME SETTINGS: opens | Continue / Achievements / PC Settings: opens |
| Pocketbike Racer | PLAYER STATS / CREDITS / PC SETTINGS: opens | RESUME / OPTIONS / PC SETTINGS / MAIN MENU: opens |

* Each one logged "PC SETTINGS selected; opening PC Settings" and "PC Settings: open".
* The Ray Tracing page showed the new "Sun shadow strength" row, at Automatic.
* Changing rows live from these menus was not exercised this round.
* In these configs Pocketbike Racer's pause menu has no ACHIEVEMENTS row.
