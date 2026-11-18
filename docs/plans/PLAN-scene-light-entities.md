# PLAN-scene-light-entities: suits and props take the map's sun or moon light

Status: ready
Pair: normal
Requires: nothing unmerged (`PLAN-sky-light-keys` and `PLAN-scene-light-authored` are on `main`). Independent of `PLAN-sky-light-maps` (data only).
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-30 of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 24)
Concept sources: none (render-only; no guidance row describes lighting)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A suit, a turret, a flag pole or a piece of debris is lit like the ground it stands on: from the map's sun or moon, in its colour and at its levels.
Today entities keep a fixed light direction and day brightness, so under a moon they glow against dark terrain and on a sun map their bright side points away from the sun.
Effects, markers and signs keep today's brightness: they are what a player reads at night.

## Scope

- In:
  - `entity.frag` reads the frame's scene light: the direction for every draw, key and ambient colour for draws that opt in.
  - Opting in: every suit-owned draw in all three suit models, debris, deployable models, flag poles, flag stands, tutorial course props.
  - The highlight of an opted-in draw takes the key colour.
  - `entityLitColor` states the new formula.
  - Two close shots in the scene-light script.
- Out (non-goals and follow-ups):
  - Not opted in, drawn as today apart from the light direction: projectiles, explosions, beams, tracers, trails, shield and overcharge shells, the flag patch, course markers and glows, signs, spawn zones, the ghost shell, the mesh-inspection views, and every draw this plan does not name.
  - Re-tuning `k_suit_lighting` under strong suns (runway VF-01), local lights on entities (`PLAN-local-lights-entities`), sun shadows, the contact shadow, map values (ISSUE 26-11-18-14 and `PLAN-sky-light-maps`).
  - No change to terrain, structure or star shaders, to any manifest, to the 2D backend.

## Current state

Read at `5e4768b`.

- `shaders/entity.frag`: no uniform block; the draw's data is record `v_instance` of the storage buffer (`EntityFragBlock`, `render/entity_shader_uniforms.hpp` `EntityFragUniforms`, 176 bytes). `const vec3 k_light_dir = vec3(0.4, 0.5, 0.75)` is used in three places: the milk shell's gloss, the glass orb's shade and gloss, and the lit term (`lambert`, the highlight's half vector). Its header comment says it shares `terrain.frag`'s `k_light_dir`, which no longer exists.
- The lit term: `exposed = color.rgb * (ambient + u.light.z * lambert) * u.exposure.x`, the soft cap by `u.exposure.y`, `lit = min(exposed + highlight, vec3(1.0))`. `u.exposure.z` and `.w` are written as 0 (`setFragLighting`).
- `render/entity_shader_uniforms.hpp`: `EntityLighting {ambient_ground, ambient_sky, diffuse, shininess, tone_specular[4], exposure = 1, white = 0}`; `k_flat_entity_lighting`, `k_unlit_entity_lighting`, `k_suit_lighting`; `setFragLighting`. `render/mesh_view_uniforms.hpp` has `k_clay_entity_lighting`.
- `render/entity_lighting.hpp`: `entityLitColor(lighting, color, tone, normal, light_dir, view_dir)` is the written definition of the lit term.
- `render/entity_renderer.cpp`: the fragment shader is created with 0 uniform and 1 storage buffer (line 328); `begin()` resets the lighting to flat; each draw records `m_lighting` (lines 521, 967; the outline and ghost shell take `k_unlit_entity_lighting`, lines 677, 692); `render(cmd, pass)` binds up to six pipelines through its `bind_pipeline` lambda and pushes no fragment uniform.
- `render/spawn_zone_renderer.cpp` creates the same fragment shader (line 204, 0 uniform buffers), draws with `k_unlit_entity_lighting` (line 47) through its own `bind_pipeline` lambda.
- `renderer3d_impl.cpp`: `drawWorld` computes `render::SceneLight const scene_light = render::sceneLight(*m_map, map_select)` (line 1529) and passes it to terrain and structures; the scene callback calls `m_spawn_zones->render(cmd, pass)` and `m_entity->render(cmd, pass)`. `beginSuitLighting(model)` sets `k_suit_lighting` for `k_mesh` only; `endSuitLighting()` sets flat. `updateDebris` brackets `addDebris` with the two. `setLighting` is called nowhere else except `drawSigns` (unlit, then flat).
- In the `render.deployables_flags` phase, under the flat default: `render::addDeployableModel` then the deployable's shield shell; the flag stands' two cylinders; per flag `addRigidMesh` (pole and T-bar) then the glowing patch box; course markers; `render::addCourseProp`; course glows; `drawSigns`.
- `render/scene_light.hpp`: `SceneLight {direction, key, ambient}`, `k_neutral_scene_light`; `sceneLight` returns the neutral light in overview and with a sky colour.
- SDL 3.4.14, Vulkan (`src/gpu/vulkan/SDL_gpu_vulkan.c`): pushed fragment uniform data belongs to the command buffer's slot and stays until the next push to that slot; binding a pipeline does not clear it. Terrain, structure, skybox and bounds grid each push their own slot 0.
- Shaders are GLSL plus checked-in `.spv` (`tools/shaders/recompile.sh`, `--check`).
- `entity_shader_uniforms_test.cc` `WritesExposureAndWhiteAndZeroesTheRestOfExposure` expects `exposure[2] == 0` after `setFragLighting(u, k_suit_lighting)`.

## Design

Module `render` only, render thread. No sim, wire, map or config change. No new target.
New target edges, each needing its line in `scripts/dependency_rules.txt`: `render:entity_renderer -> render:scene_light`, `render:spawn_zone_renderer -> render:scene_light`.

### The rule

- The frame's scene light reaches `entity.frag` as a fragment uniform block at slot 0.
- Its direction replaces `k_light_dir` for every fragment (milk shell and glass orb included; they take nothing else from it).
- A draw is scene-lit when its `EntityLighting::scene_lit` is true, written as `exposure.z` 1 (0 otherwise). With `s = exposure.z`:
  - `key = mix((1, 1, 1), scene key, s)`, `fill = mix((1, 1, 1), scene ambient, s)`;
  - `exposed = color * (ambient * fill + diffuse * lambert * key) * exposure`, then the soft cap as today;
  - `lit = min(exposed + highlight * key, 1)`.
- So a draw that is not scene-lit, and any draw under the neutral light, has today's formula; only the direction can differ.
- The final `min` keeps a lit colour at or under 1 whatever the authored levels; with a key above 1 the suit lighting's soft cap no longer guarantees it alone.

### Who is scene-lit

| Draws | Lighting set |
|---|---|
| Suit-owned draws, `k_mesh` | `k_suit_lighting` (now `scene_lit`) |
| Suit-owned draws, `k_body` and `k_capsule`; debris in those models | new `k_lit_entity_lighting` (flat numbers, `scene_lit`) |
| `addDeployableModel`, flag stand cylinders, the flag's `addRigidMesh`, `addCourseProp` | `k_lit_entity_lighting`, set before and reset to flat after each |
| Everything else | unchanged (`k_flat_entity_lighting`, `k_unlit_entity_lighting`, `k_clay_entity_lighting`: not `scene_lit`) |

`beginSuitLighting(model)` sets `k_suit_lighting` for `k_mesh` and `k_lit_entity_lighting` otherwise. A new private helper `beginPropLighting()` sets `k_lit_entity_lighting`; `endSuitLighting()` ends both. The deployable's shield shell and the flag's patch are recorded after the reset.

### Shader

`entity.frag`: `const vec3 k_light_dir` and its comment go; after the storage buffer declaration:

```glsl
// The frame's scene light, pushed at fragment slot 0 (render/scene_light.hpp
// SceneLightFragUniforms). The direction lights every draw; key and ambient only draws whose
// exposure.z is 1.
layout(set = 3, binding = 0) uniform SceneLight {
    vec4 light_dir;      // xyz: unit direction from a surface to the key light, world axes
    vec4 light_key;      // rgb: key light colour
    vec4 light_ambient;  // rgb: ambient colour
} scene;
```

The three uses of `normalize(k_light_dir)` become `scene.light_dir.xyz`. In the lit term:

```glsl
    vec3 scene_key = mix(vec3(1.0), scene.light_key.rgb, u.exposure.z);
    vec3 scene_fill = mix(vec3(1.0), scene.light_ambient.rgb, u.exposure.z);
    vec3 exposed = color.rgb * (ambient * scene_fill + u.light.z * lambert * scene_key) * u.exposure.x;
    // soft cap unchanged
    vec3 lit = min(exposed + highlight * scene_key, vec3(1.0));
```

The header comment's first paragraph and its lighting paragraph are rewritten to this rule (no mention of `terrain.frag`'s constant); `EntityFragBlock`'s `exposure` comment gains "z: 1 when the draw takes the scene light's colours".

### Renderers

- `entity_renderer.cpp`, `spawn_zone_renderer.cpp`: the fragment shader is created with 1 uniform buffer.
- `EntityRenderer::render(cmd, pass, render::SceneLight const& light)`: packs once, and its `bind_pipeline` lambda pushes the block at fragment slot 0 after each bind (the convention of the terrain and structure renderers).
- `SpawnZoneRenderer::render` keeps its signature and pushes `packSceneLight(k_neutral_scene_light)` in its `bind_pipeline` lambda (its draws are unlit; the slot must hold a block).
- `renderer3d_impl.cpp`: `m_entity->render(cmd, pass, scene_light)`.

### Public API sketch

`entity_shader_uniforms.hpp`:

```cpp
/// (EntityLighting, existing text kept, then) `scene_lit` says whether the frame's scene light
///   (render/scene_light.hpp) colours the draw: its key colour multiplies the Lambert term and
///   the highlight, its ambient colour the ambient term. False: the draw takes only the scene
///   light's direction.
struct EntityLighting {
    float ambient_ground;
    float ambient_sky;
    float diffuse;
    float shininess;
    float tone_specular[4];
    float exposure = 1.0f;
    float white = 0.0f;
    bool scene_lit = false;
};

/// \brief The flat lighting of a body standing in the scene: the numbers of
///   `k_flat_entity_lighting` with `scene_lit` true. Under the neutral scene light it draws
///   exactly as `k_flat_entity_lighting`.
inline constexpr EntityLighting k_lit_entity_lighting{0.65f, 0.65f, 0.35f, 1.0f, {0, 0, 0, 0},
                                                      1.0f,  0.0f,  true};
```

- `k_suit_lighting` gains `scene_lit` true. Its `\detail` opens "Relations, under the neutral scene light:" and its last sentence names "the default light direction (`render::k_default_light_direction`)" in place of the shader's constant.
- `k_flat_entity_lighting`, `k_unlit_entity_lighting` and `k_clay_entity_lighting` keep `scene_lit` false; each `\brief` gains "not scene-lit".
- `EntityFragUniforms`: "`exposure` (x: `EntityLighting::exposure`, y: `EntityLighting::white`, z: 1 when `EntityLighting::scene_lit`, else 0, w: 0)".
- `setFragLighting`: "... and `exposure` (x: exposure, y: white, z: 1 when `scene_lit`, else 0, w: 0)".

`scene_light.hpp`:

```cpp
/// \brief Mirrors `shaders/entity.frag`'s `SceneLight` block, std140-trivial (three vec4, 48
///   bytes): `light_dir` (xyz direction, w 0), `light_key` (rgb, a 0), `light_ambient` (rgb, a 0).
struct SceneLightFragUniforms {
    float light_dir[4];
    float light_key[4];
    float light_ambient[4];
};
static_assert(sizeof(SceneLightFragUniforms) == 48);

/// \brief `light` as the block: each member's first three floats are the field's, the fourth 0.
///   Usable in constant expressions.
[[nodiscard]] constexpr SceneLightFragUniforms packSceneLight(SceneLight const& light);
```

`entity_lighting.hpp`, a second overload; the existing one stays and its `\detail` gains "Equal to the overload below with `scene_key` and `scene_ambient` (1, 1, 1)."

```cpp
/// \brief The lit colour `shaders/entity.frag` computes before the emissive term under a scene
///   light whose direction is `light_dir`, key colour `scene_key` and ambient colour
///   `scene_ambient`.
/// \pre As the overload above; `scene_key` and `scene_ambient` finite, no channel negative.
/// \detail With `lighting.scene_lit` false the result is the overload above's for the same
///   `light_dir`, whatever the two colours. With it true: `x = color * (ambient * scene_ambient +
///   diffuse * lambert * scene_key) * exposure` per channel, `ambient` and `lambert` as above; the
///   soft cap as above on `x`; the result is `min(x + highlight * scene_key, 1)` per channel,
///   `highlight` as above. So with both colours (1, 1, 1) it equals the overload above; a key of
///   (0, 0, 0) leaves the ambient part and no highlight; an ambient of (0, 0, 0) leaves a face
///   turned away from the light black; no channel exceeds 1 for any colours. Pure.
[[nodiscard]] std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                                  std::array<float, 3> const& color, int tone,
                                                  std::array<float, 3> const& normal,
                                                  std::array<float, 3> const& light_dir,
                                                  std::array<float, 3> const& view_dir,
                                                  std::array<float, 3> const& scene_key,
                                                  std::array<float, 3> const& scene_ambient);
```

`entity_renderer.hpp`:

```cpp
    /// (existing text, with "No fragment uniforms are pushed." replaced by) After every pipeline
    ///   bind `packSceneLight(light)` is pushed on fragment uniform slot 0 (the shader's
    ///   `SceneLight` block): the frame's scene light, whose direction lights every draw and whose
    ///   colours light the draws recorded with a `scene_lit` lighting.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                render::SceneLight const& light);
```

The class comment's lighting paragraph and `setLighting`'s `\detail` gain that prepare() also writes `EntityLighting::scene_lit` into `EntityFragUniforms::exposure`.

### Numbers

No new tuning constant. Under the moon of 0.6 / 0.65 a suit's vertical face turned away from the light draws at 0.65 of its day value before the cap (`ambient` scales alone). Under a sun of 1.35 / 0.8, `k_suit_lighting`'s `exposure * (ambient_sky * 0.8 + diffuse * 1.35)` is 2.095 against `white` 2 only for a face that is straight up and straight at the sun at once (a sun at the zenith); at 50 degrees elevation it is at most `2 * (0.44 + 0.6075 * 0.766)` = 1.81.

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:entity_shader_uniforms` | 39 | one defaulted field, one constant, one flag on `k_suit_lighting`; step 1, alone |
| `//src/unbound/render:entity_renderer` | 30 | `render` signature |
| `//src/unbound/render:scene_light` | 19 | one struct, one function added |
| `//src/unbound/render:spawn_zone_renderer` | 13 | implementation only |
| `//src/unbound/render:backend_3d` | 12 | `renderer3d_impl.cpp` |
| `//src/unbound/render:entity_lighting` | 2 | one overload |

Size: 11 source files, `entity.frag.spv`, `BUILD.bazel`, `scripts/dependency_rules.txt`, one existing test pin, the scene script; one module; about 110 coder turns.

### Derived data

- `shaders/entity.frag.spv`: regenerated in step 3; `tools/shaders/recompile.sh --check` must pass.
- Scene pictures with a suit or prop on a map with a sun or moon change; the viewer stage and `--map flat` do not (neutral light).
- STATUS.md, MAP.md, PLAYTEST.md: the orchestrator.
- No hold table, layout, baked map, kernel hash, snapshot version or replay format is touched.

## Acceptance criteria

- `entity.frag` contains no `k_light_dir`, declares the `SceneLight` block of "Shader" at `set = 3, binding = 0`, and reads `u.exposure.z` only in the two `mix` lines.
- Both creators of the entity fragment shader pass 1 uniform buffer; `EntityRenderer::render` and `SpawnZoneRenderer::render` push a `SceneLightFragUniforms` at fragment slot 0 after each pipeline bind.
- `k_suit_lighting` and `k_lit_entity_lighting` are the only lighting constants with `scene_lit` true.
- In `renderer3d_impl.cpp`: `beginSuitLighting` sets a scene-lit lighting for every suit model; `addDeployableModel`, the flag stand cylinders, the flag's `addRigidMesh` and `addCourseProp` are recorded under `k_lit_entity_lighting`; the deployable shield shell, the flag patch, course markers, course glows and signs are not; `m_entity->render` receives `scene_light`.
- `scripts/dependency_rules.txt` holds the two new edge lines and no other new line.
- `entity_shader_uniforms_test.cc`'s exposure case expects `exposure[2]` 1 for `k_suit_lighting`; no other existing case is edited.
- `tools/shaders/recompile.sh --check`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `entity_shader_uniforms.hpp`, `entity_lighting.hpp`, `scene_light.hpp` and `mesh_view_uniforms.hpp` only.

- `setFragLighting`: `exposure[2]` is 1 for a `scene_lit` lighting and 0 otherwise, overwriting a stale value in both directions; `exposure[3]` 0; every other documented field as before. `uniformColorFragUniforms` gives `exposure[2]` 0.
- The constants: `k_lit_entity_lighting` equals `k_flat_entity_lighting` in every field but `scene_lit`; `k_suit_lighting` is `scene_lit`; flat, unlit and clay are not.
- `packSceneLight`: the three members hold direction, key and ambient with fourth float 0, for the neutral light and for one with distinct channels.
- `entityLitColor`, eight-argument overload:
  - not `scene_lit` (flat, unlit): equal to the six-argument result for coloured, zero and above-1 scene colours.
  - `scene_lit` with both colours (1, 1, 1): equal to the six-argument result, for `k_suit_lighting` and `k_lit_entity_lighting`, over several normals, tones and views.
  - `k_lit_entity_lighting`, no highlight: the result equals `color * (0.65 * scene_ambient + 0.35 * lambert * scene_key)` per channel while that is at most 1 (the flat weights are the documented contract of `k_flat_entity_lighting`).
  - key (0, 0, 0): a normal toward the light equals a normal away; no highlight on a highlighted tone.
  - ambient (0, 0, 0): a normal turned away from the light is black.
  - a coloured key tints the highlight: on a black colour with a highlighted tone the result's channel ratios are the key's.
  - monotone: scaling the key up never lowers a channel; the same for the ambient.
  - key and ambient well above 1 with `k_suit_lighting`: every channel at most 1.
- Smoke: `sceneLight` of a map with a dim bluish sun (levels below 1), its `key` and `ambient` into the eight-argument `entityLitColor` with `k_suit_lighting` and with `k_flat_entity_lighting`, same colour, normal and view: the suit result is darker than under `k_neutral_scene_light`'s colours in every channel, the flat result is unchanged; and `packSceneLight` of that light carries the same key.
- Not to test: the values of `k_suit_lighting`, the shader text, GPU output, which draws the backend opts in, private members.

## Playtest steps

**P-REN-113 Suits and props in the map's light.**
Settings: 3D view, `suit_model` mesh, then body, default graphics config, 1280x720 and 1920x1080 (third person for the own suit, and another player or bot at 5 m and 50 m). Maps: `skatepark` (moon), `rabbit_hole` or `katabatic_ta` (sun), `rolling_hills` (none).
- Correct: under the moon a suit, a turret, a flag pole and debris are as dim and bluish as the floor they stand on, their lit side toward the moon; glow lines, thruster flames, shots, explosions, shield shells, the flag's patch and signs are as bright as on a day map. On the sun map a suit's bright side is the side toward the sun disc, the same side as the hills'. On `rolling_hills` everything is as before.
- Wrong: suits still at day brightness on `skatepark`; a suit lit from another side than the ground; a dimmed shot, flame, patch or sign; the armour's glint white and strong under the moon; spawn zones or map select changed.
- Over-corrected: an enemy suit at 50 m on `skatepark` that cannot be found without its glow lines (note it with the map: the fix is the map's `ambient`, ISSUE 26-11-18-14); suits on the sun map washed out to flat colour on their sunlit side (note for the suit exposure re-tune).
With `glow_percent` 0 on `skatepark`: check that thruster flames and shots are still as bright as with it on a day map; if flames are dim, report it (they are recorded inside a suit bracket).

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green. Steps 3 and 4 touch `renderer3d_impl.cpp`; the orchestrator orders merges on that file.

1. `entity_shader_uniforms.hpp`: the field, `k_lit_entity_lighting`, `k_suit_lighting`'s flag and Doxygen, `setFragLighting`, the `EntityFragUniforms` text; `mesh_view_uniforms.hpp`'s `\brief`; the one pin in `entity_shader_uniforms_test.cc`. The shader ignores `exposure.z` at this point, so no picture changes.
2. `scene_light.hpp`: `SceneLightFragUniforms`, `packSceneLight`. `entity_lighting.hpp`, `entity_lighting.cpp`: the overload; the six-argument function calls it with (1, 1, 1) twice.
3. One commit: `entity.frag` and its `.spv`; both shader creations with 1 uniform buffer; the pushes in both renderers; `EntityRenderer::render`'s parameter and Doxygen; `renderer3d_impl.cpp` passing `scene_light`; the BUILD deps and the two lines in `scripts/dependency_rules.txt`. Shader, buffer count and push cannot be split. After it mesh suits are scene-lit.
4. `renderer3d_impl.cpp`: `beginSuitLighting` for every model, `beginPropLighting`, the four prop sites; their Doxygen.
5. `tools/scene_viewer/scenes/scene_light_a_maps.sh`: add `skatepark:side:4000` and `rolling_hills_1600x1600:side:4000` to the shot list; the header says the suit is lit by the map (dim and bluish on `skatepark`, unchanged on `rolling_hills`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed (algebra in `entityLitColor`). No probe was run.
- [x] Playtest and issue IDs are free or exist (P-REN-113; ISSUE 26-11-18-14); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (both inside `render`, toward a leaf); the two rule lines are named; no include cycle (`scene_light` reads `sky` and `world:map_data` only).
- [x] Blast radius filled in; the shared-header edit is step 1 alone; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: the look (nothing rendered); which effect draws are recorded inside a suit bracket (thruster flames and pods, muzzle flashes, wrist beams: with glow off their lit part would dim under a moon; the playtest step asks); that `addDeployableModel` and `addCourseProp` record no draw that should stay bright apart from their emissive parts; whether an existing test constructs `EntityLighting` with a positional initialiser that the new field breaks; that `glslc` is on the coder's PATH; night readability of enemy suits at range.
