# PLAN-cave-revamp-shell: the new ubd_cave terrain, holes, cliffs, spawns and sun

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: docs/backlog/map-rework-cave.md (piece CR-2 of docs/plans/PLAN-RUNWAY-cave-revamp.md; its decisions D2-D9 bind this plan)
Concept sources: guidance/unbound - gametypes.csv rows "maps: are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)" and "spawn zones: usually approx 25% of the map close to your base; ..." (no deviation file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`ubd_cave` gets the terrain of the revamp: a plaza around a bowl under the central crater, the highway trough (cut with exact circular lips, ready for CR-3's pipe), a 1.5 m higher outer floor, four coloured skylight holes on the quarter bisectors whose outer quarter drops as a sheer cliff to the cave floor, a pock-marked crater top with a 30 m rim, spawn zones for the two halves and a large blue sun.
The walls, the highway pipe, the orb and the houses come in CR-3 to CR-5 and stand on this shell.
The map stays a generated, frozen layout (the `ubd_stalactite` pattern), so every later piece edits numbers in one record and a `--check` test keeps the committed outputs honest.

## Scope

- In:
  - A rewritten `maps/ubd_cave_source/gen_cave.py` (frozen `Layout` record, module docstring "Contract" section, `--check`) and its generated outputs `ubd_cave.json` and `ubd_cave_layer0.png` .. `ubd_cave_layer4.png`.
  - `//maps:cave_gen_check_test` (py_test running the generator with `--check`).
  - The expectation change in `src/unbound/render/cutaway_test.cc` the five-layer stack causes (`ubd_cave` cuts to layer 2).
  - A map test of the contract (tester): `src/unbound/world/ubd_cave_map_test.cc`.
  - Rewording of the held playtest lines that describe the old cave (orchestrator, from "Playtest steps").
- Out:
  - Divider walls, tunnels, the highway pipe (CR-3); the orb, the flag stand, `"modes"`, `configs/ftdm.server.cfg` (CR-4); houses (CR-5/CR-6).
  - Until CR-3 lands the trough is an open slot 3 m deeper than the floors; that is expected on the branch.
  - Layer and structure styling beyond the hole colours; ISSUE 26-11-30-15 (overview look) stays open and its link moves into the new generator unchanged.
  - ISSUE 26-12-11-46 (minimap roof or floor) stays open: `overview_layer` is the top (runway, "Open decisions").
  - Any C++ outside tests; the `.map.ubd` format.

## Current state

- `maps/ubd_cave_source/gen_cave.py` (on the branch, unchanged by CR-1) writes a three-layer 101 x 101 cave at 4 m cells (`refine` 4): five exit shafts, one floor-to-ceiling wall, one half-height divider, two triangle spawn zones, sun diameter 0, colour (0.8, 0.86, 1.0).
  It carries `# ISSUE 26-11-30-15 ubd_cave: map-select overview is a flat dark square` above `MOON_COLOR`.
  Its PNG writer (`write_png16`) writes rows north to south so `loadHeightmapPng`'s flip reproduces the grid; keep it.
- The frozen copy `maps/ubdev_cave_fixture_source/` holds today's cave for the geometry tests (CR-1); nothing in this plan touches it.
- Manifest rules relied on (`src/unbound/world/map_compile_lib.hpp`): a layer decodes as `z_zero_mm + px * z_step_mm`; `refine` N bakes at `cell_size_mm / N` with a slope-limited cubic that keeps authored samples exactly and never overshoots a cell's corners; `restoreLayerOrder` keeps touching layers touching.
  Regions apply in stored order over layer parity, a later one re-filling or re-carving what an earlier one did (`src/unbound/world/volume_sample.hpp`); two `void` `layer_gap` regions on the same `base_layer` must not touch (`bakeMap`).
  A region may carry `fill_color`, `grid_color`, `outline_color` (`ubd_skatepark`'s entrances do).
  `skybox.sun.diameter_deg` lies in [0, 10]; `k_default_sun_diameter_deg` = 0.53.
  `spawn_layer` and `overview_layer` are even ground-layer indices.
- `src/unbound/render/cutaway_test.cc` `CutawayBakedMaps.CaveMapsWhoseTeamsSpawnUnderACeilingCutToTheGround` expects `cutawayLayer` 0 for `ubd_stalactite`, `ubd_stalactite_s`, `ubd_cave`, `ubdev_cave_stress`, `ubdev_testbed`. `cutawayLayer` (`src/unbound/render/cutaway.hpp`) returns the highest even layer at or under the spawn surface at each zone's sample point; on the new stack that is layer 2.
- `buildSpawnZoneFills` (`src/unbound/render/spawn_zone_mesh.hpp`) fans each zone from its centroid and documents "star-shaped-from-the-centroid footprints only"; `SpawnZoneMesh.EveryFillVertexOfEveryShippedMapSitsOnTheSpawnSurface` runs over `ubd_cave`.
- Generator check pattern: `//maps:stalactite_gen_check_test` (`maps/BUILD.bazel` line 666) and `gen_stalactite.py`'s `main` (`--check` regenerates in memory and exits 1 naming the first output that differs).

## Design

Module: `maps` (data) plus one existing render test; no C++ outside tests, no header, no new dependency edge.

### Frame and layer stack

x east, y north, metres, origin at the map centre; the map is 400 m x 400 m, `cell_size_mm` 2000, `refine` 2 (baked at 1 m; `refine` > 1 keeps `ubd_cave` in `refined_layered_maps_test`'s `Shipped` set), 201 x 201 authored samples, sample (100, 100) at the origin.
Every layer: `z_zero_mm` -10000, `z_step_mm` 2 (heights from -10 m to 121 m fit the 16-bit range).
Five layers, bottom up (parity: below 0 solid, 0-1 open, 1-2 solid, 2-3 open, 3-4 solid, above 4 sky):

| layer | role | height |
|---|---|---|
| 0 | deep floor | floor(x, y) - 3 m |
| 1 | twin of 0 | identical samples to layer 0 |
| 2 | floor (spawn layer) | floor(x, y), below |
| 3 | ceiling | ceiling(x, y), below |
| 4 | top (overview layer) | top(x, y), below |

The 0-1 gap has zero thickness, so the slab 1-2 reads as ground everywhere until a region opens it; this is `ubd_skatepark`'s pit doctrine, and it gives the trough exact vertical, circular lips flush with both floors.

### The Layout record (every number of the map)

`@dataclass(frozen=True) class Layout` in `gen_cave.py`, values exactly as probed (`probes/cave-revamp-1/`, `probes/cave-revamp-2/`, BASE `ba81b096e`):

| field | value | source |
|---|---|---|
| `cell_mm`, `refine`, `half_extent_m` | 2000, 2, 200 | engineering: 1 m baked cells, 2 m authored |
| `plaza_m` | 10.0 | engineering (all heights positive above the bowl) |
| `outer_rise_m` | 1.5 | draft ("inner floor height is 1.5m deeper than the outer"), D6 |
| `deep_drop_m` | 3.0 | engineering: deep floor at most 8.5 m, under the pipe's lowest ride point 9.5 m |
| `crater_radius_m` | 48.0 | today's central shaft radius |
| `bowl_depth_m` | 8.0 | engineering (bowl under the crater, draft) |
| `open_radius_m`, `rim_outer_m` | 152.0, 184.0 | today's `RIM_INNER` / `RIM_OUTER` x 4 m |
| `ceil_base_m`, `ceil_dome_m`, `ceil_dome_radius_m` | 14.0, 30.0, 175.0 | engineering: clearances below |
| `pipe_radius_m`, `pipe_bottom_below_plaza_m` | 6.0, 0.5 | draft, D6 |
| `hole_radius_m`, `hole_distance_m` | 28.0, 112.0 | today's side shafts, moved to the bisectors (D4) |
| `bulge_outer_m` | 90.0 | engineering: the cliff polygon's far arc lies beyond the rim (side edges end 185 m from the centre > 184) |
| `top_m`, `top_rim_rise_m`, `top_rim_inner_m`, `top_rim_crest_m` | 50.0, 30.0, 170.0, 190.0 | draft ("crater 30m walls"); top over the ceiling's 41.7 m maximum |
| `pock_per_quadrant`, `pock_seed`, `pock_max_centre_m` | 12, 7, 160.0 | draft ("smaller craters, max 2m depth") |
| `spawn_r_in_m`, `spawn_r_out_m`, `spawn_wall_margin_deg` | 108.0, 132.0, 10.0 | engineering: clear of the trough (outer lip 105.81 m) and the cliffs (133.3 m), 10 degrees off each wall axis |
| `z_zero_mm`, `z_step_mm` | -10000, 2 | PNG range |

Derived properties (methods on `Layout`, never stored): `highway_radius_m` = 2/3 `open_radius_m` = 101.3333; `inner_lip_m` = highway - sqrt(6^2 - 5.5^2) = 98.9354; `outer_lip_m` = highway + sqrt(6^2 - 4^2) = 105.8055; `step_radius_m` = their mean = 102.3704 (the floor step from plaza to outer floor sits in the middle of the trough, 3.43 m from each lip, more than a 2 m cell's diagonal 2.83 m, so no refined cell touching a lip sees the step).

### Height functions (the probe's, verbatim in behaviour)

- `floor(r)`: `plaza - bowl_depth * (1 - (r / crater)^2)^2` for r < crater; `plaza` for r < `step_radius`; `plaza + outer_rise` beyond.
- `ceiling(x, y)`: dome = `ceil_base + ceil_dome * (1 - (r / ceil_dome_radius)^2)`; t = smoothstep((r - open_radius) / (rim_outer - open_radius)); `max(floor, dome + (floor - dome) * t)` (today's closing rim with a higher dome).
- `top(x, y)`: `top_m + top_rim_rise * smoothstep((r - top_rim_inner) / (top_rim_crest - top_rim_inner))` plus every pock mark's term: for a mark (cx, cy, a, D) and rho = dist / a < 2: `- 0.75 D (1 - rho^2)^2` when rho < 1, plus `0.25 D exp(-((rho - 1) / 0.25)^2)`.
- Pock marks: `random.Random(pock_seed)` draws, per try, a in [4, 10], D in [0.8, 2.0], x and y in [a + 1, pock_max_centre]; a try is kept when the centre lies within `pock_max_centre - a` of the origin, at least `crater + a + 4` from it, at least `hole_radius + a + 4` from the 45-degree hole's centre and at least `1.6 (a + a')` from every kept mark; 12 kept marks in the first quadrant are mirrored into all four (48 marks).
- smoothstep(t) = t^2 (3 - 2t) on t clamped to [0, 1].

### Regions, in this stored order

1. Trough cut: circle (0, 0), radius `outer_lip`, `void`, `layer_gap`, `base_layer` 1.
2. Trough refill: circle (0, 0), radius `inner_lip`, `solid`, `layer_gap`, `base_layer` 1 (re-fills the plaza and the bowl; the slab between layers 1 and 2 follows both faces, so the bowl is untouched).
3. Central crater: circle (0, 0), radius `crater_radius`, `void`, `layer_gap`, `base_layer` 3.
4. to 7. Holes: circle at `hole_distance` along 45, 135, 225, 315 degrees, radius `hole_radius`, `void`, `layer_gap`, `base_layer` 3, `fill_color` (0.08, 0.08, 0.09, 1.0), `grid_color` (r, g, b, 0.35), `outline_color` (r, g, b, 1.0) with (r, g, b) per D4: 45 yellow (1.0, 0.90, 0.10), 135 blue (0.10, 0.55, 1.0), 225 green (0.20, 1.0, 0.35), 315 red (1.0, 0.15, 0.15).
8. to 11. Cliffs, in the same hole order: polygon `solid`, `layer_gap`, `base_layer` 2: the hole's outer quarter (centre c, hole angle psi, points c + 28 m (cos, sin)(psi + k) for k = -45 .. 45 degrees in 1-degree steps), then the far arc c + 90 m (cos, sin)(psi + k) for k = 45 .. -45.
   It fills the cave between floor and ceiling outward of the hole's outer quarter, so that quarter of the shaft wall runs on down to the floor (draft: "the quarter of the hole wall that faces away from the center goes directly over into the wall"), and its two radial side edges recede to the closing rim.

### Spawn zones

Eight convex pieces, two per quarter, in this order: team 1 for the quarter angle ranges (-90, 0) and (-180, -90), team 2 for (0, 90) and (90, 180).
Each range [lo, hi] shrinks to [lo + 10, hi - 10] degrees and splits at its middle into two pieces [a0, a1].
A piece is the polygon: the outer arc at 132 m from a0 to a1 in steps of (a1 - a0) / round((a1 - a0) / 2.5), then the corners at a1 and a0 at radius 108 / cos((a1 - a0) / 2), so the straight inner chord's midpoint lies at 108 m.
Convex pieces keep `buildSpawnZoneFills`' fan inside the zone (an annular sector is not star-shaped from its centroid; `probes/cave-revamp-1` failed `SpawnZoneMesh.EveryFillVertexOfEveryShippedMapSitsOnTheSpawnSurface` with it).
A piece covers about 1644 m^2 (the 35-degree sector to 132 m, 5322 m^2, less the triangle under its chord, 3678 m^2), so 6600 m^2 per team, about 9 % of the 72,600 m^2 open cave each: smaller than the gametypes row's "usually approx 25%" because the cave's own half is mostly plaza, trough and cliff; the outer band of a team's half is the part "close to its base".

### Manifest

`"name": "ubd_cave"`; `"skybox": {"sun": {"azimuth_deg": 51, "elevation_deg": 50, "diameter_deg": 4.24, "color": [0.30, 0.50, 1.0], "intensity": 0.6, "ambient": 0.65}}` (D9: 8 x 0.53 = 4.24); `cell_size_mm`, `refine`, the five layers, `"spawn_layer": 2`, `"overview_layer": 4`, `"regions"`, `"spawn_zones"`; no `"modes"` (CR-4).
The `# ISSUE 26-11-30-15 ...` comment line moves above the sun constants of the new generator, unchanged.

### Generator shape

- Module docstring: one paragraph of what the map is, the layer doctrine, then a "Contract (what the map test may pin)" section that states the relations of "Test contract" below in words and Layout field names, then the run line `python3 maps/ubd_cave_source/gen_cave.py [--check]`.
- `Layout` (frozen dataclass, values above), derived properties, height functions, pock-mark generation, region and zone builders, `build(lay) -> dict[str, bytes]` that renders the manifest (`json.dumps(..., indent=2) + "\n"`) and the five PNGs into memory.
- `main()`: build; with `--check`, compare each output byte for byte with the file next to the script and exit 1 printing `<name> differs` on the first mismatch, else 0; without it, write the files. Delete the old outputs the new generator no longer writes (none: layers 0-2 are overwritten, 3 and 4 are new).
- A guard before writing: every layer pair stays ordered (layer i <= layer i+1 at every sample) and every pock mark's D <= 2.0; on a violation print `refusing to write: <reason>` and exit 1.

`maps/BUILD.bazel`, next to `stalactite_gen_check_test`:

```
# The checked-in ubd_cave outputs are what gen_cave.py writes, byte for byte, and its
# layer-order and pock-depth guards pass.
py_test(
    name = "cave_gen_check_test",
    srcs = ["ubd_cave_source/gen_cave.py"],
    args = ["--check"],
    data = glob(["ubd_cave_source/ubd_cave*"]),
    legacy_create_init = False,
    main = "ubd_cave_source/gen_cave.py",
)
```

The `ubd_cave` genrule and `ubd_cave_source_files` stay as they are.

`src/unbound/render/cutaway_test.cc`: remove `"ubd_cave"` from the list in `CaveMapsWhoseTeamsSpawnUnderACeilingCutToTheGround` and add, in the same test, `EXPECT_EQ(cutawayLayer(loadIndexed("ubd_cave")), std::optional<std::size_t>{2});` with a one-line comment that its floor is layer 2 above a twin deep floor.

### Measured (probes)

`probes/cave-revamp-1/` (BASE `ba81b096e`; sanity: the fixture's layer 0 at the origin reads 1333.0 mm, its authored sample `round(1200 + 1200 sin(50/9) cos(50/11))`; no fixes):
- Bake: 5 layers, 11 regions, 0 structures, 1 m cells, 400 m; `ubd_cave.map.ubd` 13.96 MB; generator 0.36 s.
- Lips, at 10 angles (0, 17, 30, 45, 60, 90, 123, 200, 271, 333 degrees): 50 mm inside the inner lip the top is 10000 mm; 50 mm past it the column is open from 7000 mm up to the ceiling; 50 mm inside the outer lip open from 8500 mm; 50 mm past it the top is 11500 mm.
  At the trough centre the deep floor reads 7000 to 7539 mm (refined cells straddling the step), under the pipe's lowest ride point 9500 mm by at least 0.96 m.
- Cliffs, every hole at phi = -30, 0, 30 degrees: at 27.9 m from the hole centre the column is solid only up to the floor (11500), open above; at 28.1 m solid from below the floor to the top (50000); at 40 m the same.
- Bowl: top 2000 mm at the origin, 5500 mm at r = 24 m.
- Ceiling minus floor, minimum over 72 angles: 31.7 m at r = 48 m, 23.6 m at 101.3 m, 17.2 m at 125 m, 11.9 m at 145 m, 9.9 m at 152 m.
- Top within r <= 158 m: 48.70 m to 50.48 m.
- Generic tests on the new map: `terrain_shipped_faces_test`, `jet_clearance_test`, `region_test`, `refined_layered_maps_test`, `top_surface_test`, `overview_surface_test`, `map_catalog_test`, `default_config_files_test`, `net_session_test`, `client_session_test` pass; `cutaway_test` fails only on `ubd_cave` (layer 2, expected 0: the change above); `spawn_zone_mesh_test` failed on the annular zones (fixed by the convex pieces).

`probes/cave-revamp-2/` (round 2, BASE `ba81b096e`, cumulative patch with the convex zones; sanity 1333.0 mm again; no fixes): `spawn_zone_mesh_test` passes entirely (32 tests); `spawnSurfaceHeight` reads 11500 mm at r = 120 m on -45, -135, 45, 135, -20, -160 degrees; the lip readings are unchanged; `cutaway_test` fails only on `ubd_cave` expecting 0, actual 2.
The generator in `probes/cave-revamp-2/probe.patch` is the reference for the height functions, regions and zones; the coder rebuilds it into the shape below, with the numbers unchanged.

### Blast radius

- No header changes. `//maps:ubd_cave` has 70 dependents (46 tests, most through `//maps:all`); they re-run on the new map, no C++ target recompiles except `cutaway_test` and the new map test.
- Size: `gen_cave.py` rewritten (about 350 lines with the docstring), 6 generated outputs, `maps/BUILD.bazel`, `cutaway_test.cc`; tester adds one test file and its BUILD block. Two packages; about 60-80 coder turns.

### Derived data

- `ubd_cave.map.ubd` (build product) and the copies `./play` reads after `cp -f bazel-bin/maps/*.map.ubd maps/`.
- Kernel hash, snapshot, wire: unchanged (map data only).
- Replays recorded on the old `ubd_cave` no longer match its geometry; `replays/outdated/` already holds the old cave's, nothing re-captures.
- `docs/status/maps.md`: one bullet for the new `ubd_cave` (orchestrator, at merge).

## Acceptance criteria

- `python3 maps/ubd_cave_source/gen_cave.py` on the committed tree leaves `git status` clean; `bazel test //maps:cave_gen_check_test` passes.
- `maps/ubd_cave_source/` contains exactly `gen_cave.py`, `ubd_cave.json` and `ubd_cave_layer0.png` .. `ubd_cave_layer4.png`.
- `gen_cave.py` holds every number of the map in `Layout` (no numeric literal in the height, region or zone builders other than 0, 1, 2, 0.25, 0.75, 1.6, 4, the 1-degree and 2.5-degree tessellation steps, 45, 90, 180 and unit conversions) and its docstring has a "Contract" section.
- `ubd_cave.json` has 5 layers, `refine` 2, `cell_size_mm` 2000, `spawn_layer` 2, `overview_layer` 4, no `modes`, 11 regions in the order above, 8 spawn zones (4 per team, team 1 first), sun `diameter_deg` 4.24 and `color` [0.30, 0.50, 1.0].
- `bazel build //maps:ubd_cave` succeeds.
- `cutaway_test` expects layer 2 for `ubd_cave` and 0 for the other four maps; it passes.
- The tester's `ubd_cave_map_test` passes.
- `tools/merge_gate.sh --config=quiet` passes (unit stage; smoke deferred on the branch).

## Test contract

No public function changes; the contract is the baked map's, read through `loadMap("maps/ubd_cave.map.ubd")`, `solidIntervals`, `layerSurfaceAt`, `spawnSurfaceHeight` and the `GameMap` fields.
The tester writes `src/unbound/world/ubd_cave_map_test.cc` (`cc_test` `//src/unbound/world:ubd_cave_map_test`, `data = ["//maps:ubd_cave"]`, deps `:map_data`, `:volume_sample`, `:spawn_surface`, gtest).
Let P = 10000 mm, O = 11500 mm, R = 101333.3 mm, inner lip I = 98935.4 mm, outer lip E = 105805.5 mm (the documented contract of D6, not tuning values).
Column checks (`solidIntervals`) sample angles at least 10 degrees from both axes and off the grid (e.g. 13, 33, 61, 118, 207, 299 degrees) and never within 40 m of the origin: CR-3's walls and CR-5's houses stand on the axes and CR-4's orb floats over the origin, and this test must stay true when they land.
Checks of layer heights (`layerSurfaceAt`) may use any angle.

- Shape: 5 layers, `cell_size_m` 1, 400 m square, `spawn_layer` 2, `overview_layer` 4, `flag_modes` none.
- Symmetry (gametypes row "maps are always symmetrical"): each layer's height at (x, y), (-x, y), (x, -y) agrees within 2 mm at off-grid points.
- Plaza: for r in [52 m, I - 50 mm], the top of the highest solid interval under the ceiling is P +- 1 mm.
- Outer floor: for r in [E + 50 mm, 132 m], it is O +- 1 mm.
- Trough: for r in [I + 50 mm, E - 50 mm] no solid lies between 9500 mm (the pipe's lowest ride point) and the ceiling; the highest solid top below the ceiling is at most 8500 mm. (CR-3 lays the pipe into this slot and rewrites this one check.)
- Bowl: layer 2 at the origin is P - 8000 +- 1 mm; for 0 < r < 48 m layer 2 lies below P.
- Crater and holes open to the sky: at r = 42 m (inside the 48 m crater, outside the 40 m orb keep-out) and at 27.9 m from each hole centre at angles within 44 degrees of the hole's outward direction, the column's last solid interval ends at the floor (no solid above it, no upper bound missing).
- Cliffs: at 28.1 m and 40 m from each hole centre, at angles within 44 degrees of the hole's outward direction, the column is one solid interval from below the floor up to layer 4's height there (+- 1 mm); at 28.1 m toward the map centre the cave between floor and ceiling is open.
- Hole colours: the map has exactly 4 regions that are `void` circles on `base_layer` 3 with radius 28 m, centred 112 m from the origin on the four bisectors; the one in each quadrant carries the D4 outline colour of that quadrant (NE yellow, NW blue, SW green, SE red).
- Clearance: ceiling minus floor is at least 20 m on the circle r = R, at least 15 m on r = 125 m and at least 10 m on r = 145 m (every 5 degrees): the head room CR-3's tunnels and CR-5's houses rely on.
- Top: within r <= 158 m and outside the crater and hole circles, layer 4 lies in [48 m, 52 m] (pock marks at most 2 m deep); at r >= 193 m (one authored cell diagonal past the 190 m crest, where every refined cell's corners are on the crest) it is 80 m +- 2 mm.
- Spawn zones: 8 zones, 4 with team 1 whose every vertex has y < 0 and 4 with team 2 whose every vertex has y > 0; every vertex lies between 108 m and 132.01 m from the origin and at least 10 degrees from both axes; `spawnSurfaceHeight` at each zone's vertex average is O +- 1 mm.
- Sun: `skybox.sun` present, diameter 8 x 0.53 degrees within 0.01 degrees (in the stored unit), blue channel larger than red and green.
- Smoke scenario: load the map, `buildRegionIndex`, and for each team pick its first zone's vertex average: `spawnSurfaceHeight` is O, and `solidIntervals` there shows open cave from O up to the ceiling.

Do not test: the pock marks' positions, count or seed; the ceiling and top profile shapes between the stated bounds; region point counts; the PNG bytes (the `--check` test owns those); anything about the fixture map.

## Playtest steps

None new: the shell's look is judged with the walls and highway in place (CR-3).
Held rewording for the orchestrator (steps that describe the old cave; apply at the branch end):
- P-MAP-38: "along the cave's long dividers and shafts" becomes "along the cave's hole cliffs, the trough lips and the shafts".
- P-MAP-43, the `/force map ubd_cave` sub-bullet: "the minimap shows the roof as a light field with five dark shaft holes" becomes "the minimap shows the crater top: a disc inside its rim ring with five dark shaft holes".
P-REN-69, P-REN-139 (c) and P-MAP-37 stay valid for the new cave as written.

## Sequencing

1. Rewrite `gen_cave.py` (Layout, functions, builders, guard, `--check`, docstring) and run it; commit the generator with its six outputs.
   `bazel build //maps:ubd_cave` passes. The tree is red in `cutaway_test` until step 3; steps 1-3 land as consecutive commits in one coder run.
2. Add `//maps:cave_gen_check_test`; it passes.
3. Change `cutaway_test.cc` as in Design; `bazel test //src/unbound/render:cutaway_test //src/unbound/render:spawn_zone_mesh_test` pass.
4. `tools/merge_gate.sh --config=quiet`.

Disjoint from CR-4 except `ubd_cave.json`/`gen_cave.py`; CR-3 to CR-5 build on this plan and do not run in parallel with it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API; the map contract is in Test contract.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
