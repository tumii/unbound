# PLAN-structure-carve-key: a structure carves its own site (`carve_terrain`), `ground_relative` on the top surface

Status: ready
Requires: `PLAN-void-span-walls.md` merged for the walk-in criterion and playtest; `PLAN-void-span-render.md` merged for the scene shot. The bake code itself depends on neither.
Pair: normal
Backlog source: docs/backlog/MAJOR2-structure-terrain-carve.md, "What is missing" items 2 and 3, "Decide first"; plan 3 of 4 (1: `PLAN-void-span-walls.md`, 2: `PLAN-void-span-render.md`, 4: `PLAN-tutorial-sw-carve.md`)
Concept sources: none (no guidance CSV row covers the map source format; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A building is fitted into terrain today by shaping the terrain around it in the map's generator. With `"carve_terrain": true` on a structure the bake emits a void z-span region from the structure's footprint, from its bottom up to open sky, so a building can stand on any slope with no terrain inside it.
`ground_relative` now measures from the surface seen from above, so it works on stacked maps (issue 26-07-31-04 item a).
A small internal map, `carve_slope`, shows the feature and carries the scene shot and playtest.

## Scope

- In:
  - Manifest keys `carve_terrain`, `carve_bottom_mm`, `carve_inset_mm` on a structure: parse, serialize, bake.
  - `ground_relative` of structures and objectives resolved with `topSurfaceHeight`.
  - Map editor and README: the three keys survive open and save and are editable.
  - New internal map `maps/carve_slope_source/` with its generator, and one scene script.
  - Item (a) of issue 26-07-31-04 ticked in the issue file (the file stays; items b to d are open).
- Out (non-goals and follow-ups):
  - Carves for `arc` and `bend`: rejected with a message.
  - Hiding carve walls a structure covers, or a default inset: decided against (developer). The carve sits on the footprint; region walls are drawn with back faces culled and face inward, so they are never drawn against the structure's outer face.
  - `exportMap` does not recover the key: a baked carve exports as a plain void z-span region.
  - The tutorial (plan 4). No existing map gains a carve here.
  - `ter_to_source.py`: converted maps keep their structures as they are.

## Current state

Read at `43dc807`.

- `world/map_compile_lib.hpp`: `StructurePlacement` (66) has `ground_relative`, `mirror`, three colours, `cuts`, `bowl_start`, `bowl_end`. `parseStructure` (`.cpp` 671) reads them; `structureToJson` (`.cpp` about 1860-1941) writes each only when non-default.
- `bakeMap` (`.cpp` 2692) order: layers; `placeStructures` (2815; `ground_relative` adds `sampleGround(map, centre)`, layer 0, at 1278; cuts via `expandBoxCuts`; mirror copies via `reflectStructureX/Y`); `markJoinedPipeEnds`; `placeRegions` (2819; mirror copies via `reflectRegionX/Y`); `validateRegions`; bounded-pair footprint check; `buildRegionIndex` (2834); `validateLayerOrder`; `rebakeNormalsAroundBoundedPairs`; zones, spawn zones; objectives (`ground_relative` adds `sampleGround`, 2843); validations; `transformMapOrientation`.
- `world/top_surface.hpp` `topSurfaceHeight(map, x, y)`: the top of the column's highest solid; bit for bit `sampleGround`'s height in a column with one layer and no region. Target `//src/unbound/world:top_surface` (deps `:map_data`, `:volume_sample`). `map_compile_lib` does not depend on it yet (`world/BUILD.bazel` 643-657).
- `"ground_relative": true` is used by 12 shipped maps (`arx_novena_ta` 10, `dangerous_crossing_t1/t2/ta` 8 each, `drydock_ta` 10, `katabatic_t2` 12, `katabatic_ta` 4, `raindance_t1/t2` 17 each, `raindance_ta` 10, `riverdance_t2` 9, `slice_valley` 2). Each has one layer and no region, so `topSurfaceHeight` equals `sampleGround` there bit for bit and no baked map changes. No stacked map uses the key.
- `maps/tools/editor/model.js`: `structureRecordFromManifest` (232) and the save function (about 281-325) copy structure fields one by one, so an unknown key is dropped on save. `editor.js:1089` adds the `ground_relative` checkbox. The editor's JavaScript has no automated test (issue 26-09-13-12).
- `maps/tools/map_pack.py` does not inspect structure keys (no `ground_relative` in it).
- A dev map is wired in three places of `maps/BUILD.bazel` (`pipe_park`: genrule at 205, filegroup at 295, the `all_fpsmaps` list at 397) and listed in `maps/internal_maps.txt`.
- Region walls and caps are drawn back-face culled (`render/terrain_renderer.cpp:250`).

## Design

Modules: `world` (`:map_compile_lib`), `maps/` (tools, one new map), `tools/scene_viewer/scenes`. New edge inside `world`: `:map_compile_lib` -> `:top_surface` (same package, allowed).

### Keys

On a structure record:

| Key | Type, default | Meaning |
|---|---|---|
| `carve_terrain` | bool, false | The bake emits one carve region for this structure. |
| `carve_bottom_mm` | number, 0 | Added to the structure's lowest z to give the carve's bottom; negative digs below the structure. |
| `carve_inset_mm` | number >= 0, 0 | The carve's footprint lies this far inside the structure's on every side. |

`carve_bottom_mm` or `carve_inset_mm` without `carve_terrain: true` fails `structure.carve_bottom_mm needs carve_terrain` (likewise inset). `serializeManifest` writes `carve_terrain` when true and the other two when non-zero.

### The carve region

For the authored structure s after its style and `ground_relative` z are resolved, before `expandBoxCuts` (the host, not its pieces):

- Footprint:
  - box (plain, tapered, with cuts) and wedge: polygon of the four corners (+hx', +hy'), (-hx', +hy'), (-hx', -hy'), (+hx', -hy') in the yaw-local frame, rotated by `yaw_rad` about the centre, with hx' = `half_x_mm - inset`, hy' = `half_y_mm - inset`. A tapered box uses its bottom rectangle.
  - frustum: circle about the centre, radius `radius_mm - inset` (the bottom radius). Sphere: circle, radius `radius_mm - inset`.
  - arc, bend: fail `structure.carve_terrain: not supported for an arc or bend`.
  - a reduced half extent or radius not above 0 fails `structure.carve_inset_mm leaves no footprint`.
- Span: `z_min_mm` = lowest z of s (`center_z_mm - half_z_mm`; sphere `center_z_mm - radius_mm`) + `carve_bottom_mm`; `z_max_mm` = the highest finite height sample of all layers of the map, in mm, + `k_carve_sky_margin_mm`. When `z_min_mm >= z_max_mm` (the structure's bottom is above all terrain) the bake fails `bake: structure <i> carves nothing: its carve bottom lies above the terrain`.
- Record: `sign = k_void`, `extent = k_z_span`, `base_layer = 0`, no `style`.
- Mirror: when the structure's `mirror` is true the region is followed by its reflected copies exactly as `placeRegions` does for an authored region (`reflectRegionX`, `reflectRegionY`, both). A structure's and its carve's copies therefore coincide.
- Order: all carve regions come after all authored regions and their copies, in authored structure order. No later region can refill a carve.

Numbers: `k_carve_sky_margin_mm` = 1000.0, an engineering choice, in `map_compile_lib.hpp`: any positive margin puts the top above every terrain surface; neither the simulation (plan 1) nor the mesh (plan 2) depends on how far.

### Bake order

1. layers (unchanged);
2. authored regions: `placeRegions`, `validateRegions`, the bounded-pair footprint check, `buildRegionIndex`;
3. `placeStructures`, with `ground_relative` adding `topSurfaceHeight(map, centre)`; it also returns the carve regions; `markJoinedPipeEnds`;
4. carve regions appended to `map.regions` (polygon points to `map.region_points`); when any was added, `validateRegions` again (its warnings may repeat; accepted) and `buildRegionIndex` again;
5. `validateLayerOrder`, `rebakeNormalsAroundBoundedPairs`, zones, spawn zones (unchanged);
6. objectives: `ground_relative` adds `topSurfaceHeight` on the map with its carves, so a flag stand inside a carved building stands on its floor;
7. the rest unchanged.

A `ground_relative` structure is placed on the surface before its own carve exists (step 3 precedes 4), so it does not sink into the hole it makes.

### Demo map `carve_slope`

`maps/carve_slope_source/gen_carve_slope.py` (deterministic, stdlib only, `--check` like `gen_pipe_park.py`), writing `carve_slope.json` and `carve_slope_layer0.png`:

- One layer, 41 x 41 samples, 2 m cells (80 m x 80 m), height `0.25 * x` m (x east, origin at the centre): a plane rising 1 m per 4 m toward +x, from -10 m to +10 m. Heights are multiples of 0.5 m at the samples, so they quantise exactly with a 1 mm step.
- Structures (absolute z unless stated), all `carve_terrain: true`:
  - `house`: box, centre (0, 0, 1750), half (4000, 4000, 3250), so z from -1500 to 5000; `carve_bottom_mm` 1500 (floor at z = 0, the terrain's height at x = 0); two cuts, in host-local mm:
    - interior, world x and y in [-3.5 m, 3.5 m], z in [-1 m, 5 m] (open to the sky, walls 0.5 m thick): `center_mm` (0, 0, 250), `half_mm` (3500, 3500, 3000);
    - door through the west wall, world x in [-4 m, -3.5 m], y in [-1 m, 1 m], z in [-1 m, 2 m] (its sill at the terrain's height at x = -4 m): `center_mm` (-3750, 0, -1250), `half_mm` (250, 1000, 1500).
    Result: west of x = 0 the terrain (below the floor height) is the ground inside the house, sloping up from -0.875 m at the inner west wall to 0 at x = 0; east of x = 0 the carve's flat floor at z = 0; the east wall is buried up to 1 m. The door is on the downhill side, where the terrain meets it from below.
  - `tower`: frustum, centre (0, 20000), bottom radius 3000, top radius 2000, bottom at z = -1000, height 8000, no `carve_bottom_mm`.
  - `ball`: sphere, centre (0, -20000, 1000), radius 2500; `carve_inset_mm` 500.
  - `ramp`: wedge, centre (20000, 0), half (3000, 2000, 1000), `ground_relative: true` with centre z offset 0, `yaw_deg` 30.
- Two spawn zones (team 1 and 2, circles of radius 8 m at (-25 m, 0) and (25 m, 0)), no objectives.
- Wiring: the three `maps/BUILD.bazel` places as for `pipe_park`, a `py_test` for `--check` if `pipe_park` has one (mirror what it has), and a line in `maps/internal_maps.txt`.

Scene script `tools/scene_viewer/scenes/map_e_carve_slope.sh` (copy `map_d_testbed_ceiling.sh`'s shape): `--map bazel-bin/maps/carve_slope.fpsmap --suit medium --camera free --camera-frame world --size 1280x720 --at 100`, run three times into sub-folders with these cameras: outside uphill looking at the buried east wall (`--camera-at 14000,-9000,7000 --look-at 0,0,1000`), inside looking east along the floor (`--camera-at -2500,0,1000 --look-at 3500,0,500`), from above (`--camera-at -1000,-1000,22000 --look-at 0,0,0`). The header comment says what correct looks like: no terrain inside the house, the floor flat east of the middle, the dirt wall inside ending at the terrain line, no flicker bands along the outer walls.

### Editor and README

- `model.js`: `structureRecordFromManifest` copies `carve_terrain` (bool), `carve_bottom_mm` and `carve_inset_mm` (numbers, default 0) for box, wedge, frustum and sphere records; the save function writes them under the serializer's rule above.
- `editor.js`: beside the `ground_relative` checkbox, a `carve_terrain` checkbox and two number fields shown while it is checked, for those four kinds.
- `maps/tools/README.md`: the three keys in the `structures` bullet; `ground_relative` reworded to "an offset from the surface seen from above at the structure's centre (the top of the highest solid; on a one-layer map without regions, the terrain)"; same for objectives.

### Public API sketch

`world/map_compile_lib.hpp`:

```cpp
/// \brief Height in millimetres by which a carve region's top lies above the map's highest
///   layer sample.
inline constexpr double k_carve_sky_margin_mm = 1000.0;

struct StructurePlacement {
    // existing members
    bool carve_terrain = false;    // "carve_terrain": the bake emits a carve region (bakeMap)
    double carve_bottom_mm = 0.0;  // "carve_bottom_mm": added to the structure's lowest z
    double carve_inset_mm = 0.0;   // "carve_inset_mm": the carve lies this far inside the footprint
};
```

`parseManifest`'s Doxygen, structure paragraph, gains:

```cpp
/// A structure may carry "carve_terrain" (bool, default false), "carve_bottom_mm" (number,
/// default 0) and "carve_inset_mm" (number >= 0, default 0), stored in StructurePlacement.
/// "carve_bottom_mm" or "carve_inset_mm" on a structure without `"carve_terrain": true` fails
/// `structure.carve_bottom_mm needs carve_terrain` / `structure.carve_inset_mm needs
/// carve_terrain`; a negative inset fails `structure.carve_inset_mm must be >= 0`;
/// "carve_terrain": true on an arc or bend fails `structure.carve_terrain: not supported for an
/// arc or bend`.
```

`serializeManifest`'s Doxygen gains: "A placement with `carve_terrain` writes `"carve_terrain": true`, and `carve_bottom_mm` / `carve_inset_mm` when not 0; all three re-parse to equal values."

`bakeMap`'s Doxygen: replace "ground_relative z (sampled at the host's centre)" and add a paragraph:

```cpp
/// ground_relative. A structure's or objective's ground_relative z is its authored z plus
/// `topSurfaceHeight` at its (x, y): for a structure on the map with its authored regions and
/// without any carve region, for an objective on the finished map (carve regions included). In a
/// column with one layer and no region this is layer 0's height, bit for bit.
/// Carve regions. For every structure whose placement has `carve_terrain`, in authored order,
/// one region is appended to `map.regions` after all authored regions and their mirror copies,
/// followed by its own mirror copies when the structure's `mirror` is true (the same copies, in
/// the same order, as an authored region gets). The region is k_void, k_z_span, unstyled, with
/// - footprint: box or wedge: the polygon of the four corners (+hx, +hy), (-hx, +hy), (-hx, -hy),
///   (+hx, -hy) of the yaw-local frame rotated by yaw about the centre, hx = half_x_mm -
///   carve_inset_mm, hy = half_y_mm - carve_inset_mm (a tapered or cut box: its uncut bottom
///   rectangle); frustum: the circle of radius radius_mm - carve_inset_mm about the centre;
///   sphere: likewise with its radius;
/// - z_min_mm: the structure's lowest z (centre z - half_z_mm, a sphere's centre z - radius_mm,
///   after ground_relative) + carve_bottom_mm;
/// - z_max_mm: the highest finite height of any layer sample of the map, in mm, +
///   k_carve_sky_margin_mm.
/// A reduced half extent or radius <= 0 fails `structure.carve_inset_mm leaves no footprint`;
/// z_min_mm >= z_max_mm fails `bake: structure <i> carves nothing: its carve bottom lies above
/// the terrain` (<i> the authored index). Carve regions pass the same validation as authored
/// ones, and the region index covers them. A cut box emits one carve for the host, none per
/// piece. exportMap writes a carve as a plain region.
```

### Blast radius

| Header | Target | Dependents (of 1316) |
|---|---|---|
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 126 (the map genrules and the bake tests; nothing in the game links it) |

Any change to `map_compile_lib.cpp` rebakes every map; that is one rebuild per step. Expected size: about 12 files (`map_compile_lib.hpp/.cpp`, `world/BUILD.bazel`, `model.js`, `editor.js`, `README.md`, the generator and its two outputs, `maps/BUILD.bazel`, `internal_maps.txt`, the scene script, the issue file), 2 modules plus data, about 110 coder turns.

### Derived data

- Baked maps: every `.fpsmap` is rebuilt by the genrules; none changes in content (see Current state on `ground_relative`). The coder checks this for `raindance_t1` and `slice_valley`: `map_export` output of the baked map before and after has identical structures (state the comparison in the commit message).
- `./play`'s copies in `maps/*.fpsmap` are stale after the merge (`cp -f bazel-bin/maps/*.fpsmap maps/`), as after every bake change; the orchestrator notes it.
- Tests that enumerate maps: `world/top_surface_test.cc`, `world/overview_terrain_test.cc`, `render/spawn_zone_mesh_test.cc` name maps explicitly and do not need the new one; `dist:layout_test` and `world/map_catalog` tests may count maps: run `tools/run_tests.sh` after the wiring step and adapt only a list that names every dev map.
- Kernel hash, snapshot version, replays: untouched.
- STATUS "Maps, world, editor, tools" and MAP's bake line: the orchestrator adds the key.

## Acceptance criteria

- `parseManifest(serializeManifest(spec))` keeps `carve_terrain`, `carve_bottom_mm` and `carve_inset_mm` of every structure.
- For each of box, tapered box, box with cuts, wedge, frustum and sphere, a manifest with `carve_terrain` bakes exactly one extra region per structure copy, void, z-span, after every authored region, with the footprint, `z_min_mm` and `z_max_mm` of the `bakeMap` Doxygen; with the map's mirror on and the structure's `mirror` true, as many carve regions as structure host copies, each coinciding with one.
- An arc or bend with `carve_terrain` fails with the documented message.
- On a three-layer map with a slab over a cavern, a `ground_relative` structure at a point under which the slab exists is placed on the slab's top, not on layer 0.
- Every shipped map's baked structures are unchanged (commit message states the comparison).
- `bazel build //maps:all_fpsmaps` builds `carve_slope.fpsmap`; `python3 maps/carve_slope_source/gen_carve_slope.py --check` exits 0; `carve_slope` is in `maps/internal_maps.txt`.
- In `carve_slope.fpsmap`: `solidIntervals` at the house's centre has its top at the floor height (the house's lowest z + its `carve_bottom_mm`), and at a point inside the house on the downhill side its top is the terrain's height there (below the floor height).
- With plan 1 merged: a body of each suit walking east from outside through the house's door reaches the flat floor and stops at the east inner wall; no tick moves it more than its walking speed allows (a test through `tools/course_dims` `runScripted` on the baked map).
- With plan 2 merged: `tools/scene_viewer/scenes/map_e_carve_slope.sh` writes three PNGs (the reviewer counts them) and the art critic finds no terrain inside the house and no z-fighting on its outer walls.
- Item (a) of `docs/issues/low-26-07-31-04-map-compiler-cleanups.md` is ticked with one line naming the rule; the `ISSUE 26-07-31-04` link above `placeStructures` is removed (the one above `serializeManifest` stays for item c).
- `tools/run_tests.sh` and the merge gate scripts pass.

## Test contract

- `parseManifest`: each key absent (defaults), present; `carve_bottom_mm` negative, zero, positive; inset 0, positive, negative (rejected); bottom or inset without `carve_terrain` (rejected); `carve_terrain` on arc and on bend (rejected); a non-bool `carve_terrain` (rejected as other bools are).
- `serializeManifest`: round trip; keys absent from the JSON when default.
- `bakeMap`, carve regions (hand-built specs and layer images):
  - one class per kind (box, tapered box, box with cuts, wedge, frustum, sphere), yaw 0 and a non-zero yaw for box and wedge: footprint corners equal the documented rotation; frustum and sphere ignore yaw;
  - inset: 0, positive; equal to the smaller half extent (rejected) and one unit either side (0.001 mm is not meaningful; use 1 mm below: accepted, equal and above: rejected);
  - `z_min_mm` equals lowest z plus `carve_bottom_mm` for negative, zero and positive values, with and without `ground_relative`;
  - `z_max_mm` equals the highest sample of any layer plus `k_carve_sky_margin_mm` (name the constant, not its value), on a one-layer and a three-layer map;
  - a structure above all terrain (rejected);
  - order: authored regions first (with mirror copies), then carves; a manifest with two carving structures keeps their order;
  - mirror x, y, both; `mirror: false` on the structure gives one region;
  - flip and quarter turns (`transformMapOrientation`): each carve footprint still coincides with its structure's bottom outline.
- `bakeMap`, `ground_relative`: one layer without regions (equals layer 0's height, existing tests), a slab over a cavern (the slab's top), inside a void shaft (the surface under the shaft), a carving `ground_relative` structure (placed on the uncut surface); an objective inside a carve (on the carve's floor).
- Smoke: `carve_slope.fpsmap` loaded from the build output: the two `solidIntervals` relations of the acceptance list, and the walk-in run for each suit.
- Must not be tested: the demo map's coordinates and sizes other than through the relations above, the margin's value, warning text of the repeated region validation, the editor's JavaScript (no harness; issue 26-09-13-12).

## Playtest steps

- P-MAP-49 (after plans 1 and 2 are merged): `./play --host` with `map_path = carve_slope` in the server config (or `/dev_test_map carve_slope`), any suit, 3D view.
  - Walk up the slope through the house's west door. Correct: you walk in on the slope, reach a flat floor in the east half, and the east wall stops you. Wrong: an invisible wall at the door, a shove into the house when you come near it, or falling through the floor.
  - Jet out over the east wall and land on the slope outside. Correct: nothing holds you in the air above the walls. Wrong: you slide down an invisible wall back into the house.
  - Stand outside uphill and look along the outer walls at the terrain line, moving the view. Correct: a clean line where terrain meets wall. Wrong: flickering bands (z-fighting) or a strip of terrain poking through the wall. Over-corrected: a visible gap between terrain and wall.
  - Look at the tower, the ball and the ramp: each stands in a hole of its own outline with no terrain inside; around the ball's lower half and the tower's foot a moat is expected (the carve is a vertical prism).
- P-MAP-50: open `carve_slope` in `./run_map_editor`, select the house, toggle nothing, save, and diff `carve_slope.json`: the three carve keys are still there.

## Sequencing

1. `map_compile_lib.hpp/.cpp`: the three `StructurePlacement` fields, parse, serialize, their Doxygen. No bake effect yet. Builds alone.
2. `world/BUILD.bazel` dep `:top_surface`; bake order steps 2, 3 and 6 with `topSurfaceHeight`. Builds alone; no shipped map changes (check stated in the commit message).
3. Carve regions in `placeStructures` and bake order step 4; `k_carve_sky_margin_mm`; `bakeMap`'s Doxygen.
4. `maps/carve_slope_source/` generator and outputs, `maps/BUILD.bazel`, `internal_maps.txt`.
5. `model.js`, `editor.js`, `README.md`.
6. Scene script; tick the issue item and remove the one code link.

Steps 1 to 3 touch only `map_compile_lib`; no other plan may edit it in parallel. Steps 4 to 6 are data and tools and may be coded in parallel with plan 2 (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` (existing), and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [ ] Geometric premises carry a probe result. Established by probe: the walk-in on a ramp with a carve whose floor is at the terrain height in the middle (terrain-carve-2, `ramp_carve`, light and heavy: enters from downhill, stops at the buried wall minus the radius, flies over unhindered). Not established: the house itself (walls, door cut) was not baked or run, and the no-z-fighting premise rests on reading the cull mode, not on a picture; the scene shot and P-MAP-49 are the check.
- [x] Playtest and issue IDs are free or exist (P-MAP-48 is the last used); shot time 100 ms is a multiple of 10; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (bake only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
