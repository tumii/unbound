# PLAN-cave-revamp-houses: dummy houses on both sides of each wall, cellars joined under the wall

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: docs/backlog/map-rework-cave.md ("On the walls, there is a house in realistic-ish dimensions with its back to the wall. (See sketch)"); the developer, 2026-12-20: "just place a dummy gable roof 2 story house there with a cellar that connects the houses on both sides of the walls" (piece CR-5 of docs/plans/PLAN-RUNWAY-cave-revamp.md, decisions D7, D8)
Concept sources: guidance/unbound - gametypes.csv row "maps: are always symmetrical, ..." (houses mirror across every wall and both axes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Each divider wall gets a pair of two-storey houses, one on each side with its back to the wall, and a cellar under each house; the two cellars of a pair are joined by a passage under the wall, so the house pair is a covered crossing between two quarters.
The house is a stand-in with real-world dimensions (3 m storeys, 40-degree gable roof, a door a heavy fits through); CR-6 replaces its shape from the developer's sketch and keeps its place, the cellars and the passage.

## Scope

- In:
  - `maps/ubd_cave_source/gen_cave.py`: fourteen `Layout` fields, `houses()` (structures) and `cellar_regions()` (regions), a third cut (the passage) on each wall box; regenerated `ubd_cave.json`.
  - Tests (tester): house, cellar and passage checks in the map test; door, hatch and passage runs in the physics test.
- Out:
  - Stairs, interior walls, furniture, roof overhangs, chimneys, colours (CR-6, from the sketch).
  - Any change to CR-2's terrain, CR-3's tunnels or highway, CR-4's orb.

## Current state

- Depends on CR-3 (`PLAN-cave-revamp-walls.md`) merged: each wall box (centre 116 m out along its axis, half (68, 2, 19.5) m, z 6 to 45 m, `yaw_deg` 90 k) has two cuts (highway tunnel, outer tunnel); the outer floor is 11.5 m (`plaza_m + outer_rise_m`), the deep floor under it 8.5 m; the outer tunnel lining spans 142.8 to 147.2 m along the wall; the highway's outer lip is at 105.81 m. CR-4 (orb) may land before or after; it does not touch the houses.
- Under the outer floor the ground is the slab between layers 1 (deep floor, 8.5 m) and 2 (floor, 11.5 m) (CR-2's stack). A `void` region with `"extent": "z_span"`, `"base_layer": 0`, `"z_min_mm"`, `"z_max_mm"` carves terrain over an absolute height span; the touching-voids bake rule covers `layer_gap` voids only (`src/unbound/world/map_compile_lib.hpp`). Regions never remove structures; a wall needs a box cut.
- Wedge keys: `{"kind": "wedge", "center_mm", "half_mm", "yaw_deg"}`; its top rises from `-half_z` at local -x to `+half_z` at local +x, solid beneath (`unbound/structure/structure_primitive.hpp`).
- Ceiling over the house band: 28.2 to 29.6 m (`probes/cave-revamp-5`); 17.2 m above the floor at r = 125 m (`probes/cave-revamp-1`).
- Spawn zones keep 10 degrees off each axis (19.7 m from the wall at their nearest corner); the houses reach 10 m from the wall axis.
- `solidIntervals` reads terrain and regions only; structure checks use `structureContainsPoint` (`src/unbound/world/structure_contains.hpp`).

## Design

Module: `maps` (data); tests in `world` and `physics`. No C++ outside tests, no new dependency edge.

### Frame

For wall k (axis angle a = 90 k degrees) and side sg in {+1, -1}: u along the wall's axis (outward from the centre), v across it; world (x, y) = (u cos a - v sin a, u sin a + v cos a). The wall's faces are v = +-2 m.

### Layout fields (values as probed, `probes/cave-revamp-5/`, BASE `ba81b096e`)

| field | value | source |
|---|---|---|
| `house_centre_m` | 124.0 | engineering: between the highway's outer lip (105.8 m) and the outer tunnel lining (142.8 m), house spans 119-129 m |
| `house_half_length_m` | 5.0 | engineering: 10 m along the wall ("realistic-ish") |
| `house_depth_m` | 8.0 | engineering: 8 m from the wall face |
| `house_wall_m`, `slab_m` | 0.3, 0.3 | engineering |
| `storey_m` | 3.0 | engineering: two storeys of 3 m (draft "2 story") |
| `roof_pitch_deg` | 40.0 | engineering: gable roof, ridge 4 tan 40 = 3.356 m over the eaves |
| `door_half_width_m`, `door_height_m` | 0.8, 2.4 | engineering: the heavy (1.4 m wide, 2.2 m tall) walks through |
| `window_half_m`, `window_sill_m` | 0.6, 4.0 | engineering: two 1.2 m windows on the upper floor's front |
| `hatch_half_m` | 0.9 | engineering: a 1.8 m square hole, wider than the heavy's 1.4 m |
| `cellar_floor_m` | 9.0 | engineering: 2.5 m cellar under the 11.5 m floor, above the 8.5 m deep floor |
| `passage_half_width_m` | 1.5 | engineering: 3 m wide, 2.5 m tall under the wall |

### Per house (wall k, side sg), structures in this order

`houses()` and `cellar_regions()` in `probes/cave-revamp-5/probe.patch` (`maps/ubd_cave_source/gen_cave.py`) are the reference; the coder rebuilds them in the generator's style with the numbers unchanged. With floor F = 11.5 m, shell top F + 6 = 17.5 m, storey mid z F + 3:
1. Front wall: box at (u 124, v sg (2 + 8 - 0.15)), half (5, 0.15, 3), z centre F + 3, `yaw_deg` a; cuts: door centred at u 0 from F to F + 2.4 (half 0.8 x 1.2 high); two windows at u -2.5 and +2.5, sill F + 4, 1.2 m square.
2. Two side (gable-end) walls: boxes at u 124 +- (5 - 0.15), v sg (2 + 4), half (0.15, 4, 3), z centre F + 3.
3. Ground slab: box over the interior (u 124 +- 4.7, v from 2 to 9.7 on side sg), z F - 0.3 to F, with a hatch cut 1.8 m square centred at u 127, v sg 3.5.
4. Upper slab: the same footprint, z F + 3 - 0.3 to F + 3, hatch at u 121, v sg 3.5.
5. Roof: two solid wedges, each half (2, 5, 1.678) m (local x across, y along, z up), bottom at 17.5 m, centred at v sg 4 and v sg 8, each rising toward the ridge over v sg 6 (`yaw_deg` a +- 90 as in the reference); ridge 20.856 m.
The divider wall is the house's back; it has no back wall of its own.

### Cellars and passage

- One `void` `z_span` region per wall, `base_layer` 0, z 9.0 to 11.5 m: the H-shaped polygon of the two cellars (u 119.3 to 128.7, v 2 to 9.7 and -2 to -9.7) joined by the passage (u 122.5 to 125.5, v -2 to 2), twelve vertices in the reference's order. Appended after CR-2's cliffs.
- Each wall box gets a third cut, the passage: centre (124 - 116, 0, (9 + 11.5) / 2 - 25.5) m, half (1.5, 3, 1.25) m.

### Measured (probes)

`probes/cave-revamp-5/` (BASE `ba81b096e`, cumulative with rounds 1-4; sanity 1333.0 mm in both tests; CR-3's tunnel rows and runs unchanged; no fixes):
- Bake: 401 structures after cut expansion, 15 regions, 14.06 MB.
- Columns, all four walls, both sides: cellar (u 124, v +-6): terrain open from 9.0 m, no structure from 9.0 to 11.2 m, ground slab 11.2 to 11.5 m, upper slab 14.2 to 14.5 m, roof 17.55 to 20.85 m; passage (u 124, v 0): open from 9.0 m to 11.5 m, the wall again from 11.5 m; door (v +-9.85): no structure from 11.5 to 13.9 m; ground hatch (u 127, v +-3.5): no slab at 11.2 to 11.5 m; upper hatch (u 121, v 3.5): no slab at 14.2 to 14.5 m.
- Runs on the +x wall, heavy and light alike crossing, never inside terrain or a structure: skiing in through the door at 5 m/s (163 ticks); dropping through the ground hatch from 12 m to below 9.3 m (74 ticks, still falling onto the 9 m cellar floor); skiing from one cellar through the passage into the other (heavy 273 ticks, 3.7 m/s at the end).
- Generic map tests: as after CR-3 (all pass; `cutaway_test` passes with CR-2's expectation).

### Blast radius

- No header changes; `//maps:ubd_cave`'s 70 dependents re-run.
- Size: `gen_cave.py`, `ubd_cave.json`; tester: two test files. About 50 coder turns.

### Derived data

- `ubd_cave.map.ubd` (build product). Kernel hash, snapshot, wire: unchanged. `docs/status/maps.md` bullet (orchestrator).

## Acceptance criteria

- `bazel test //maps:cave_gen_check_test` passes; rerunning the generator leaves `git status` clean; the PNGs are unchanged.
- `ubd_cave.json` holds 8 houses of 7 structures each (front wall with 3 cuts, 2 side walls, 2 slabs with 1 cut each, 2 wedges), 4 `z_span` void regions after the cliffs, and a third cut on each wall box, all from `Layout` fields.
- `bazel build //maps:ubd_cave` succeeds; the tester's tests pass; `tools/merge_gate.sh --config=quiet` passes.

## Test contract

Structure column and frame as in CR-3's test contract; all four walls and both sides are checked the same way.

`src/unbound/world/ubd_cave_map_test.cc` (extend):
- Cellar: at (u 124, v +-6) `solidIntervals` has an interval ending at 9.0 m +- 1 mm and nothing solid between 9.0 m and the ceiling; the structure column is free over [9.02, 11.18] m and occupied over [11.22, 11.48] m (the ground slab).
- Passage: at (u 124, v 0) terrain ends at 9.0 m, the structure column is free over [9.02, 11.48] m and occupied from 11.52 m up to at least 44.9 m.
- Door: at (u 124, v +-9.85) free over [11.52, 13.88] m, occupied at 14.0 m.
- Hatches: at (u 127, v +-3.5) free over [11.0, 14.0] m; at (u 121, v +-3.5) occupied at 11.35 m, free over [14.0, 17.4] m.
- Roof: at (u 124, v +-6) the highest occupied height is 17.5 + 4 tan(40 degrees) m = 20.856 m within 60 mm; at (u 124, v +-2.2) and (u 124, v +-9.8) it is below 18.0 m (the eaves).
- Clearance: at the ridge the ceiling (layer 3) is at least 5 m above the ridge.
- Away from houses: at u 135 and u 110 (v +-6) no structure occupies [12, 25] m.

`src/unbound/physics/ubd_cave_walls_sim_test.cc` (extend; same helpers as CR-3's runs, ski held, energy refilled):
- Door: for each house, heavy and light, from 4 m outside the front at the door's u, feet 50 mm over the floor, 5 m/s toward the wall: past the front wall's inner face (2 m inside) within 400 ticks.
- Hatch: for each house, heavy, at rest with feet at 12 m over the ground hatch's centre, no input: within 300 ticks below 9.3 m, and after 300 ticks resting on the cellar floor (feet at 9.0 m within 60 mm, grounded).
- Passage: for each wall, heavy, from the + cellar's centre on its floor, 5 m/s toward the wall: reaches the - cellar's centre (v -6) within 400 ticks.
- Every run: no tick ends with the feet in terrain or a body point inside a structure.
- Do not test: the window positions, the exact roof heights other than the ridge, tick counts beyond the bounds above.

## Playtest steps

Held for the branch end (area MAP): `./play --host`, `/force map ubd_cave`, 3D, 1280x720, heavy:
- Walk into a house by its door, drop through the floor hatch, run through the cellar passage under the wall, jet up through the other house's hatch and walk out of its door. Correct: every opening is passable at a walk or a short jet; the cellar is enclosed (no sky, no gap to the outside); the house sits with its back flat on the wall; its roof is a plain gable. Wrong: snagging on a hatch rim or the door frame, a gap between house and wall, light leaking into the cellar.
CR-6 supersedes this step's shape wording when the sketched house lands.

## Sequencing

1. `Layout` fields, `houses()`, `cellar_regions()`, the passage cut on each wall; regenerate; `bazel build //maps:ubd_cave` and `bazel test //maps:cave_gen_check_test`.
2. `tools/merge_gate.sh --config=quiet`.

Runs after CR-3; touches `gen_cave.py`, so never in parallel with CR-4.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric and manoeuvre premises carry probe results (`probes/cave-revamp-5/`, BASE `ba81b096e`) with passed sanity lines; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
