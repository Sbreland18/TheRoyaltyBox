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

## Still to record (per title)

* Full partition extraction (`tools/gdf_extract.py`) with every file's size and SHA-256.
* `default_unpacked.xex` (`tools/xex_unpack.py`): size and SHA-256.
* XEX header: title ID, media ID, version, build timestamp, load address, entry point, image size,
  TLS slots, stack size; import libraries with record counts and versions; XDK static libraries.
* Cross-title comparison: XDK version, BlitzWare archive structure, shader container format,
  audio codec, movie codec, UI middleware, achievement (XDBF/SPA) counts.
* XenonAnalyse and the analysis burn-down to zero for all three titles (`docs/recomp-status.md`).
