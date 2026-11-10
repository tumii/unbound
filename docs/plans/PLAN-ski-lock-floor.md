# PLAN-ski-lock-floor: the ski lock's board clearance reads the floor under the board, not layer 0

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md ("26-10-11-14 (layer-0 readers ...)"); closes issue 26-10-11-14 (its last item, (a)) and item (e)(2) of issue 26-10-01-07
Concept sources: none (the ski lock's board clearance has no guidance CSV row; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A ski lock on a structure or region wall keeps its leaned board above the floor the body is actually over, on every level of a stacked map.
Today the board's low edge is measured against layer 0, which on stacked maps is buried: on the skatepark's lower floor it reads 6 m too low, so a lock near the floor is accepted with the board inside the floor, and inside a shaft it reads the uncarved rim, so a lock below the rim never forms.

## Scope

- In:
  - `skiLockBoardClearance` (`physics/ski_field.cpp`) takes the ground under the board's edge from the column's solid intervals.
  - Doxygen in `ski_field.hpp` and `ski_step.hpp` that names layer 0.
  - `maps/tools/README.md`: the layer-role convention (the issue's "Done when").
  - One shared constant for the 1 mm "buried" tolerance that `map_data.cpp` and `render/spawn_zone_mesh.cpp` each define (reviewer nit from the top-surface plan).
- Out (non-goals and follow-ups):
  - Structures are still not consulted by the clearance (as today).
  - The other items of issue 26-10-01-07 ((b), (c), (d), (e)(1), (e)(3), (e)(4), (f)) stay.
  - `render/ski_dish.cpp` draws the ski dish against `sampleGround` (layer 0) and is wrong on stacked maps in the same way; the issue text mentions its 500 mm tolerance flipping. Display only; follow-up for the orchestrator to file.
  - `k_kernel_identity_hash` does not change (probe), because the identity scenario holds no ski lock on a stacked map. The simulation does change there, so a client and a server on builds either side of this change would disagree in such a lock while reporting the same hash. Extending the identity scenario is a follow-up for the developer to decide.
  - Later plan of the same draft: the tutorial and rabbit_hole ports with kind masks removed.

## Current state

- `src/unbound/physics/ski_field.cpp` `skiLockBoardClearance(map, feet, normal, radius)`: `+infinity` for a map without layers; else the edge point `E = feet + o * radius * cos(k_ski_lock_board_lean) - (0, 0, skiLockMinHeight(radius))` with `o` the unit horizontal part of `normal`, and the result `E.z - sampleGround(map, E.x, E.y).height_mm`. It carries `// ISSUE 26-10-11-14`. The file is part of `//src/unbound/physics:sim` (248 dependents), which already depends on `//src/unbound/world`.
- Callers, both in `physics/ski_step.cpp`: `skiTickStart` (a new lock on a structure or region face needs a clearance of at least 0; a terrain face and a held lock are exempt) and `skiLiftToLockLine` (step rule 11b: while locked on a non-terrain face, a negative clearance lifts the feet by that amount and stops a downward velocity).
- `src/unbound/world/volume_sample.hpp` `solidIntervals(map, x, y)`: the column's solid runs ascending, each with optional `lower` and `upper` (`IntervalBound::height_mm`); a region-free single-layer column has one run whose top is bit for bit `sampleGround`'s height. It returns a vector by value.
- `src/unbound/world/map_data.cpp` `spawnSurfaceHeight` defines a local `k_buried_tol_mm = 1.0`; `src/unbound/render/spawn_zone_mesh.cpp` defines `k_layer0_normal_tol_mm = 1.0` for the same comparison. `map_data.hpp` belongs to `//src/unbound/world` (593 dependents).
- `maps/tools/README.md` "Manifest keys", `layers` bullet: describes the keys and the `bounded` rule, not which layer is ground and which is ceiling.
- `docs/STATUS.md` line 21: `k_kernel_identity_hash` = `0xa1e0ff80cac346f6`.

## Design

One function body in the sim, documentation, and one constant moved to a header. No wire, snapshot, config or thread change. `stepWorld` stays pure: the new read is a pure function of map and position.

Rule. With `E` as today, the ground under the board is read from `solidIntervals(map, E.x, E.y)`, walking the runs upward:

```cpp
double const feet_z = feet.z.numerical_value_in(mm);
std::optional<double> ground_mm;
for (SolidInterval const& run : solidIntervals(map, edge.x, edge.y)) {
    bool const starts_at_or_below_feet =
        !run.lower.has_value() || run.lower->height_mm.numerical_value_in(mm) <= feet_z;
    if (!starts_at_or_below_feet) break;  // ascending: every later run lies above the feet
    if (!run.upper.has_value()) break;    // rock without end around the feet: no floor to add
    ground_mm = run.upper->height_mm.numerical_value_in(mm);
}
if (!ground_mm.has_value()) return Length{std::numeric_limits<double>::infinity() * mm};
return edge.z - *ground_mm * mm;
```

So the ground is the top of the highest solid run that begins at or below the feet: the floor of the level the body is on. On plain terrain that is layer 0, as today. On a slab it is the slab's top; in a shaft or pit it is the floor inside it; where the column at `E` is solid at the feet's height (the edge reaches into higher ground) it is the top of that solid, which is what layer 0 gave on plain terrain. A run above the feet (a ceiling, the slab over a cave) is never the ground.

The function gains the includes `<optional>` and `src/unbound/world/volume_sample.hpp`; the `// ISSUE 26-10-11-14` line goes. Take the body from the probe's patch (`generated/probe/ski-lock-floor-1/probe.patch`, file `ski_field.cpp`), without the probe-only `skiLockBoardClearanceLayer0`.

Cost: `solidIntervals` allocates a small vector. The clearance runs at most twice per tick for a body that holds or opens a lock on a non-terrain face, never for other bodies.

Shared tolerance: `src/unbound/world/map_data.hpp` gains `inline constexpr double k_buried_tolerance_mm = 1.0;` next to `spawnSurfaceHeight`; `map_data.cpp` and `spawn_zone_mesh.cpp` use it and drop their local constants.

README: one sentence in the `layers` bullet (text in the sketch below).

Numbers: none new.

Probe `generated/probe/ski-lock-floor-1/` (BASE `1afe4d6ebd9dc38214b1dec98b3482903f8eb438`; one fix, an include in the probe test, which cannot move a number; sanity passed):
- Single-layer maps (katabatic_t2, pipe_park; 32 000 feet positions, heights and face directions each): old and new results are exactly equal.
- Stacked maps, feet 200 mm above every floor of every sampled column: the new rule gives the expected clearance (200 mm minus `skiLockMinHeight`) in every sample. Layer 0 was the floor in 338 of 6096 samples on the skatepark, 60 of 3659 on the tutorial, 2574 of 6124 on the testbed, 3600 of 3628 on rabbit_hole; in every other sample it lay below the floor (never above), by up to 260.7 m on the skatepark.
- All 89 tests under `//src/unbound/physics/...` pass with the change, including `ski_field_test`, `ski_step_test` and `kernel_identity_test` (hash unchanged).

### Public API sketch

`src/unbound/physics/ski_field.hpp`:

```cpp
/// \brief How far the outer (low) edge of a ski lock's board clears the floor below it, for feet
///   at `feet` on the face with outward normal `normal` and a capsule of `radius`.
/// \pre `normal` has a horizontal part (a lock face); `radius > 0`.
/// \detail With `o` the unit horizontal direction out of the face (`(normal.x, normal.y, 0)`
///   normalized), the edge point is `E = feet + o * radius * cos(k_ski_lock_board_lean) - (0, 0,
///   skiLockMinHeight(radius))` (the board's sole faces the wall, so its low edge is the one away
///   from the face). The floor under it is read from `solidIntervals(map, E.x, E.y)`: of the
///   solid runs that begin at or below `feet.z` (a run without lower bound does), the top of the
///   highest. That is layer 0 on plain terrain (the result is then `E.z - sampleGround(map, E.x,
///   E.y).height`, exactly), the top of a slab for a body on an upper floor, the floor of a shaft
///   or pit for a body inside it, and, where the column at `E` is solid at the feet's height, the
///   top of that solid. A run that begins above the feet is never the floor. A run without top
///   that begins at or below the feet adds no floor: the highest top below it counts, and when
///   there is none the result is `+infinity`. The result is `E.z` minus that floor's height.
///   So a result >= 0 means the feet are at least `skiLockMinHeight` above the floor under the
///   board's low edge: the leaned board fits with its full narrow-side width. The floor is
///   measured under the edge, not under the feet, so a half pipe whose wall curves into the floor
///   only asks for the clearance the leaned board itself needs. step() applies it only to a
///   structure or region lock face: a terrain lock face is exempt, because the face is the ground
///   the board rides and a half pipe is not affected. Structures are not consulted. A
///   map without terrain layers gives `+infinity`. Pure.
/// \todo ISSUE 26-10-01-07 Ski lock behaviour: heading slide, jump-off, edge cases
[[nodiscard]] Length skiLockBoardClearance(GameMap const& map, Vec3<Length> const& feet,
                                           Vec3<double> const& normal, Length radius);
```

`src/unbound/physics/ski_step.hpp`, `skiTickStart` rule 4: "above the layer-0 terrain under the board's outer, low edge" becomes "above the floor under the board's outer, low edge (`skiLockBoardClearance`)". No other sentence changes.

`src/unbound/world/map_data.hpp`:

```cpp
/// \brief How far below the top of a solid run a height must lie to count as buried in it, in
///   millimetres: `spawnSurfaceHeight`'s climb rule, and the tolerance within which a spawn
///   surface counts as layer 0's own.
inline constexpr double k_buried_tolerance_mm = 1.0;
```

`maps/tools/README.md`, appended to the `layers` bullet: "Layer roles follow the index: layer 0 and every even layer is a ground face (solid below it), every odd layer a ceiling (the underside of the slab that ends at the next layer). Layer 0 need not be the surface a player stands on: where it is buried under a slab, the slab's top is."

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/map_data.hpp` | `//src/unbound/world` | 593 | one constant added; nothing existing changes |
| `physics/ski_field.hpp`, `ski_step.hpp` | `//src/unbound/physics:sim` | 248 | Doxygen only |

Size: 2 files in `world`, 3 in `physics`, 1 in `render`, 1 README; about 30 coder turns. The world header edit is step 1, alone.

### Derived data

- Kernel hash: unchanged (probe). Snapshot and replay versions: unchanged (no field changes). A replay that holds a ski lock on a structure or region wall of a stacked map plays back differently from the change on.
- No baked map, hold table or layout depends on the function.
- Issue files for the orchestrator: 26-10-11-14 closes (file and its one code link); 26-10-01-07 loses item (e)(2).
- STATUS for the orchestrator: the sentence "the ski lock still reads layer 0 (issue 26-10-11-14)" goes.

## Acceptance criteria

- For each suit's capsule radius: on a single-layer map the clearance equals `E.z - sampleGround(E).height` exactly; on a slab, in a shaft and in a pit it is `E.z` minus that level's floor.
- A new lock on a region wall with the feet less than `skiLockMinHeight` above a slab's top is refused, and a held lock there ends each step with a clearance of at least 0 against the slab's top, for light, medium and heavy.
- A lock on a shaft's wall below the rim, with room for the board over the shaft's floor, forms.
- `ski_field.cpp` carries no `ISSUE 26-10-11-14` line; no file defines `k_buried_tol_mm` or `k_layer0_normal_tol_mm`.
- `maps/tools/README.md` states the layer roles.
- `k_kernel_identity_hash` is unchanged and `//src/unbound/physics:kernel_identity_test` passes.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Fixtures from `testing/map_fixtures.hpp` (`flatFloor`, `flatSlabWithShaft`, `thickSlabWithShaft`, `twoStackedGaps`, `verticalSideCavern`) and hand-built layers; radii from `suitCapsule` of each suit.

`skiLockBoardClearance`
- Single layer, no region: equal to `E.z - sampleGround(E).height` exactly, for feet above, at and below the terrain and for face normals in several directions, tilted and overhanging (the existing expectations hold unchanged).
- Body on a slab (`feet.z` above the slab's top at `E`): measured against the slab's top, not the cave floor or layer 0 below it.
- Body in the cave under the slab: measured against the cave floor; the slab above is never the floor.
- Body inside a void shaft through the slab, feet below the rim: measured against the floor under the shaft. Edge point one side and the other of the shaft's border (radius minus and plus 1 mm along `o`): the shaft's floor inside, the slab's top outside when the feet are at or above the slab's underside, the cave floor when they are below it.
- The boundary of "begins at or below the feet": a slab whose underside is 1 mm below `feet.z` is the floor (its top counts, the result is negative); 1 mm above, it is not.
- Column solid at the feet's height (the edge reaches into a rise): measured against the top of that solid.
- A last ceiling with rock above without end, feet in the cave below: the cave floor. The same with feet at or above that ceiling's height: the highest floor below, as the Doxygen states; a hand-built column with no bounded run at or below the feet: `+infinity`.
- Bounded pair: inside a footprint the pair's top for a body on it; outside the footprint, layer 0.
- A map without layers: `+infinity`. Structures on the map do not change the result. Same inputs give the same result.
- The `\pre` violations (a vertical `normal`, `radius <= 0`) are undefined; do not test them.

`skiTickStart`, `skiLiftToLockLine` (through their own headers)
- A new lock on a region wall standing on a slab: refused with the feet below `skiLockMinHeight` over the slab's top, opened at or above it; for each suit.
- A held lock on that wall, pushed down: after `skiLiftToLockLine` the clearance against the slab's top is at least 0 and a downward velocity is 0; a body already high enough is unchanged.
- The same pair of cases on a shaft's wall below the rim, against the shaft's floor.
- Terrain lock faces stay exempt.

Smoke: `stepWorld` on a stacked fixture with a solid region wall on the slab, for each suit: ski with attach held along the wall from a start just above the slab; over the run the body's feet never end a tick lower than `skiLockMinHeight` above the slab's top under the board's edge while `ski_locked`, and the lock holds.

Must not be tested: the exact clearance values on shipped maps, how many column queries a tick makes, `k_buried_tolerance_mm`'s value, the README.

## Playtest steps

- P-MOV-27 Ski lock near the floor on a stacked map (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `/force map skatepark`, `bots 0`, 3D, 1280x720; light, then medium, then heavy):
  - On the lower floor, ski along a stadium wall with attach held, starting as low as the game lets the lock form: the board's low edge stays above the floor, and steering down the wall stops at the floor instead of sinking the board into it.
  - On the hill and in a tower tunnel, lock onto a wall near that level's floor: the same.
  - In a pit, lock onto the pit's wall below the rim, where the board has room over the pit's floor: the lock forms and holds its height (where that wall is a region face, it did not form before).
  - `/force map katabatic_t2`, lock onto a base wall near the ground: unchanged from before.
  - Wrong: the board cutting into a floor, a lock snapping the body up to a height that is no floor of the level it is on, a lock that cannot form although the board visibly has room.

## Sequencing

Steps in order; each builds and leaves the tree green.

1. `world/map_data.hpp`: `k_buried_tolerance_mm`; `world/map_data.cpp` and `render/spawn_zone_mesh.cpp` use it.
2. `physics/ski_field.cpp` (new body, includes, issue link removed), `physics/ski_field.hpp` and `physics/ski_step.hpp` Doxygen.
3. `maps/tools/README.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
