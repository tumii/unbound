# PLAN-sky-sun: a map's skybox can carry a sun

Status: ready
Pair: normal
Backlog source: docs/backlog/MINOR0-housekeeping-pre-playtest.md
Concept sources: none (no guidance row describes the sky; no `guidance/deviation-*.md` or `under-playtest-*.md` touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A generated blue sky is an even gradient with nothing in it; a sun gives the player a fixed bearing in the sky.
A map's `skybox` gets an optional `sun` (direction and size), drawn as one round disc, and the three shipped maps with a generated blue sky get one.

Draft line covered (second half; the first half is `PLAN-sky-stars`, which must have landed):

> * Stars are drawn over the blue day sky => make stars optional (enabled by default) for map skyboxes; you could also add a SUN mode, one large round point (dimension similar to earth's sun in the sky)

## Scope

- In:
  - Manifest key `skybox.sun` (`azimuth_deg`, `elevation_deg`, optional `diameter_deg`), parsed, serialized, oriented with the map at bake, stored in the `.fpsmap`, loaded.
  - The 3D view draws the sun as a round disc inside the skybox pass.
  - A sun on `rabbit_hole`, `katabatic_ta` and `drydock_ta` (developer's decision), with the real sun's size.
  - One scene script that shows it; `maps/tools/README.md` documents the key.
- Out (non-goals and follow-ups):
  - No lighting, shadow, glare, lens flare or halo; the sun is a flat disc and changes nothing else in the frame.
  - No sun for a map without a `skybox` key, and none where a viewer stage map sets `sky_color`.
  - No editor fields for the sun: the editor keeps `skybox` as one object, so the key survives a save; editing it there is a follow-up.
  - `ter_to_source.py` does not learn the key (README "Hand-edited content" names it).
  - No point-sprite or separate sun renderer (see Design for why the disc lives in `skybox.frag`).
  - Follow-up for the developer after P-REN-67: per-map `diameter_deg` and directions are tuning, changed in the manifests without a plan.

## Current state

After `PLAN-sky-stars` (verify before starting; if a name below is missing, stop and report):

- `src/unbound/world/map_data.hpp`: `struct Skybox { face_size; rgba; bool stars = true; }`. `map_data.cpp`: the `.fpsmap` ends with the skybox block and then `uint8 skybox_stars`; unversioned format, no reader for older layouts; a short file throws `"LoadMap: read error in <path>"`.
- `src/unbound/world/map_compile_lib.hpp`: `struct SkyboxSource { equirect_path; face_size = 512; yaw_deg = 0.0; bool stars = true; }`. `map_compile_lib.cpp`: `parseSkybox` rejects unknown keys; `bakeMap` runs `transformMapOrientation(map, spec.flip_x, spec.rotate_quarter_turns)` and then sets `map.skybox` from `bakeSkybox(image, face_size, spec.skybox->yaw_deg + 90.0 * spec.rotate_quarter_turns)`, so the sky picture turns with the quarter turns and is not mirrored by `flip_x`.
- Orientation of a yaw in `transformMapOrientation` (signs): `yaw = flip_x ? pi - yaw : yaw; yaw += pi / 2 * quarter_turns; yaw = std::remainder(yaw, 2 * pi)`. Quarter turns are counter-clockwise seen from +z (`maps/tools/README.md`).
- `src/unbound/render/sky.hpp` (`//src/unbound/render:sky`, deps `//src/unbound/world`, `//third_party/sdl3`; namespace `unbound::render`): `skyClearColor`, `drawsSkybox`, `drawsStars`.
- `src/unbound/render/skybox_renderer.hpp/.cpp` (`:skybox_renderer`, namespace `unbound::render3d`): `SkyboxRenderer::render(cmd, pass, view_rotation, projection)`; the vertex stage has one uniform buffer, the fragment stage none (`createShader(..., /*num_uniform_buffers=*/0, /*num_samplers=*/1)`).
- `src/unbound/render/shaders/skybox.vert` passes the unit-cube corner as `out_direction` in world axes (right-handed, z up); `skybox.frag` is one `texture(skybox_sampler, in_direction)`. Fragment uniform blocks in this tree use `layout(set = 3, binding = 0)` (`bloom_composite.frag`).
- `.spv` files are checked in beside their GLSL; `tools/shaders/recompile.sh` regenerates them with `glslc` and `--check` compares (the build never compiles GLSL).
- `renderer3d_impl.cpp` draws `m_skybox->render(cmd, pass, skybox_view, proj)` when `render::drawsSkybox(*m_map) && m_skybox`, then the stars when `render::drawsStars(*m_map)`.
- `rabbit_hole`: generated manifest (`gen_rabbit_hole.py`, checked byte for byte by `//maps:rabbit_hole_gen_check_test`), no flip, no rotation. `katabatic_ta`: `rotate_quarter_turns` 1, no `flip_x`. `drydock_ta`: neither. All three have `"stars": false`.
- `tools/scene_viewer`: `--fov` is the horizontal FOV, default 90 degrees (`scene_script.hpp`); `--map <name>` loads `maps/<name>.fpsmap`.

## Design

Modules: `world` (data, file format, compiler), `render` (`sky`, `skybox_renderer`, one shader, the 3D backend's call site), `maps/`. One new edge inside the render package: `:skybox_renderer` -> `:sky`.

**Why the skybox shader.** The disc is decided per fragment from the same world direction the cube is sampled with, so it is round at any resolution, needs no point-size support and no pipeline of its own, and cannot move against the sky. Probe `generated/probe/sky-sun-1/` (`BASE` e9fa298; both sanity lines passed; the one fix was a worktree-only link to the baked map and moves no number): a disc of the default size at azimuth 0, elevation 30 degrees, on `rabbit_hole` with the viewer's 90 degree FOV:

| Shot | Result |
|---|---|
| looking at the sun, 1280x720 | centroid on the image centre (639.5, 359.5); bounding box 6 x 6 px (blended edge pixels included) |
| looking at the sun, 1920x1080 | centroid on the image centre (959.5, 539.5); bounding box 10 x 10 px |
| camera turned 20 degrees counter-clockwise (seen from above), 1280x720 | disc right of centre, centroid x 838 |
| looking along +y, level | no disc |

So azimuth is counter-clockwise from +x seen from +z in world axes, and the pinhole size holds: diameter in px = `2 * tan(diameter / 2) * (width / 2) / tan(hfov / 2)`, 5.9 px at 1280 and 8.9 px at 1920 for 0.53 degrees and 90 degrees FOV.

**Numbers.**
- `k_default_sun_diameter_deg = 0.53` in `map_compile_lib.hpp`: the sun's apparent diameter from Earth (0.533 degrees mean), the draft's "dimension similar to earth's sun". The developer chose a manifest key with this default so a map can enlarge it after the playtest.
- `diameter_deg` range (0, 10]: engineering bound; above it the disc is no longer a sun.
- `elevation_deg` range [0, 90]: at or above the horizon.
- `k_sun_color = {1.0f, 0.96f, 0.84f}` in `render/sky.hpp`: warm white, engineering choice, judged in P-REN-67.
- Shipped suns (engineering choices, off the flag axis, which is north-south after the bake; judged in P-REN-67):

| Map | `azimuth_deg` | `elevation_deg` | orientation | baked azimuth |
|---|---|---|---|---|
| `rabbit_hole` | 20 | 50 | none | 20 |
| `katabatic_ta` | -90 | 40 | `rotate_quarter_turns` 1 | 0 |
| `drydock_ta` | 160 | 35 | none | 160 |

  None sets `diameter_deg`.

**Data.** `Skybox` gains `std::optional<SkySun> sun`, angles in radians in the baked map's frame.

**File format.** After `uint8 skybox_stars`: `uint8 skybox_has_sun`; when 1: `3x double` azimuth_rad, elevation_rad, diameter_rad. Always written; it is the file's new tail. No reader for the older layout. Update the layout comment.

**Manifest.** `skybox.sun`: optional object; keys `azimuth_deg` (required, any finite number), `elevation_deg` (required), `diameter_deg` (optional); any other key, a missing required key or a value out of range fails the parse with a message naming `manifest.skybox.sun.<key>`. `serializeManifest` writes `azimuth_deg` and `elevation_deg` always and `diameter_deg` only when it differs from the default.

**Bake.** `bakeMap`, after it set `map.skybox` from `bakeSkybox` and copied `stars`: `map.skybox.sun = SkySun{orientedAzimuthRad(azimuth, spec.flip_x, spec.rotate_quarter_turns), elevation, diameter}` (degrees to radians first). The sun follows the map's orientation like a sign's yaw and ignores `skybox.yaw_deg`. `orientedAzimuthRad` is the one definition of that rule: `transformMapOrientation`'s sign-yaw lines call it instead of repeating the formula.

**Render.** `render/sky.hpp` gets `SunDisc` and `sunDisc(map)`. `SkyboxRenderer::render` takes the disc; the fragment stage gets one uniform buffer, pushed every call with `SDL_PushGPUFragmentUniformData(cmd, 0, ...)` (all zero without a sun). The call site passes `render::sunDisc(*m_map)`.

`skybox.frag` (then `tools/shaders/recompile.sh`); this is the probe's function with the constants as uniforms:

```glsl
layout(set = 3, binding = 0) uniform FragParams {
    vec4 sun_dir_sin_radius;  // xyz: unit direction to the sun, world axes; w: sin of its angular radius
    vec4 sun_color;           // rgb; a: 1 with a sun, 0 without
} u;

void main() {
    vec4 sky = texture(skybox_sampler, in_direction);
    vec3 d = normalize(in_direction);
    // sin of the angle to the sun: exact for small angles, where acos(dot) loses float precision.
    float s = length(cross(d, u.sun_dir_sin_radius.xyz));
    float edge = max(fwidth(s), 1e-7);
    float disc = (1.0 - smoothstep(u.sun_dir_sin_radius.w - edge, u.sun_dir_sin_radius.w + edge, s)) *
                 step(0.0, dot(d, u.sun_dir_sin_radius.xyz)) * u.sun_color.a;
    out_color = vec4(mix(sky.rgb, u.sun_color.rgb, disc), sky.a);
}
```

**Maps.** `rabbit_hole` through `gen_rabbit_hole.py` (add `"sun": {"azimuth_deg": 20, "elevation_deg": 50}` to the `skybox` dict, run `python3 maps/rabbit_hole_source/gen_rabbit_hole.py`, commit its output); `katabatic_ta` and `drydock_ta` by hand in their manifests.

**Scene.** `tools/scene_viewer/scenes/sky_a_sun.sh`, in the shape of `bend_a_facets.sh` (header comment with correct and wrong, `out` default, one `shoot`): `--map rabbit_hole --suit medium --spawn-xy 0,0,300 --camera free --camera-frame world --camera-at 0,0,400000 --look-at 604023,219846,1166044 --size 1280x720 --at 500`. The look-at is the camera plus 1000 m along the baked sun direction (azimuth 20, elevation 50: 0.604023, 0.219846, 0.766044). Correct: one round warm-white disc at the image centre, about 6 px across, on the blue gradient, no stars. Wrong: no disc, a disc off centre, a square or ragged disc.

**README** (`maps/tools/README.md`): the `skybox` bullet gets "`sun`: `{azimuth_deg, elevation_deg, diameter_deg}`, a round disc in the sky; azimuth counter-clockwise from +x in the authored map, turned and mirrored with `rotate_quarter_turns` and `flip_x`, independent of `yaw_deg`; elevation in [0, 90]; `diameter_deg` in (0, 10], default 0.53, the real sun"; "Hand-edited content" gets "the `sun` of `katabatic_ta` and `drydock_ta`"; the editor's "Limits" item gets "a skybox's `sun` is kept on save but has no field".

No config key, binding or wire change.

### Public API sketch

```cpp
// src/unbound/world/map_data.hpp

/// \brief A sun in a map's sky: where it stands and how large it is, in the baked map's frame.
/// \detail `azimuth_rad` is counter-clockwise from +x seen from +z, `elevation_rad` up from the
///   horizon, `diameter_rad` the disc's apparent diameter. Plain data: `saveMap` and `loadMap`
///   keep the three values exactly.
struct SkySun {
    double azimuth_rad = 0.0;
    double elevation_rad = 0.0;
    double diameter_rad = 0.0;
};

// Skybox gains, after `stars`:
//   /// The map's sun, if it has one. Independent of `stars`; `saveMap` and `loadMap` keep its
//   /// presence and its values, with and without faces.
//   std::optional<SkySun> sun;
```

```cpp
// src/unbound/world/map_compile_lib.hpp

/// \brief Default of `skybox.sun.diameter_deg`: the sun's apparent diameter from Earth.
inline constexpr double k_default_sun_diameter_deg = 0.53;

/// \brief The manifest's `skybox.sun` object, in the authored map's frame.
/// \detail `parseManifest` requires `azimuth_deg` (any finite number) and `elevation_deg` in
///   [0, 90]; `diameter_deg` is optional, in (0, 10], default `k_default_sun_diameter_deg`. A
///   missing required key, a key other than these three, a non-number or a value outside its
///   range throws std::runtime_error. `serializeManifest` writes `azimuth_deg` and
///   `elevation_deg` always and `diameter_deg` only when it differs from the default, so
///   `parseManifest(serializeManifest(spec))` keeps all three.
struct SkySunSource {
    double azimuth_deg = 0.0;
    double elevation_deg = 0.0;
    double diameter_deg = k_default_sun_diameter_deg;
};

// SkyboxSource gains: std::optional<SkySunSource> sun;  (absent key = no sun)

/// \brief The azimuth of a horizontal direction after the map's bake-time orientation.
/// \pre `quarter_turns` in [0, 3]; `azimuth_rad` finite.
/// \detail The flip comes first and mirrors x (azimuth a becomes pi - a), then each quarter turn
///   adds pi / 2 (counter-clockwise seen from +z). The result is wrapped into [-pi, pi]. With no
///   flip and no turn it returns the input wrapped. A sign's yaw and a sun's azimuth both go
///   through this function.
[[nodiscard]] double orientedAzimuthRad(double azimuth_rad, bool flip_x, int quarter_turns);
```

`bakeMap` (add to its Doxygen): "With `spec.skybox->sun`, the baked `GameMap::skybox.sun` holds `orientedAzimuthRad(azimuth, spec.flip_x, spec.rotate_quarter_turns)`, the elevation and the diameter, all in radians; `skybox.yaw_deg` does not move it. Without it, `skybox.sun` is empty."

```cpp
// src/unbound/render/sky.hpp

/// \brief The colour of a map's sun disc (r, g, b in 0..1).
inline constexpr std::array<float, 3> k_sun_color = {1.0f, 0.96f, 0.84f};

/// \brief What the skybox pass needs to draw a sun.
struct SunDisc {
    std::array<float, 3> direction{};  ///< unit vector from the camera to the sun, world axes (z up)
    float sin_radius = 0.0f;           ///< sin of half the apparent diameter
    std::array<float, 3> color{};      ///< r, g, b in 0..1
};

/// \brief The sun the 3D frame draws for `map`, if any.
/// \detail Empty when `map.sky_color` is set, when `map.skybox.sun` is empty, or when
///   `map.skybox.face_size == 0` (the disc is part of the skybox pass). Otherwise `direction` is
///   (cos(e) cos(a), cos(e) sin(a), sin(e)) for azimuth a and elevation e, a unit vector;
///   `sin_radius` is sin(diameter / 2); `color` is `k_sun_color`. Independent of
///   `map.skybox.stars`.
[[nodiscard]] std::optional<SunDisc> sunDisc(GameMap const& map);
```

```cpp
// src/unbound/render/skybox_renderer.hpp

/// \brief Draws the cube around the camera and, with `sun`, a round disc of `sun->color` where
///   the view direction lies within the sun's angular radius of `sun->direction`.
/// \pre `pass` is already begun by the caller with a depth target. `sun->direction`, when set, is
///   a unit vector.
/// \detail `view_rotation` is the camera's rotation only, `projection` the active projection.
///   Depth test and write are both off; call first, before the stars, terrain and entities. The
///   disc's edge is smoothed over about one pixel; without `sun` the frame equals the cube alone.
void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, Mat4 const& view_rotation,
            Mat4 const& projection, std::optional<render::SunDisc> const& sun);
```

### Blast radius

- `src/unbound/world/map_data.hpp`, target `//src/unbound/world`: 584 of 1275 targets. One new struct and one defaulted member appended to `Skybox`, in sequencing step 1 alone with the file format.
- `src/unbound/world/map_compile_lib.hpp`, `:map_compile_lib`: 114 dependents.
- `src/unbound/render/sky.hpp`, `:sky`: 11 dependents. `src/unbound/render/skybox_renderer.hpp`, `:skybox_renderer`: 11 dependents (one caller, `renderer3d_impl.cpp`).
- Size: 12 code files (`map_data.hpp/.cpp`, `map_compile_lib.hpp/.cpp`, `sky.hpp/.cpp`, `skybox_renderer.hpp/.cpp`, `skybox.frag`, `skybox.frag.spv`, `render/BUILD.bazel`, `renderer3d_impl.cpp`), plus `gen_rabbit_hole.py` with its regenerated manifest, two manifests, the README and one scene script; modules `world` and `render` plus `maps/`. About 110 coder turns. This is at the upper edge of the size limit; the data files are one-key edits.

### Derived data

- Every baked `.fpsmap` changes (new tail); all rebake with the build. A hand-copied `.fpsmap` outside `bazel-bin` must be copied again.
- `skybox.frag.spv`: regenerated in this plan (`tools/shaders/recompile.sh`).
- `maps/rabbit_hole_source/rabbit_hole.json`: regenerated by its script in this plan.
- Replays, snapshots, the kernel hash, hold tables, STATUS's version block: untouched.

## Acceptance criteria

- `loadMap(saveMap(map))` keeps the presence and the three values of `skybox.sun`, with and without faces, and still keeps `skybox.stars`.
- A manifest sun parses, serializes back and re-parses to the same three numbers; each violation named in `SkySunSource`'s Doxygen is rejected.
- `bakeMap` of a manifest with `"sun": {"azimuth_deg": -90, "elevation_deg": 40}` and `rotate_quarter_turns` 1 gives a baked azimuth of 0 (within 1e-9 rad); the same manifest with another `skybox.yaw_deg` gives the same sun.
- `transformMapOrientation` contains no second copy of the yaw formula: its sign-yaw lines call `orientedAzimuthRad`.
- `sunDisc` is empty for a map with a sky colour, without a sun or without faces; otherwise its direction is a unit vector that follows the formula in its Doxygen.
- `tools/shaders/recompile.sh --check` exits 0.
- `grep -l '"sun"' maps/*_source/*.json` lists exactly `rabbit_hole`, `katabatic_ta` and `drydock_ta`, with the values of the Design table and no `diameter_deg`.
- `bazel test //maps:rabbit_hole_gen_check_test //src/unbound/world/... //src/unbound/render:sky_test //src/unbound/render:skybox_renderer_test` passes; `bazel build //...` bakes every map.
- `tools/scene_viewer/scenes/sky_a_sun.sh` exists, its shot time is 500 ms, and its shot shows one round disc at the image centre (art-critic).
- `maps/tools/README.md` documents `sun` in the `skybox` bullet, under "Hand-edited content" and in the editor's limits.
- `scripts/dependency-graph.sh --check` passes with the new `:skybox_renderer` -> `:sky` dep.

## Test contract

- `saveMap` / `loadMap`: sun absent, sun present, each with and without faces; the three values come back exactly; `stars` is unaffected by the sun.
- `parseManifest`, `skybox.sun`: absent (no sun); both required keys (diameter equals `k_default_sun_diameter_deg`); explicit diameter. Rejected: `azimuth_deg` missing; `elevation_deg` missing; an unknown key; a string value; `elevation_deg` -0.001 and 90.001 (0 and 90 are accepted); `diameter_deg` 0 and 10.001 (10 is accepted). A negative `azimuth_deg` and one above 360 are accepted.
- `serializeManifest`: a default-diameter sun serializes without the substring `diameter_deg`; a sun with another diameter round-trips it.
- `orientedAzimuthRad`: no flip and no turn returns the input; flip alone maps 0 to pi (either sign) and pi / 2 to pi / 2; each quarter turn adds pi / 2; the flip is applied before the turns (flip plus one turn maps 0 to -pi / 2); results stay in [-pi, pi]. Compare angles modulo 2 pi with a tolerance of 1e-9.
- `bakeMap`: the baked sun's azimuth equals `orientedAzimuthRad` of the authored one for one case with a flip and a turn; elevation and diameter are the authored values in radians; `skybox.yaw_deg` does not change it; a spec without a sun bakes none.
- `sunDisc`: the three empty classes; azimuth 0, elevation 0 gives +x; azimuth 90 degrees gives +y; elevation 90 degrees gives +z; the direction has unit length for a general pair; `sin_radius` equals sin of half the diameter; `color` equals `k_sun_color`. Float tolerance 1e-6.
- Smoke: parse a manifest with a sun, a flip and a quarter turn, bake it with a small sky image, `saveMap`, `loadMap`, and assert `sunDisc` of the loaded map points along the oriented azimuth and the authored elevation.
- Must not be tested: the shipped maps' sun values, the value of `k_default_sun_diameter_deg` or `k_sun_color`, the shader, pixel sizes, the file offset of the new fields, `SkyboxRenderer::render` (needs a GPU device).

## Playtest steps

- P-REN-67 The sun (`./play --host`, 3D, 1920x1080, default FOV):
  - `/force map rabbit_hole`: one small round warm-white disc about half way up the sky; it keeps its place among the hills while you turn and does not move when you fly. Wrong: no disc, a square, a disc that slides with the camera position, stars around it.
  - `/force map katabatic_ta`, then `drydock_ta`: a sun on each; from either base, looking at the enemy base, the sun is to the side, not ahead or behind.
  - `/force map katabatic_t2`, `dangerous_crossing_t2`: no added disc.
  - Report: is the real size (about 10 px at 1080p, 90 degree FOV) large enough to read as a sun, or should the three maps set `diameter_deg` (try 1.5); is the colour right against the blue.

## Sequencing

1. `map_data.hpp` / `.cpp`: `SkySun`, `Skybox::sun`, `saveMap`, `loadMap`, the layout comment. Green on its own (no map has a sun yet). The only step that touches the header most of the tree includes.
2. `map_compile_lib.hpp` / `.cpp`: `k_default_sun_diameter_deg`, `SkySunSource`, `SkyboxSource::sun`, `orientedAzimuthRad` (and the sign-yaw lines calling it), `parseSkybox`, `serializeManifest`, `bakeMap`.
3. `render/sky.hpp` / `.cpp`: `k_sun_color`, `SunDisc`, `sunDisc`.
4. One commit: `skybox.frag`, the regenerated `skybox.frag.spv`, `skybox_renderer.hpp/.cpp` (the fragment uniform and the new parameter), the `:sky` dep in `render/BUILD.bazel`, the call site in `renderer3d_impl.cpp`. These do not build apart: the shader's uniform block, the shader's `num_uniform_buffers` and the push belong together.
5. `gen_rabbit_hole.py` with its regenerated manifest, the two hand-edited manifests (needs step 2), `sky_a_sun.sh`, the README.

After `PLAN-sky-stars`, never beside it (same files). Not beside `PLAN-maps-housekeeping` (README, `map_compile_lib.cpp`). Independent of `PLAN-py-init-warning`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (The state after `PLAN-sky-stars` is that plan's contract, not yet code.)
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/sky-sun-1/` and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (at its upper edge).
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
