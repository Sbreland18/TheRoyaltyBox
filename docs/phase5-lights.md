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

## Round 56: the lights, emitters and geometry for ray tracing

### Lights (`patches/<game>/scene_lights.cpp`)

Each title says where its draws keep their lights (`Video::SetLightRegisterLayouts`). The patch
hooks the code that sets the lights up and checks a hash gate of quoted instructions (and, for
Big Bumpin' and Sneak King, the parameter names) once.

With ray tracing on, the command processor reads each scene-camera draw's vertex constants
(`CollectRegisterLights`) and checks them:

* counts are whole and within the slots;
* directions are unit length with w 0;
* positions have w 1;
* colours are 0 to 16.

It merges the same light across draws (directions within 0.03 rad, positions within 1 unit;
the brightest colour stays) and adds the frame's lights at its end (`Video::AddSceneLight`).

* **Big Bumpin' and Sneak King** (`blitzware_common/engine_scene_lights.*`):
  * There are two layouts:
    * the level packages' shaders: `cNoofLights` c9, `dirLights` c10, `pointLights` c14
      (Sneak King: c12);
    * the executable's: c4 / c6 / c10.
  * `dirLights` points at the light. The point lights carry no radius; the patch gives them
    2500 units (Big Bumpin') or 1000 (Sneak King).
  * Spot slots are not read: no draw had one, and their layout is not known.
* **Pocketbike Racer:**
  * light0-3 are at c22-c33. A zero colour means an unused slot; w 0 is directional, giving
    the direction the light travels.
  * The lights are in the object's space: the generated shaders take `dot(light_pos,
    -unpacked_normal)`. Each slot goes to world space through `model_screen_matrix` (c4-c7)
    and the inverse of the scene camera's `world_to_clip`. Draws whose result is not affine
    are skipped (another camera's).
  * A merged light that fewer than a tenth of the most-seen light's draws had is dropped.
    Some draws are drawn through another camera, and they give the three lights turned.
  * The point slots (w 1) are not taken. The only ones are on a few draws near the start line,
    in the sun's colour, a few units from the world origin: not lamps.

Measured (`--rt-view lights`, the RT light log, 21:9):

| Title | Scene | Lights each frame |
|---|---|---|
| Big Bumpin' | match (The Deep) | 1 directional (to the light (0.11, 0.23, -0.97), colour (0.95, 0.95, 0.91)) and 4 point lights at y 400-1565 |
| Sneak King | first level | 1 directional: the sun, travelling (0.57, -0.60, -0.56), colour (1.0, 0.75, 0.61). The engine's own vertex-lit shader has it at half that colour; it is merged into one |
| Pocketbike Racer | race | 3 directional, colour (0.38, 0.22, 0.13), travelling (0.65, -0.70, -0.30), (0.35, -0.02, -0.94), (0.94, -0.02, 0.35) |

The lights debug view now shades directional lights. Their shadow ray stops at a quarter of the
far plane, because Big Bumpin's and Sneak King's sky domes are depth-writing draws in the scene
structures. A shadowed surface keeps a quarter of the light. In Sneak King's first level and
Big Bumpin's arena the sun's ray is still blocked everywhere within that reach, by the dome,
the canopy or the arena roof (not yet told apart), so the lights view shows them at that
quarter. Pocketbike Racer's race is lit and shadowed. The ray-traced shadow, GI and ReSTIR passes still skip
directional lights ("directional: not yet").

### Emitters

`Video::SetEmissiveSources` names either a vertex register or a pixel-shader constant. With ray
tracing on, each captured draw takes its emitted light from it, unless a material override sets
`Emissive`.

* **Big Bumpin':**
  * The packages' "radiant emittance" materials use a float4 `cRadiantEmittance` (c4 or c8 by
    shader) and a `radiantEmittanceMap`. Examples: `ma_radiantemittance_glow`,
    `ma_lightmapspecularradiantemittance_lightbox` / `_stallhighbloom`,
    `ma_specularnormalsradiantemittance_metalwithlightspuckonly`,
    `ma_skinnedspecularradiantemittance_rides...`, `ma_alpharadiantemittance_stars` / `_moon`.
  * The renderer indexes the D3D shader containers in `Packages\` by microcode hash, once in
    the background (149 pixel containers, 9 with the constant). It reads the constant from the
    pixel constants.
  * The container is not next to the microcode IM_LOAD reads.
  * Match: 1 emissive draw a frame.
* **Pocketbike Racer:**
  * The generated vertex shaders start from `material_emissive` c15
    (`total_diffuse = material_emissive`).
  * A third of a race's draws have one, nearly all grey (0.13-0.5, w 0.5): the materials' own
    ambient. Only a full one (brightest channel at least 0.95) is taken: 4-8 draws a frame.
    Which objects these are was not identified.
* **Sneak King:** none found. The executable names `cRadiantEmittance`, but no shader
  (executable or packages) declares it.
* **Arena rigs, street lights, headlights and lamps:** not marked. They have no emissive term
  of their own; they are in the light maps or the lit textures. Texture identities
  (`--dump-textures` and a `<identity>.ini`) are the way to mark them.

### Geometry

* The per-frame BLAS (opaque and alpha-tested) and the static cache run with ray tracing on.
  The RT log now gives the TLAS's instances by mask (1 opaque, 2 alpha-tested, 4 cached) and
  the cache's candidates per frame.
* **Big Bumpin':**
  * 86 draws: 19 are their mesh's only draw, and only 1 stays still for 30 frames. The bumper
    cars move, and bob by about 0.9 units.
  * The arena is drawn as repeated shared meshes, which the cache does not keep.
  * 0-1 cached instances a frame.
* **Sneak King:**
  * Every draw has alpha test on (RB_COLORCONTROL), and the cache keeps opaque draws only, so
    nothing is cached.
  * All its geometry is in the alpha-tested BLAS.
* **Pocketbike Racer:** up to 5 cached chunks in a race.
* **Note:** every BLAS geometry is built opaque (`RayGeometry::opaque` is never cleared). Alpha
  only comes in through opacity micromaps where the device has them.

## Round 57: the sun in the ray-traced passes

### What blocked the sun

* A new view, `--rt-view sun`, traces each pixel's ray to the frame's first directional light:
  * lit surfaces are grey (0.3 + 0.7 n.l);
  * blocked ones take the colour of the draw that blocks them (dimmed with distance);
  * surfaces facing away are dark blue.
* In Big Bumpin' and Sneak King the sky dome blocked the sun everywhere. Sneak King's dome
  reaches about 20,000 units from the eye on every side; its terrain and forest reach about
  4,400 at most. The ray origin and bias (0.05 along the normal) were not at fault.
* **Sky rule** (RtScene::UpdateStaticCache): from each draw's world bounds, a draw that
  surrounds the eye (its bounds hold it on all sides and above) is the dome when its smallest
  reach is over 2% of the far plane and over twice the next such draw's. The far plane now
  comes from both roots of the inverted projection (RtScene::FarPlane).
  * The dome is left out of the frame's BLAS ("1 sky left out" in the RT log).
  * Big Bumpin' match: 86 of 87 draws in (far plane 25,001). Sneak King first level: 107 draws.
  * Pocketbike Racer: no dome found (far plane 2,249); its sky is not around the eye.
* With the dome out, Big Bumpin's arena floor is lit, with shadows from its walls and cars.
  Sneak King's ground is lit, with shadows from the trees and characters.

### Directional lights in shadows, GI and ReSTIR

* **Shadows (RtShadows, hard and SIGMA soft):** these titles have no light passes or shadow
  volumes for the traced shadows to replace. Their sun is in each vertex's colour. So for titles
  with register light layouts (patches/<game>/scene_lights.cpp), CommandProcessor::RtSunDraw
  runs once a tile's base pass is drawn, like the occlusion pass:
  * It traces the frame's first directional light through TraceShadows (the last frame's lights
    stand in until this frame's are collected).
  * Where the sun is blocked it scales the colour by 1 - 0.55. That share of a lit surface's
    light is an estimate, because the constants do not separate the sun from the ambient.
  * Surfaces facing away from the sun are left as they are.
* TraceShadows takes a directional light as a point 10^6 units back along its direction, with
  w = -1 marking it. The shaders skip surfaces facing away. The SIGMA light radius is the sun's
  angular radius (0.27 degrees) at that distance.
* **GI, ReSTIR GI and the radiance cache:** LightAt (kGiShader) now gives a directional light its
  n.l, with its shadow ray toward the sun.

### Ray-traced passes against raster, 21:9 (1696x720), RTX 5090

| Game | Raster | RtShadows hard | + SIGMA soft | All passes (NRD) | All + DLSS RR (Quality) |
|---|---|---|---|---|---|
| Big Bumpin' match | 102.5 fps, GPU 1.12 ms | 121.2, 2.05 ms | 111.7, 2.14 ms | 107.5, 2.64 ms | 107.8, 3.61 ms |
| Sneak King first level | 171.4, 0.34 ms | 146.1, 1.24 ms | 143.9, 1.35 ms | 137.0, 1.81 ms | 137.6, 2.83 ms |
| Pocketbike Racer race | 71.9, 0.58 ms | 63.9, 1.38 ms | 60.3, 1.47 ms | 62.4, 1.76 ms | 60.1, 2.69 ms |

"All passes" is RtShadows, RtAo, RtReflections and RtGi (ReSTIR, NRD ReBLUR and SIGMA). Each fps
figure is the game's last 10-second log line, which follows the game's own pacing. The GPU time is
the RT cost. The DLSS RR runs render at 1131x480.

* Pocketbike Racer's race is at night. Its first directional light is the moon, so the 0.55
  share is too strong there; a per-title share is a follow-up.
* Sneak King's forest puts much of the ground in canopy shadow, so the level is darker with
  shadows on than in raster.

### Static cache

* **Opaque alpha-tested draws:** a texture's top level is checked at upload for alpha 1
  everywhere (8_8_8_8, DXT1 without its transparent index, DXT2/3, DXT4/5). An alpha-tested draw
  with such a texture is taken as opaque. The scene capture log counts them ("N alpha-tested
  with an opaque texture"): 88 of 107 draws in Sneak King and 59 of 86 in Big Bumpin'.
* **Shared meshes:** each draw has a cache key, its identity plus, for a mesh drawn more than
  once in a frame, its order among those draws. Each placement is tracked and kept on its own.
  If the order changes, the bounds no longer match and the placement is dropped as moved, then
  kept again once it is still.
* The log now gives the hit rate: the frame's opaque draws that are in the cache.

| Game | Before | Now |
|---|---|---|
| Big Bumpin' match | 0-1 kept | 17 kept in 6 chunks (20% of opaque draws) |
| Sneak King first level | 0 (every draw alpha-tested) | 175 kept in 37 chunks; 46-71 of the frame's 88-98 (52-72%) |
| Pocketbike Racer race | 5 chunks | 63 kept in 5 chunks (9%), still rising after 10 s |

## Round 58: sun strength, path tracing, DXR 1.2, settings

### Sun shadow strength

* The share of a lit surface's light that the sun's shadow takes away is now measured from the
  game's own constants. A layout can name its ambient register
  (`LightRegisterLayout::ambient_register`). On each draw that has it, the sun's share is its
  first directional light's luminance against all the draw's lights plus the ambient. The
  share is smoothed over frames and capped at 80%.
  * Sneak King: cAmbientLight c5 in the executable's shaders: **50%**.
  * Big Bumpin': the same register; few of its draws carry it, so one frame's mean ranged from
    25% to 96% before smoothing.
  * Pocketbike Racer: global_ambient c11. The night race's moon is **25%**.
  * Without a measurement: the title's `Video::SetSunShareDefault`, else 55%.
* graphics.ini `RtSunShadowStrength` (auto, or 10-100 percent) overrides the measured value. A
  PC Settings row ("Sun shadow strength": Automatic, 25, 50, 75, 100%) is on the Ray Tracing
  page, greyed while Shadows is off.
* **The sun now uses hard shadows.** With soft shadows on, SIGMA's output left the sun's shadow
  out in Sneak King: no visible change even at 100%. The hard pass at 100% shows the trees' and
  the King's shadows, and NRD's directional-light penumbra encoding did not change the SIGMA
  result. Sneak King draws its frame in bands of 160 rows, a likely place to look. At these
  scenes' distances the sun's 0.27-degree disc gives a penumbra of a few units.
* **Sneak King against raster:** the 3D area's mean luminance is 0.205 in both. The brightest
  30% of pixels are 0.292 in raster and 0.296 with shadows. So the level is not darker overall;
  shadows move light, not the level's exposure. (At 100% strength in a hard-shadow test the
  mean dropped to 0.116.)

### ReSTIR GI and path tracing, 21:9 (1696x720), RTX 5090

GPU ms is the game's last 10-second log line. All runs have RtShadows, RtAo, RtReflections,
RtGi and RtRestir on, with NRD.

| Game | ReSTIR GI (NRD) | Path tracing, 1 bounce | 4 bounces | 4 bounces + DLSS RR (Quality) |
|---|---|---|---|---|
| Big Bumpin' match | 2.44 ms | 2.48 ms | 2.48 ms | 3.38 ms |
| Sneak King first level | 2.12 ms | 2.38 ms | 2.38 ms | 3.39 ms |
| Pocketbike Racer race | 1.77 ms | 1.78 ms | 1.82 ms | 2.63 ms |

* Four bounces cost about the same as one. These scenes are open (an arena, a forest, a car
  park), so most paths leave the scene after their first bounce.

### DXR 1.2 on the RTX 5090

Mean GPU ms over each run's last 8 seconds (`--frame-log`), all passes on as above:

| Game | Neither | SER | Opacity micromaps | Both |
|---|---|---|---|---|
| Big Bumpin' | 2.44 | 2.45 | 2.55 | 2.57 |
| Sneak King | 2.12 | 2.25 | 2.27 | 2.44 |
| Pocketbike Racer | 1.77 | 1.85 | 1.87 | 1.88 |

* **SER** (the ReSTIR sample pass): 0.01-0.13 ms slower. It stays off by default.
* **Opacity micromaps:** the array holds whole-triangle states only. Of Sneak King's 23,552
  alpha-tested triangles, 114 are opaque, 615 transparent and 22,823 "unknown" (the any-hit
  shader still tests them), so the foliage gains nothing and the build costs 0.1-0.15 ms.
  Subdivided micromaps (per-texel states from the alpha textures) are what would help.

### PC Settings rows

* Every graphics.ini key now has a PC Settings row except `DamageBlur` (read and ignored, from
  earlier builds) and `Reflex` (another name for LowLatency).
* New rows:
  * Sun shadow strength (above).
  * Element masks (`MaskBuffers`), greyed unless Frame generation or DLSS 5 is on.
* New greying:
  * Shader Execution Reordering needs Global illumination or Path tracing on.
  * Opacity micromaps needs a ray-traced effect on.
* These come on top of the capability greying (no DXR 1.2, Vulkan, vendor).

## Round 59: the sun's soft shadows

### What the probes showed

Round 58 switched the sun to hard shadows because Sneak King showed no soft sun shadow. Each
probe this round was a temporary edit, since reverted. They ran at 100% sun strength in Sneak
King's first level, with its 160-row bands:

* **The composite works.** Forcing "blocked" into SIGMA's input for the left part of each band
  darkened exactly that part, through SIGMA, the light's history and the apply pass.
* **The trace matches the hard one.** The apply pass read SIGMA's raw input instead of its
  output, with a sun disc of radius 0. It showed the same result as the hard pass. Taking out
  the facing test (surfaces facing away from the sun) changed nothing either.
* **Where the scene has shadows, soft shows them.** The same scripted route ends either by
  the lumber cabin or at the forest gate. By the cabin, trunk and building shadows show with
  SIGMA as they do hard. Big Bumpin' and
  Pocketbike Racer show their sun shadows too.
* **Still open:** at the forest gate, round 58's hard run showed
  dappled canopy shadows that the soft runs there do not. I did not find the reason this round.

The sun pass asks for soft shadows again when `RtSoftShadows` is on (f4f0c58).

### Cost, 21:9 (1696x720), RTX 5090

Shadows on, sun strength automatic, GPU ms a frame over each run:

| Game | Hard | Soft (SIGMA) |
|---|---|---|
| Big Bumpin' | 1.96 | 2.04 |
| Sneak King | 1.60 | 1.82 |
| Pocketbike Racer | 1.37 | 1.47 |

## Round 60: the canopy at the forest gate

* **Soft, hard and raster are the same there.** One scripted route, Sneak King's first level,
  ending at the gate, shot at 64 s, 21:9, sun strength 100%. The ground, wall and treetops
  have the same mean brightness to 0.1 of 255 with soft shadows, hard shadows and no
  ray-traced shadows. The difference image shows only the King's pose and a plant.
* **The ray-traced scene has nothing between the gate and the sun.** `--rt-view sun` shows
  the ground lit everywhere, though it treats alpha-tested geometry as solid there.
  `--rt-view draws` shows the trunks and the gate, but no canopy over the ground.
  * The canopy above the gate is off-screen from this camera. The frame never draws it, so
    the scene capture does not have it.
  * The static cache did not keep it either.
* **So it is not the soft trace.** Round 59's comparison put this soft run against round 58's
  hard run, which was a different run with a different view.
* **What would fix it:** keep shadow casters that are off-screen, for example the static cache
  keeping alpha-tested foliage (it keeps opaque draws only), or a capture wider than the view.

## Round 61: off-screen shadow casters, scoped

Not built this round. The static cache keeps opaque draws only; Sneak King's canopy is truly
alpha-tested, so keeping it is more than a change of filter.

* **Draw counts** in Sneak King's first level, per frame:
  * 112-237 draws in all;
  * 93-218 of them alpha-tested with an opaque texture (already kept as opaque);
  * about 19 truly alpha-tested (the foliage).
* **Why the cache cannot keep foliage as it is:**
  * A shadow ray's alpha test (`Occluder`) finds the hit draw's UVs and texture through the
    hit table. The table indexes the frame's own vertex buffer (`g_Vertices`), so a kept
    chunk's vertices cannot be sampled.
  * A kept chunk with no alpha test would shadow its leaf cards as solid quads.
* **What it needs:**
  1. Alpha-tested chunks:
     * their own BLAS, non-opaque, mask 2, built once like the opaque chunks;
     * their vertices kept with their UVs (the captured format already holds TEXCOORD0);
     * their draws' texture and sampler indices.
  2. A second vertex buffer and a small table for those chunks in the shadow shaders.
     `Prim()` and `FindDraw()` read from it when an instance ID marks a kept chunk (a high bit
     in the geometry table).
  3. Keeping a draw's texture alive while its chunk is kept (or dropping the chunk when the
     texture cache frees it), so a reused bindless index is never sampled.
  4. A bound: only alpha-tested draws whose bounds lie within a few hundred units of the eye,
     at most about 64 draws (a few MB at Sneak King's sizes), oldest first out.
* **Expected cost:** a BLAS build per new kept chunk, as the opaque cache, and one more any-hit
  path in the shadow traces. Measure it on the gate's route against round 60's soft run.

## Round 62: off-screen foliage casters, built

`RtOffscreenFoliage` (graphics.ini, default `off`, in no preset; PC Settings > Graphics
"Off-screen foliage", greyed without a ray-traced effect or without the static geometry cache).

* **What it keeps** (runtime/rt/rt_scene.cpp, `UpdateKeptCasters`): draws that are alpha-tested
  and textured, stable, not sky, within 6000 units of the eye; at most 64 casters, 24 MB and 4
  new ones a frame; dropped past 1.5x the range, then farthest first.
* **Each kept caster has:**
  * its own vertex buffer and non-opaque BLAS (mask 2);
  * a 256x256 R8 copy of its texture's alpha (a compute pass at the mip nearest 256), sampled
    through the bindless table with swizzle (1,1,1,a), so the texture cache may free the original.
* **How shadow rays read it:** each frame its vertices are appended after the frame's own in the
  capture buffer, and its hit-table entry points at them. The shadow shaders are unchanged: the
  alpha test reads the kept UVs and the kept alpha.
* **Measured at the forest gate** (D3D12, RTX 5090, hard shadows, 3440x1440):
  * 8 to 18 casters kept, 3,300 to 23,500 triangles, 0.7 to 3.3 MB (vertices and alpha;
    their BLAS besides);
  * GPU 1.63 / 1.35 ms a frame on vs 1.61 / 1.33 ms off (about +0.02 ms); 140 vs 144 fps.
  * Vulkan: the same counts (9 to 11 casters, 1.2 to 1.8 MB) and no errors. On the walk to the
    gate the log once had "4 not drawn this frame": the kept copies stood in for those 4.
* **What it changes at the gate: nothing visible yet.**
  * `--rt-view sun` and the lit image match with the setting on and off, also with Photo Mode
    looking up into the canopy and back down at the bush's shadow.
  * The log shows why: "0 not drawn this frame". Sneak King still draws every kept caster
    there, so the frame's own draws already cast those shadows.
  * The gate's ground shadows come from the bush and the trunks; the leaf cards over the gate
    are on screen whenever their shadow is.
  * Where the game does cull a caster (far behind the camera, or turned away), the kept copy
    stands in. That case still needs a route that shows it.

## Next

* **Off-screen foliage:** find a Sneak King view where the game culls a canopy draw while its shadow
  is on screen, and compare on vs off there.
* **Spot lights** in Big Bumpin' and Sneak King: find a scene that has one.
