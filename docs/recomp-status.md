# Recompilation status

Fork: `Sbreland18/XenonRecomp` branch `bk-trilogy` at `54f17c5`. Runs on the dev PC
(clang-cl 23.1.5, `tools/recomp.ps1 -Game all -BuildDir build\xr`), 2026-12-15.

## Final counts (Phase 0 done-when)

| Title | Functions | Unsupported instr. | Switch errors | Missed jump tables | Split functions | `// ERROR` | XenonRecomp exit |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| Big Bumpin' (`bigbumpin`) | 18,594 | 0 | 0 | 0 | 0 | 0 | 0 |
| Pocketbike Racer (`pocketbikeracer`) | 13,450 | 0 | 0 | 0 | 0 | 0 | 0 |
| Sneak King (`sneakking`) | 15,254 | 0 | 0 | 0 | 0 | 0 | 0 |

Each title's config: 8 verified save/restore helpers, `invalid_instructions` for its own EH
handler word (size 8) and zero padding words (size 4), and `functions` size entries
(19 / 17 / 19) for tails split off by `.pdata`. Switch tables: 366 / 236 / 316.

## Burn-down

| Step | Big Bumpin' | Pocketbike Racer | Sneak King |
| :--- | :--- | :--- | :--- |
| XenonAnalyse | 359 tables | 233 tables | 311 tables |
| First XenonRecomp run | 28,167 fns, 207 unsupported, 62 `// ERROR`, 6 RC-bit lines | 20,047 fns, 207 unsupported, 44 `// ERROR`, 6 RC-bit, 2 tables without entries | 23,099 fns, 207 unsupported, 62 `// ERROR`, 6 RC-bit |
| Fork adds 12 instructions (vcmpequh/vcmpgtsh/vcmpgtsw(.), record-form vcmpgtub/uh, vavguh, vpkswus, vpkuhus, vrlh, vcfpuxws128, cror, crorc) | 0 unsupported | 0 unsupported | 0 unsupported |
| Missed tables (find_missed_tables.py verified + 10 reviewed library sites + 2 recompiler-reported) | +1 verified, +6 reviewed | +1 verified, +2 reported | +1 verified, +4 reviewed |
| `functions` sizes for split tails and cut switch functions | 0 `// ERROR` | 0 `// ERROR` | 0 `// ERROR` |
| EH words / padding to `invalid_instructions` | 18,594 fns | 13,450 fns | 15,254 fns |

The 207 unsupported instructions were the same in all three titles (shared XDK library code).
Four switch sites (Big Bumpin' 0x82490188 / 0x82571134, Sneak King 0x82460D84 / 0x824FBB84)
are bounded by the size of their table only: no compare guards them in the function or its
callers. See `docs/open-items.md`.

## Second executables: CharacterTool.xex (Phase 3)

Big Bumpin' and Pocketbike Racer each carry `CharacterTool.xex` (the Create Character menu
starts it with XamLoaderLaunchTitle). Each is unpacked to `source/<disc>/CharacterTool_unpacked.xex`
(`tools/xex_unpack.py`) and recompiled from its own config (`tools/<id>_chartool/`); every
address in it was found in that image, none carried over from default.xex. Run on the dev PC,
2026-12-15 (round 28).

| Title | Functions | Unsupported instr. | Switch errors | Missed jump tables | Split functions | `// ERROR` | XenonRecomp exit |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| Big Bumpin' CharacterTool (`bigbumpin_chartool`) | 12,532 | 0 | 0 | 0 | 0 | 0 | 0 |
| Pocketbike Racer CharacterTool (`pocketbikeracer_chartool`) | 12,532 | 0 | 0 | 0 | 0 | 0 | 0 |

| Step | Big Bumpin' CharacterTool | Pocketbike Racer CharacterTool |
| :--- | :--- | :--- |
| Image | 6,037,504 bytes, TitleID 4D538801, 8,193 `.pdata` entries | 6,037,504 bytes, TitleID 4D538803, 8,193 `.pdata` entries |
| Helpers (find_helpers.py, full sequence) | 8 verified, 0x82282210-0x8228759C | 8 verified, same addresses |
| `invalid_instructions` (pdata_scan.py) | EH handler word 0x823BBC84 (35 of 38 flagged starts, nowhere else in .text), zero words | 0x823BBC1C (35 of 38), zero words |
| XenonAnalyse | 223 tables | 223 tables |
| First XenonRecomp run | 12,548 fns, 0 unsupported, 0 switch errors, 18 `// ERROR`, 2 split, 1 verified + 5 review missed tables | same |
| Missed tables added | 1 verified (0x8221CEE8, cmplwi r19,20) + 5 reviewed: 0x822F4604 (in-function cmplwi 5), 0x823781F8 / 0x82378348 (caller cmplwi 33 / 18), 0x8238BA7C (caller cmplwi 5), 0x82395F2C (26 words, bounded by the table only, as Big Bumpin's default.xex 0x82490188) | same sites, 0x20 lower from 0x822F45E4 on |
| `functions` sizes | 0x822F44F8 size 0x1B8, 0x82395F10 size 0x320 (their tables' cases had been split off) | 0x822F44D8 size 0x1B8, 0x82395EF0 size 0x320 |
| Final | 12,532 fns, all counts 0 | 12,532 fns, all counts 0 |

Running (round 29): both tools draw the Create Character screens and decode their menu music
through the XMA register hooks (`patches/<id>_chartool/xma_apu.cpp`); the audio check passes.
The game passes 12 bytes of launch data ("default.xex"); backing out, the tool sets 6 bytes
("CCTb" 00 00) and relaunches default.xex, whose launch parser (Big Bumpin' sub_8253F9B0)
applies a character only when byte 4 is 1, so the game returns to its title screen. Saving a
character writes `Characters.bin` with a 256x256 PNG thumbnail cut from a 512x256 resolve
(0x19338000).

Round 30: both configs name setjmp (0x822862D0) and longjmp (0x82285F80). Without them the
guest longjmp in libjpeg's error_exit (0x8211EF18) returned instead of jumping, and the tool
crashed (ctr=0, lr=0x821378B0) when D3DX probed the saved PNG with its JPEG decoder; now it
shows "Character Saved!" and reads the save back. The thumbnail is still black: the title
reads the resolve as soon as its fence passes, while the writeback of the resolve arrives at
the next swap (a synchronous read at the resolve, tried as a test, gave the right picture).

## Build

Full build (`build\main`, all three `BK_BUILD_*` ON): 0 warnings; all six executables link.
Recompiled libraries: BigBumpinRecompLib 90.9 MB, PocketbikeRacerRecompLib 75.2 MB,
SneakKingRecompLib 81.4 MB (round-3 sizes).

Generated import tables (`build/main/runtime/<game>/import_table.inc`):

| Title | Stubbed (FUNC) | Implemented (IMPL) | Variables |
| :--- | ---: | ---: | ---: |
| Big Bumpin' | 29 | 181 | 10 |
| Pocketbike Racer | 20 | 173 | 10 |
| Sneak King | 28 | 178 | 10 |
