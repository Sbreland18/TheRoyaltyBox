# Phase 4: scene buffers, upscalers, frame generation, element masks (2026-12-16)

The renderer had come from a title that tiled in columns and resolved its scene depth. These
three titles tile differently:

| Title | How it tiles | Depth | Where the HUD is drawn |
|---|---|---|---|
| Pocketbike Racer | full-width bands | resolves no depth | in each band, then bloom and a composite |
| Big Bumpin' | 3x2 grid at 21:9 (480 + 240 rows) | inverted | after the scene, in a band composite |
| Sneak King | full-width bands | inverted | in each band, before the band's resolve |

Every measurement below is at 21:9 1696x720 on the RTX 5090 with D3D12, unless noted. The debug
views are `--scene-view depth|normals|motion|reprojection|objects|masks`.

## Lighter per-draw work (c163dd4)

* **What:** Pocketbike Racer's full grid start draws about 7,700 times a frame. The GPU thread's
  draw translation held it at about 35 fps, while the GPU itself needed 1.6 ms a frame.
* **How:**
  * The per-draw debug marker is recorded only while a capture tool is loaded or the frame is
    traced.
  * The pipeline key string is reused, and pipelines sit in an XXH3-hashed `unordered_map`.
  * Texture fetch lists are walked in place.
  * A D3D12 frame slot whose upload ring overflowed grows it the next time the slot is used,
    up to 512 MB. The grid start needed 79 MB.
* **Verified:**
  * Grid start (62-70 s): 35.6 → 39.5 fps; median frame 26.0 → 24.1 ms; p95 32.5 → 28.0 ms.
  * Big Bumpin' arena: 155 → 158 fps.
* **Limits:** most of what remains is memory stalls on the guest vertex and index reads that
  detect CPU-side changes (about 9 KB hashed per draw).

## Pocketbike Racer scene camera and band tiles (8a50f58)

* **What:** the scene buffers (depth, normals, motion), the upscalers and frame generation get
  the race camera.
* **How:**
  * `patches/pocketbikeracer/scene_camera.cpp` hooks `sub_821D00E0`, which sets the view and
    projection for each camera:
    * SetView copies to 0x825FBCE8 and SetProjection to 0x825FBC28 (quoted, hash-gated);
    * the frame's last perspective, unmirrored call is the scene's;
    * the water reflection is mirrored and skipped by its determinant;
    * the 2D overlay is orthographic and skipped.
  * The scene is complete once resolves of the frame's first full-size colour target cover the
    screen, whatever the tile shape.
  * A predicated tile's window scissor is the full height or the full width
    (`SceneTileScissor`).
  * The title resolves no depth, so each tile's depth is copied at its depth clear (a rectangle
    with depth function always) after the tile's scene. What follows in the tile is overlay.
  * Upscaler modes below native keep this title at the display size (native anti-aliasing),
    with a log line: its HUD is inside the scene.
  * A replaced upscaler is kept 4 frames before it is freed, which fixes the D3D12 device
    removal 887A0005.
* **Verified:**
  * The depth, normals and motion views look right.
  * DLSS, FSR and XeSS start.
  * DLSS frame generation 2x: 72 → 140 fps.

## Grid tiles and inverted depth (38fa6ba)

* **What:** Big Bumpin's scene buffers showed the cleared depth and one motion colour per tile.
* **How:**
  * The title clears its full-size copies tile by tile, two or three times a frame. A tile
    counts towards the scene only once it has drawn with the scene camera
    (`m_tile_scene_drawn`).
  * A grid tile scissor counts when the draw's viewport is the whole screen (848 / -360).
  * The depth copy applies the scene draws' viewport z (scale -1, offset 1) and stores
    clip z / w, with 0 near.
  * The fallback for a HUD inside the tiles needs 16 or more scene draws before the depth
    clear, in 30 frames running.
* **Verified:** Big Bumpin' and Sneak King views look right; DLSS, FSR and XeSS run in Quality
  mode in both.

## Big Bumpin' and Sneak King scene camera (f3ff45d)

* **What and how:** the two titles share an engine render block, at 0x826E4C40 in Big Bumpin'
  and 0x82643870 in Sneak King. The view is at +288, the projection at *(+864), and the viewport
  at +192/+196.
  * `patches/blitzware_common/engine_scene_camera.cpp` hands the camera over after each call of
    the view setter, when the viewport is the whole screen and the projection is a perspective,
    unmirrored one.
  * The setters are `sub_820A74A8` (Big Bumpin') and `sub_82093408` (Sneak King). Each is gated
    on its words, together with the view * projection update (`sub_820A7378` / `sub_820932D8`).
* **Verified:** c0 and c3 of the arena's draws are columns 0 and 3 of view * projection.

## Frame generation and upscaler speed in Big Bumpin' (round 54)

* **What:** DLSS frame generation did not double in matches. Its upscalers ran at 73-79 fps,
  against 129 native.
* **Cause:** Big Bumpin's last grid tile's colour resolve completes the scene, and starts the
  upscaler, before that tile's depth resolve. That depth was then copied at the full size
  against the 1131x480 render size, so the scene-buffer textures were rebuilt every frame and
  the export frame was reset. Frame generation never saw a matching export, and the rebuild cost
  the frame rate.
* **How:** each tile's depth is copied at its own colour resolve, while the tile is still at
  the render size (`command_processor_draw.cpp`, the colour-resolve capture).
* **Verified (match):**
  * Frame generation 2x: 110 → 219 fps.
  * DLSS Quality: 117-125 fps against 105-129 native over 73-93 s.
  * In the same build: Sneak King 165 → 330, Pocketbike Racer 71 → 139.

## Frame generation paused without the scene (round 54)

* **What:** movies and menus were interpolated.
* **How:** `SetFrameGenerationInputs` pauses generation on a frame that has either of these:
  * the pillarboxed 1280x720 picture (`PillarboxedDraw` reports it);
  * fewer than 256 scene-camera draws.
* **Measured scene draws per frame:**
  * menus and movies: 5 in Big Bumpin', 30 in Sneak King;
  * Big Bumpin's Select Ride screen: 85-170;
  * matches 500-640, Sneak King levels 900-2000, Pocketbike Racer races 1500-3500.
* **Verified:** on the menus of all three titles, displayed = rendered; in play, displayed =
  2x rendered.
* **Limits:** a transition frame can still double for one 10 s sample (Sneak King's level
  start showed 573 → 588).

## Element masks (round 54)

* **Big Bumpin':**
  * The composite starts with a clear quad (VS 760AACF6, no texture fetches) that started the
    "HUD" and marked the whole arena mural. A draw that samples nothing no longer starts the
    HUD (`ElementMasks::NoteDraw`, `samples`).
  * The arms flag is the near plane as clip w - z. It compared the near plane against an
    inverted-depth viewport and flagged every pixel, so it is now off under a viewport that
    maps depth otherwise.
  * Verified: in a match, 5 HUD rectangles (the player panels and the timer); no arms.
* **Sneak King:**
  * The HUD is drawn into each band after the band's scene, with no depth clear.
  * The first screen-space draw starts the band's overlay and copies its HUD-less colour
    (`ElementMasks::NoteTileHud`). A screen-space draw has textures, an identity w row (c3
    (0, 0, 0, 1)), no stencil test, and follows 16 or more scene draws; the shadow volumes'
    stencil quad is not one.
  * Verified: 5 HUD rectangles (map, missions); the King is not marked. With DLSS the HUD is no
    longer jittered (283-307 fps, 286-312 native).
* **Pocketbike Racer:**
  * Its HUD is drawn into the bands before its bloom and composite, so no copy taken there is
    the final picture without the HUD.
  * Tile copies are dropped when post-processing follows (logged). This title gets no HUD
    mask.
* **Pocketbike Racer's water reflection** (1024x768 surface 10000410, scissor of the full
  height, viewport 512 / -384) was taken for a scene tile, which jittered and counted it. A tile
  now needs a full-screen viewport in every case. The trackside tyres show their own motion in
  `--scene-view objects`.
