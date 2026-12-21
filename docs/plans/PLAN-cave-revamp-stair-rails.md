# PLAN-cave-revamp-stair-rails: the up ramp's stairwell gets railings toward the corridor

Status: ready
Branch: feature/cave-revamp
Pair: normal (runway F5: cave map pieces run normal, and the art critic judges them after the reviewer)
Backlog source: developer playtest of the branch, 2026-12-21 (relayed by the orchestrator, confirmed with the planner): "the inner wall around the up-ramp towards the central hallway (2 walls) should be made in parapet height". Runway F13, piece CR-17.
Concept sources: none (map dressing; the house follows the developer's sketch, runway F9).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the upper floor of every cave house, the up ramp's stairwell is boxed in by full-height walls. The two walls facing the central corridor become railings `parapet_height_m` (1 m) high, so the stairwell reads as open from the corridor and a player can see and jet across it. The wall toward the right-hand rooms stays full height.

## Scope

- In: in `maps/ubd_cave_source/gen_cave.py`, two of the upper walls move from `upper_walls` to a new `Layout` field `upper_rails` and are built from the upper floor to `parapet_height_m` above it. Then the Contract docstring, the regenerated `ubd_cave.json`, and the map tests.
- Out: ground-floor walls, the a 9 wall, the ramp, platform and slab hole, other house dimensions, and any change to the balcony parapet.

## Current state

All references are to `maps/ubd_cave_source/gen_cave.py` at branch head 6bf74f88c.
- Plan coordinates: a runs along the wall from the outer end (0 to 14); b runs out from the wall's face (0 to 10, front wall outer face at 10.3).
- `Layout.up_channel_a = (7.0, 9.0)` and `up_ramp_b = (2.0, 8.0)`. The up ramp rises toward the wall to a 2 x 2 m platform at b 0-2 under the upper slab's hole. The hole spans a 7.1-8.9 and b 2-8 (`houses()`, lines 727-730).
- `Layout.upper_walls` (lines 223-226) holds six tuples (a0, b0, a1, b1, deep, doors). The stairwell's walls are:
  - `(7.0, 2.0, 7.0, 8.2, False, ())`: the long wall between the stairwell and the central corridor (a 5-7).
  - `(9.0, 0.0, 9.0, 8.2, False, ())`: the long wall toward the right-hand rooms (a 9-14).
  - `(7.1, 8.1, 8.9, 8.1, False, ())`: the short end wall across the stairwell's front, facing the corridor's front part by the balcony door.
- `houses()` line 723 builds them with `walls(lay.upper_walls, up, up, top)`, where `up` is the upper floor (outer floor + `storey_m`) and `top` the eaves (outer floor + 2 `storey_m`). `walls()` (lines 692-702) makes one box per tuple, `house_inner_wall_m` (0.2 m) thick, from z0 to z1.
- `parapet_height_m = 1.0` (line 233) is today used only for the balcony rail (lines 739-742).
- The Contract docstring's Houses bullet (lines 92-112) names `ground_walls` and `upper_walls`, and the balcony parapet.
- Tests that touch the house:
  - `src/unbound/world/ubd_cave_map_test.cc`, section "houses and cellars" (lines 829-1013): constants `k_upper_floor`, `k_parapet` and `k_storey`; helpers `plan()`, `structureTopBelow()`, `expectOpen()`, `expectSpan()` and `structureAt()`. `TheTwoHousesOfEachWallAreMirrorImages` samples none of the three walls.
  - `src/unbound/physics/ubd_cave_walls_sim_test.cc` routes A-C (lines 283-303) walk the corridor at a 6 and the platform at b 1. Neither crosses a stairwell wall, and both stay below 1 m over the upper floor next to it.

## Design

- One module (`maps/`), one generator. No new code path: the rails reuse `walls()`.
- `Layout` changes:
  - `upper_walls` loses the tuples `(7.0, 2.0, 7.0, 8.2, False, ())` and `(7.1, 8.1, 8.9, 8.1, False, ())`; the other four stay as they are and in order.
  - New field, placed right after `upper_walls`:
    ```python
    # upper walls that stand only parapet_height_m above the upper floor (the stairwell's corridor sides)
    upper_rails: tuple = ((7.0, 2.0, 7.0, 8.2, False, ()), (7.1, 8.1, 8.9, 8.1, False, ()))
    ```
- `houses()`: right after line 723, add `walls(lay.upper_rails, up, up, up + lay.parapet_height_m)`.
  - Every house keeps its record count, so the map's structure count stays the same.
  - Footprints are unchanged, so the minimap's marks are unchanged.
- Contract docstring, Houses bullet:
  - "A wall tuple of `ground_walls` and `upper_walls`" becomes "A wall tuple of `ground_walls`, `upper_walls` and `upper_rails`".
  - After the up-ramp sentence, add: "The walls in `upper_rails` (the stairwell's sides toward the upper corridor) stand only `parapet_height_m` above the upper floor; every other upper wall reaches the eaves."
  - Lines stay at 105 characters or fewer.
- Numbers: the rail height is `parapet_height_m` (1 m, the developer's word "parapet height"). The walls' plan positions are unchanged.
- No probe. The change only removes material more than 1 m above the upper floor and keeps every footprint. A heavy (2.2 m tall) cannot walk over a 1 m rail (step height 0.15 m), and none of routes A-C passes through the removed volume, so no route changes.

### Public API sketch

There is no C++ API change. The map's contract, as the generator's docstring will state it, is the one the tester pins:

- On the upper floor of each house, the stairwell's corridor-side wall (plan a 7, b 2-8.2) and its front end wall (plan b 8.1, a 7.1-8.9) have their top at the upper floor + `parapet_height_m`. Above that, up to the eaves, they are open.
- The stairwell's wall toward the right-hand rooms (plan a 9, b 0-8.2) reaches from the upper floor to the eaves.
- The two houses of a wall stay mirror images.

### Blast radius

- `maps/ubd_cave_source/gen_cave.py` and `ubd_cave.json` are `srcs` of `//maps:ubd_cave`, which has 71 reverse dependencies (`bazel query 'rdeps(//..., //maps:ubd_cave)'`). These are data dependencies, and only cave tests read the house.
- No header changes.
- Files changed: 2 by the coder (`gen_cave.py`, `ubd_cave.json`) and 1 by the tester (`ubd_cave_map_test.cc`).
- One module. About 15 coder turns.

### Derived data

- `maps/ubd_cave_source/ubd_cave.json` is regenerated by the coder.
- The baked `ubd_cave.map.ubd` is a build product.
- Snapshot version, kernel hash, hold tables, layouts and STATUS's version block are unaffected.
- `docs/status/maps.md`'s cave line gains "railings on the stairwell's corridor sides" (the orchestrator's file).

## Acceptance criteria

- `gen_cave.py` has `upper_rails` with exactly the two tuples above, and `upper_walls` has the remaining four.
- `houses()` builds `upper_rails` from `up` to `up + lay.parapet_height_m`.
- `python3 maps/ubd_cave_source/gen_cave.py --check` passes on the committed `ubd_cave.json`; `//maps:cave_gen_check_test` passes.
- The Contract docstring names `upper_rails` and their height as written in Design.
- `ubd_cave.json`'s structure count is unchanged from 6bf74f88c.
- The tests from the test contract pass for all four walls and both sides; `bazel test //src/unbound/world:all //src/unbound/physics:all` is green.

## Test contract

All tests go in `src/unbound/world/ubd_cave_map_test.cc`, section "houses and cellars". Each loops over `k_wall_deg` and `k_sides` and reuses the existing helpers and constants. Comment the new test with the Contract rule it pins (`upper_rails`, `parapet_height_m`).

- `EachStairwellIsRailedTowardTheCorridorAndWalledTowardTheRooms` (new). For every house:
  - Corridor-side rail, plan point (7.0, 5.0): `structureTopBelow(p, k_outer, k_upper_floor + 2500.0)` is within 1 mm of `k_upper_floor + k_parapet`. `expectOpen(p, k_upper_floor + k_parapet + 10.0, k_upper_floor + k_storey - 10.0, ...)`.
  - Front end rail, plan point (8.0, 8.1): the same two checks.
  - Room-side wall, plan point (9.0, 5.0): `structureAt` is true at `k_upper_floor + k_parapet + 10.0` and at `k_upper_floor + k_storey - 10.0`.
- `TheTwoHousesOfEachWallAreMirrorImages`: add the plan points (7.0, 5.0) and (8.0, 8.1) to `k_points`.
- Smoke: the existing routes A-C in `ubd_cave_walls_sim_test.cc` stay green unchanged. They are the end-to-end walk through the changed floor.
- Do not test: the rail thickness, the tuple values themselves, or record order in the JSON.

## Playtest steps

Supersede nothing. Amend the held "New, area MAP (houses)" step in the runway by appending to its Correct clause: "on the upper floor, the stairwell beside the corridor is open above a waist-high railing on the corridor side and at its front end, with a full wall toward the right-hand rooms". Append to its Wrong clause: "a full-height wall between the corridor and the stairwell".

## Sequencing

1. Coder, one commit:
   - In `gen_cave.py`, make the `Layout` change, the `houses()` line and the docstring edit.
   - Run `python3 maps/ubd_cave_source/gen_cave.py` to regenerate `ubd_cave.json`, then `--check`.
   - Run `bazel test //maps:all //src/unbound/world:all //src/unbound/physics:all`.
   - The tree is green after this step: no existing test samples the removed volume.
2. Tester: the test contract.

Touches `gen_cave.py`, so it does not run in parallel with any other `gen_cave.py` piece; none is open.

## Open questions

None. The developer confirmed on 2026-12-21 which walls are meant: the a 7 wall and the b 8.1 end wall at 1 m; the a 9 wall stays full height.

## Ready checklist (planner)

- [x] No C++ API; the map contract is stated in the API sketch.
- [x] Every number has a source (`parapet_height_m`, the existing tuples).
- [x] Current state cited from `gen_cave.py`, `ubd_cave_map_test.cc` and `ubd_cave_walls_sim_test.cc` at 6bf74f88c.
- [x] No geometric premise needs a probe: material is only removed, footprints are kept, and no route crosses the removed volume.
- [x] Playtest amends a held step in absolute terms.
- [x] No playtest ID or issue ID is needed; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; 3 files, one module.
- [x] Simulation invariants untouched (map data only).
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
