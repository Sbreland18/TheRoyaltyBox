# Phase 2: first frame

All three titles draw their front ends and their first arena, level and race on D3D12 and on
Vulkan. They do so through the shared PM4 command processor, RHI and XenosRecomp translation.
Everything below was measured on the dev PC (Windows 11, RTX 5090) with the windowed runners:
`BigBumpinRecomp`, `SneakKingRecomp` and `PocketbikeRacerRecomp`. Each run used scratch
`--save-dir` / `--mods-dir` / `--config-dir` folders and `--mute`. Scripted runs used
`--press`, which drives the title's virtual pad inside the process and never Windows input.
They ran only while the PC was idle.

## How the BK titles draw a frame (all three, from each title's own `--trace-draws`)

* **Predicated tiling in screen bands.** Big Bumpin' and Sneak King draw the frame in 4 bands
  of 192 lines. Pocketbike Racer uses 3 bands of 256 lines plus a full resolve. Each band
  replays the same draw list. Pre-passes (bloom and luminance) are 640x480 tiles in 2x2.
* **Composite.** VS 5392 / PS 1209 draws a far-plane quad through a reversed-Z viewport, in
  all three titles.
* **Front buffer.** `VdSwap` passes a texture fetch constant in r4, which is the swap's front
  buffer. Each title's front buffers sit at its own addresses (Big Bumpin' `0x1849D000` /
  `0x18835000`, 1280x720). The presenter shows that resolve, not the frame's last one.
* **Big Bumpin' HDR chain.** The scene is drawn as 640x480 tiles into `0x17D24000`
  (k_16_16_16_16_FLOAT resolve, info `0000F001`). Tone-map PS 8558 samples it as format 29
  together with bloom (`0x17265000`, `0x17345000`) and exposure (`0x174D5000`). The result is
  resolved to `0x16EAA000` and band-composited to the front buffer.
* **No shader library.** `--prebuild-shaders` logs "no shader library found" for every title.
  Shaders are bare microcode in the draw stream and are translated when first drawn.

## Fixes, in the order they were found

| Problem (title where found) | Cause | Fix | Commit |
| :--- | :--- | :--- | :--- |
| Every frame black (all) | The last resolve was shown, a 1728-wide target was used, band resolves remade and cleared the texture, and formats were missing | Swap front buffer from the `VdSwap` fetch constant; resolve height covers the whole frame; formats 3/4/7/15/24/26-32/36-38/50 | e8fc242, 860d2d5 |
| Shader compile crash, NULs in the HLSL (BB) | VS export of point size dereferenced `end()` | Fork: `oPts` / `oUnusedExport` | 14c0d9a (fork 295ee59) |
| GPU hang / device removed in the BB demo | Nested loops shared one `aL` | Fork: per-depth loop index and saved `aL`, start/step from the loop constant | 64ab483 (fork b311f16) |
| SK/BB start-up stall | Worker threads read their PCR processor before `KeSetAffinityThread` | Thread start gate (creator's next wait, or 50 ms) | 64ab483 |
| Asynchronous reads finished synchronously (SK) | `NtReadFile` returned success on overlapped handles | `STATUS_PENDING` on non-synchronous handles, as Xenia | 14c0d9a |
| BB top band black, SK movies black | Far-plane composite tied or was clipped against cleared depth | Non-writing depth tests accept ties; `PA_CL_CLIP_CNTL` clip disable; z snap within 1e-5·w | 991578d |
| BB demo arena black | k_16_16_16_16_FLOAT resolves were only cleared | Resolve kept as an 8_8_8_8 copy, tiled at 8 bytes per texel; fetches as format 29/32 sample it | 723f798, 59d9a90 |
| Spiky stretched rider meshes (PBR) | Relative constant addressing read the wrong bit for the second/third constant operand | Fork: per-operand `const_0_rel_abs` / `const_1_rel_abs`, as Xenia's `src_const_is_addressed` | 8d1ea70 (fork 2baadf8) |
| SK particle quads skipped | CPU-built draws refused k_8_8_8_8 signed integer | CPU geometry converts such formats to float4 streams | 95ddcbe |
| Alpha test NOTEQUAL ignored (SK draws almost everything with it) | Only GREATER/GEQUAL were translated | Every comparison is made in the shader from `RB_COLORCONTROL`; this removed Sneak King's leaf-card shards (their texture alpha is 0 around the leaves) | ed7a682 (fork 25c313d) |
| Sneak King's whole picture dark once NOTEQUAL was honoured | Stencil-shadow setup quads (VS 760AACF6212E632C, depth-only mode, vertex alpha 0) were rejected by the alpha test, so their stencil writes never happened | No alpha test in depth-only mode (`RB_MODECONTROL.edram_mode` 5), where the pixel shader does not run (Xenia `IsPixelShaderNeededWithRasterization`) | see git log |

## Verified

Build: clang-cl RelWithDebInfo, all three titles, **0 warnings**. Full `ctest`: **35/35**.

| Test | bigbumpin | pocketbikeracer | sneakking |
| :--- | :--- | :--- | :--- |
| `<game>_title_screen_renders` | swap 800, marquee + Press START, 158,086 colours, 83.5 % lit | swap 1000, attract video + logo, 252,413 colours, 89.0 % lit | swap 3200, title screen after the intro, 126,561 colours, 99.7 % lit |
| `<game>_level_renders` (D3D12) | swap 1650, The Broiler (Last Man Standing) countdown, 94.3 % lit | swap 2600, night car-park race with HUD, 87.7 % lit | swap 1800, logging camp, Missions 0/20, 99.8 % lit |
| `<game>_level_renders_vulkan` | 94.3 % lit | 87.9 % lit | 99.8 % lit |

The render checks reject the legal screens (about 1 % lit) and Sneak King's NEW GAME /
CONTINUE GAME menu (42 % lit). The thresholds are 50,000 colours, 60 % lit for title screens
and 75 % for levels. Level runs start from an empty save folder (`<game>_level_save_reset`
fixture), because a save changes the menus.

Press scripts (`runtime/bk_runtime.cmake`):

* **Big Bumpin':** `Start@32 A@36 A@40 UP@44 LEFT@46 A@48 A@52 A@56`. The first A only skips
  the transition video. The D-pad is pressed only on the Single Player screen, because Up on
  the main menu reaches CREATE CHARACTER (see Limits).
* **Pocketbike Racer:** `Start@20`, then A every 4 s from 25 to 69.
* **Sneak King:** `Start@25`, then A every 4 s from 30 to 74.

Frame rate: about 30 fps in Big Bumpin' and Sneak King, and 28–60 in Pocketbike Racer. The
titles' own 30 Hz limiter is in place; unlocking it is Phase 4. GPU time is under 1.8 ms per
frame. Vulkan logged 0 validation errors; its only warnings are Streamline's unsupported
Vulkan hooks.

## Limits

* **Big Bumpin' Create Character** launches a second executable
  (`XamLoaderLaunchTitle(82711200)`), and the runner exits with code 6. Supporting it means
  recompiling that executable too (Phase 3).
* **Sneak King particles (VS FC8DAAA0B40330FF):** the shader computes its own fetch index
  (vertex index × 0.25, one record per quad). The translation turns each `vfetch` into a
  per-vertex attribute, so these draws are still skipped ("Draw reads past vertex buffer").
  They need vfetch with a computed index.
* HDR render targets are kept as 8_8_8_8, 20e4 depth has a packed view, depth ties are relaxed,
  and point size is dropped (`docs/open-items.md`, "From Phase 2").
* Signed texture components are sampled as unsigned, and render-target pitches other than
  1280 are drawn into the logical target (logged once).
* 1280x720 only: aspect-ratio hooks are Phase 4.
