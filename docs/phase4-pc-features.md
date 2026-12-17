# Phase 4: PC features (2026-12-16)

Frame rate, widescreen, menus and settings for all three titles. Windows dev PC (RTX 5090,
175 Hz primary display, D3D12 unless noted) and the Linux host-only build. Scratch
`--config-dir` / `--save-dir` / `--mods-dir` folders under `%TEMP%\bk_phase3\rNN\` for every
run. The renderer work (scene camera, upscalers, frame generation, element masks) is in
[phase4-scene-buffers.md](phase4-scene-buffers.md).

## Ring write pointer polling (6296dda)

* **What:** the GPU thread no longer waits up to 1 ms for packets the title has written.
* **How:** the BK titles store `CP_RB_WPTR` with a plain `stw`, and no hook tells the GPU thread.
  The command processor now polls the write pointer after its packets.
* **Verified:** Big Bumpin' with its limiter off ran at about 33 fps before and 84-110 fps after.

## Host frame pacing and unlocked frame rate (10c7b07, c8b5498, 4a69ed4, 8339c55, c117181)

* **What:** `UnlockFrameRate` (default on) lifts each title's 30 fps lock. `FrameRateLimit`
  caps the frame rate (0 = no cap). `BackgroundFrameRate` and `PauseOnFocusLoss` apply while
  the window is unfocused. VSync still follows its own setting.
* **How:** `patches/blitzware_common/frame_pacing.{h,cpp}` makes one `Pace()` call per
  presented frame. It sleeps until 1.5 ms before the deadline using 1 ms timer ticks, then
  yields. A frame that ends more than one period late restarts the schedule.
  * Big Bumpin': `sub_82451408` is the engine frame clock (object at 0x826EB104). Its limiter
    flag at +72 is cleared for the call and then restored, which skips the 30 fps `Sleep(0)`
    wait. The 12 fps minimum-rate dt clamp at +32 stays. `sub_820CC8E0`, the vblank-wait
    builder, presents at `D3DPRESENT_INTERVAL_IMMEDIATE` (device+13220).
  * Sneak King: `sub_82421CA0` (object at 0x82649D0C, clamp at 20 fps) and `sub_820B7AB8`, in
    the same way.
  * Pocketbike Racer has no limiter of its own. `sub_82218EF8` queues the swap's
    `WAIT_REG_MEM` vblank wait; it presents immediately (the D3D library's own branch at
    82218F14).
  * Every patch is gated on the quoted instruction words.
* **Verified:**
  * `FrameRateLimit 60` holds 60.0 fps in all three titles, and VSync holds 175.0.
  * The fixed-tick audit found no change between locked and unlocked runs in these checks:
    * Big Bumpin's Shockball timer reads the same at the same real times;
    * Pocketbike Racer's last-lap messages come at the same real times;
    * Sneak King's opening camera is at the same positions at the same real times.
  * The render ctests write `UnlockFrameRate = off`, because they check fixed swap numbers.
* **Limits:** only the systems listed were audited. See the three-channel fade below, the one
  frame-rate dependence that was found.

## Big Bumpin' fade by frame time (f0b91ab)

* **What and how:** `sub_82557C58` is called once a frame from `sub_825E0580`. It stepped three
  fades by a fixed 1/60 a frame, so unlocked they ran ahead. It now uses half the engine frame
  time (0x82708B9C), which is the same as before at 30 fps. Gated on its first 16 words and its
  three constants.
* **Verified:** at 90-180 fps the fade steps by the frame time; for example, 153 → 0 over 0.5 s.
* **Other 1/60 and 1/30 users:** the remaining users in both games are either not called in
  play or move at the same speed locked and unlocked. One example is Sneak King's
  `sub_823F0838`, which moves NPCs at 95-135 units a second either way.

## Widescreen and field of view (d040a68, 7f67c50, 09c8057, 10d8f0b, 981d1a0)

* **What:** `AspectRatio` sizes the back buffer (`Port::ResolveRenderSize`, built with
  `BK_TITLE_WIDESCREEN`).
  * The 3D view is Hor+ above 16:9 (as tall as at 16:9, and wider).
  * 16:10 keeps the titles' own Vert+.
  * HUDs and menus keep their proportions.
* **How (Big Bumpin' and Sneak King):** `patches/blitzware_common/engine_widescreen.*` builds a
  tiling-rectangle table for any size (full-width bands, sized for the eDRAM), and provides
  `UiScope`, which shows the engine size as the centred 16:9 box while HUD and menu code runs.
  * Big Bumpin':
    * device setup `sub_824A78E0` (global 0x826E2110) uses the back buffer's size and table;
    * the movie pixel aspect `sub_822E88F8` +140 stays at 1;
    * the HUD and menus `sub_8242BCB0` run inside `UiScope`.
  * Sneak King:
    * device setup `sub_82476BC0` (global 0x82640D50, tables 0x825AB250);
    * `sub_822CC718`;
    * eight HUD and menu functions that scale the 640x480 layout.
  * Hor+ (`EngineWidescreen::FovScope`): the engine derives the vertical angle from the aspect.
    While that code runs, the aspect reads as at most 16/9.
    * Big Bumpin': `sub_8249FAD8` (aspect 0x826E5008).
    * Sneak King: `sub_8246EE30` and the inline copy in `sub_8242A998` (aspect 0x82643C38).
* **How (Pocketbike Racer):** its screen code already lays out the HUD for each size, anchored
  to the screen edges.
  * `sub_820EA938`'s screen-size globals (0x826D64DC..F0) are set to the back buffer's size.
  * So is the presentation-parameters size (`sub_821A6368`, memset of 0x826C0860).
  * `sub_8245FAB8` +140 stays at 1.
* **Verified:** checked at 21:9 1696x720, at 1728x720 on the 3440x1440 desktop, at 16:10 and at
  16:9, on D3D12 and Vulkan.
  * Matches, levels and races span the width.
  * HUDs are centred or edge-anchored, as each title designs them.
  * 16:9 is unchanged.
  * 2-player Pocketbike Racer split-screen was checked at all three ratios.

## 16:9 movies and black menu sides (c613922)

* **What:** at 21:9, Big Bumpin' and Sneak King draw their 1280x720 movie or backdrop texture
  stretched over the whole target, once per band. Also, the rows below the first band kept old
  pictures at the menu sides.
* **How:**
  * `Port::SetPillarboxedPicture(1280, 720)` is set by both widescreen patches. A draw whose
    fetch constant 0 is that texture and whose viewport covers the target is narrowed to the
    picture's aspect.
  * `CarryBandClear` carries a band resolve's colour clear to the next band's rows.
* **Verified:** at 21:9, 16:10 and 16:9 on D3D12, and at 21:9 on Vulkan: the title movies, the
  menus, the flyover and match, and the level.
* **Limits:** not at 16:9, where the patch does not set the picture size; that case needs
  nothing.

## Scripted presses for players 2-4 (fd7207b)

* `--press 2:START@30` presses START on player 2. A scripted pad is connected only when no real
  device is on that user. Presses for a real pad are dropped, with a warning logged once.

## D3D12 present mode log (70ec166)

* The log says how frames are presented: with VSync, without it (tearing allowed), or without it
  (tearing not supported). It says so once, and again whenever VSync is switched.

## PC Settings in the games (c2eafea, 5067ade, 0baa977, fd527fc, 36cdd9d, af2953d)

* **What:**
  * F10 and Back + Start open the panel in menus and in play.
  * Each title gets a PC SETTINGS row in its Options and pause menus (`PcSettingsInOptions`).
  * While a panel is open and the title swaps no more frames, the GPU thread presents the last
    frame again every 33 ms, so the panel stays live.
* **Rows:**
  * The added rows are greyed with their reason while their parent setting is off.
  * The binding rows are labelled with what each control does in that game.
  * Effects that no hook reads say "Not hooked in this game yet".
* **How:**
  * Pocketbike Racer: rows are copied after the row parse, with unused action ids 20 and 21. The
    menu action `sub_820C50B8` opens the panel.
  * Big Bumpin': the package read filters (FNV-1a 64 gated) copy the CREDITS and RESUME GAME
    rows. The strings lookup `sub_82127B50` returns "PC SETTINGS" for the new keys, and the A
    handler `sub_82578548` opens the panel.
  * Sneak King, Help & Options: the hidden Controls row becomes PC SETTINGS
    (`L_KingMe_fetm.xen`).
  * Sneak King, pause menu: a copy of the Achievements row (`PauseMenu_fetm.xen`).
  * Sneak King, both: `sub_8253F660` (SelectMenuPage "pc-settings") opens the panel, and
    `sub_820BB188` supplies the text.
* **Verified:** in every menu with the row, the row draws, the cursor reaches it and wraps, A
  opens the panel, a change is saved, and closing leaves the cursor on the row.

## Achievements in Pocketbike Racer's pause menu (25a99f1, 4e34880)

* With `AchievementsInPauseMenu` on (the default), the pause menu reads RESUME / OPTIONS /
  ACHIEVEMENTS / PC SETTINGS / MAIN MENU. The row opens the achievement list, as
  `XamShowAchievementsUI` does. Big Bumpin' and Sneak King already have the row.

## Bloom and depth of field toggles (3267d3a)

* **Big Bumpin':** the effect setter is `sub_820A2BC0`. It passes 0 for `g_fBloomScale` and
  `g_fStarScale` while Bloom is off, and 0 for `cBlurAmount` while Depth of field is off.
* **Pocketbike Racer:** while Bloom is off, the `cl_glow` on functions `sub_821A6BB8` and
  `sub_821A6C98` run the off function `sub_821A6C28`. Measured: the glow state was 1 for 430 of
  12,900 reads with Bloom on, and 0 of 12,900 with it off.
* **Sneak King** never calls its setter in play, so the rows stay grey with that reason.
* **Subtitle size** is greyed: none of the three titles shows subtitles.

## Sneak King RT hold or toggle (a151ce6)

* `bindings.ini SneakMode = hold` (the default) or `toggle`. In toggle mode a press of RT holds
  it until RT or Start is pressed again. It has a Controls row, greyed in the other games.

## PlayStation button prompts (round 55)

* **What:** with `ButtonPrompts = playstation`, or `auto` with a PlayStation pad last used, the
  games' prompt balls become cross, circle and square in the PlayStation colours.
* **Found:** `--dump-textures` on the menus, the match, race and level, and the pause menus.
  * Big Bumpin': A, B and X (64x64 DXT3).
  * Sneak King: A and B (a 42-pixel ball in a 64x64 DXT3 texture).
  * Pocketbike Racer: A and B (32x32 DXT5).
  * No game draws them as font glyphs.
* **How:**
  * `ButtonGlyphs::MatchKnown` matches each texture by its identity (the `--dump-textures`
    name, kept in `kKnown` in `button_glyphs.cpp`).
  * `ButtonGlyphs::Known` draws the replacement from nothing in that game's style:
    * Big Bumpin': a glossy ball with a black rim and a black-outlined symbol;
    * Sneak King: a smaller glossy ball with two highlight dots;
    * Pocketbike Racer: a flat ball.
  * The symbols are plain shapes; no art from the games or from Sony is used.
* **Verified:**
  * Big Bumpin': the main menu, Single Player and Select Ride show Back ○, Select ✕ and ✕ Have It
    Your Way ▢ (square).
  * Sneak King: the main menu and New Game show Select ✕ and Back ○.
  * Pocketbike Racer: the menu bar shows ✕ Accept and ○ Back.
  * With `ButtonPrompts = auto` and the scripted (Xbox) pad, the games' own prompts stay.
* **Limits:**
  * Y, the shoulder buttons and the triggers were not uploaded on those screens, so they are not
    replaced.
  * Sneak King's in-level prompts (`hud_button_*`) were not seen.
