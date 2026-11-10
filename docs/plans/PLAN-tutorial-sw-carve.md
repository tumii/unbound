# PLAN-tutorial-sw-carve: the tutorial's SW building carves its site's edge instead of flattening it

Status: ready
Requires: `PLAN-void-span-walls`, `PLAN-void-span-render` and `PLAN-structure-carve-key` (all merged; this plan was checked against `6d98314`).
Pair: low
Backlog source: docs/backlog/MAJOR2-structure-terrain-carve.md, "Decide first": "Whether the tutorial's building sites keep their flattening or move to carves". Developer's decision: the SW building moves to a carve, the East site stays; plan 4 of 4.
Concept sources: none (a map edit; no `guidance/` row or deviation touches the tutorial's terrain).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The SW building's site is flattened to the lowland height up to and including the sample lines its north and east walls stand on, so outside those walls the ground bends to the floor's height in the last 2 m cell.
After this plan the ground on those two lines keeps its natural height wherever that lies above the floor, the terrain meets the wall there as it would without a building, and the building's roof box carves away what then stands inside the footprint.
It is the first shipped map that uses `carve_terrain`, which is what the backlog draft asked the tutorial sites to show.

The visible gain is small and is stated here so nobody expects more (probe `tutorial-sw-carve-1`): 72 of 134 samples on the north line rise above the floor, by at most 0.63 m; 51 of 111 on the east line, by at most 1.84 m.
The largest outward step in the last cell along the east wall falls from 1.51 m to 0.18 m; along the north wall the belt's rise of about 9.6 m in one cell is the natural ground and stays.

## Scope

- In: two edits in `maps/tutorial_source/gen_tutorial.py` (`pre_river_m`, `sw_building`) with their docstrings and the module docstring; the regenerated `tutorial.json` and `tutorial_layer0..2.png`; one scene script.
- Out (non-goals and follow-ups):
  - The site's interior stays flattened. Un-flattening it was probed on paper and rejected: the natural ground inside lies between -1.93 m and 3.93 m, so the 266 m by 222 m hall floor would become a patchwork of terrain and carve floor, with buried terrain under it for every reader of layer 0 (spawn placement, the ski dish, the 2D slice).
  - Where the natural ground on the two lines lies below the floor (62 north, 60 east samples) it is still raised to the floor, as today; the hall has no floor slab that could bridge a dip. A floor slab is a different building, not this plan.
  - The East site keeps its flattening: the East building stands on supports 6 m above the ground, nothing to carve.
  - No C++ change. No change to the west and south border lines (the map's edge), the tunnel, the niche, booths, zones or spawns.
  - The wedge moat (issue 26-11-10-18) does not concern a plain box.

## Current state (read at `6d98314`)

- `maps/tutorial_source/gen_tutorial.py`:
  - `pre_river_m` (505): `if x <= SW_SITE_X_MAX and y <= SW_SITE_Y_MAX: z = LOWLAND_Z` (521-522). `SW_SITE_X_MAX = -4.0`, `SW_SITE_Y_MAX = -18.0`, `LOWLAND_Z = 1.0`, `CELL_M = 2.0`; samples lie on even coordinates, so both limits are sample lines and equal `SW_X1`, `SW_Y1`, the outer faces of the east and north walls.
  - `sw_building` (985): 13 boxes plus the floor slabs; walls `WALL_T` = 1 m thick from `SW_WALL_Z0` = -5 to `SW_ROOF_Z` = 45; the last box of the list literal is the roof over the whole site, `box(x_map0, SW_X1, y_map0, SW_Y1, SW_ROOF_Z - 1, SW_ROOF_Z)`, a plain box without yaw whose rectangle is the site (x -270..-4, y -240..-18).
  - `layer_m` (644): in the tunnel cavity's columns (|x - `TUNNEL_X`| <= 7) the row y = `TUNNEL_Y0` = -18 has layer 0 at the tunnel floor (-1.5 m) and layers 1, 2 from the pair; `terrain_m` is not read for layer 0 there. `is_tunnel` needs `terrain_m >= 6.5`; the natural ground on y = -18 is at most 1.63 m, so `layout_error` stays `None` (probed).
  - The checked-in outputs are what the script writes: `//maps:tutorial_gen_test` runs `--check`.
- `src/unbound/world/map_compile_lib.hpp`, `bakeMap` Doxygen, "Carve regions": a plain box with `carve_terrain` appends one `k_void` `k_z_span` region, `base_layer` 0, polygon = its rectangle, `z_min_mm` = the box's lowest z + `carve_bottom_mm`, `z_max_mm` = the map's highest layer sample + `k_carve_sky_margin_mm`.
- `src/unbound/render/terrain_mesh.hpp` "Span cut": a cell whose four corners are all <= the span's bottom is spared, so the flat interior (exactly 1.000 m; `Z_ZERO_MM`/`Z_STEP_MM` quantise 1.0 m exactly) is untouched. `region_wall_faces.hpp`: the floor cap is drawn only where the region opened rock, nothing where the terrain already lay at or below the bottom.
- `src/unbound/world/volume_sample.hpp` `nearestBoundaries`: an open void is a lateral wall only where rock stands outside it at the body's height; at the tunnel mouth the rock outside lies below -1.5 m and above 6 m, so the mouth stays open (existing test `TutorialMapPhysicsTest.EverySuitWalksFromTheArmoryIntoTheTunnel` passed on the changed map).
- Issues: none touched or closed. 26-11-10-15 (tunnel port leftovers) and 26-11-10-18 (wedge moat) are unrelated.

## Design

Only `gen_tutorial.py` and its outputs change.

1. `pre_river_m`: the site clause becomes

```python
    if x <= SW_SITE_X_MAX and y <= SW_SITE_Y_MAX:
        on_edge = x == SW_SITE_X_MAX or y == SW_SITE_Y_MAX
        z = max(z, LOWLAND_Z) if on_edge else LOWLAND_Z
```

2. `sw_building`: the roof box becomes

```python
        dict(box(x_map0, SW_X1, y_map0, SW_Y1, SW_ROOF_Z - 1, SW_ROOF_Z), carve_terrain=True,
             carve_bottom_mm=mm(LOWLAND_Z - (SW_ROOF_Z - 1))),
```

   `carve_bottom_mm` is an offset from the box's lowest z (44 m), so the carve's bottom is `LOWLAND_Z`; it writes `-43000`.

3. Regenerate: `python3 maps/tutorial_source/gen_tutorial.py`. All of `tutorial.json` and the three PNGs change (outside the cavity all three layers are the terrain).

What this does, cell by cell: the ring of cells inside the footprint along the two lines ramps from the line's height down to the flat interior; the carve removes that ramp above 1 m and leaves a flat floor. 1 m of the ring lies under the wall box, the other 1 m is hall floor drawn as the region's cap. Outside, the terrain ends at the wall's outer face at its own height.

Numbers and their sources:

| Value | Source |
|---|---|
| `LOWLAND_Z`, `SW_SITE_X_MAX`, `SW_SITE_Y_MAX`, `SW_ROOF_Z` | existing constants, unchanged |
| carve bottom = `LOWLAND_Z` | the hall floor's height (booths, zones and bot zones stand on it) |

No new constant.

### Probe results

`generated/probe/tutorial-sw-carve-1/` (the design above applied, BASE `6d98314`, both sanity lines passed, no fixes) and `generated/probe/tutorial-sw-carve-2/` (baseline walks on the unchanged map, same BASE, sanity passed, no fixes):

- The generator runs, `--check` passes, `layout_error` is `None`; the bake prints no error and no warning; the map has 39 regions (38 before) and 269 structures.
- Interior: all 14763 samples at 1.000 m, as before.
- The column surface (terrain and regions, no structures) is 1.000 m at every probed point inside the footprint up to 1 cm from the line, at the highest and at a lowest border sample of each wall; 1 cm outside it is the natural height (1.671 m north at x = -98, 2.834 m east at y = -154).
- `bazel test //...`: 683 of 683 pass on the changed tree with no test adapted; `//:smoke` passes. `tutorial_map_test`, `course_test`, `director_test`, `tutorial_front_test`, `terrain_shipped_faces_test` and `tutorial_tunnel_roof_test` were rerun, not cached.
- Walking each suit into the north and east wall for 400 ticks, at the highest and a lowest border sample: the end position along the walk axis is the same at both and the same as on the unchanged map (inner face minus the body radius). Feet height varies by up to 12 mm while pushing against a wall on the unchanged map already. With the change it is at most 6 mm at the north wall's highest sample (12 before) and 10 mm at the east wall's (5 before); the low samples are unchanged. No row leaves the floor by more than 12 mm.

Not probed: the picture. The prober has no video device, so no shot of the changed map exists; the scene script below and P-MAP-51 are the check.

### Public API sketch

No C++ declaration changes. The generator's docstrings are its contract (`gen_tutorial_test.py` tests against them); these are the changed ones.

`pre_river_m`, replacing "and the building sites, the later overriding the earlier":

```python
    """The ground surface before the river, canyon and crater pit are cut in, metres: the
    lowland, volcano, belt and hills by maximum, the strip, the valley, the C-D band (flat at
    LOWLAND_Z + PAD_H within PAD_HALF_X of each of PAD_XS and PAD_HALF_Y of y = -Y_N) and the
    building sites, the later overriding the earlier. The SW site (x <= SW_SITE_X_MAX and
    y <= SW_SITE_Y_MAX): LOWLAND_Z at every sample with x < SW_SITE_X_MAX and y < SW_SITE_Y_MAX;
    on the lines x == SW_SITE_X_MAX and y == SW_SITE_Y_MAX the surface so far, raised to
    LOWLAND_Z where it lies below (the SW building's roof carves what stands above the floor
    inside the footprint). The East site: LOWLAND_Z."""
```

`sw_building`, the sentence about the roof ("a roof over the whole site") becomes:

```
a roof over the whole site that carries "carve_terrain": true and "carve_bottom_mm" =
mm(LOWLAND_Z - (SW_ROOF_Z - 1)), so the bake carves the site from LOWLAND_Z up (the hall's
floor is the flat terrain, and the carve's floor within one cell of the north and east walls),
```

Module docstring: add to the first paragraph "The SW building carves its site: the ground keeps its height up to the north and east walls."

### Blast radius

No header changes. `//maps:tutorial_fpsmap` has 12 dependents (`bazel query 'rdeps(//..., //maps:tutorial_fpsmap)' | wc -l`), 11 of them tests.
Size: 6 changed files (the generator, four regenerated outputs, one new scene script), one module (`maps/`) plus `tools/scene_viewer/scenes/`, about 25 coder turns.

### Derived data

- `maps/tutorial_source/tutorial.json`, `tutorial_layer0.png`, `tutorial_layer1.png`, `tutorial_layer2.png`: regenerated in this plan.
- `maps/tutorial.fpsmap` is built by Bazel from those; the copy under `maps/` is the developer's (the playtest step rebuilds it).
- Kernel hash, snapshot version, hold tables, layouts: untouched (no code change; `kernel_identity_test` and `replay_test` do not load the tutorial).
- Existing tests: none needs adapting (683 of 683 on the changed tree). `TutorialMapTest.BuildingSitesAreFlatLowland` samples the interior only (x <= -12, y <= -22).
- `docs/STATUS.md`: one clause for the orchestrator ("the tutorial's SW building carves its site").

## Acceptance criteria

- `python3 maps/tutorial_source/gen_tutorial.py --check` exits 0 (`//maps:tutorial_gen_test` passes).
- `tutorial.json` holds exactly one structure with `"carve_terrain": true`: the SW roof box, with `carve_bottom_mm` equal to `mm(LOWLAND_Z - (SW_ROOF_Z - 1))`; no `carve_inset_mm` anywhere.
- `terrain_m` is `LOWLAND_Z` at every sample strictly inside the site, at least `LOWLAND_Z` at every sample on its two lines, and above `LOWLAND_Z` at one sample or more on each line.
- The baked map's column surface is `LOWLAND_Z` (within 1 mm) at every point inside the site rectangle that is not in the tunnel cavity's columns, the two lines' inner side included.
- `tools/run_tests.sh` passes with no existing test changed or removed.
- `tools/scene_viewer/scenes/map_f_tutorial_sw_walls.sh` exists, runs after `bazel build //tools/scene_viewer //maps:all`, and writes four shots.
- The docstrings of `pre_river_m` and `sw_building` and the module docstring state the rule as sketched; no comment names this plan or the old behaviour.

## Test contract

Tests come from the generator's docstrings and the public headers; no number below is to be pinned except where it is a named generator constant.

- `gen_tutorial.pre_river_m` (Python, `gen_tutorial_test.py`):
  - interior class (x < `SW_SITE_X_MAX`, y < `SW_SITE_Y_MAX`): equals `LOWLAND_Z`; boundaries: the samples one cell inside each line, and the map's corner sample.
  - line class (x == `SW_SITE_X_MAX` or y == `SW_SITE_Y_MAX`, inside the site): >= `LOWLAND_Z`; equals the value the function gives with the site clause disabled wherever that is >= `LOWLAND_Z` (compute by setting `SW_SITE_X_MAX` out of range and clearing the `lru_cache`s, then restoring), and `LOWLAND_Z` where it is lower; at least one sample of each kind on each line.
  - outside class (one cell beyond each line): unchanged by the site clause.
- `gen_tutorial.sw_building`: exactly one record carries `carve_terrain`; it is a box whose rectangle is the site and whose lowest z plus `carve_bottom_mm` is `mm(LOWLAND_Z)`.
- Baked map (`tutorial_map_test.cc`, through `world/volume_sample.hpp` and `course_dims`):
  - exactly one `k_void` `k_z_span` region has the site rectangle as polygon, with `z_min_mm` at the lowland height (shape per `bakeMap`'s "Carve regions");
  - `pointInSolidColumn` just under the floor is true and just above it is false at points inside the rectangle within 2 m of each line, sampled along both walls outside the cavity columns (floats: probe 1 mm either side of the floor height);
  - just outside each line the top layer's height is above the floor at one sample or more, and no structure-free air gap opens between terrain and wall there (`solidAt` at mid-height of the step, half a metre inside the wall box);
  - per suit: a walk from the hall straight into the north wall and one into the east wall, at a line sample above the floor and at one on the floor, end grounded-or-within-2-cm of the floor at the same position along the walk axis (relation between the two runs, not a literal).
- Smoke scenario: the existing `EverySuitWalksFromTheArmoryIntoTheTunnel` and the director/course tests on the baked map are the end-to-end check; no new smoke.
- Must not be tested: how many line samples rise or by how much, the feet-height jitter in millimetres, the region's index or the region count, `z_max_mm`'s value, mesh triangle counts.

## Playtest steps

- P-MAP-51 Tutorial SW building on carved ground (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play`, tutorial; or `./play --host`, `/force map tutorial`, `bots 0`; 3D, 1280x720; light, then heavy):
  - Outside, fly along the SW building's east wall (x = -4 m, south of the strip) and its north wall. Correct: the ground runs into the wall at its own height, a clean line, no flicker. Wrong: a flickering band where ground meets wall, a slit of sky, a strip of dirt standing clear of the wall. Unchanged and not a fault: the steep bank along the north wall (the belt), and short ramps up to the wall where the ground lies below the floor.
  - Inside, walk the ground floor along the north and east walls, also holding forward into the wall while strafing. Correct: one flat floor to the wall, no dirt wedge at the wall's foot, no visible seam or colour change in the last metre. Wrong: a step, a strip of another colour, a hole. Over-corrected: none expected.
  - Walk from the hall through the tunnel mouth and back, then ride the half pipe into the hall. Correct: as before, no invisible wall at the mouth.

## Sequencing

1. `gen_tutorial.py`: the two edits and the three docstrings; run the script; commit the generator with its four outputs together (the tree is red between the edit and the regeneration: `tutorial_gen_test`).
2. `tools/scene_viewer/scenes/map_f_tutorial_sw_walls.sh`, modelled on `map_e_carve_slope.sh` (same `shoot` function, `--map bazel-bin/maps/tutorial.fpsmap`, `--suit medium`, `--size 1280x720`, `--at 100`), header comment stating what is correct in each shot, with:
   - `north_outside`: `--camera-at -90000,-10000,16000 --look-at -98000,-18000,2000`
   - `east_outside`: `--camera-at 8000,-146000,7000 --look-at -4000,-154000,2500`
   - `hall_north_inside`: `--camera-at -90000,-22000,2500 --look-at -98000,-19000,1000`
   - `hall_east_inside`: `--camera-at -8000,-146000,2500 --look-at -5000,-154000,1000`

   (x = -98 m and y = -154 m are the highest line samples of the north and east wall.) Run it and look at the four shots before handing off.

Both steps touch only `maps/tutorial_source/` and the scenes folder; they can run beside any plan that does not regenerate the tutorial.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has its contract (docstrings; no C++ API).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometry and walks carry probe results with passed sanity lines; derived data is listed.
- [x] P-MAP-51 is free; cited issues exist; the shot time is a 10 ms multiple; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared header; the plan fits the size limit.
- [x] Simulation invariants: no code change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- [ ] Not established: how the changed map looks (no shot could be taken in the probe), in particular whether the 1 m of carve floor along the inner walls reads the same as the terrain floor beside it.
