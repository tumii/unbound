# PLAN-lean-step: the step measures only region boundaries within reach, and asks for ski surfaces only when the answer counts

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; piece PX-10 of `PLAN-RUNWAY-physics-exact.md`, finding W4 of the physics review and the re-profile after PX-7
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The simulation step costs less than half as much with 16 moving agents on `ubd_skatepark` and about a third less in a firefight, with the same result bit for bit.
That is room on the server's tick for more agents and rounds.

## Scope

- In: region boundary queries that skip what is out of reach; two ski surface queries left out where they decide nothing.
- Out:
  - any change of a result: the kernel hash, the ski-lock hash and the snapshot version stay;
  - gathering ski candidates once per tick (the review's fix for W4): the walk through the structure grid it would save is 1 to 3 % of a skiing agent's step, the rest of a query is work on the candidates themselves;
  - the repeats noted for this piece: `stepRise` repeating the bisection of `classifyLedgeContact`, and `touchedSolids` after a refused step. In 192,000 skiing and walking ticks on four maps the first ran twice and the second never;
  - a closed form for the ledge top (`ledgeTopMm`): it moves the hash;
  - the ski distance to a sloped pipe, which reads too long (see Current state): correcting it changes results;
  - the laser rays; allocations; ISSUE 26-12-22-38.

## Current state

- `src/unbound/world/volume_sample.cpp`
  - `polygonBoundary` measures the distance to every edge of a polygon region; the polygons of `ubd_skatepark` have up to 710 edges. `polygonBoundaryDistance` and `firstPolygonCrossing` walk all edges again.
  - `sweepBoundaries` takes the regions of the grid cells the path covers (`footprintCandidateRegions`). For each it first finds the nearest boundary point at the start, middle and end of the path, with the region's vertical span there, and only then asks whether the path reaches the boundary at all.
  - `nearestBoundaries` returns a contact for every candidate region, however far its boundary is.
- `boundaryPushOuts` (`src/unbound/physics/volume_contact.cpp`) is the only caller of `nearestBoundaries` outside tests. It drops every contact farther than the cylinder's radius plus `k_boundary_touch_mm`, on either side.
- `skiTickEnd` (`ski_step.cpp`) queries `skiSurface` whenever ski is held. Its result is read through `skiing`, `locked` and `bears`, which all need `start.engaged`, and `physics_world.cpp` reads `surface.normal` only when `skiing`.
- The call of `skiApproachVelocity` in `step` (`physics_world.cpp`) queries `skiSurfaceWithin` at the tick-start feet again, with a longer range. The function changes nothing when the nearest surface is within `k_ski_range`, which `ski.surface` already tells.
- The distance `skiSurfaceWithin` reports does not depend on its range, except for a structure arc with `slope != 0`. There `capsuleArcOverlap` divides the penetration, which includes the range, by `k = sqrt(1 + slope^2 n_z^2)` (`n_z` of the unsheared normal), so a gap `g` reads as `range * (1 - 1/k) + g / k`: longer the longer the range. The doc of `skiSurfaceWithin` says otherwise.

## Design

Six source files change plus their headers; no new file, no new dependency edge, no thread, config, wire or map-format change.

**Edges out of reach** (`volume_sample.cpp`, unnamed namespace)
- `edgeBeyond(a, b, x_lo, x_hi, y_lo, y_hi, reach)`: whether the box around edge a-b is farther than `reach + k_edge_box_slack_mm` from the given box. Compare squares, no root.
- `k_edge_box_slack_mm = 0.01`: an engineering choice, far above the rounding of the exact edge tests (below 1e-6 mm at map size), far below any length that matters.
- `polygonBoundary` and `polygonBoundaryDistance` skip an edge that is `edgeBeyond` the query point by the best distance so far. `firstPolygonCrossing` skips one that is `edgeBeyond` the path's box by `radius`.
- `polygonNearPath(map, r, x0, y0, x1, y1, reach)`: whether any edge is not `edgeBeyond` the path's box.
- No box is stored: they come from the two end points, which are in cache anyway. The map format stays.

**`sweepBoundaries`**, same result, cheapest test first. Per candidate region:
1. A polygon that is not `polygonNearPath` by `radius` is skipped.
2. The path test as today: inside or outside, `signed0`, the crossing.
3. The vertical test (three points, span, `voidWallActsOn`) runs last, only for a region that would change the answer, and stops at the first point that passes. Make it a local function.
4. A region touched at the start that passes the vertical test ends the loop: regions come in ascending id and nothing beats a travel of 0.

**`nearestBoundariesWithin`** (new, public): `nearestBoundaries` with a reach. A polygon that is not `polygonNearPath` is skipped before it is measured, any shape once its boundary turns out farther than `reach`. `nearestBoundaries` calls it with infinity.
`boundaryPushOuts` calls it with `radius + 2 * k_boundary_touch_mm`: twice, so that its own exact test keeps deciding at the edge.

**Ski queries**
- `skiTickEnd` runs its `skiSurface` query only when ski is held and `start.engaged`. The query for `preparing` is unchanged.
- `SkiSurface::distance_exact` (new, last member, default true): false exactly when the surface is a structure arc with `slope != 0`. `skiSurfaceWithin` sets it from the solid; the choice and the tie-breaks do not read it.
- `skiApproachIsIdle(surface)` (new, `ski_approach.hpp`): found, not a region boundary, `distance_exact`, and `distance <= k_ski_range - 1 mm`. The step calls `skiApproachVelocity` only when `skiApproachIsIdle(ski.surface)` is false.
  - The margin of 1 mm (one unit of stored position) covers that a distance read at another range differs by up to 1e-6 mm.
  - A sloped arc is left out because its distance reads longer at the approach field's range: near 500 mm the field can act although the surface reads as within `k_ski_range`. One that is not the nearest does no harm: the nearest surface keeps its distance at every range, so the field still finds something within `k_ski_range`.
  - Region boundaries are left out because `boundaryPushOuts` drops a region whose top is nearer than its side, and that depends on the range.
  - It holds for a locked agent too, whose `feet_up` is the surface's own normal: that surface still counts.

### Public API sketch

`src/unbound/world/volume_sample.hpp`:

```cpp
/// \brief `nearestBoundaries` without the boundaries farther than `reach_mm` from the cylinder's axis.
/// \pre `reach_mm >= 0`, infinity allowed; every layer height of `map` is finite (MapLayer).
/// \detail Exactly the contacts of `nearestBoundaries(map, cylinder)` with
///   `|signed_distance_mm| <= reach_mm`, in the same order, bit for bit. Pure.
std::vector<BoundaryContact> nearestBoundariesWithin(GameMap const& map,
                                                     FootprintCylinder const& cylinder,
                                                     MilliMeterF64 reach_mm);
```

`src/unbound/physics/ski_approach.hpp`:

```cpp
/// \brief Whether `skiApproachVelocity` leaves every velocity unchanged for a body whose
///   `skiSurface` at the same feet is `surface`.
/// \detail True when `surface` is found, its kind is not `k_region`, its `distance_exact` is set,
///   and its distance is at most `k_ski_range` less 1 mm: the approach field does nothing within
///   `k_ski_range` of a surface.
///   False otherwise, which says nothing about the velocity. Pure.
[[nodiscard]] bool skiApproachIsIdle(SkiSurface const& surface);
```

`src/unbound/physics/ski_field.hpp`, in `SkiSurface`:

```cpp
    /// Whether `distance` is the same at every query range (within 1e-6 mm). False for a structure
    /// arc with `slope != 0`, whose distance reads longer the longer the range.
    bool distance_exact = true;
```

The doc of `skiSurfaceWithin` names that exception where it says that `distance` does not depend on `range`; that of `skiSurface` says that the choice does not read the new member.

`src/unbound/physics/ski_step.hpp`: `SkiEnd::surface` and `skiTickEnd` say that `s1` is the surface found while `input.controls.ski_held` and `start.engaged`, else nothing found.

### Blast radius

`volume_sample.hpp`: `//src/unbound/world:volume_sample`, 831 dependent targets; its edit is one declaration and a step of its own.
`ski_approach.hpp`, `ski_field.hpp`, `ski_step.hpp`: `//src/unbound/physics:sim`, 467 targets.
Eleven files with the headers, two modules, about 40 coder turns.

### Derived data

None. `0xfdc6fddb315d7679` (kernel), `0x6abd0aaed07055e8` (ski lock) and snapshot version 88 stay, or whatever the branch holds when this starts.

### Probe

`probes/lean-step-1/` (`BASE` beside it): `prototype.patch` (`patch -p0`), drivers, `out/`. The patch shows the logic; its formatting, the forward declarations and the condition written inline in `physics_world.cpp` are not to be copied.
Results are bit-identical, sanity lines passed (thousands of hits per map, both builds the same count):

| Check | Size |
|---|---|
| `sweepBoundaries`, `nearestBoundaries` | 60,000 queries each on 7 maps |
| `boundaryPushOuts` | 60,000 queries on 7 maps |
| an agent stepped with mixed input: position, velocity, skiing, lock, preparing | 1,080,000 ticks on 12 maps |
| physics tests with the changed code preloaded, kernel identity test included | 121 tests, 3,071 cases, all pass |
| `volume_sample_test` | 77 cases, all pass |

`skiApproachIsIdle` was measured by itself (`idle.cc`, `out/idle-range.txt`), on the 51 maps with structures, 60,000 capsule places each around their solids, a third of them at sloped arcs where a map has any:

| Question | Result |
|---|---|
| Ski distance and normal of one solid at 500 mm against 2.0 to 3.5 m range, every kind without slope (4,041,254 pairs) | distance within 1e-11 mm, normal equal |
| The same for sloped arcs (slopes to 0.375) | up to 185 mm apart |
| Calls that turn the velocity although idle, without the `distance_exact` condition | 248 of 6,663,828, up to 1.8 degrees, on the 5 maps with sloped arcs |
| The same with it | 0 |
| Places idle with the condition, of those idle without it | 1,649,417 of 1,665,957 |

The prototype and its step times below are without the condition; it costs the skip only beside a sloped arc.
No agent was locked in the 1,080,000 ticks; the lock is covered by the unit tests only.
The full suite, the smoke tests and `perf_gate.py` were not run on the prototype.

Mean step, three alternating runs each on `ubd_skatepark` (`tools/bench/scenarios/`, 6 s):

| Scenario | Before | After |
|---|---|---|
| `skatepark_baseline` (16 moving agents) | 189 us | 79 us |
| `skatepark_firefight` | 282 us | 193 us |
| `skatepark_laser` | 109 us | 109 us |

One agent alone, both changes: `arx_novena_ta` 7.6 to 4.3 us, `ubd_rabbit_hole` 4.9 to 3.3 us; maps without regions gain little (`ubd_drop`, `raindance_t1`: within the noise).

## Acceptance criteria

- The kernel identity, ski-lock and projectile identity tests pass with their expected values untouched.
- No test's expected value changes.
- `nearestBoundariesWithin` with infinity returns what `nearestBoundaries` returns, and `nearestBoundaries` is that call.
- `sweepBoundaries` reads a region's vertical span only for a region that would change the answer.
- `skiTickEnd` makes no `skiSurface` query when `start.engaged` is false; the step does not call `skiApproachVelocity` when `skiApproachIsIdle(ski.surface)`.
- `skatepark_baseline`: mean `sim` step at most 60 % of the merge base's, both run in turn on the same machine. `skatepark_firefight`: at most 80 %.
- `skatepark_laser`: at most 105 % of the merge base's, measured the same way. (`perf_gate.py check dev` cannot judge while `skatepark_rope` has no `dev` baseline.)

## Test contract

- `nearestBoundariesWithin`: for a circle, a wall and a polygon region, solid and void, on both sides of the boundary: reach below, at and above the distance; the contacts equal those of `nearestBoundaries` filtered by distance, field for field, over a seeded set of queries on one map with polygons of many edges. Reach 0 and infinity.
- `sweepBoundaries`: two regions touched at the start give the lower id; a touched region out of the vertical span does not hide one farther along the path; a long polygon whose near edge is the last one of its loop is still hit; a path between two far edges of a large polygon hits nothing.
- `skiApproachIsIdle`: nothing found; terrain and structure at 0, just inside and just beyond `k_ski_range - 1 mm`; a region boundary at 0 (false); a surface with `distance_exact` false at 0 (false). For true: `skiApproachVelocity` at the same feet returns the velocity unchanged for hard approaches from several directions, for an upright `feet_up` and for the surface's own normal.
- `SkiSurface::distance_exact`: false beside a structure arc with a slope, true beside a level arc, a bend, a box, a capsule, terrain and a region boundary, and true when nothing is found; true when a box is nearer than a sloped arc that is also in range.
- The case the condition is for: under or over a sloped arc (0.375) at a distance that `skiSurface` reads as just below `k_ski_range - 1 mm`, moving hard at it, `skiApproachVelocity` changes the velocity and `skiApproachIsIdle` is false.
- `skiTickEnd`: not engaged beside a surface: `surface.found`, `skiing`, `locked`, `bears` false, `preparing` as before. Engaged: as before.
- Smoke: none new; the existing ski, cave and skatepark smoke tests cover the step.
- Not to be tested: the slack, how many edges are measured, timings.

## Playtest steps

None: nothing a player can see changes.

## Sequencing

1. `volume_sample.hpp` and `.cpp`: `nearestBoundariesWithin`.
2. `volume_sample.cpp`: `edgeBeyond`, `polygonNearPath`, the three edge loops, the order in `sweepBoundaries`. Run `volume_sample_test` and the kernel identity test before going on.
3. `volume_contact.cpp`: `boundaryPushOuts` with a reach.
4. `ski_field`, `ski_step`, `ski_approach`, `physics_world.cpp`: `distance_exact` and the two ski queries.
5. The bench comparison of the acceptance criteria; numbers into the hand-off.

It can run beside PX-9a (disjoint files). PX-9b also edits `physics_world.cpp`, in another function: whichever merges second takes the other in.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
