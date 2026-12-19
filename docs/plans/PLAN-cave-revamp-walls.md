# PLAN-cave-revamp-walls: four divider walls with circular tunnels, and the ring highway

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: docs/backlog/map-rework-cave.md ("4 walls along the compass axes ... 2 perfectly circular tunnels through each ...", "Highway is a circular pipe with a 6m radius, and 1m thickness; though only the lower part ..."; piece CR-3 of docs/plans/PLAN-RUNWAY-cave-revamp.md, decisions D2, D6, D7)
Concept sources: guidance/unbound - gametypes.csv row "maps: are always symmetrical, ..." (the walls and the highway keep both mirror symmetries)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The cave gets its four quarters: a 4 m wall on each compass axis from the crater rim to the cave edge, each pierced by two perfectly circular tunnels, one for the ring highway (radius 6 m) and one small one near the edge (radius 1.5 m, one heavy at a time), and the highway itself, the lower part of a 6 m pipe running in a full circle through all four walls, its lips flush with the plaza and the outer floor that CR-2 cut for it.
The quarters, the highway loop and the chokepoint tunnels are what make the map play as an arena.

## Scope

- In:
  - `maps/ubd_cave_source/gen_cave.py`: ten `Layout` fields, a `walls_and_highway()` builder, `"structures"` in the manifest; regenerated `ubd_cave.json`.
  - Tests (tester): the map test's wall, tunnel and highway checks; a physics test of passing the tunnels.
- Out:
  - Houses and cellars (CR-5), the orb (CR-4; if CR-4 merged first, its sphere stays the manifest's first structure and the walls follow it).
  - Structure colours beyond the map default; tunnel mouth trims; any change to the terrain, regions or zones of CR-2.
  - A test that two heavies cannot pass side by side (no agent-agent collision is involved; it is a geometric fact, below).

## Current state

- Depends on CR-2 (`PLAN-cave-revamp-shell.md`) merged: `gen_cave.py` with `Layout`, `build(lay)`, `--check`, `//maps:cave_gen_check_test`; plaza `plaza_m` 10, outer floor 11.5, `highway_radius_m` 101.3333, `inner_lip_m` 98.9354, `outer_lip_m` 105.8055 (the trough's exact lips), crater radius 48, `pipe_radius_m` 6, `pipe_bottom_below_plaza_m` 0.5; ceiling minus floor at least 23.6 m on the highway circle, 11.9 m at r = 145 m; the top layer at least 48.7 m inside r = 158 m and rising to 80 m past 190 m (`probes/cave-revamp-1`).
- Structure manifest keys (as in `maps/ubd_skatepark_source/ubd_skatepark.json` and `maps/arx_novena_ta_source/arx_novena_ta.json`): box `{"kind": "box", "center_mm", "half_mm", "yaw_deg", "cuts": [{"center_mm", "half_mm"}]}` (a cut is a box in the host's yaw-local frame, centred `center_mm` from the host centre, subtracted at bake; it may reach past the host); arc `{"kind": "arc", "center_mm", "yaw_deg", "length_mm", "radius_mm", "thickness_mm", "sweep_start_deg", "sweep_deg"}` (extruded along local y; `sweep_deg` 360 is a closed ring; concave by default, the ride surface at `radius_mm`, the wall outward to `radius_mm + thickness_mm`); bend `{"kind": "bend", "center_mm", "yaw_deg", "bend_radius_mm", "bend_deg", "radius_mm", "thickness_mm", "sweep_start_deg", "sweep_deg"}` (the arc's cross-section revolved about the vertical axis; sweep angles measured from straight below the axis, positive toward local +x = outward) (`unbound/structure/structure_primitive.hpp`).
- `solidIntervals` (`src/unbound/world/volume_sample.hpp`) reads terrain and regions only; structures are read by `structureContainsPoint` (`src/unbound/world/structure_contains.hpp`, target `//src/unbound/world:structure_contains`) and by the physics contacts.
- Physics test helpers to copy: `src/unbound/physics/cave_sim_test.cc` (`makeAgent`, `setVelocity`, `xMm`/`yMm`/`zMm`, `stepAgent` = `step(s, input, k_step_now, map, freeHeading()).state`, `feetInsideSolid`); a suit is set with `state.spawn.suit_type`; `PlayerInputState::controls.ski_held` keeps a body's speed on level ground (`unbound/state/controls.hpp`); the physics tick is 10 ms.

## Design

Module: `maps` (data); tests in `world` and `physics`. No C++ outside tests, no new dependency edge.

### Layout fields (values as probed, `probes/cave-revamp-4/`, BASE `ba81b096e`)

| field | value | source |
|---|---|---|
| `wall_inner_m`, `wall_outer_m` | 48.0, 184.0 | D7: from the crater rim (`crater_radius_m`) to the closed rim (`rim_outer_m`) |
| `wall_half_thickness_m` | 2.0 | draft "Wall thickness is 4m" |
| `wall_bottom_m`, `wall_top_m` | 6.0, 45.0 | engineering: below the deep floor (>= 7 m under the walls), above the ceiling everywhere (<= 41.7 m), below the top (>= 48.7 m) |
| `pipe_thickness_m` | 1.0 | draft "1m thickness" |
| `highway_lining_thickness_m` | 2.6 | engineering: lining outer radius 8.6 m >= 6 sqrt(2) = 8.49 m, the half-diagonal of the square cut |
| `outer_tunnel_radius_m` | 1.5 | D2 |
| `outer_tunnel_at_m` | 145.0 | engineering: 7 m inside the open cave edge (152 m); ceiling 11.9 m over the floor there |
| `outer_lining_thickness_m` | 0.7 | engineering: outer radius 2.2 m >= 1.5 sqrt(2) = 2.12 m |

Derived (in the builder, not stored): highway axis height `plaza_m - pipe_bottom_below_plaza_m + pipe_radius_m` = 15.5 m; outer tunnel axis `plaza_m + outer_rise_m + outer_tunnel_radius_m` = 13.0 m (its circle's lowest point lies on the 11.5 m floor); the pipe's lip angles `acos((6 - 0.5) / 6)` = 23.556 degrees inward and `acos((6 - 0.5 - 1.5) / 6)` = 48.190 degrees outward.

### Structures, in this order (after CR-4's sphere if it is already there)

For k = 0, 1, 2, 3 (axis angle a = 90 k degrees, c = cos a, s = sin a; mid-wall distance m = (48 + 184) / 2 = 116 m):
1. Wall box: centre (m c, m s, (6 + 45) / 2), half (68, 2, 19.5) m, `yaw_deg` a, two cuts:
   - highway: centre (101.3333 - 116, 0, 15.5 - 25.5) m, half (6, 3, 6) m;
   - outer: centre (145 - 116, 0, 13 - 25.5) m, half (1.5, 3, 1.5) m.
2. Highway lining: closed arc at (101.3333 c, 101.3333 s, 15.5) m, `yaw_deg` a, `length_mm` 4000, `radius_mm` 6000, `thickness_mm` 2600, `sweep_start_deg` 0, `sweep_deg` 360.
3. Outer lining: closed arc at (145 c, 145 s, 13) m, `yaw_deg` a, `length_mm` 4000, `radius_mm` 1500, `thickness_mm` 700, `sweep_start_deg` 0, `sweep_deg` 360.

Then the highway: one bend at (0, 0, 15.5) m, `yaw_deg` 0, `bend_radius_mm` 101333.333, `bend_deg` 360, `radius_mm` 6000, `thickness_mm` 1000, `sweep_start_deg` -23.556344, `sweep_deg` 71.746..., i.e. from the inner lip angle to the outer lip angle (compute both from the Layout with `acos`, round to 6 decimals as the probe did).

Each lining fills the square cut outside its circle, so each tunnel is an exact circle in the wall's faces; the straight lining and the curved highway differ by at most 2 cm across the 4 m wall (101.3 m bend radius), which the ride probe crossed at 91-94 % of its speed.
`walls_and_highway()` in `probes/cave-revamp-4/probe.patch` (`maps/ubd_cave_source/gen_cave.py`) is the reference; the coder rebuilds it into the generator's style with the numbers unchanged.
The module docstring's Contract gains the walls, tunnels and highway as relations (those of Test contract).
Geometric fact for the docstring, not a test: with the heavy's capsule (radius 0.7 m, height 2.2 m) standing in the 1.5 m tunnel, its farthest point is 1.1 m from the axis; two heavies side by side reach 1.506 m, so only one fits.

### Measured (probes)

`probes/cave-revamp-3/` (BASE `ba81b096e`; sanity 1333.0 mm): the walls and highway bake (69 structures after the cuts expand; 13.97 MB); the generic map tests pass on it (`terrain_shipped_faces`, `spawn_zone_mesh`, `refined_layered_maps`, `jet_clearance`, `region`, `top_surface`, `overview_surface`, `camera_boom_maps`; `cutaway_test` fails only on the expectation CR-2 changes); CR-2's terrain readings are unchanged.
`probes/cave-revamp-4/` (cumulative; sanity 1333.0 mm in both tests; no fixes):
- Structure runs, every wall, at 0 and +-1.9 m across: outer tunnel axis [6000, 11500] and [14500, 45000] (open 11.5 to 14.5 m); highway tunnel axis [6000, 9500] and [21500, 45000] (open 9.5 to 21.5 m); 10 m from both tunnels (r = 125 m) one run [6000, 45000]; 1.4 m beside the outer axis open 12.45 to 13.55 m; 5.9 m beside the highway axis open 14.4 to 16.6 m (both on their circles).
- Highway at 20 degrees: the ride surface's top is 9500 mm at r = R, 9840 at R +- 2 m (D6: 15.5 - sqrt(36 - 4) = 9.843), 9900 at the inner lip + 0.2 m, 11250 at the outer lip - 0.2 m.
- Skiing (ski held, 6 m/s) along +y through the +x wall's outer tunnel: heavy, medium and light all cross, never inside a structure (heavy 231 ticks, end speed 4.57 m/s); the control run on open floor crosses (5.83 m/s).
- Skiing along the highway bottom through the +x wall, counter-clockwise: heavy at 20 m/s crosses, end 18.66 m/s (93 %); light at 20 m/s 18.27 m/s (91 %); heavy at 40 m/s 37.60 m/s (94 %); never inside a structure.

### Blast radius

- No header changes; `//maps:ubd_cave`'s 70 dependents re-run.
- Size: `gen_cave.py`, `ubd_cave.json` (PNGs unchanged); tester: the world map test and one new physics test with its BUILD block. About 40 coder turns.

### Derived data

- `ubd_cave.map.ubd` (build product). Kernel hash, snapshot, wire: unchanged. `docs/status/maps.md` bullet (orchestrator).

## Acceptance criteria

- `bazel test //maps:cave_gen_check_test` passes; rerunning the generator leaves `git status` clean; the PNGs are unchanged (`git diff --stat` lists none).
- `ubd_cave.json` holds 4 boxes with 2 cuts each, 8 closed arcs and 1 bend with the values of Design (plus CR-4's sphere if merged), all built from `Layout` fields.
- `bazel build //maps:ubd_cave` succeeds; the tester's tests pass; `tools/merge_gate.sh --config=quiet` passes.

## Test contract

Let a structure column at (x, y) be the set of heights z in [0, 50 m], sampled every 10 mm, where `structureContainsPoint(p, {x, y, z})` holds for some `p` in `map.structures`; "along" and "across" are a wall's own axis (outward) and its normal.
All four walls (a = 0, 90, 180, 270 degrees) are checked the same way.

`src/unbound/world/ubd_cave_map_test.cc` (extend; deps `:structure_contains`):
- Wall body: at along in {60, 80, 135, 170} m (clear of both tunnels and of CR-5's cellar passage at 122.5-125.5 m) and across in {-1.9, 0, 1.9} m the column is occupied from at most 6.1 m to at least 44.9 m without a gap; at along 60, 80 and 170 m and across +-2.1 m no structure occupies [12 m, 40 m].
- Highway tunnel: at along = R (101.3333 m), across in {-1.9, 0, 1.9}: open over [9.52 m, 21.48 m], occupied at 9.48 m and at 21.52 m; at along = R + d for d in {3, -3, 5.9} m the open span is [15.5 - sqrt(36 - d^2) + 0.02, 15.5 + sqrt(36 - d^2) - 0.02] m and its two ends +-0.04 m outside are occupied (a circle of radius 6 m about (R, 15.5 m)).
- Outer tunnel: the same at along = 145 m about z 13 m with radius 1.5 m (d in {0, 1, -1, 1.4} m).
- Highway: at angles 20, 70, 160, 250, 340 degrees and s in {-2.2, -1, 0, 2, 4.2} m (r = R + s), the highest occupied height below 15 m is 15.5 - sqrt(36 - s^2) m within 20 mm; at r = I - 0.1 m and r = E + 0.1 m nothing is occupied above the floor (the pipe ends at its lips).
- Symmetry: the structure columns at (x, y), (-x, y) and (x, -y) are equal at the sample points above.
- CR-2's checks stay as they are (they read terrain, or sample columns 10 degrees off the axes).

`src/unbound/physics/ubd_cave_walls_sim_test.cc` (new; `cc_test` `//src/unbound/physics:ubd_cave_walls_sim_test`, `data = ["//maps:ubd_cave"]`, deps as `cave_sim_test` plus `//src/unbound/world:structure_contains`):
- Outer tunnels: for each wall and each suit (light, medium, heavy), a body standing 6 m before the wall on the tunnel's line, feet 50 mm over the 11.5 m floor, moving 6 m/s along the wall normal with `ski_held` and energy refilled each tick, is 6 m past the far face within 600 ticks; no tick ends with the feet in terrain (`insideSolid`) or a body point (feet + 0.3 m, mid-height, head - 0.3 m) inside a structure.
- Highway: for each wall, a heavy and a light on the ride bottom (r = R, feet at 9.55 m) 12 degrees before the wall, moving 20 m/s tangentially toward it with `ski_held`, reach 6 degrees past it within 900 ticks with at least 70 % of the start speed, never inside terrain or a structure.
- Smoke: the heavy's run through the +x wall's outer tunnel above, through the app's `step`.
- Do not test: exact end speeds or tick counts, the lining thicknesses, the structure count, two bodies in the tunnel.

## Playtest steps

Held for the branch end (area MAP): `./play --host`, `/force map ubd_cave`, 3D, 1280x720, heavy, then light:
- Ski the highway one full lap at speed: Correct: the pipe runs as one smooth trough through all four walls; its lips meet the plaza and the outer floor without a step or a gap; each wall tunnel is a round hole the pipe passes through. Wrong: a jolt, a lip or a seam at a tunnel mouth; a crack between pipe lip and floor; a square corner visible in a tunnel.
- Walk through each outer tunnel as a heavy: Correct: it passes upright at a walk; the hole is a clean circle in both faces. Wrong: the heavy sticks, crouches or is pushed back.
- Look along each wall from the plaza: Correct: the walls run from the crater rim into the cave edge and up into the ceiling with no slit of sky or rock edge showing at the top. Wrong: a gap between wall top and ceiling, or the wall showing through the crater top.
Supersedes none.

## Sequencing

1. `Layout` fields and `walls_and_highway()` in `gen_cave.py`, `"structures"` in the manifest; regenerate; `bazel build //maps:ubd_cave` and `bazel test //maps:cave_gen_check_test`.
2. `tools/merge_gate.sh --config=quiet`.

Runs after CR-2; touches `gen_cave.py`, so never in parallel with CR-4 or CR-5.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric and manoeuvre premises carry probe results (`probes/cave-revamp-3/`, `probes/cave-revamp-4/`, BASE `ba81b096e`) with passed sanity lines; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (physics test -> world:structure_contains is physics -> world, the allowed direction).
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
