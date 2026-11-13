# PLAN-carve-normals: terrain normals are not taken through a span cut

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("tutorial: north wall of SW building strange skiing behavior -> ego hangs on it, revisit physics on the cut regions"). Developer in the planning session: it is the inner face, inside the hall; the lock rules stay as they are.
Concept sources: guidance/unbound - movement.csv rows ",on ground: only ski,"omnidirectional friciton minimization, not as effiecient as directional"" and ",on wall: forward + ski,"wallrun/-slide (accelerate up to normal run speed, slide above)"". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer.

## Goal

The flat floor of the tutorial's SW hall behaves as flat ground right up to the north and east walls, and the belt outside behaves as the gentle slope it is right up to the wall.
Today the bake differences terrain heights through the slope that the building's carve removes, so the last cell of floor reports a normal up to 78 degrees off vertical at an unchanged height: a walking suit stops 0.7 m short of the wall and a skiing one locks onto a face that is not there.

## Scope

- In: the bake's per-sample terrain normal ignores a neighbour when the terrain between the sample and that neighbour is removed by a void `k_z_span` region (authored or from `carve_terrain`).
- Out, decided:
  - The ski lock's rules. A locked rider that runs into a booth lectern has its lock jump onto the lectern's side and creep away from the wall for about 3 s (probe `playtest-1111-1`, runs C4 and C5); the developer keeps that. A rider that attaches without speed along the wall stays at rest; acceleration on the wall is a feature gap beyond v0. Neither is reopened here.
  - The booths' positions.
  - Any change in `physics`, `volume_sample` or the renderer. The terrain mesh reads the same normals and changes its shading with them; that is wanted (ISSUE 26-11-10-19) and judged by the art critic, not designed here.

## Current state

Read at `a52f466`.

- `world/map_compile_lib.cpp` `bakeMap`: the first pass (about lines 2985 to 3001) sets every sample's normal from `slopeAxis(lo, hi, centre, cell_mm)` over the layer's own heights (`slopeAxis`, line 808: central difference, one-sided when a neighbour is absent, 0 when both are). After `appendCarveRegions` and `buildRegionIndex` (line 3029), `rebakeNormalsAroundBoundedPairs(&map, all_heights_mm, cell_mm)` (line 2806, anonymous namespace) recomputes normals with neighbours dropped across bounded-pair footprint borders; it returns at once on a map without a bounded pair.
- `world/map_compile_lib.hpp` 485 to 502: `bakeMap`'s "Normals" paragraph, the public statement of both rules.
- `world/volume_sample.cpp` `layerSurfaceAtImpl` (228): a layer's normal at a point is the blend of its four samples' `normals_xyz_m`; `bearingFace` reports that normal for a layer face and (0, 0, 1) for a void `k_z_span` region's floor (`sampleFaceAtCenter`). `physics/ski_field.cpp` `skiSurfaceWithin` takes the terrain candidate's normal from it, and a terrain lock needs no board clearance (`physics/ski_step.cpp` line 37). `render/terrain_mesh.cpp:915` copies the same normals to the lattice vertices.
- `maps/tutorial_source/gen_tutorial.py` `sw_building()`: the roof box carries `carve_terrain`, baking a void `k_z_span` region over x -270..-4 m, y -240..-18 m from `LOWLAND_Z` (1 m) to the sky. The terrain sample row y = -20 m is at 1 m; the row y = -18 m, on the footprint's edge, is at belt height (about 20.6 m at x = -100 m) since the landed `tutorial-belt` change.
- Maps with a void `k_z_span` region or a `carve_terrain` structure: `tutorial` and `carve_slope` (`grep -lE '"z_span"|carve_terrain' maps/*_source/*.json`).
- Issues: `26-11-10-19` (a flat floor beside a span cut is shaded as if it sloped) describes the same normals from the renderer's side, with the pre-belt rise of 0.63 m. `26-10-28-01` (c) and `26-10-01-07` stay open.

### Probes

`generated/probe/playtest-1111-1/` (BASE `a52f466`, sanity passed), section `== C hall ==`, light suit, inner face at y = -19.0 m:

- C1, walking north at x = -100 m with ski and attach held: stops at y = -20.18 m, creeps to y = -20.00 m and stays, its height flickering between 1.000 and 1.036 m. Touching the wall would be y = -19.30 m.
- C2, the same floor at 30 degrees to the wall: locks at y = -20.44 m, 1.14 m between capsule and wall, and rides there at 6.5 m/s.
- C3, started at y = -19.5 m (on the carve's floor): identical to the flat-map control C7 (2.275 m/s along the wall, 548 mm above the floor).

`generated/probe/ski-cut-1/` (BASE `a52f466`, sanity passed: at y = -30 m the bearing face is at 1000.000 mm with normal (0, 0, 1)), `bearingFace` for a 300 mm footprint at z = 1000 mm, x = -100 m:

| y | bearing face | height | normal z |
|---|---|---|---|
| -22.0 m and south | layer 0 | 1000.0 mm | 1.000 |
| -21.0 m | layer 0 | 1000.0 mm | 0.775 |
| -20.5 m | layer 0 | 1000.0 mm | 0.478 |
| -20.0 m | layer 0 | 1000.0 mm | 0.200 |
| -19.9 m to -19.3 m | region 38 (the carve's floor) | 1000.0 mm | 1.000 |

The three layers coincide there (same height and normal each). North of the wall the top layer reports normal z 0.256 at y = -17.9 m and 0.508 at y = -17.5 m on ground that falls 0.26 m per metre (normal z 0.97 from y = -16.7 m on).

## Design

One file of logic, `src/unbound/world/map_compile_lib.cpp`, plus the contract and one constant in `map_compile_lib.hpp`. No new dependency edge, no format change (`.fpsmap` keeps its layout; the stored normals differ).

Rule (span cuts): along each axis, for each of a sample's two neighbours, take the plan point half a cell from the sample towards that neighbour and the height `(h(sample) + h(neighbour)) / 2`. The neighbour is absent when that point lies in or on the plan shape of a void `k_z_span` region whose span holds that height: `z_min_mm + k_span_cut_slack_mm < height < z_max_mm`. Absent neighbours go through `slopeAxis` as today.

- It applies to every layer and composes with the bounded-pair rules: a neighbour is absent when any rule makes it absent; a pair layer's unused samples are still skipped.
- Implementation: the existing pass `rebakeNormalsAroundBoundedPairs` becomes one pass with both drop rules (name it for what it does, e.g. `rebakeNormalsAroundCuts`); it runs when the map has a bounded pair or a void `k_z_span` region, and still leaves every other map untouched. It already runs after the carve regions exist.
- `k_span_cut_slack_mm = 2.0` in `map_compile_lib.hpp`: the 2 mm step tolerance `volume_sample` uses for a span's lateral walls (STATUS "Simulation core"), so terrain lying on a cut's floor to within quantisation does not count as removed. Engineering choice.

Recomputed for the hall at x = -100 m (heights from the probe: rows -24, -22, -20 at 1000 mm, row -18 at about 20 600 mm, cell 2000 mm):
- Row -20: towards -18 the midpoint height is about 10 800 mm, inside the carve's span and footprint, so that neighbour is absent; the slope is `(1000 - 1000) / 2000 = 0`; normal (0, 0, 1). Towards -22 the midpoint height is 1000 mm, not above `1000 + 2`, so that neighbour stays.
- Row -22: both midpoints at 1000 mm; unchanged, (0, 0, 1).
- So every blend over the cells -22..-20 gives (0, 0, 1): the floor reports the same ground as the hall's middle, where C1 skis freely, up to the carve's floor, which already reports (0, 0, 1).
- Row -18: towards -20 the midpoint (-19 m, about 10 800 mm) is cut, so the normal comes from the north side alone and matches the belt's own slope.

### Public API sketch

```cpp
// world/map_compile_lib.hpp

/// \brief How far above a void k_z_span region's bottom a layer must lie, in mm, before the
///   region counts as removing it for the bake's normals (the lateral-wall step tolerance of
///   world/volume_sample; engineering).
inline constexpr double k_span_cut_slack_mm = 2.0;
```

`bakeMap`'s Doxygen, "Normals": the first paragraph stays. The sentence "On a map with at least one bounded pair two more rules apply" and its two bullets stay. After them:

```cpp
/// Span cuts. On a map with at least one void `k_z_span` region (authored, or baked from a
/// `carve_terrain` structure) one more rule applies to every layer, in the same frame: along
/// each axis, for each of the sample's two neighbours, take the plan point half a cell from the
/// sample towards that neighbour and the height `(h(sample) + h(neighbour)) / 2`. When that
/// point lies in or on the plan shape of such a region (`pointInOrOnPlanShape`) and
/// `z_min_mm + k_span_cut_slack_mm < height < z_max_mm` for it, the neighbour is absent.
/// A neighbour is absent when any rule of this section makes it absent. A sample a bounded
/// pair does not use still keeps its first-paragraph normal.
/// So no slope is taken through terrain a span cut removes: a sample beside a cut takes its
/// normal from the side that is still there, a flat floor beside a cut-away rise has normal
/// (0, 0, 1), and a map with neither a bounded pair nor a void `k_z_span` region bakes exactly
/// the first paragraph.
```

The closing sentence of the bounded-pair part ("and a map without a bounded pair bakes exactly the first paragraph") is replaced by the last clause above.

### Blast radius

- `//src/unbound/world:map_compile_lib`: 134 dependents. The header edit is one constant and Doxygen; it is step 1 alone.
- 2 changed files, 1 module, about 60 coder turns.

### Derived data

- `maps/tutorial.fpsmap` and `maps/carve_slope.fpsmap` bake with different normals (build products; refresh `./play`'s copies with `cp -f bazel-bin/maps/*.fpsmap maps/`). Every other map bakes byte-identically (no void `k_z_span` region, bounded-pair rule unchanged).
- Kernel identity hashes: expected unchanged, since `physics/kernel_identity_test.cc` builds both scenario maps in C++ (`makeScenarioMap`, `makeSkiLockMap`) and never bakes; the test confirms it. No snapshot or replay version change.
- Tests that may pin old normals near a span cut: `world/map_compile_test.cc`, `tutorial/map_test.cc`, anything on `carve_slope`. The tester's.
- Scene shots that change in tone: `tools/scene_viewer/scenes/map_f_tutorial_sw_walls.sh` and the `tutorial-sw-carve` / `tutorial-belt` shots named in ISSUE 26-11-10-19.

## Acceptance criteria

1. `map_compile_lib.hpp` carries `k_span_cut_slack_mm` and the "Span cuts" paragraph; `map_compile_lib.cpp` has one normals pass applying both drop rules.
2. On the baked tutorial map, `bearingFace` for a footprint of each suit's radius at z = `LOWLAND_Z`, at x = -100 m and every 100 mm of y from -23.0 m to the inner face minus the radius, reports height 1000 mm within 1 mm and normal z of at least 0.999.
3. On the baked tutorial map the top layer's normal on the belt at x = -100 m, from 0.1 m to 2 m north of the wall's outer face (the cell beside the wall), has z of at least 0.9 (it was 0.26 at 0.1 m; the rule gives about 0.96 there, the belt's own fall of 0.26 m per metre).
4. Light suit, `scene_trace --out unwritten --map "$PWD/bazel-bin/maps/tutorial.fpsmap" --suit light --spawn-xy -100000,-30000,1000 --do "look:90,0@0,move:f:5000@0,ski:5000@300,attach:5000@300" --until 5000 --trace -`: the feet's y at 4000 ms is north of -19 500 mm (it was -20 000 mm).
5. Light suit, the same with `--spawn-xy -120000,-26000,1000 --do "look:30,0@0,move:f:6000@0,ski:6000@300,attach:6000@300" --until 6000`: at 4000 ms the suit is `ski_locked` with its feet's y north of -19 800 mm, that is, within the lock's reach of the real wall (it was -20 441 mm).
6. Every map source without a void `k_z_span` region and without `carve_terrain` bakes to a byte-identical `.fpsmap` before and after (the coder names the compared maps in the commit message).
7. `kernel_identity_test` passes without re-pinning; `tools/run_tests.sh` passes.

Criteria 4 and 5 use the light suit because its radius separates the old stop from the wall most clearly; criterion 2 carries the medium and heavy suits.

## Test contract

`bakeMap` (through its public inputs), normals of a single-layer map unless stated:

- No void `k_z_span` region, no bounded pair: every normal equals the first paragraph's (the existing expectation).
- A flat floor, one row of samples raised, a void `k_z_span` region whose footprint ends on the raised row and whose bottom is the floor's height: the floor sample next to the rise has normal (0, 0, 1); the raised sample takes its slope from the side outside the region only; a floor sample two cells away is unchanged.
- Slack boundary: a neighbour whose midpoint height is `z_min_mm + k_span_cut_slack_mm` exactly is kept; one representable step above it is absent; a midpoint height at or above `z_max_mm` is kept.
- Plan boundary: a midpoint outside the region's plan shape keeps its neighbour; one exactly on the shape's edge drops it.
- Both neighbours of an axis cut away: that axis' slope is 0.
- A solid `k_z_span` region, a void `k_layer_gap` and a void `k_layer_offset` region: no effect.
- A `carve_terrain` structure's baked region counts like an authored one.
- With a bounded pair on the same map: the pair rules' existing expectations still hold, and a sample the pair does not use keeps its first-paragraph normal.
- Smoke: the baked tutorial map, criteria 2 and 3, and a scripted walk into the hall's inner north wall through `course_dims::runScripted` ending with the capsule within the ski layer's reach of the face.

Do not test: the probe table's normal values, 2.0 as a literal apart from the constant, the name of the private pass, pixel tones.

## Playtest steps

- P-MAP-53 Tutorial, SW hall, each suit. (a) Ski and walk on the hall floor straight at the inner north wall and at the east wall: correct: you reach the wall and slide along it; wrong: you stop about a metre short, shake, or attach to thin air. (b) Outside, ski the belt south against the building's north face: correct: the ground carries you to the wall; wrong: the last metre pulls or tilts you as if it fell away. (c) Look at the hall floor along the north and east walls and at the belt's last metres: correct: one tone up to the wall (ISSUE 26-11-10-19); wrong: a darker band. Known and kept: on the strip floors a wall ride stops at each booth lectern and the lock creeps along its side before dropping.

## Sequencing

1. `map_compile_lib.hpp`: the constant and the Doxygen paragraph. Builds alone.
2. `map_compile_lib.cpp`: the single pass with both rules and its run condition. `bazel build //...` rebakes the maps.

Can run in parallel with every other open plan; `PLAN-tutorial-wall-ride` edits only the generator and `tutorial.json`, and the two bakes compose.

## Out of scope / follow-ups

- ISSUE 26-11-10-19 is expected to be met by this change; closing it waits for the art critic's verdict on the hall and belt shots (the orchestrator closes it, with its code link).
- The lectern hang and the lock at rest (see Scope) if they bother players after v0.
- The bake's normals are still central differences blended over a cell, so a real cliff's foot within one cell reports a tilted normal on any map; that is terrain smoothing, not a cut.

## Open questions

None.

## Ready checklist (planner)

- [x] The changed public contract (`bakeMap`'s Normals section, the constant) is written out with its rule and boundaries.
- [x] Numbers: the hall rows recomputed from the rule (row -20: slope 0; row -18: one-sided north); slack 2 mm with its source.
- [x] "Current state" cited from code read for this plan.
- [x] Two probes with path, BASE and passed sanity lines; derived data listed.
- [x] P-MAP-53 is free; issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared header is step 1 alone; fits the size limit.
- [x] Simulation invariants: `stepWorld` untouched; map data only.
- [x] Acceptance criteria and test contract cover the "In" scope line, criterion 2 for each suit.
- [x] Open questions empty.
