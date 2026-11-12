# PLAN-tutorial-wall-ride: leg A's wall hangs lower and stands taller

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-11.md ("tutorial: skiing on wall is sometimes not detected, sometimes hard to achieve -> maybe lower the wall a bit and make it a bit taller."). Developer decisions in the planning session: the wall spans roof + 3 m to roof + 13 m; the "ride on the same flight" rule of the step stays.
Concept sources: guidance/unbound - movement.csv row ",on wall: forward + ski,"wallrun/-slide (accelerate up to normal run speed, slide above)"". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer.

## Goal

The floating wall of the tutorial's leg A ("Ride the wall to pillar A") is easier to reach and to stay on: its lower edge comes down from 5 m to 3 m above the roof and its top goes up from 11 m to 13 m, so the height band in which a suit can attach grows from 6 m to 10 m.

## Scope

- In: `WALL_Z` in the tutorial map generator, the regenerated `tutorial.json`.
- Out:
  - The step's completion rule (`k_in_zone_after_wall_ride`, the technique latch): unchanged by decision.
  - The lesson text, the wall's plan position, length and thickness.
  - Any physics change. The probe showed that a rider who attaches without speed along the wall stays at rest; the developer decided that acceleration on a wall is a feature gap beyond v0 (it also needs animation and tuning). The lock's 0.5 m reach stays.

## Current state

Read at `a52f466`.

- `maps/tutorial_source/gen_tutorial.py`: `TOP_Z = 36.0` (line 108), `WALLS = [{"x": (147.5, 148.0), "y": (36.5, 68.0)}]` (301), `WALL_Z = (TOP_Z + 5.0, TOP_Z + 11.0)` (302), `leg_a_walls()` (902) builds one box from them. The wall is 0.5 m thick, 31.5 m long, z 41 m to 47 m.
- Around it: the East roof ends at y = 15 m (`ROOF_HALF_Y`), so the wall is not over the roof; pillar A is a frustum of radius `R_A` = 5 m about (158, 70) with its top at `TOP_Z` and a stopper ring 5 m high, its nearest point 5 m east of the wall's east face; the hill under the wall is at most `HILL_Z` = 26 m. Nothing else lies in x 147.5..148, y 36.5..68, z 39..49.
- `maps/BUILD.bazel` `tutorial_gen_test` (line 245) runs the generator's `--check`: the checked-in `tutorial.json` and layer PNGs must equal its output byte for byte. `tutorial_fpsmap_gen` bakes `tutorial.fpsmap`.
- `src/unbound/tutorial/map_test.cc`: `legAWalls()` (738) finds the wall as "boxes whose lower edge is at least 5 m above TOP_Z" between the roof and pillar A, and `OneFlyingWallWestOfPillarAReachingAlongsideIt` (757) asserts that lower edge; `TheLegAWallLocksARiderOfEverySuitDriftingAlongAndTowardItsEastFace` (923) starts a rider 2 m above the lower edge. Both pin the old lower edge.
- `src/unbound/tutorial/steps.hpp` row `Phase::k_leg_a` (484): message "A wall floats north of the roof … Climb above its lower edge first, then ride it: hold {down} and {forward} along the wall."; rule `k_in_zone_after_wall_ride`; `tutorial/course.cpp:300`: the technique is `ego.live.body.ski_locked`.
- Lock entry (`physics/ski_step.cpp` 31 to 38): attach held, the nearest surface within `k_ski_range` (500 mm, `physics/constants.hpp:38`) is a lock face, the view within 60 degrees of the face's level line, and for a structure a non-negative board clearance.
- Open issues touched, not closed: `26-10-26-20` (tutorial legs leftovers), `26-10-01-07` (ski lock behaviour).

### Probe

`generated/probe/playtest-1111-1/` (BASE `a52f466`, sanity passed: the documented flat-map wall lock of `ski_board_b_wall_lock.sh` reproduced, first locked at 180 ms, 183 locked ticks). A suit placed at rest beside the wall's west face on the current map, holding ski, attach and forward:

| Sweep (others at baseline: gap 300 mm, feet 43.0 m, view along the wall) | Locks | Does not lock |
|---|---|---|
| Gap between capsule and face | 100, 300, 450 mm | 600, 900 mm |
| Feet height (lower edge 41.0 m, top 47.0 m) | 40.5, 41.0, 41.2, 43.0, 46.0, 46.9 m at once; 47.3 m after falling for 240 ms | none tried below 40.5 m |
| View yaw off the wall's line | 0, 30, 55 degrees | 65, 90 degrees |
| Suit | light, medium, heavy at baseline | |

So the attach band in height is the wall's own height plus about half a metre below its lower edge, which is what this plan enlarges; the gap and view limits are the lock's and stay.

## Design

- One constant: `WALL_Z = (TOP_Z + 3.0, TOP_Z + 13.0)`, i.e. z 39 m to 49 m. Source: developer decision.
- Regenerate with `python3 maps/tutorial_source/gen_tutorial.py`; only `tutorial.json` changes (one box's `center_mm` z and `half_mm` z: centre 44 000 mm, half 5 000 mm); the layer PNGs stay byte-identical.
- Lower edge against bodies on the roof: the tallest suit is 2.2 m (heavy row, `common/suit/suits.hpp`), the edge is 3 m above the roof level and 21.5 m north of the roof's edge, so nobody walks into it.
- No module, dependency, thread, config, key, wire or map-format change. One data package (`maps/tutorial_source`).

### Public API sketch

None: no C++ declaration changes. The generator's contract, as `leg_a_walls()`'s docstring states it after the change:

```python
def leg_a_walls():
    """One box per WALLS entry over its x and y span, from WALL_Z[0] to WALL_Z[1]: the lower edge
    above the tallest suit standing at TOP_Z, the top WALL_Z[1] - WALL_Z[0] above it."""
```

### Blast radius

- `maps/tutorial_source/gen_tutorial.py` and `tutorial.json`; `//maps:tutorial_fpsmap` has 12 dependents (both binaries through `//maps:all_fpsmaps`, the tutorial tests, the scene tools), all data deps: a rebake, no recompile.
- 2 changed files, 1 package, about 15 coder turns.

### Derived data

- `maps/tutorial.fpsmap`: rebuilt by the genrule; refresh `./play`'s copy (`cp -f bazel-bin/maps/tutorial.fpsmap maps/`).
- Kernel identity hashes: unchanged (`physics/kernel_identity_test.cc` does not load the tutorial map).
- `src/unbound/tutorial/map_test.cc`: the two tests above read the old lower edge; they are the tester's to move to the new relation.
- No scene script, hold table, snapshot or replay depends on the wall.

## Acceptance criteria

1. `gen_tutorial.py` has `WALL_Z = (TOP_Z + 3.0, TOP_Z + 13.0)` and `python3 maps/tutorial_source/gen_tutorial.py --check` passes on the checked-in outputs (`//maps:tutorial_gen_test`).
2. `git diff --stat` for the change shows `tutorial.json` and `gen_tutorial.py` only among map sources; the three layer PNGs are untouched.
3. The baked map holds exactly one box between the roof and pillar A whose lower edge is above the roof level by more than the tallest suit's height; its lower edge is 3 m and its top 13 m above `TOP_Z`, its plan footprint unchanged (x 147.5..148 m, y 36.5..68 m).
4. For each suit (light, medium, heavy), a rider beside either long face within the lock's reach, looking along the wall and holding ski, attach and forward, takes a lock with its feet anywhere from the lower edge to the top.
5. `tools/run_tests.sh` passes.

## Test contract

No public C++ function changes. The map tests (`src/unbound/tutorial/map_test.cc`) state relations read from the baked map, not literals:

- The leg A wall is found as the box between the roof's north edge and pillar A's south edge whose lower edge is above the roof level by more than the tallest suit's height (not "at least 5 m").
- Its top is above its lower edge by more than its lower edge is above the roof (taller than its clearance).
- Its east face is west of pillar A and it reaches alongside pillar A (unchanged).
- Lock per suit: the existing drift scenario, plus a rider with its feet at the lower edge and one just below the top, each locking (relation to the wall's own extents, read from the map).
- Smoke: the leg A step end to end through `TutorialDirector` with a scripted rider (lock, release, land in `pillar_a`) completes the phase, as the existing leg tests do.

Do not test: 3 m, 13 m, 39 000 or 49 000 as literals; the lock's reach or view angle (physics' own tests).

## Playtest steps

- P-MOD-70 Tutorial, leg A ("Ride the wall to pillar A"), each suit, default keys, first person. From the roof's edge spawn jump, jet north-east up to the wall, fly close beside it, look along it and hold ski + forward. Correct: the wall now starts just above head height and is visibly taller; attaching works anywhere on its face; riding to its north end and dropping onto pillar A completes the step. Wrong: the suit bumps its head on the wall while still on the roof, or the wall hides pillar A from the roof. Known and kept for v0: a suit that attaches with no speed along the wall hangs there without moving; arrive with speed along the wall.

## Sequencing

1. Edit `WALL_Z`, update `leg_a_walls()`'s docstring, run the generator, commit `gen_tutorial.py` and `tutorial.json` together.

One step; the tree builds. `map_test.cc`'s two wall tests fail until the tester moves them, in the same branch. Parallel with every other open plan; `PLAN-carve-normals` changes the bake, not the generator, and the two compose.

## Out of scope / follow-ups

- "Attached but the step did not complete": with the same-flight rule kept, a rider that attaches at rest, hangs, drops and touches ground outside pillar A's zone loses the latch by design. The hang itself is the feature gap named under Scope.
- The lesson text still says "Climb above its lower edge first"; the probe shows a lock from half a metre below it, and that the real conditions are "within half a metre of the face" and "looking along it". A wording pass belongs to `docs/backlog/finish-tutorial-for-v0.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] No C++ API change; the generator docstring states the contract.
- [x] Numbers: 36 + 3 = 39 m, 36 + 13 = 49 m, centre 44 m, half height 5 m; band 10 m against 6 m.
- [x] "Current state" cited from code read for this plan.
- [x] Probe result with path, BASE and a passed sanity line; derived data listed.
- [x] P-MOD-70 is free; issue IDs exist; no "with tests" in coder steps.
- [x] No dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line, for each suit.
- [x] Open questions empty.
