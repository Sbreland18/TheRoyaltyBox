cmake_minimum_required(VERSION 3.25)

project(BKTrilogyRecomp LANGUAGES C CXX)

# The titles: id | CMake name | window title | disc (source/<disc>/) | xex stem. Each one is built
# only when enabled and its recompiled code exists (recomp/<id>/generated), so owners of 1, 2 or
# 3 discs build what they own. Big Bumpin' and Pocketbike Racer each carry a second executable,
# CharacterTool.xex (the Create Character menu starts it with XamLoaderLaunchTitle and it
# launches default.xex again): it is recompiled as its own target on its disc's switch
# (BK_BUILD_BIGBUMPIN / BK_BUILD_POCKETBIKERACER).
set(BK_TITLES
    "bigbumpin|BigBumpin|Big Bumpin'|bigbumpin|default"
    "bigbumpin_chartool|BigBumpinCharacterTool|Big Bumpin' Create Character|bigbumpin|CharacterTool"
    "pocketbikeracer|PocketbikeRacer|Pocketbike Racer|pocketbikeracer|default"
    "pocketbikeracer_chartool|PocketbikeRacerCharacterTool|Pocketbike Racer Create Character|pocketbikeracer|CharacterTool"
    "sneakking|SneakKing|Sneak King|sneakking|default")
option(BK_BUILD_BIGBUMPIN "Build Big Bumpin' (needs recomp/bigbumpin/generated)" ON)
option(BK_BUILD_POCKETBIKERACER "Build Pocketbike Racer (needs recomp/pocketbikeracer/generated)" ON)
option(BK_BUILD_SNEAKKING "Build Sneak King (needs recomp/sneakking/generated)" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(WARNING "This project is developed with clang; other compilers are untested.")
endif()

option(BK_BUILD_TOOLS "Build XenonRecomp / XenonAnalyse from tools/XenonRecomp" OFF)
# D3D12 is Windows-only; Vulkan is the backend elsewhere (Linux, Steam Deck; Phase 6). The
# Vulkan backend is always built (with its headers fetched by tools/fetch_sdks.py; without them
# only its entry point, which says so).
if(WIN32)
    set(BK_D3D12_DEFAULT ON)
else()
    set(BK_D3D12_DEFAULT OFF)
endif()
option(BK_RHI_D3D12 "Build the D3D12 RHI backend (primary, Windows)" ${BK_D3D12_DEFAULT})
if(BK_RHI_D3D12 AND NOT WIN32)
    message(FATAL_ERROR "BK_RHI_D3D12 needs Windows: configure with -DBK_RHI_D3D12=OFF")
endif()
# Host-only: the runtime libraries, the renderer and the unit tests without the recompiled game
# code (recomp/generated is local, translated game code, never committed). On when that code is
# not there; can be forced on to check the path where it is.
option(BK_HOST_ONLY "Build without the recompiled game code (runtime libraries and unit tests only)" OFF)
# Where the local game data and the recompiled code are (never committed). The defaults are the
# repository's own git-ignored folders; the launcher (Phase 7) points them at its build folder.
set(BK_SOURCE_ROOT "${PROJECT_SOURCE_DIR}/source" CACHE PATH
    "Local game data: <game>/default_unpacked.xex and <game>/game/ (never committed)")
set(BK_RECOMP_ROOT "${PROJECT_SOURCE_DIR}/recomp" CACHE PATH
    "Parent of each title's XenonRecomp output, <game>/generated/ (never committed)")

if(BK_BUILD_TOOLS)
    add_subdirectory(tools/XenonRecomp)
endif()

enable_testing()

# Recompiled game code (recomp/<game>/generated, local only) -> <Name>RecompLib static libraries
if(NOT BK_HOST_ONLY)
    add_subdirectory(recomp)
endif()

# Shared runtime (one instance per title, see runtime/CMakeLists.txt).
add_subdirectory(runtime)
