# Phase 6 groundwork: Linux and the Steam Deck, checked on the Windows PC (2026-12-17, round 61)

## `tools/xex_unpack.py` against XexTool

XexTool v7.0 (`-e u -c u`) and `xex_unpack.py` were run on copies of each disc's executables
(the ISOs and `source/` were not changed).

| Executable | Input | XexTool file (bytes, SHA-256) | Plain `xex_unpack` | `--xextool` |
|---|---|---|---|---|
| Big Bumpin' `default.xex` | LZX | 6,823,936, `131DCF38…35185304` | different file, same image | identical |
| Big Bumpin' `CharacterTool.xex` | LZX | 4,661,248, `D39E6695…726263B8` | different file, same image | identical |
| Pocketbike Racer `default.xex` | basic | 6,168,576, `F2FED398…ECB9C46E` | identical | identical |
| Pocketbike Racer `CharacterTool.xex` | LZX | 4,661,248, `5A224983…BC5F5E34` | different file, same image | identical |
| Sneak King `default.xex` | LZX | 6,135,808, `F9E7A29E…DB43A44E` | different file, same image | identical |

**Plain `xex_unpack`.**
* The loaded image is the same as XexTool's in all five.
* The file differs for the four LZX ones. XexTool does not write an LZX image out whole: it
  writes it with basic compression.
* The build uses the plain output, and docs/phase0.md records its hashes, so the plain output
  is unchanged.

**What XexTool does differently, now in `--xextool`:**
* **Basic compression.** Each run of all-zero 32 KiB pages becomes a zero run, and the run at
  the image's end is left out. The file format info is rewritten as that block list. The
  header data after it moves up or down with it.
* **Import libraries.** It zeroes each import library's byte at +0x24 (the high byte of its
  name index). Then it computes the import digest chain again:
  * the SHA-1 of each library from its +4 is stored in the library before it;
  * the first library's is stored in the security info at +0x12C.
* Then the header digest, as before.

**Tests.**
* Five ctests (`xex_unpack_xextool_<title>_<stem>`) check each `--xextool` output against
  XexTool's SHA-256. They are skipped (77) where `source/<title>/game` is not present.
* `--image` now pads a basic file's image to its full size. XexTool's Sneak King file leaves
  out its last 32 KiB of zeros.

## The Steam Deck preset (`--simulate-gpu steamdeck`)

The same steps were run in each game:
1. A fresh config folder.
2. `Preset = auto`, then a start with `--simulate-gpu steamdeck`. The log says "Graphics
   preset auto: AMD Custom GPU 0405 (simulated) -> Steam Deck", then "Settings preset: Steam
   Deck (16:10) applied".
3. graphics.ini then holds:
   * Backend vulkan, Borderless on, AspectRatio auto, VSync on, FrameRateLimit 60;
   * Upscaler fsr, quality, DynamicResolution 60 (Windows; off on Linux);
   * RtShadows, RtAo, RtReflections, RtGi and RtPathTracing off.
4. The second start used those settings. AspectRatio was set to 16:10 by hand (the Deck's
   panel; auto takes this PC's 21:9 desktop). Borderless was set off, so the window is
   1280x800 here.

**Results:**
* All three games ran on Vulkan (RTX 5090) with a 1280x800 back buffer and the frame rate
  capped at 60 fps.
* FSR 3.1.6 drew 853x533 and upscaled it to 1280x800. No ray-traced pass ran.
* Shots, cropped to the 1280x800 client area:
  * Big Bumpin' in a match;
  * Sneak King by the cabin and at the forest gate;
  * Pocketbike Racer at the start of a race.

**Found along the way:** with `Preset = auto`, a Deck re-applies its preset at every start,
graphics.ini's hand-set AspectRatio and Borderless included. A setting changed in the game's
own menu makes the preset custom, so this only affects hand edits of graphics.ini.

## Not covered here

* A Linux build and a run on SteamOS: this PC is Windows.
* The Deck's own GPU: the simulation only selects the preset; this PC's GPU draws.
