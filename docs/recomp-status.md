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
