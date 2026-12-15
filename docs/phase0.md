# Phase 0: tooling and extraction

Status: **in progress** (2026-12-15). Every value below was read from the owner's own discs on
the owner's PC; nothing is copied from another title or from the previous port.

## Bootstrap

* Repository bootstrapped from `Sbreland18/Condemned2-port` at `1f27781` without `patches/`,
  `recomp/generated/`, `source/`, `docs/` (except `third-party-licenses.md`), game-specific
  `tools/config.toml` / `switch_tables.toml` or the launcher's single-game file manifest (CLAUDE.md §3).
* Recompiler forks: `Sbreland18/XenonRecomp` and `Sbreland18/XenosRecomp`, branch `bk-trilogy`
  created from `condemned2` (the branch Condemned2-port's `.gitmodules` tracks):
  XenonRecomp `27e7a30b4887d778e4e1f5d521963c1a285489f3`, XenosRecomp `c29f766e991594654c83a598afab9daf7cb68b8d`.
* Runtime split into per-title instances (`runtime/bk_runtime.cmake`): `<Name>Kernel`, `<Name>Gpu`,
  ... plus `<Name>Headless` and `<Name>Recomp` for `BigBumpin`, `PocketbikeRacer`, `SneakKing`;
  `BK*` targets in a host-only build. Third-party libraries are built once.
* Original icons (`tools/icon/make_icon.py`): `bktrilogy` (launcher), `bigbumpin`,
  `pocketbikeracer`, `sneakking`; per-title window icons and window titles from the first build.

## Disc images (hybrid Original Xbox / Xbox 360)

Each image holds **one** game partition (XDVDFS volume descriptor `MICROSOFT*XBOX*MEDIA` at
partition + 0x10000) whose root contains both `default.xex` (Xbox 360) and `default.xbe`
(Original Xbox). The Xbox 360 executable is `default.xex` in that partition; the `.xbe` files are
never used. No `$TitleUpdate` folder or `.xexp` exists on any of the three discs, so no title
update is applied.

| Title | Image file | Size (bytes) | SHA-256 | Game partition offset |
| :--- | :--- | ---: | :--- | :--- |
| Big Bumpin' | `Big Bumpin' (USA).iso` | 7,825,162,240 | `B09D0C976CA4F2A1C610F8C1F34183072F54EA28C261FDD743FD30677068F8CE` | `0x18300000` (XGD1 layout) |
| Pocketbike Racer | `PocketBike Racer (USA).iso` | 7,825,162,240 | `7CE65B10E1F31AC258D991E8966FBFFF67C6A8900A69C645C743CDDA8DB4D916` | `0x18300000` (XGD1 layout) |
| Sneak King | `Burger King Sneak King.iso` | 7,027,228,672 | `140E94CEAC8F53440E98FCBE3C70006D6D0DF741B31AAB601E71E938699AEEDF` | `0x0` (rebuilt image, game partition only) |

Because Sneak King's image is a rebuilt game-partition image rather than a full disc dump, the
launcher's intake must accept the game partition at either offset (Phase 7, `tools/gdf_extract.py`).

### Root listings

* **Big Bumpin':** `$SystemUpdate/`, `CharacterTool.xbe` 2,715,648, `CharacterTool.xex` 1,667,072,
  `dashupdate.xbe` 58,421,248, `default.xbe` 2,633,728, `default.xex` 2,646,016, `Packages/`,
  `update.xbe` 2,342,912, `Videos/`.
* **Pocketbike Racer:** `$SystemUpdate/`, `CharacterTool.xbe` 2,715,648, `CharacterTool.xex` 1,671,168,
  `data360.wad` 184,585,674, `dataXB1.wad` 133,634,762, `default.xbe` 2,334,720, `default.xex` 6,168,576,
  `dsstdfx.bin` 18,608, `Movies/`, `Music/`, `Packages/`, `update.xbe` 2,342,912.
* **Sneak King:** `$SystemUpdate/`, `dashupdate.xbe` 58,421,248, `default.xbe` 2,998,272,
  `default.xex` 2,387,968, `movies/`, `Packages/`, `update.xbe` 2,342,912.

`CharacterTool.xex` on Big Bumpin' and Pocketbike Racer is a second Xbox 360 executable (not the
game); it is recorded but not recompiled unless the game launches it (to be checked in Phase 1).

## Base `default.xex`

All three start with `XEX2`.

| Title | Size (bytes) | SHA-256 | First 0x18 bytes |
| :--- | ---: | :--- | :--- |
| Big Bumpin' | 2,646,016 | `001278B18EBB0C05732612DCC2C5BCCD0BDD8DF65B074307C562414475AD795E` | `58455832 00000001 00002000 00000000 00000108 0000000E` |
| Pocketbike Racer | 6,168,576 | `6ED29E9399680B6F7A5D49010A900CCFB64CD3B3AF404CE447FB7B9B1EC7D616` | `58455832 00000001 00002000 00000000 00000088 0000000E` |
| Sneak King | 2,387,968 | `A613C183751D127AED07553E2889B5D530DD825F2099C5FDF44E87928C8E6206` | `58455832 00000001 00002000 00000000 00000088 0000000E` |

## Unpacked `default_unpacked.xex` (`tools/xex_unpack.py`, verified on the dev PC)

| Title | Original compression | Size (bytes) | SHA-256 | PE image |
| :--- | :--- | ---: | :--- | :--- |
| Big Bumpin' | LZX (header already in XexTool's shifted layout) | 7,610,368 | `ADB3AECDF63EAAC6C8191CAE56112D7422443C678085512AF3CA7EBC10144880` | 0x740000, starts `MZ` |
| Pocketbike Racer | basic | 6,168,576 | `F2FED398CA1CA586347872FF7D09CE775692271A4A33F4BEAE80B64FECB9C46E` | 0x700000, starts `MZ` |
| Sneak King | LZX | 6,955,008 | `8BD6C04D0438DAFF3129469881B6EE6AA31BBBA81573066217C6654EF1096C61` | 0x6A0000, starts `MZ` |

All three were re-run with commit `fb778c4`; Pocketbike Racer and Sneak King reproduce their
earlier hashes.

## XEX header facts

Common to all three: version 0.0.0.70, load address 0x82000000, stack 0x40000, 64 TLS slots,
XDK 2.0.3424.0, no Title Update on disc.

| Title | Title ID | Media ID | Built (UTC) | Entry | Image size | Imports |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| Big Bumpin' | `4D538801` | `56F9F46F` | 2006-09-20 | `0x820AAFE0` | `0x740000` | xam 158, xboxkrnl 272 |
| Pocketbike Racer | `4D538803` | `346E875D` | 2006-09-26 | `0x8220B9F8` | `0x700000` | xam 136, xboxkrnl 260 |
| Sneak King | `4D538802` | `5D787B9D` | 2006-09-13 | `0x820963C8` | `0x6A0000` | xam 148, xboxkrnl 274 |

Big Bumpin's xam library record has `0xEF00` in its name-index field, so `tools/xex_info.py`
prints its name as `?`; the string table holds only `xam.xex` and `xboxkrnl.exe` (see open items).

## Achievements (XDBF/SPA in each `default.xex`)

| Title | XDBF VA | Achievements | Gamerscore |
| :--- | :--- | ---: | ---: |
| Big Bumpin' | `0x82720000` (23 entries, title name "Big Bumpin") | 12 (IDs 12-24, no 22) | 200 |
| Pocketbike Racer | see `build/phase0_report` | 12 | 200 |
| Sneak King | see `build/phase0_report` | 12 | 200 |

Big Bumpin': World Bump Champion 15, First Victory 10, Slippery Like Eel 10, Mine! 20,
Outclassed! 20, What happened? 20, Knockout King 20, Striker 20, Not Playing Anymore! 20,
Hat Trick 20, Win the Bump Master Classic 10, Charge!! 15. Some names end in a newline in the
string table; the achievement parser must trim them.

## Still to record (per title)

* Every extracted file's size and SHA-256 in this doc (the PC holds `manifest.tsv` per title).
* XDK static libraries per title.
* Cross-title comparison: BlitzWare archive structure (`.xbp`/`.xen`, `.wad`), shader container
  format, audio codec, movie codec (XMV + WMV/ASF seen), UI middleware.
* XenonAnalyse and the analysis burn-down to zero for all three titles (`docs/recomp-status.md`).
