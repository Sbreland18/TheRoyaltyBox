# Phase 0 wrap-up: tooling and extraction (2026-12-15)

| Item | bigbumpin | pocketbikeracer | sneakking | launcher / host | Where |
| :--- | :--- | :--- | :--- | :--- | :--- |
| ISO hashed, Xbox 360 partition found | done (0x18300000) | done (0x18300000) | done (0x0) | | `docs/phase0.md` |
| Partition extracted, no title update | 188 files | 79 files | 139 files | | PC `source/<game>/game` |
| `default.xex` unpacked (`tools/xex_unpack.py`) | LZX, `ADB3AECD…` | basic, `F2FED398…` | LZX, `8BD6C04D…` | LZX decoder `tools/lzx.py` | `docs/phase0.md` |
| XEX facts, imports, achievements | done (12 / 200G) | done (12 / 200G) | done (12 / 200G) | | `docs/phase0.md` |
| Fork branches `bk-trilogy` | | | | XenonRecomp `54f17c5`, XenosRecomp `c29f766` | `.gitmodules` |
| Helpers, switch tables, all counts 0 | done | done | done | | `docs/recomp-status.md`, `tools/<game>/` |
| Recompiled library + exes build, 0 warnings | done | done | done | | `build\main` on PC |
| Windows host-only build + ctest | | | | 0 warnings, 13/13 | `docs/project-notes.md` |
| Linux host-only build + ctest | | | | clang 18.1.3, cmake 3.28.3, 0 warnings, 13/13 | cloud |
| Launcher `cargo build` / `cargo test` | | | | 0 warnings / 24 pass, 3 ignored | `launcher/` |
| Original icons | done | done | done | done | `tools/icon/make_icon.py` |
| Headless boot (early look, Phase 1) | dashboard exit at 4 s | 300 swaps, pass | dashboard exit at 4 s | | `docs/open-items.md` |

## Not done

* Switch tables and config entries from the burn-down are on the dev PC, not yet committed:
  waiting on the owner's OK for the commit there.
* Per-file SHA-256 manifest of each disc in `docs/phase0.md` and the launcher manifest
  (`launcher/src/manifest.rs` is empty): the PC holds `manifest.tsv` per title.
* Cross-title table rows for archive format, shader containers, audio and movie codecs and UI
  middleware: these need the Phase 1–2 runs to read the formats.
* `longjmp` / `setjmp` helper addresses: `find_helpers.py` does not search for them yet.
* Per-title `xex_unpack --check` ctests against the recorded hashes.

## Questions for the owner

* OK to commit and push the six `tools/<game>` files from the PC?
