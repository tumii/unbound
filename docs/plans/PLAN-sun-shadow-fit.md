# PLAN-sun-shadow-fit: where a map's sun shadow map lies and how it is read

Status: ready
Pair: low
Requires: nothing unmerged.
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-31, stage 1, of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 26)
Concept sources: none (render-only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The pure half of sun shadows: which maps cast a shadow at all, the one matrix that lays a shadow map over a map's geometry for its sun, how fine that map is, and the rule a fragment uses to decide whether it is lit.
The GPU plans after it (`PLAN-sun-shadow-terrain`, `PLAN-sun-shadow-structures`) draw and sample the map with exactly these functions, so the geometry is tested here without a GPU.
Nothing draws differently after this plan.

## Scope

- In: a leaf `render/shadow_fit` with the cast rule, the fit, the fragment block, the written definition of the lookup and its bias, and the environment switch.
- Out (non-goals and follow-ups):
  - Any GPU object, shader or call site: the two plans named above.
  - The graphics key `sun_shadows` (`PLAN-sun-shadow-key`, not written); entities casting or receiving (stages 2 and 3, not planned).
  - Cascades, a moving or per-frame shadow map.

## Current state

Read at `947a6d7`.

- `world/map_data.hpp`: `SkySun {azimuth_rad, elevation_rad, diameter_rad, color, intensity, ambient}`; `GameMap::sky_color` (render-only, set by the viewer stage).
- `render/sky.hpp`: `sunDirection(SkySun const&)` gives the unit direction from the ground to the sun, `(cos e cos a, cos e sin a, sin e)`.
- `render/scene_light.hpp`: `sceneLight(map, overview)`; the terrain and structure shaders compute `light = k_ambient * ambient + k_diffuse * lambert * key`.
- `render/gpu_debug.hpp`: the precedent for an environment switch as a pure leaf (`k_gpu_debug_env`, `gpuDebugRequested(char const*)`).
- SDL 3.4.14 (`include/SDL3/SDL_gpu.h`, "Coordinate System"): clip x and y run from -1 (left, bottom) to 1 (right, top), depth from 0 to 1; texture coordinates have their origin at the top-left. The scene uses reversed depth: compare `GREATER`, clear 0 (`render/gpu_context.hpp`).
- Vertex positions of terrain and structures are world millimetres as `float` (`render/terrain_mesh.hpp` `TerrainVertex`, `render/structure_mesh.hpp` `StructureVertex`).

## Design

New `shadow_fit.hpp`, `shadow_fit.cpp`, target `:shadow_fit` (deps `//src/unbound/world:map_data`), namespace `unbound::render`. One new target edge, needing its line in `scripts/dependency_rules.txt`: `render:shadow_fit -> world`.

### Developer decisions (2026-11-18)

- Only a light with a visible disc casts: a sun entry with diameter 0, and a map without a sun entry, cast nothing.
- A shadow removes the whole key light; the ambient part stays.
- The shadow map is drawn once per map (sun and geometry are static).

### The layout (probe `generated/probe/sun-shadow-1/`, BASE `947a6d7`, both sanity lines held, no fixes)

The map is sheared, not seen along the light: a world point `p` belongs to the ground point `s = p.xy - k * (p.z - z0)` with `k = L.xy / L.z` (`L` the direction to the sun), and its depth is its height. All points on one light ray share `s`; the highest one is the lit one. Texels are then uniform in world x and y whatever the sun's elevation.

Measured over the 22 shipped maps at 4096 texels: ground texel 0.02 to 0.64 m with this layout at each map's own (or the default) light direction, against 0.04 to 1.12 m along the light for a map seen along the light; at a sun 8 degrees up 0.03 to 0.96 m against 0.2 to 5.0 m. At 2048 the 2 km maps are at 1.0 to 1.3 m. Rule fixed before the run: the layout with the smaller worst texel; 4096 where 2048 is coarser than 0.5 m; one map is enough while 4096 stays under 1.0 m. So: the sheared layout, one map, at most 4096.

The probe's function for the side (`W`, `D`, `H` the bounds' extents, `a`, `e` azimuth and elevation): `max(W + |cos a| H / tan e, D + |sin a| H / tan e) / n`. `shadowFit` is that with the margins below.

### Numbers

All in `shadow_fit.hpp`; engineering choices unless a source is named.

| Constant | Value | Source |
|---|---|---|
| `k_shadow_min_elevation_rad` | 5 degrees | below it `1 / tan e` exceeds 11 and the map's side explodes |
| `k_shadow_target_texel_mm` | 250 | a quarter of the terrain's 1 m cell |
| `k_shadow_sizes` | 1024, 2048, 4096 | probe: 4096 is needed for every map over about 500 m |
| `k_shadow_height_margin_mm` | 1000 | keeps every surface off depth 0 (the clear value) and 1 |
| `k_shadow_edge_texels` | 2 | border texels left empty on each side |
| `k_shadow_bias_base_mm` | 30 | against acne on flat ground |
| `k_shadow_bias_texels` | 1.5 | slope term, in texels |
| `k_shadow_min_facing` | 0.1 | caps the slope term on grazing faces |

### Public API sketch

```cpp
/// \brief The environment variable that switches sun shadows off.
inline constexpr char const* k_no_sun_shadows_env = "UNBOUND_NO_SUN_SHADOWS";

/// \brief Whether the value of `k_no_sun_shadows_env` switches sun shadows off: false for a null
///   pointer, the empty string and exactly "0"; true for every other string. Pure, constexpr.
[[nodiscard]] constexpr bool sunShadowsDisabled(char const* value);

/// \brief Whether `map`'s light casts shadows in a frame; `overview` is the map-select camera.
/// \detail True iff `overview` is false, `map.sky_color` is empty and `map.skybox.sun` has a value
///   with `diameter_rad > 0`, `intensity > 0` and `elevation_rad >= k_shadow_min_elevation_rad`.
///   Independent of `map.skybox.face_size` and `map.skybox.stars`. Pure.
[[nodiscard]] bool castsSunShadow(GameMap const& map, bool overview);

/// \brief An axis-aligned box in world millimetres.
struct ShadowBounds {
    std::array<float, 3> min{};
    std::array<float, 3> max{};
};

/// \brief The smallest box holding both; a box with `min[i] > max[i]` on any axis counts as
///   empty and the other is returned (two empty boxes give an empty box). Pure.
[[nodiscard]] ShadowBounds unionBounds(ShadowBounds const& a, ShadowBounds const& b);

/// \brief A map's shadow map: `matrix` (column-major, world mm (x, y, z, 1) to clip) and its size.
/// \detail `size` is texels per side; `texel_mm` the world x and y size of one texel;
///   `height_range_mm` the world height that clip depth 0..1 spans.
struct ShadowFit {
    std::array<float, 16> matrix{};
    std::uint32_t size = 0;
    float texel_mm = 0.0f;
    float height_range_mm = 0.0f;
};

/// \brief The shadow map for geometry inside `bounds` lit from `direction`.
/// \pre `bounds` not empty; `direction` unit with `direction[2] >= sin(k_shadow_min_elevation_rad)`.
/// \detail With `k = direction.xy / direction.z`, `z0 = bounds.min.z - k_shadow_height_margin_mm`,
///   `R = bounds.max.z - bounds.min.z + 2 * k_shadow_height_margin_mm` (`height_range_mm`): a point
///   `p` has ground point `s = p.xy - k * (p.z - z0)`. Over the box, `s` spans a rectangle; `side`
///   is its longer extent. `size` is the first of `k_shadow_sizes` with `side / (size - 2 *
///   k_shadow_edge_texels) <= k_shadow_target_texel_mm`, else the last; `texel_mm = side / (size -
///   2 * k_shadow_edge_texels)`. The matrix maps `s` minus the rectangle's centre, divided by
///   `texel_mm * size / 2`, to clip x and y, `(p.z - z0) / R` to clip z, and w to 1. So every
///   point of the box lands with clip x, y in (-1, 1) and z in (0, 1); two points on one line
///   along `direction` get the same x and y, the one nearer the light the larger z; a horizontal
///   step of `texel_mm` moves x or y by `2 / size`. Pure.
[[nodiscard]] ShadowFit shadowFit(ShadowBounds const& bounds,
                                  std::array<float, 3> const& direction);

/// \brief A point's place in the shadow map: texture coordinate `uv` (origin top-left) and depth.
struct ShadowCoord {
    std::array<float, 2> uv{};
    float depth = 0.0f;
};

/// \brief Where `point_mm` reads `fit`'s map: with `c = fit.matrix * (point, 1)`, `uv = (0.5 +
///   0.5 c.x, 0.5 - 0.5 c.y)` and `depth = c.z`. Pure.
[[nodiscard]] ShadowCoord shadowCoord(ShadowFit const& fit, std::array<float, 3> const& point_mm);

/// \brief How much height (mm) a fragment's depth is raised before the comparison, so a lit
///   surface does not shadow itself: `k_shadow_bias_base_mm + k_shadow_bias_texels * fit.texel_mm
///   * |normal.xy| * direction.z / max(dot(normal, direction), k_shadow_min_facing)`.
/// \pre `normal` and `direction` unit; `dot(normal, direction) > 0`.
/// \detail The second term is the height a plane with that normal rises over one texel of the
///   sheared map, times `k_shadow_bias_texels`. So a horizontal surface gets the base alone and
///   the bias grows as the surface turns edge-on to the light, up to the cap. Pure.
[[nodiscard]] float shadowBiasMm(ShadowFit const& fit, std::array<float, 3> const& normal,
                                 std::array<float, 3> const& direction);

/// \brief Whether a fragment is lit against one stored depth: `depth + bias_mm /
///   fit.height_range_mm >= stored_depth`. The shaders' comparison (`GREATER_OR_EQUAL`), stated
///   for one texel. Pure.
[[nodiscard]] bool shadowLit(ShadowFit const& fit, float depth, float bias_mm, float stored_depth);

/// \brief The shadow part of the terrain and structure shaders' `FragParams`, std140-trivial
///   (five vec4, 80 bytes): `matrix` (a mat4) and `params` (x: 1 / size, y: texel_mm, z:
///   height_range_mm, w: 1 when shadows are on, 0 when off).
struct ShadowFragUniforms {
    float matrix[16];
    float params[4];
};
static_assert(sizeof(ShadowFragUniforms) == 80);

/// \brief `fit` as the block, shadows on.
[[nodiscard]] ShadowFragUniforms packShadow(ShadowFit const& fit);

/// \brief The block that switches shadows off: an identity matrix and `params` (1, 0, 1, 0).
[[nodiscard]] ShadowFragUniforms noShadow();
```

### Blast radius

`:shadow_fit` is new; nothing depends on it. Size: 2 source files, `BUILD.bazel`, one rule line; about 40 coder turns.

### Derived data

None.

## Acceptance criteria

- `shadow_fit.hpp` declares exactly the sketch; the constants hold the Numbers table; `sizeof(ShadowFragUniforms) == 80` is asserted.
- `scripts/dependency_rules.txt` holds `render:shadow_fit -> world` and no other new line.
- No file outside `src/unbound/render/shadow_fit.*`, `src/unbound/render/BUILD.bazel` and `scripts/dependency_rules.txt` changes.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `shadow_fit.hpp`, `map_data.hpp` and `sky.hpp` only.

- `sunShadowsDisabled`: null, empty, `"0"` (false); `"1"`, `"yes"`, `"00"`, `" 0"` (true).
- `castsSunShadow`: a sun with positive diameter and intensity above the minimum elevation (true); then one condition broken at a time: `overview`, a sky colour, no sun, diameter 0, intensity 0, elevation just below the minimum (false) and just above it (true); with and without faces, stars 0 and 1 (unchanged).
- `unionBounds`: two overlapping boxes, two disjoint boxes, one empty with one full in both orders, two empty.
- `shadowFit`, for a light straight above, one at 45 degrees along +x, one low (10 degrees) along a diagonal, and `sunDirection` of a real `SkySun`:
  - all eight corners and the centre of the box: clip x, y strictly inside (-1, 1), z strictly inside (0, 1) (through `shadowCoord`: uv in (0, 1)).
  - two points on one line along the direction: equal uv, larger depth for the one nearer the light.
  - a horizontal step of `texel_mm` along x, and along y: uv moves by `1 / size` on one axis and not on the other; +x moves u up, +y moves v down.
  - a vertical step of `height_range_mm / 2`: depth changes by 0.5.
  - `size` is one of the three; a box small enough for the first size gets it; a box of 2 km gets the last; `texel_mm <= k_shadow_target_texel_mm` whenever `size` is not the last.
  - the light straight above: `texel_mm * (size - 2 * k_shadow_edge_texels)` equals the box's longer horizontal extent; a lower light never gives a smaller `texel_mm * size` for the same box.
- `shadowBiasMm`: a horizontal normal-up surface gives the base; tilting the normal away from the light raises it monotonically; at and beyond the facing cap it stays finite and equal; it scales with `texel_mm` in its slope term.
- `shadowLit`: a fragment on the stored surface (same depth) is lit; one lower by more than the bias is not; one higher is.
- `packShadow` / `noShadow`: the matrix copied in order; `params` as documented; `noShadow().params[3] == 0`.
- Smoke: a box of 400 x 400 x 60 m and a sun from `sunDirection` at 40 degrees: the top centre of a 20 m tower standing on the floor and the floor point `20 m / tan(40 degrees)` behind it (away from the sun) share their uv within a texel, the tower's depth is the larger, and `shadowLit` with the tower's depth as stored says the floor point is not lit while a floor point twice as far is (against its own depth).
- Not to test: the values of the bias, margin, target and size constants beyond the relations above; matrix entries by index.

## Playtest steps

None: nothing draws differently.

## Sequencing

1. `shadow_fit.hpp`, `shadow_fit.cpp`, the target in `render/BUILD.bazel`, the rule line. One commit.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] The layout rests on probe `sun-shadow-1` (results, path and BASE above; sanity passed; no fixes).
- [x] No playtest step; no "with tests" in coder steps.
- [x] One new target edge, named, allowed by MAP.md (render reads world); no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: that the bias numbers avoid acne and light leaks on real terrain (first seen in `PLAN-sun-shadow-terrain`'s playtest; they are constants of this leaf and are tuned there); the probe measured terrain height only, so a map whose structures rise far above its terrain gets a larger side than the probe's rows.
