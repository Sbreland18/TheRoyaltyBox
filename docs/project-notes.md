# Project notes

## Owner's PC toolchain (checked 2026-12-15)

* git 2.56.0; Python 3.14.7 (Microsoft Store alias); CMake 4.4.4; Ninja 1.13.2 (winget).
* LLVM 23.1.5 at `C:\Program Files\LLVM\bin` (clang-cl, lld-link), **not on PATH**: put it first on
  PATH after `vcvars64.bat`.
* VS Build Tools 2022 17.14: `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`.
* Windows SDK 10.0.26100.0. rustup 1.29.3 / cargo (the launcher's pinned toolchain is fetched by
  rustup on first build). GitHub CLI: not installed.
* Working copy: `C:\Users\sbrel\Documents\TheRoyaltyBox`. Disc images: `C:\Users\sbrel\Documents\The Royalty Box\Game ISOs\`.

## Fork remotes

* `tools/XenonRecomp`: `https://github.com/Sbreland18/XenonRecomp.git`, branch `bk-trilogy`.
* `tools/XenosRecomp`: `https://github.com/Sbreland18/XenosRecomp.git`, branch `bk-trilogy`.

## Windows host-only build (2026-12-15, dev PC)

* `python tools/fetch_sdks.py`: 29 of 29 SDKs and source trees in place, no hash mismatches
  (about 895 MB, all git-ignored under `runtime/thirdparty/`).
* `cmake -B build\host -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBK_HOST_ONLY=ON` with clang-cl 23.1.5: every optional SDK
  detected (XeSS, DirectStorage, Anti-Lag 2, Streamline, NRC, LibNTC + CUDA 13.3.1, Vulkan, NRD).
  Build 628/628 steps, 0 warnings. `ctest`: 13/13 passed.
