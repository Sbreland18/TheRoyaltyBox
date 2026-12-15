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
