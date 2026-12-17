# Phase 5 groundwork: the games' lights (2026-12-17)

This is a survey for the ray-tracing work. No ray-tracing pass uses these lights yet.

I took the light counts from one traced in-game frame per game: a Big Bumpin' match, Sneak
King's first level, and a Pocketbike Racer race. For each frame I logged the light constants of
every draw with temporary code, which has since been removed. The register numbers come from
each game's own shader constant tables: in the executable for the engine's built-in shaders, and
in the level packages for the level shaders.

## None of the three games sets the port's light list yet

`Video::AddSceneLight` is never called by any of these games. `--rt-view lights` therefore shows
no lights. Each game needs a light patch, built on what is below.

## Big Bumpin' and Sneak King (one engine)

* **Baked lighting:**
  * The level shaders sample a `lightMap`: 58 of the 185 shaders in Big Bumpin's level packages
    do.
  * Two more Big Bumpin' level shaders use a `lightCubeTexture`, and two use a
    `diffuseLightingMap`.
  * The executable also holds spherical-harmonics light sources
    (`DefaultSHLightSource*` …) and a light matrix (`CFWorldNodeLightMatrix`,
    `bdGetLightMatrixElement`).
  * The static world is therefore lit from baked data.
* **Dynamic lights:** vertex lighting for the cars, characters and props. The constants are:
  * `cNoofLights`, which holds the light counts (directional, point, spot);
  * `dirLights` (2 registers per light);
  * `pointLights` and `spotLights` (3 registers per light);
  * `cAmbientLight`.

  At most 2 lights of each type light one draw. The registers are c9 and then c10 / c14 / c20
  in the level shaders, and c4 to c10 / c188 in the engine's own.
* **The effect parameters are looked up by name** in `sub_824985E8` / `sub_824987A8`
  (Big Bumpin') with the D3DX effect's GetParameterByName. The handles are kept at +28
  (`dirLights`), +32 (`pointLights`), +36 (`spotLights`) and +40 (`cNoofLights`).
* **Big Bumpin' match (The Deep), one frame:**
  * 479 draws use the dynamic-light shader.
  * Each of them has 1 directional light and 2 point lights; none has a spot light.
  * 1 directional light: direction (0.11, 0.23, -0.97), colour (0.95, 0.94, 0.91).
  * 4 point lights over the arena, three at height 400 and one at 1565. Their colours range
    from 0.2 to 0.57, and the third register is 0.
* **Sneak King, first level, one frame:**
  * 75 draws use the level's dynamic-light shader, with 1 directional light each (the sun):
    direction (-0.57, 0.60, 0.56), colour (1.0, 0.75, 0.61).
  * No point or spot lights in this frame. The level package has one such shader, which allows
    up to 2 directional, 1 point and 2 spot lights.
  * Other shaders have `cBasinMin/MaxLighting` and `cLightDirection`.
* **A global light list that was empty in play:** `sub_8251DFA0` (Big Bumpin') and
  `sub_824EDCC8` (Sneak King) read a circular list at 0x826770A0 / 0x825D5CE0. Its entries have
  type 1 = directional, 2 = point and 3 = spot, with the vector at +48 or +64. The list was empty
  in every frame of the match and the level, so the per-object lights come from elsewhere. A
  patch should read the draw constants above, or find their writer.

## Pocketbike Racer

* **Shaders:** the shaders are built at run time from HLSL text. `sub_821E74A8` writes the
  registers:
  * `global_ambient` c11;
  * `light0..3_colour` / `_pos` / `_attenuation` c22-c33 (vertex shader).

  So up to 4 lights per draw. The levels also have light maps (`lightmap : TEXCOORD2`,
  `light_texture` s2).
* **Light types:** `sub_82112BE8` makes a light, with r3 = 6 DirLight, 7 / 10 PointLight,
  8 SpotLight or 9 FlareLight. The level lumps name the same types
  (`BZ_LUMP_TYPE_DIRLIGHT` / `POINTLIGHT` / `SPOTLIGHT` / `FLARELIGHT` / `AMBIENTLIGHT`).
  `sub_82112BE8` was not called on the route to the race, so the race's lights are made some
  other way.
* **Race, one frame:** 3,812 draws, each with 3 directional lights (w = 0) in the same orange
  colour (0.38, 0.22, 0.13). Their directions are (0.7, -0.7, -0.3), (0.3, 0, -0.9) and
  (0.9, 0, 0.3). The attenuation register holds a per-object value (9.7-11.9 in w). No point
  lights were active in that frame; street lights and headlights did not show up as lights.

## Next

* **Per game:** hand the frame's lights to `Video::AddSceneLight`, with their positions in world
  space:
  * Big Bumpin' and Sneak King: from the dynamic-light constants, or from their writer.
  * Pocketbike Racer: from c22-c33.
* **Find the emitters that are not lights,** such as Big Bumpin's arena light rigs and Pocketbike
  Racer's street lights and headlights. They are probably baked into the light maps or drawn as
  emissive geometry, and are candidates for emissive materials (`MaterialOverrides`).
