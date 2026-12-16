# Phase 3: playable (2026-12-15 to 2026-12-16)

All three titles and both Create Character programs on the Windows dev PC (RTX 5090, D3D12
unless noted), and the Linux host-only build in the cloud (Ubuntu 24.04, clang 18). Scratch
`--config-dir` / `--save-dir` / `--mods-dir` folders under `%TEMP%\bk_phase3\rNN\<game>\` for
every run; scripted input only while the owner was idle 10 minutes or more.

## Multiplayer: no System Link in any of the three games

* **What:** CLAUDE.md §0.2 asks for an offline System Link LAN in Big Bumpin' and Pocketbike
  Racer. Neither game has System Link: their multiplayer is local split-screen (Pocketbike
  Racer also offers AI players). Big Bumpin' draws its "Xbox Live" row greyed out; the
  Leaderboard rows call the sign-in UI. Sneak King is single-player (PLAY GAME, ACHIEVEMENTS,
  HELP & OPTIONS).
* **So:** the System Link items of §0.2.1 and §0.2.3 do not apply. §0.2.2 (no dead LIVE rows)
  is done below. `SystemLinkOffline` stays as the parent key of the menu cleanup.

## Dead Xbox LIVE rows hidden (Big Bumpin', Pocketbike Racer)

* **What:** `HideLiveMenuEntries = on` (graphics.ini, `Port::Config`, default on, effective only
  while `SystemLinkOffline` is on) removes the main menu's Xbox Live and Leaderboard(s) rows.
  The rows below close up and the cursor wraps as the original menu does. Either key off gives
  the original menu at the next start.
* **How, Pocketbike Racer** (`patches/pocketbikeracer/live_menu_rows.cpp`): every front-end
  screen is built once by `sub_820CA668`, whose parser `sub_820CA100` adds one 488-byte row per
  row line (`bl 0x820c9208` at 820CA4A0, then `lwz r11,4(r28) | addi r11,r11,1 | stw r11,4(r28)`).
  The main menu is screen 13 (7 rows; action id at +332: XBOX LIVE 2, LEADERBOARDS 4). The hook
  wraps the outermost parser call (return address 820CA70C), removes both rows before the layout
  (`sub_820C8080`) runs, rewrites the action-id table (screen+128) and links each line's ends
  as Left/Right neighbours (cursor code `sub_820C52A8` otherwise picked the nearest rectangle).
  Hash gate: 32 instruction words at 820CA700, 820CA480, 820C9E88, 820C53B4, 820C53D8.
* **How, Big Bumpin'** (`patches/bigbumpin/live_menu_rows.cpp`): the rows are entities of
  `os_03_MainMenu` (class `FrontEndMenu`) in `Packages\w_FrontEnd_fetm.xen`, not code; hiding
  them in code (IsA 206 false, `sub_825F4360`) still drew them. A VFS read filter
  (`Vfs::AddReadFilter`, called by NtReadFile before the read completes) edits the file in
  memory when its FNV-1a 64 hash is 398E138CF553A31D: removes `strItemXboxLiveGame` and
  `strItemLeaderBoard`, links MULTIPLAYER Down to ACHIEVEMENTS and back, sets the child count
  to 14, moves the rows below up and lowers the stream size. The cursor step `sub_82577A78`
  follows the rows' Up/Down name links without a null check, so removing rows without
  relinking crashed.
* **Verified:** both keys on/off in both games; every remaining row opens its screen
  (screenshots before each A); Windows full + host builds 0 warnings, ctest 36/36.

## Achievements entries

* `XamShowAchievementsUI` opens the port's achievement list (F4 overlay) after Xenia's
  xam_ui.cc: X_ERROR_NO_SUCH_USER for other users or titles, X_ERROR_ACCESS_DENIED while open,
  XN_SYS_UI 1 then X_ERROR_SUCCESS; XN_SYS_UI 0 200 ms after the list closes. Verified from
  each game's ACHIEVEMENTS entry (BB lr 8247188C, PBR 820B3F44, SK 82441D2C).

## Create Character (Big Bumpin', Pocketbike Racer)

* **What:** `CharacterTool.xex` is recompiled as a second program per disc
  (`BigBumpinCharacterTool*`, `PocketbikeRacerCharacterTool*`, `tools/<disc>_chartool/`, all
  recompile counts 0). `XamLoaderLaunchTitle` starts the other program with the same folders
  and flags and the launch data in a temp file (`--launch-data`); an empty path still exits 6.
* **Round trip:** the game passes "default.xex\0"; the tool returns the 6 bytes "CCTb\0\0" and
  the game restarts at its title screen. The tool's "return a character" form (byte 4 = 1,
  `sub_820873D0`) has no caller in this build. Big Bumpin' reads custom characters itself:
  SELECT CHARACTER's "?" slot opens the device selector and `save:\Characters.bin`
  (`sub_825F3A58` → vtable 0x8207C76C +12 `sub_825EE5B8`) and shows "Select your custom
  character" with the thumbnails.
* **setjmp / longjmp** were not named in the tools' configs, so the recompiled longjmp
  returned: libjpeg's error exit (on the PNG thumbnail D3DX first tries as a JPEG) then called
  a null pointer. Set in both tools (0x822862D0 / 0x82285F80) and, by the same code pattern,
  in the three games (BB 0x823F1EC0 / 0x823F1B70, PBR 0x825580D0 / 0x82557FB0, SK
  0x823D15A0 / 0x823D1350), each checked against its own jmp_buf use (+144 r1, +304 cr,
  +308 lr, +312).
* **Thumbnail:** the tool encodes its 256x256 PNG from the 512x256 save-dialog resolve at
  0x19338000 on the CPU. Small colour resolves (up to 512x512) are now written back to guest
  memory; a one-off resolve waits for the GPU (`Rhi::CanReadTextureInFrame`, D3D12), because
  the title's EVENT_WRITE_SHD fence is written as the packet is parsed. Verified: 45,076-byte
  PNG of the character, shown again when the tool reloads. Vulkan reads back without waiting,
  so the thumbnail is still black there (open item).
* The tools' keyboard completion routine (XOVERLAPPED) is queued as an APC as Xenia does.

## Audio

* **XMA:** register-path hooks rewrite every context from the voice table
  (`patches/<game>/xma_apu.cpp`, `patches/blitzware_common/xma_voice_registers.h`). BB decodes
  23 contexts (32 / 44.1 kHz), SK 42 (44.1 kHz); PBR's effects are PCM.
* **Dashboard music player (XMP):** Pocketbike Racer plays its soundtrack through XMP title
  playlists (`GAME:\MUSIC\360\*.WMA`: 8 WMA Pro 44.1 kHz, the front-end track WMAv2 48 kHz).
  `audio/asf_reader` (from the published ASF specification), `audio/wma_stream` (FFmpeg wmapro
  and, newly enabled in the pinned n9.1 build, wmav2) and `kernel/xmp_music` decode the
  playlist on its own thread, resample to 48 kHz and mix into FL/FR at the XMP volume.
  Verified: race music (e.g. DM_JP_FIREDEDIT[6].WMA, 0x0162), race RMS -29 to -33 dBFS against
  -42 to -46 before, decoder about 1 % of a core, render-driver callbacks at the full 187.5/s.
  The front end never starts a playlist, as on the console.
* **Focus mute / pause:** "Audio muted (window focus lost)" / "unmuted" with `--unfocus`
  (which now drives the audio mute too); output stops while unfocused.
* **Dynamic range:** presets load from audio.ini; the processing is covered by
  `audio_dynamic_range`. `--check-audio` measures before that stage.

## Input

* Per-title default bindings from the owner's manual lists (`runtime/input/default_bindings_*.inc`).
  Every listed action was checked in game from the keyboard. Sneak King's first person and
  zoom are the stick clicks, so V = left stick click, Z / middle mouse = right stick click
  (LB = Q, RB = F). An existing bindings.ini keeps its old lines.
* Users 1-3 without a pad get ERROR_DEVICE_NOT_CONNECTED (as Xenia); BB and PBR multiplayer
  show "Press START to join" for them and do not hang.

## Saves, backups, mods

* Saves per disc (`saves/<disc>/`), mods per disc (`mods/<disc>/`). Big Bumpin' and Sneak King
  reload their saves (custom characters; CONTINUE GAME); Pocketbike Racer writes its profile
  setting 63E83FFF on leaving Player Stats and reads it back unchanged.
* Content saves keep 5 timestamped backups; a copy identical to the newest is skipped (each save
  was backed up twice, often with the same bytes). Profile settings have no backups.
* The VFS checks `<mods>\<path>` before the disc for every open. Pocketbike Racer looks for
  every file loose before reading `DATA360.WAD`, so loose mods win; BB and SK read whole
  `.xen` packages, which a mod can replace whole.

## Stub audit

* Routes: all menus, a match / race / level, pause menus and back, Create Character with
  naming and saving, LIVE rows with the cleanup off. Stubs hit: XamShowAchievementsUI (all
  three games) and the XOVERLAPPED completion routine (both tools), both fixed. Reruns: 0 stubs
  in all five programs. Imports never reached on these routes keep their logged failures.

## Stability and memory

* 15-minute unattended runs (D3D12, A every 8 s): no crash in any game.
* Guest vertex / index buffers were cached forever (`m_guest_buffers`): Pocketbike Racer grew
  about 170 MB/min, Big Bumpin' about 75 MB/min. Entries unused for 300 frames are now dropped
  every 60 frames. After: PBR 3,442 MB at 60 s and 3,399 MB at 903 s; BB 3,409 to 3,500 MB over
  6 minutes; SK flat at 3,345 MB over 15 minutes.

## Limits

* The King Games ident (7.57 s in its header) ends after about 5.4 s in all three games, and
  Pocketbike Racer's company idents do not skip with A (open items).
* A/V sync of the long movies was not measured.
* Vulkan: Create Character thumbnail is black.
