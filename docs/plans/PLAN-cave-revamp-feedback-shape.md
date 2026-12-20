# PLAN-cave-revamp-feedback-shape: smaller middle hole, arched wall ends, deeper bowl, bigger pock marks, round play area, sky image

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: docs/backlog/improve-cave-feedback-round1.md (in `main`'s checkout): "half radius of middle hole"; "the walls lower end shall remain where it is, its upper end go to the hole edge using an arch shape"; "the bowl ... may be double as deep at the lowest point"; "use a round out of bound grids"; "the crater on top can be double in size (all dimensions)"; "why is there no blue moon visible? its shade is there but it is not drawn in the sky?". Piece CR-10 of docs/plans/PLAN-RUNWAY-cave-revamp.md, decisions F1, F2, F4 (developer, 2026-12-21).
Concept sources: guidance/unbound - gametypes.csv row "maps: are always symmetrical, ..." (every change keeps both mirror symmetries).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The first feedback round's shape changes to `ubd_cave`:
- The ceiling's middle hole shrinks from 48 m to 24 m.
- The walls keep their foot at 48 m on the plaza and reach inward over an arch to the hole's edge.
- The bowl is twice as deep.
- The top's pock marks are twice as big.
- The play area is a circle.
- The blue sun's disc is drawn: the map gets a sky image, and the sky shader draws the disc only on maps with one.

## Scope

- In:
  - `maps/ubd_cave_source/gen_cave.py`: Layout changes and new fields, the middle-hole region, `arch()`, the wall box's new extent and fourth cut, the arch sectors, `sky_png()`, the manifest's `skybox.equirect`/`face_size` and `play_bounds`, `main` creating the `skybox/` folder; the Contract docstring; regenerated `ubd_cave.json`, layer PNGs and the new `skybox/ubd_cave_sky.png`.
  - `maps/BUILD.bazel`: `cave_gen_check_test`'s `data` glob also takes `ubd_cave_source/skybox/*`.
  - `src/unbound/world/ubd_cave_map_test.cc`: the three tests that pin the old crater, bowl and pock numbers follow the new contract (coder, step 2, so the tree stays green); the tester adds the new checks.
- Out:
  - The hole wedges (feedback item "the lower wall segments that come in to the colored holes ...": CR-11), the dressing (house outline colours, obsidian highway, obsidian bowl paint, crystals, rocks: CR-13).
  - The sun's position (stays at azimuth 51, elevation 50, F4).

## Current state (branch `feature/cave-revamp` at f6913c58f)

- `gen_cave.py` `Layout`: `crater_radius_m` 48 is the ceiling crater's radius (`regions()`: `circle(0, 0, crater_radius_m, "void", 3)`), the bowl's radius (`floor_height`), the walls' inner end (`wall_inner_m` 48) and the pock marks' keep-out (`pock_marks`). `bowl_depth_m` 8; pock radius 4-10 m, depth 0.8-2.0 m, `pock_depth_max_m` 2.0 (also the guard's limit). `ceiling_height(lay, x, y)` is the domed ceiling (43.43 m at r 24.1 m).
- `walls_and_highway()`: per axis a box from `wall_inner_m` to `wall_outer_m` (`mid_m`, `half_m`), z `wall_bottom_m` 6 to `wall_top_m` 45, with three cuts (highway tunnel, outer tunnel, cellar passage), then the two `wall_tunnel()` linings; then the highway bend.
- `build()` writes `skybox.sun` only, so `GameMap::skybox.face_size` is 0 and `sunDisc()` (`src/unbound/render/sky.hpp:44`: "Empty when ... `map.skybox.face_size == 0` (the disc is part of the skybox pass)") draws no disc, while the sun still lights the map.
- A sky image: `maps/ubd_skatepark_source/gen_skatepark.py` `write_sky()` (8-bit RGB equirect, zenith row to horizon at mid-height) and its manifest `"skybox": {"equirect": "skybox/ubd_skatepark_sky.png", "face_size": 128, ...}`. `maps_sources()` (`maps/maps.bzl`) globs `<source>/**`, so the bake sees a `skybox/` subfolder.
- `"play_bounds"` (`src/unbound/world/map_compile_lib.hpp:289`): `"shape": "circle"` with `"center_mm"` and `"radius_mm"`; colour and grid spacing default.
- `ubd_cave_map_test.cc` pins the bowl at 8 m (`BowlFloorIsEightMetresUnderThePlazaAtTheOriginAndBelowItInsideTheCrater`), the crater open from floor to sky at 48 m (`CraterIsOpenFromTheFloorToTheSky`) and the top within 2 m of 50 m (`TopIsWithinTwoMetresOfFiftyMetresInsideThePocks`).

## Design

Module: `maps` (data), one test file in `world`, one BUILD glob. No C++ outside tests.

### Layout

| field | value | source |
|---|---|---|
| `middle_hole_radius_m` (new, after `crater_radius_m`) | 24.0 | F2: "half radius of middle hole" |
| `crater_radius_m` | 48.0 (unchanged) | stays the bowl's radius, the walls' foot and the pock keep-out |
| `bowl_depth_m` | 16.0 | "double as deep" |
| `pock_radius_min_m`, `pock_radius_max_m` | 8.0, 20.0 | F1: pock marks doubled |
| `pock_depth_min_m`, `pock_depth_max_m` | 1.6, 4.0 | F1 |
| `arch_split_deg` (new) | (135, 140, 150, 165, 180) | engineering: sector ends of the arch's upper fill (below) |
| `bounds_radius_m` (new) | 200.0 | "a round out of bound grid": the circle inscribed in the 400 m map |
| `sky_size`, `sky_face_size` (new) | (256, 128), 128 | the skatepark's sky |
| `sky_zenith`, `sky_horizon` (new) | (0.02, 0.03, 0.06), (0.10, 0.11, 0.14) | engineering: a dark sky under which the blue sun reads |

### Middle hole

`regions()`: the ceiling crater circle takes `middle_hole_radius_m`. Between 24 m and 48 m the ceiling and the rock above it now close over the bowl's rim.

### The arch (`arch(lay, deg)`, returning `(u_end, rho, z_s, arcs)`)

In a wall's own frame (u outward along its axis, z up):
- The wall ends at `u_end = middle_hole_radius_m + hidden_overlap_m` (24.1 m), just outside the hole, so its end face lies in the rock above the ceiling.
- The arch is the circle of radius `rho = wall_inner_m - u_end` (23.9 m) about `(u_end, z_s)`, with `z_s = ceiling_height(lay, u_end, 0) - rho` (19.531 m). It runs from the pier top `(wall_inner_m, z_s)` to the ceiling at `u_end`.
- Under the circle, and below `z_s` inside `wall_inner_m`, the wall is open; it stands from the circle up to `wall_top_m`.
- The wall box spans `u_end` to `wall_outer_m` (`mid_m = (u_end + wall_outer_m) / 2`, `half_m = (wall_outer_m - u_end) / 2`), with a fourth cut: u from `u_end - 1` to `wall_inner_m`, z from `wall_bottom_m - 1` to `z_s + rho`, across `cut_half_y`.
- Arc sectors fill the cut back outside the circle: arcs at `(u_end, 0, z_s)` (rotated by the wall's yaw), `yaw_deg` the wall's, `length_mm` 2 (`wall_half_thickness_m` + `lining_proud_m`), `radius_mm` rho, sweep `[s0, s1]` for the sectors (90, 135), then consecutive pairs of `arch_split_deg`.
  - Each sector's thickness is `far - rho + hidden_overlap_m`, with `far = rho / cos(45 deg)` for the first sector and `rho / cos(180 - s0)` for the others: just enough to reach the cut's far edge over its sweep.
  - One quarter ring of constant thickness would rise to 53.4 m and out through the top; the split keeps every sector inside the rock.
- `arch()` in `probes/cave-revamp-6/probe.patch` is the reference; rebuild it in the generator's style with the numbers unchanged. The wall loop appends the sectors after the two tunnel linings.

### Sky and bounds

- `sky_png(lay)` as in the probe's patch (the skatepark's `write_sky` with the Layout's colours, built in memory); `build()` puts it at `outputs["skybox/ubd_cave_sky.png"]`.
- The manifest gains `skybox.equirect` = `"skybox/ubd_cave_sky.png"` and `skybox.face_size` = `sky_face_size`, plus `"play_bounds": {"shape": "circle", "center_mm": [0, 0], "radius_mm": mm(bounds_radius_m)}`.
- `main` creates each output's folder before writing; `--check` compares the sky image too.

### Measured (`probes/cave-revamp-6/`, BASE f6913c58f; sanity: the outer floor at r 125 m, 20 degrees reads 11500.0 mm; one compile fix in the probe test only)

- Bake: 430 structures after cut expansion, 15 regions, 5 layers, 14.44 MB. 40 pock marks placed (10 per quadrant of the 12 asked; the clearances leave no room for more).
- Bowl: layer 2 is -6000 mm at the origin, 1003 mm at r 24 m and 9997 mm at r 48 m. Deep floor at the origin: -9000 mm, inside the 16-bit range (`z_zero_mm` -10000).
- Middle hole at 20 degrees: open to the sky at r 10, 20, 23.5 m; at r 24.5 m the rock spans 43.41 to 50 m; at 30 m, 43.12 to 50 m.
- Arch, all four walls, v in {-1.9, 0, 1.9} m:
  - Every u from 24.2 to 47.9 m is open up to the circle's height (within 20 mm) and occupied from there to the wall top. At u 42 and 46 m two sectors reach 45.2 and 45.4 m, inside the rock.
  - u 24.0 m is free of structure.
  - u 48.1 and 52 m are one run from 6 to 45 m.
- No structure rises above the top surface: the worst structure top is 3375 mm below it.
- Top between r 52 and 158 m: 47.34 to 50.91 m.
- `skybox.face_size` 128 with the sun present; `play_bounds` is a circle of radius 200000 mm.
- Tests:
  - The generic map tests pass: `cutaway`, `terrain_shipped_faces`, `spawn_zone_mesh`, `camera_boom_maps`, `jet_clearance`, `region`, `top_surface`, `overview_surface`, `refined_layered_maps`, `map_catalog`, `flag_presence` (ftdm on `ubd_cave`) and `ubd_cave_walls_sim` (tunnels, doors, hatches, passage, highway).
  - `ubd_cave_map_test` fails exactly the three tests named in "Current state".
  - `cave_gen_check_test` fails because its `data` glob misses `skybox/`.

### Blast radius

- No header changes; `//maps:ubd_cave`'s dependents re-run.
- Files: `gen_cave.py`, `ubd_cave.json`, 5 layer PNGs, the sky PNG, `maps/BUILD.bazel`, `ubd_cave_map_test.cc`. About 50 coder turns.

### Derived data

- `ubd_cave.map.ubd` (build product), the checked-in generator outputs (above). Kernel hash, snapshot, wire: unchanged. `docs/status/maps.md` (orchestrator).

## Acceptance criteria

- `bazel test //maps:cave_gen_check_test` passes (its glob covers `skybox/`); the generator writes every output and `--check` is clean after a rerun.
- `ubd_cave.json` has the crater region at `middle_hole_radius_m`, four wall boxes from `u_end` with four cuts each, 4 x 5 arch sectors, `skybox.equirect`, `skybox.face_size` and a circular `play_bounds`, all from `Layout` fields.
- `bazel build //maps:ubd_cave`, the tester's tests and `tools/merge_gate.sh --config=quiet` pass.

## Test contract

`src/unbound/world/ubd_cave_map_test.cc`. The coder rewrites the three tests to these statements; the tester adds the rest. Structure columns are sampled with `structureContainsPoint` over `map.structures`.
- Bowl: layer 2 at the origin is `plaza_m - bowl_depth_m` (-6000 mm) within 5 mm, below the plaza everywhere inside r 47 m, and the plaza at r 48.5 m.
- Middle hole: at angles 20, 110, 200, 290 degrees (off the walls), the column at r 23 m is open from the floor to the sky (solidIntervals: one interval, ending at layer 2), and the column at r 25 m has solid between the ceiling and the top (an interval whose lower bound is within 50 mm of layer 3 there).
- Arch, every wall, v in {-1.9, 0, 1.9} m, u in {24.5, 30, 36, 42, 47.5} m: the structure column is free from layer 2 up to `z_s + sqrt(rho^2 - (u - u_end)^2) - 0.05 m` and occupied from `+ 0.05 m` above it to `wall_top_m - 0.05 m`. Here `z_s`, `rho` and `u_end` are recomputed from the map: `u_end` = 24.1 m, `rho` = 23.9 m, `z_s` = layer 3 at (u_end, 0) minus rho. At u = 23.9 m no structure lies under 50 m; at u 48.5 and 60 m the column is occupied from 6.05 to 44.95 m.
- Nothing pokes out: at u in [24.5, 60] m (step 0.5 m) and v in {-2.1, 0, 2.1} m on every wall, the highest occupied structure height is below layer 4 there.
- Top: inside `pock_max_centre_m` and outside r 52 m, layer 4 lies within 4 m below and 1 m above `top_m` (pock marks at most `pock_depth_max_m` deep, rims at most a quarter of it high); past `top_rim_crest_m` it is `top_m + top_rim_rise_m` (unchanged).
- Sky and bounds: `map.skybox.face_size` > 0 and `map.skybox.sun` holds a value; `map.play_bounds` is a circle centred at the origin with radius 200000 mm.
- Every other existing check stays as is. The physics sim test is unchanged; it already passes on the new map.
- Do not test: the pock count, the arch sectors' count or thicknesses, the sky image's pixels.

## Playtest steps

Held for the branch end (area MAP), `./play --host`, `/force map ubd_cave`, 3D, 1280x720:
- From the plaza beside a wall, look up the wall's inner end: Correct: the wall rises from its foot at the bowl's edge, curves over in a round arch and meets the ceiling at the middle hole's rim; the bowl shows under the arch. Wrong: a step, a flat corner or a slit of sky between the arch and the ceiling.
- From the bowl's lowest point, look up through the middle hole and then out of a coloured hole: Correct: a dark sky; through a coloured hole the blue sun's disc is visible where the shading says it is. Wrong: no disc anywhere in the sky.
- Fly toward the map's corner on the top: Correct: the out-of-bounds grid is a circle around the map. Wrong: a square grid.
Supersedes the wording of the held P-MAP-38 line that names the crater at 48 m, if any (orchestrator: reword at the branch end).

## Sequencing

1. `gen_cave.py` (Layout, region, `arch()`, wall box and cut, sectors, `sky_png()`, manifest, `main`), `maps/BUILD.bazel` glob; regenerate; `bazel build //maps:ubd_cave`, `bazel test //maps:cave_gen_check_test`.
2. The three `ubd_cave_map_test.cc` rewrites; `tools/merge_gate.sh --config=quiet`.

Step 1 alone leaves `ubd_cave_map_test` red on those three tests; do both steps before handing off. Touches `gen_cave.py`, so it never runs in parallel with CR-11 or CR-13.

## Open questions

None.

## Ready checklist (planner)

- [x] No API; every number has a source and was recomputed (u_end, rho, z_s, sector heights: 45.4, 46.55, 46.19, 44.27 m against a top of at least 47.3 m).
- [x] Current-state claims cited from code read on f6913c58f.
- [x] Geometry carries the probe (`probes/cave-revamp-6/`, sanity passed); derived data listed.
- [x] Playtest steps absolute; no "with tests" in coder steps.
- [x] No new dependency edge; blast radius filled; within size limits.
- [x] Simulation invariants hold (map data only).
- [x] Open questions empty.
