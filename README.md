# The Royalty Box: BK Trilogy native PC port (`BKTrilogyRecomp`)

A native x86-64 PC port suite for the three 2006 Xbox 360 titles *Big Bumpin'*, *Pocketbike Racer*
and *Sneak King*, built by static recompilation: each game's PowerPC code is translated to C++
ahead of time, with no CPU emulation at run time. One shared host runtime (`BKRuntime`) serves all
three titles, and one unified launcher builds any 1, 2 or all 3 of them from the owner's discs.

> **Bring your own copy. No game files are included.**
> This repository contains only the port's own code. Every game is built locally from the
> player's own legally obtained Xbox 360 disc and checked by SHA-256 first. Nothing from the games
> is downloaded or distributed. This project is not affiliated with or endorsed by the games'
> publishers or any restaurant brand; all icons and artwork here are original.

## Status

Phase 0 (tooling and extraction) is in progress. See [`docs/phase0.md`](docs/phase0.md) and
[`docs/recomp-status.md`](docs/recomp-status.md). The engineering specification is
[`CLAUDE.md`](CLAUDE.md).

## Layout

| Folder | What it holds |
| :--- | :--- |
| `runtime/` | Shared host runtime: kernel shims, GPU (D3D12 + Vulkan), RT, audio, input. Compiled once per title (`runtime/bk_runtime.cmake`) because each title has its own image layout. |
| `recomp/<game>/` | Per-title static library from XenonRecomp's output (`generated/`, git-ignored). |
| `patches/<game>/` | Per-title hooks, each quoting that title's own PowerPC code. `patches/blitzware_common/` holds host-side helpers only. |
| `tools/` | XenonRecomp / XenosRecomp forks (branch `bk-trilogy`), extraction and analysis scripts, per-title `config.toml` / `switch_tables.toml`, icon generator. |
| `launcher/` | Rust + Slint launcher and local builder (becomes the unified 3-title hub in Phase 7). |
| `source/` | The owner's extracted dumps, one folder per title (git-ignored). |

## Building

See CLAUDE.md §5. In short (Windows, from a VS x64 prompt with LLVM first on PATH):

```
python tools/fetch_sdks.py
powershell tools/recomp.ps1 -Game all
cmake -B build/main -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/main --parallel
```

Each title is built only when `-DBK_BUILD_<GAME>=ON` (the default) and its `recomp/<game>/generated`
exists. `-DBK_HOST_ONLY=ON` builds the shared runtime and its unit tests with no game data at all.

## Origin

The host runtime is carried over from the Condemned 2 port (`Sbreland18/Condemned2-port` at
`1f27781`) without its patches, generated code, docs, game-specific tool data or single-game launcher
manifest (CLAUDE.md §3).
