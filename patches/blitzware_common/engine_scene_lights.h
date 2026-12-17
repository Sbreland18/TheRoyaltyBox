#pragma once

// The lights of the engine Big Bumpin' and Sneak King share, for ray tracing
// (Video::SetLightRegisterLayouts; docs/phase5-lights.md). patches/<game>/scene_lights.cpp
// hold each title's addresses, quoted instructions and register layouts; host-side code only.
//
// What the engine does (both titles): the world is lit from light maps and spherical-harmonics
// data; cars, characters and props are vertex-lit by the effect parameters cNoofLights (x
// directional, y point, z spot lights), dirLights (direction towards the light, colour: two
// registers each), pointLights (position w 1, colour, a third register: three each),
// spotLights and cAmbientLight. The effect setup functions look the parameters up by name
// (D3DX GetParameterByName, the effect's vtable +36) and keep the handles; their registers come
// from each shader's constant table: c9 / c10 / c14 / c20 in the level packages' shaders, c4 /
// c6 / c10 in the engine's own. Values are world space: the same light has the same values in
// every draw of a frame (measured in a Big Bumpin' match: 1 directional, 4 point lights).

#include "kernel_video.h"

#include <cstdint>
#include <vector>

namespace BKPatches::EngineSceneLights
{
struct CodeWords
{
    uint32_t address;
    uint32_t words[12];
    uint32_t count;
};
struct Text
{
    uint32_t address;
    const char* text; // compared with its terminating zero
};

struct Title
{
    const char* name;
    const CodeWords* code;
    uint32_t code_count;
    const Text* texts;
    uint32_t text_count;
    const Video::LightRegisterLayout* layouts;
    uint32_t layout_count;
    const Video::EmissiveSource* emissive; // may be null
    uint32_t emissive_count;
};

// From the title's effect setup hooks: checks the gate once and, if it passes, hands the layouts
// to the renderer.
void Register(const Title& title);
} // namespace BKPatches::EngineSceneLights
