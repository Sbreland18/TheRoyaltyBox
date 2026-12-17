#pragma once

// The scene camera for the engine Big Bumpin' and Sneak King share (Video::SetSceneCamera;
// CLAUDE.md §8: upscalers, frame generation, motion vectors). patches/<game>/scene_camera.cpp
// hold each title's addresses, quoted instructions and hash gate; host-side code only here.
//
// What the engine does (both titles; the render block is one global, the offsets are the same):
// - The camera's view, D3D style (row vectors), is at block+288. The title's view setter builds
//   it from the camera's position and axes (block+0..+56) and marks the derived matrices dirty.
// - The projection in use is the matrix block+864 points to (block+800 or block+736): the
//   perspective with the viewport's scale and offset (block+896) folded in. block+352 is
//   view * that projection, computed lazily (the dirty bit) and what the shaders' c0-c3 are made
//   from: measured at 21:9 in a Big Bumpin' match, c0 and c3 of the arena's draws are columns 0
//   and 3 of view(+288) * *(+864).
// - block+192 / +196 (floats) are the size of the viewport being drawn: the screen for the
//   scene, 512x256, 256x128, 64x64, ... for the reflection, glow and luminance passes.
// - The view setter runs many times a frame (about 60 in a match): for the scene, its
//   reflections (a view turned about x), the glow passes and the shadow's light (another
//   projection), each with the viewport of its pass.
//
// So the scene camera is the view set while the viewport is the whole screen, with a perspective
// projection (_34 = 1, _44 = 0) and an unmirrored view (its 3x3 has determinant > 0). Each such
// call replaces the frame's camera; the renderer reads it at the frame's first scene draw.

#include <cstdint>

namespace BKPatches::EngineSceneCamera
{
struct CodeWords
{
    uint32_t address;
    uint32_t words[16];
    uint32_t count;
};

struct Title
{
    const char* name;         // for the log
    uint32_t block;           // the render block
    const CodeWords* expected; // the hash gate: compared once
    uint32_t expected_count;
};

// After the title's view setter ran: hands the camera to the renderer if it is the scene's.
void AfterViewSet(const Title& title);

// Photo Mode's free camera replaces the view the title set (AfterViewSet); at the start of each
// frame, before the title updates its camera, the title's own view goes back (its camera reads
// it). Called from the title's frame clock (patches/<game>/frame_rate.cpp).
void RestoreView();
} // namespace BKPatches::EngineSceneCamera
