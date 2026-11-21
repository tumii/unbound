# PLAN-structure-grid-queries: the physics structure queries on the structure grid (broad phase, part 2 of 2)

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (bases "of the right footprint and height"), via docs/plans/PLAN-classic-interior-all-slopes.md goal 1 (the structure broad phase). Part 1 (PLAN-structure-grid) has landed.
Concept sources: none (engine performance; `guidance/` has no row on it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Part 1 gave every loaded map a structure grid (`GameMap::structure_grid`) and moved `clearanceAlong` onto it. The physics contact queries still visit every structure, several times per agent per tick: body contacts, support, the ski field, step-up, and the projectile and rope sweeps. katabatic_t2 now has 1299 structures, and the all-slopes converter will produce 10k to 20k.

This plan carries the grid into the kernel together with the tick's solids, and has those queries visit only the grid's candidates. It also stops `stepWorld` copying every map structure into a new vector every tick. Results stay bit for bit the same. Probe structure-grid-3 ran 17,550 queries each of contacts, ski contacts and support. Together they took 102.4 ms on the grid at 35,802 structures, against 430.7 ms over every structure at today's 1299.

## Scope

- In:
  - **`physics:solid_set`, new:**
    - `SolidSet`: the tick's solids as one index space, map structures first, then deployable solids. It does not copy the map's structures, and it carries the map's grid when the grid covers them.
    - `forEachSolidCandidate`.
    - `k_solid_query_pad_mm`.
  - **Step 1, mechanical:** every physics function that takes the tick's solids as `std::span<StructurePrimitive const> solids` takes `SolidSet solids` instead.
  - **Step 2:** `queryStructureContacts`, `classifyStructureSupport` and `grapple_step.cpp` `sweepLeg` visit `forEachSolidCandidate`. Everything that reaches them reaches the grid too: `sweptStructureContacts`, `capsuleClearOf`, `stepLift`, `steppedSweepLift`, the ski field, `classifyFaceSupport`, the projectile sweep and the rope update.
  - `stepWorld` builds its solids as `SolidSet{map, deployableSolids(next.deployables)}`. The four kernel entry points that pass `map.structures` pass `SolidSet{map}`.
  - `deployableSolids`, new in `physics/deployable_step.hpp`.
- Out:
  - The callers outside physics that build `worldSolids(map, deployables)` themselves:
    - `app/world_overlays.cpp`, `app/preview_overlays.cpp`, `app/main.cpp:1327`;
    - `preview/grapple_aim.cpp`, `preview/trajectory.cpp` (through its callers);
    - `client/remote_projectile_reconstructor.cpp`.

    They compile unchanged, because a vector converts to a `SolidSet` without a grid, and they run today's path. Moving them is the follow-up PLAN-structure-grid-callers.
  - `nearestStructureSurface` keeps its span: every caller passes one solid.
  - The `structures` spans inside `grapple_step.cpp` (`insertionSolve`, `classifyContact`, `wrapAnchorStructure`, `pivotArcLength`, `ropePath`) stay spans: they index one structure, or sweep with a keep filter that matches one index.
  - `render/camera_arm.cpp`, `world/spawn_surface.cpp` (ISSUE 26-07-31-02 (b)); tight (`structureBounds`) boxes as a second filter.

## Current state

- **Part 1 (landed),** `src/unbound/world/structure_grid.hpp` (`//src/unbound/world:structure_grid`):
  - `StructureBox {Vec3<double> min_mm, max_mm}`, `StructureGrid` (`boxes[i]` = the bounding sphere's centre ± (radius + `k_structure_grid_box_pad_mm` = 2 mm)), `k_structure_grid_cell_mm` = 8000;
  - `structureGridCovers(grid, n)` (`boxes.size() == n`);
  - `structureGridCandidates(grid, query, &out)`: every i whose box meets `query`, ascending, each once;
  - `segmentMeetsBox`.
- `GameMap::structure_grid` is built by `loadMap` and is not in the file. Hand-built maps (tests, `flatGroundMap`, `makeFlatMap`) have an empty grid. `boundingSphere` lives in `src/unbound/world/structure_sphere.hpp`, which `physics/surface_contact.hpp` includes.
- **The tick's solids:**
  - `physics/world_step.cpp:193` builds `std::vector<StructurePrimitive> const solids = worldSolids(map, next.deployables)`, a copy of every map structure plus `deployableSolid(d)` per deployable (`physics/deployable_step.hpp`).
  - It passes it to `step` (220–221), the late-round catch-up `catchUpLateRound` (90, 323, 411), `spawnFromBasis` users (311, 401), `advanceGrappleHook` (445), `stepProjectile` (500) and `applyGrappleTethers` (574).
  - Index i < `map.structures.size()` is a map structure, a higher one a deployable (`world_step.cpp:513` reads `projectile.scratch.impact_solid` that way).
- **Signatures taking `std::span<StructurePrimitive const> solids`:**
  - in `physics:types` headers: `surface_contact.hpp` (`queryStructureContacts`, `classifyStructureSupport`, `sweptStructureContacts`, plus `nearestStructureSurface`, which stays), `projectile.hpp:499`, `physics_world.hpp:288`, `volume_contact.hpp:174`;
  - in `physics:sim` headers: `ski_field.hpp` (56, 72, 271), `step_up.hpp` (75, 84, 94), `action_gate.hpp:246`, `launch_clearance.hpp:60`, `grapple.hpp` (63, 92), `agent_drive.hpp:83`, `ski_step.hpp` (118, 223), `grapple_step.hpp` (135, 169, 196), `body_contacts.hpp:131`, `ski_approach.hpp:60`;
  - file-local ones in `world_step.cpp:90`, `grapple_step.cpp` (153 `sweepLeg`, 485, 633, 776), `grapple.cpp` (65, 139, 208), `ski_step.cpp` (16, 180), `agent_drive.cpp:59`.
- In those bodies `solids` is only used as `.empty()`, `.size()`, `[i]`, one `.subspan(i, 1)` (`grapple_step.cpp:184`), two range-for loops (`surface_contact.cpp`), and passed on.
- **The loops over every solid:**
  - `surface_contact.cpp` `classifyStructureSupport` and `queryStructureContacts`: each rejects by `boundingSphere(s)` against the body sphere (centre (bottom + top) / 2, reach |top − bottom| / 2 + radius; support uses radius + `k_ground_epsilon_mm`), then `capsuleStructureOverlap`. Contacts come out in ascending index order; for support the deepest wins and ties go to the lower index (strict `>`).
  - `sweptStructureContacts` calls `queryStructureContacts` per substep.
  - `grapple_step.cpp` `sweepLeg` rejects by sphere (radius + `k_leg_sweep_radius_mm`) against the leg and keeps the earliest contact along the leg, the lower index on a tie.
- **Kernel entry points that pass `map.structures`:** `physics_world.cpp:456` (`step` without solids), `projectile.cpp:251` (`stepProjectile` without solids), `volume_contact.cpp:257` (`classifyFaceSupport(map, ...)`), `action_gate.cpp:176` (`checkAuthoredActions`).
- `worldSolids` is also called by 14 tests and by the six out-of-scope callers above. It stays.
- `kernel_identity_test` and `replay_test` step hand-built maps with empty grids, so neither exercises a grid. The new smoke test below does.
- ISSUE 26-07-31-02 (a) says the physics queries loop over every structure. ISSUE 26-10-25-07 says the rope sweeps' per-tick cost is unmeasured; it stays open.

## Design

### Probe results this design rests on

- **`generated/probe/structure-grid-1/` and `-2/` (BASE e9b1d28), see part 1:**
  - grid-filtered `queryStructureContacts` (400 mm and 900 mm) and `classifyStructureSupport` returned exactly today's results over 10,260 capsule queries on katabatic_t2 (760 structures then) and on a copy split to 24,320;
  - 8 m cells were cheapest for these queries (contacts 12.8 against 16.6 ms at 16 m).
- **`generated/probe/structure-grid-3/` (BASE 8f1af1c):**
  - katabatic_t2 is now 1299 structures (classic-interior-slopes regenerated the maps). Rounds 1–2's stored sanity counts therefore no longer apply.
  - The map-independent checks held: production support against the no-reject loop, 0 mismatches over 17,550 queries; and equal plain-box volume between the original and the split copy (322,734.639 m³).
  - Querying the grid with the box of the **body sphere** instead of the capsule's own box:

    | ms per 17,550 queries | contacts | ski (900 mm) | support | sum | candidates per query |
    |---|---|---|---|---|---|
    | every structure, 1299 (today) | 144.8 | 146.2 | 139.7 | 430.7 | 1299 |
    | grid, capsule box, 35,802 | 24.8 | 37.5 | 25.5 | 87.8 | 8.45 / 13.55 / 8.46 |
    | grid, body-sphere box, 35,802 | 29.6 | 43.0 | 29.8 | 102.4 | 11.73 / 18.42 / 11.75 |

  - 0 mismatches for both boxes.
  - The body-sphere box costs 1.17× the capsule box, under the 1.5× the rule allowed. So **the body-sphere box is chosen**: with it, equality follows from the sphere reject that is already there and assumes nothing about `capsuleStructureOverlap`.
  - These grid timings include a probe-only copy of the candidates into a vector.

### Modules and files

`physics` only. New dependency edges: `physics:types -> physics:solid_set -> world:structure_grid, world:map_data`. Both are allowed by `scripts/dependency_rules.txt` (`physics -> world`).

| Step | File | Change |
|---|---|---|
| 1 | `src/unbound/physics/solid_set.hpp` | new, header-only: `SolidSet`, `forEachSolidCandidate`, `k_solid_query_pad_mm` |
| 1 | `src/unbound/physics/BUILD.bazel` | `cc_library(name = "solid_set", hdrs = ["solid_set.hpp"], deps = ["//src/unbound/world:map_data", "//src/unbound/world:structure_grid", "//unbound/structure:structure_primitive"])`; `:types` and `:sim` deps += `:solid_set` |
| 1 | the 14 headers and 15 `.cpp` files listed under Current state (`surface_contact`, `projectile`, `physics_world`, `volume_contact`, `ski_field`, `step_up`, `action_gate`, `launch_clearance`, `grapple`, `agent_drive`, `ski_step`, `grapple_step`, `body_contacts`, `ski_approach`, `world_step.cpp`) | `std::span<StructurePrimitive const> solids` → `SolidSet solids`; `#include "src/unbound/physics/solid_set.hpp"` in each header; `solids.subspan(i, 1)` → `solids.single(i)` |
| 2 | `src/unbound/physics/surface_contact.hpp`, `.cpp` | the two queries visit `forEachSolidCandidate`; Doxygen |
| 2 | `src/unbound/physics/grapple_step.cpp` | `sweepLeg` visits `forEachSolidCandidate`; its Doxygen |
| 2 | `src/unbound/physics/deployable_step.hpp`, `.cpp` | `deployableSolids`; `worldSolids` built on it (same result) |
| 2 | `src/unbound/physics/world_step.cpp` | `SolidSet{map, deployable_solids}` instead of `worldSolids` |
| 2 | `physics_world.cpp`, `projectile.cpp`, `volume_contact.cpp`, `action_gate.cpp` | `map.structures` → `SolidSet{map}` at the four entry points |

### SolidSet

- **Storage:** a value type of two spans and one pointer: `m_statics`, `m_extras`, `m_grid`. Index i < `m_statics.size()` reads `m_statics[i]`, a higher one `m_extras[i - m_statics.size()]`. Passed by value like the span it replaces.
- **Construction from a contiguous range** (vector, array, span) of `StructurePrimitive`: implicit, every element static, no grid. This keeps every existing caller compiling, the six outside physics and the tests included.
- **`SolidSet(GameMap const& map, std::span<StructurePrimitive const> extras = {})`:** statics are `map.structures` and extras are `extras`. The grid is `&map.structure_grid` when `structureGridCovers(map.structure_grid, map.structures.size())`, else none.
- **No copy:** `stepWorld` no longer copies the map's structures each tick (one `StructurePrimitive` per structure into a new vector; `sim.solids` was 0.016 ms at 2692 structures, `generated/probe/broadphase-1/`, and grows with the count). Only the deployables are built per tick.
- **Lifetime:** the set views storage it does not own. `stepWorld`'s `deployable_solids` vector lives for the whole tick; temporaries passed straight into a call live for the full expression, as the spans did.

### Candidates and why results are unchanged

- `forEachSolidCandidate(solids, query, visit)`:
  - without a grid: visit(i) for i = 0 .. size() − 1, which is today's loop;
  - with a grid: visit(i) for every i from `structureGridCandidates(*grid, query)` (ascending), then for every extra index (ascending, all above the statics).
  - The candidate vector is a local `std::vector<std::uint32_t>`: queries nest (the rope sweep calls the swept query inside its own visit), so no shared scratch.
- **`queryStructureContacts`:** query = body centre ± (body_reach + `k_solid_query_pad_mm`) on each axis, with today's body_center and body_reach; inside the visit, today's body unchanged (sphere reject, exact test, `solid_index = i`). `classifyStructureSupport`: the same with its probe-radius reach.
- **Why the result is unchanged:**
  - Today a solid reaches the exact test only if its sphere meets the body sphere, so on each axis |c_s − c_b| ≤ r_s + R_b.
  - Then the solid's grid box (c_s ± (r_s + 2 mm)) meets the query (c_b ± (R_b + 1 mm)), with 3 mm to spare for rounding. Any solid left out would have been rejected anyway.
  - Indices are visited ascending, as today, so the contact order, the deepest-support tie rule and `solid_index` are unchanged.
- **`sweepLeg`:** query = the box of `from_mm` and `to_mm` grown by `k_leg_sweep_radius_mm + k_solid_query_pad_mm`; inside, today's body (keep, sphere-vs-leg, pieces, `solids.single(i)`). A solid today's test keeps has a sphere within `k_leg_sweep_radius_mm` of a point on the leg, so its box meets the query. The visit order stays ascending, so "the lower index on a tie" holds.
- **The pad:** `k_solid_query_pad_mm` = 1 mm, an engineering choice matching `clearanceAlong`'s 1 mm.

### Public API sketch

```cpp
// src/unbound/physics/solid_set.hpp  (:solid_set)

/// \brief How far a query's box is grown on every face before it asks the structure grid, in mm.
inline constexpr double k_solid_query_pad_mm = 1.0;

/// \brief The solids one kernel call collides with, as one index space: index i < staticCount() is
///   the i-th static solid (for a set built from a map, map.structures[i]); index
///   staticCount() + k is the k-th extra solid (a deployable's, in deployables order).
/// \detail Holds views, not copies: the viewed storage must outlive the set. A set built from a
///   map carries the map's structure grid when structureGridCovers(map.structure_grid,
///   map.structures.size()); every other set carries none. Without a grid every query visits
///   every solid; with one, forEachSolidCandidate narrows the static solids.
class SolidSet {
public:
    /// \brief The empty set: size() 0, no grid.
    SolidSet() = default;

    /// \brief Every element of `solids`, in order, as static solids; no extras, no grid. Implicit,
    ///   so a std::vector, std::array or std::span of StructurePrimitive converts where a SolidSet
    ///   is taken.
    template <std::ranges::contiguous_range Range>
        requires std::convertible_to<Range const&, std::span<StructurePrimitive const>>
    SolidSet(Range const& solids);

    /// \brief map.structures as static solids, then `extras`; grid() is &map.structure_grid when
    ///   structureGridCovers(map.structure_grid, map.structures.size()), else nullptr.
    explicit SolidSet(GameMap const& map, std::span<StructurePrimitive const> extras = {});

    /// \brief staticCount() plus the number of extras.
    [[nodiscard]] std::size_t size() const;
    /// \brief size() == 0.
    [[nodiscard]] bool empty() const;
    /// \brief The number of static solids.
    [[nodiscard]] std::size_t staticCount() const;
    /// \brief The solid at index i (the viewed object, not a copy).
    /// \pre i < size().
    [[nodiscard]] StructurePrimitive const& operator[](std::size_t i) const;
    /// \brief A one-element span over the solid at index i: its data() is &(*this)[i].
    /// \pre i < size().
    [[nodiscard]] std::span<StructurePrimitive const> single(std::size_t i) const;
    /// \brief The structure grid over the static solids, or nullptr when the set carries none.
    [[nodiscard]] StructureGrid const* grid() const;
};

/// \brief Calls visit(i) once for every index i of `solids` a query confined to `query` must
///   consider, in ascending order.
/// \pre `query` finite with min_mm <= max_mm on each axis.
/// \detail Without a grid: every index 0 .. size() - 1. With one: every static index whose grid
///   box meets `query` (structureGridCandidates, closed faces), then every extra index. Every
///   solid whose bounding sphere meets `query` is visited, since a grid box contains its solid's
///   bounding sphere. `visit` may call other queries (no shared scratch).
template <typename Visit>
void forEachSolidCandidate(SolidSet const& solids, StructureBox const& query, Visit&& visit);
```

```cpp
// src/unbound/physics/surface_contact.hpp  (signatures from step 1; Doxygen changes in step 2)

/// \detail (queryStructureContacts; replaces "A cheap per-solid bounding-sphere reject prunes the
///   exact test; solid counts are tiny, so nothing fancier."): A solid is tested exactly only when
///   its bounding sphere meets the body's (centre (capsule_bottom + capsule_top) / 2, reach
///   |capsule_top - capsule_bottom| / 2 + radius). The solids considered are
///   forEachSolidCandidate(solids, centre ± (reach + k_solid_query_pad_mm)), which contains every
///   such solid, so the result is the same with and without a grid. (rest unchanged; the
///   sentence about std::vector converting implicitly now names SolidSet)
std::vector<SurfaceContact> queryStructureContacts(SolidSet solids,
                                                   Vec3<Length> const& capsule_bottom,
                                                   Vec3<Length> const& capsule_top, Length radius);

/// \detail (classifyStructureSupport, appended): The body sphere uses radius +
///   k_ground_epsilon_mm; solids are visited as in queryStructureContacts, so the result is the
///   same with and without a grid.
StructureSupport classifyStructureSupport(SolidSet solids, Vec3<Length> const& capsule_bottom,
                                          Vec3<Length> const& capsule_top, Length radius);

std::vector<SurfaceContact> sweptStructureContacts(SolidSet solids, ...);  // contract unchanged
```

```cpp
// src/unbound/physics/deployable_step.hpp

/// \brief deployableSolid(d) for every d in `deployables`, in order. Pure.
[[nodiscard]] std::vector<StructurePrimitive> deployableSolids(
    std::vector<DeployableState> const& deployables);

/// \brief (worldSolids, unchanged contract) `map.structures` followed by deployableSolids(
///   deployables): a copy, for callers outside the kernel; stepWorld uses SolidSet{map,
///   deployableSolids(deployables)} instead.
[[nodiscard]] std::vector<StructurePrimitive> worldSolids(
    GameMap const& map, std::vector<DeployableState> const& deployables);
```

Every other renamed signature keeps its Doxygen. Where a `\pre` or `\detail` says "`solids` is `worldSolids(map, ...)`" (`grapple_step.hpp` 75, 142, 172; `projectile.hpp:487`), it now reads "`solids` is `SolidSet{map, deployableSolids(...)}`: the map structures first, then the deployables", the same index space.

### Blast radius

| Header | Target | rdeps | Kept small by |
|---|---|---|---|
| `surface_contact.hpp`, `projectile.hpp`, `physics_world.hpp`, `volume_contact.hpp` | `//src/unbound/physics:types` | 295 | parameter type only, all in step 1 |
| 10 `:sim` headers | `//src/unbound/physics:sim` | 287 | parameter type only, all in step 1 |
| `solid_set.hpp` | new `:solid_set` | 0 before; then those of `:types` | leaf |
| `deployable_step.hpp` | `:sim` | 287 | one added function, step 2 |

The tree has 1543 targets. Step 1 rebuilds physics and everything above it once, and step 2 does again.

Size: 31 files in step 1, a one-token change per signature plus an include per header, best done with a scripted replace and then the build. Step 2 changes 10 files. One module (`physics`). This is over the dozen-file guideline, which the developer accepted when choosing two plans: the step 1 churn is mechanical. About 90 to 130 coder turns.

### Derived data

- Kernel hash, snapshot version, replays: unchanged. Results are equal by construction; `kernel_identity_test` and `replay_test` pass unedited.
- `.fpsmap`, the grid, `clearanceAlong`: unchanged.
- Relation tests: none touched.
- **Docs (orchestrator):**
  - MAP.md physics line: `:solid_set`, `SolidSet`, `deployableSolids`;
  - `docs/status/simulation.md`: one sentence (the kernel's structure queries visit the grid's candidates);
  - ISSUE 26-07-31-02 (a): reword to "done; outside callers in PLAN-structure-grid-callers", or close it once that lands.

## Acceptance criteria

1. `src/unbound/physics/solid_set.hpp` declares `k_solid_query_pad_mm`, `SolidSet` and `forEachSolidCandidate` with the Doxygen above. `:solid_set` is header-only and depends only on `//src/unbound/world:map_data`, `//src/unbound/world:structure_grid` and `//unbound/structure:structure_primitive`.
2. After step 1, no physics header or `.cpp` declares a parameter `std::span<StructurePrimitive const> solids`, except `nearestStructureSurface`. Every test and every caller outside physics compiles without an edit.
3. `queryStructureContacts`, `classifyStructureSupport` and `sweepLeg` reach solids only through `forEachSolidCandidate`, with the query boxes of the Design.
4. `world_step.cpp` builds `SolidSet{map, deployable_solids}` from `deployableSolids(next.deployables)` and no longer calls `worldSolids`. `physics_world.cpp`, `projectile.cpp`, `volume_contact.cpp` and `action_gate.cpp` pass `SolidSet{map}` where they passed `map.structures`.
5. Every existing test passes unedited, `kernel_identity_test` and `replay_test` included.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`solid_set_test.cc` (`//src/unbound/physics`):
- **From a range** (vector, `std::array`, span): `size()` and `staticCount()` equal the range's size, `operator[](i)` is the range's element i (same address), `grid()` is nullptr, and `single(i).size() == 1` with `single(i).data() == &set[i]`.
- Default set: `empty()`, `size() == 0`, `grid() == nullptr`.
- **From a map:**
  - with `structure_grid = buildStructureGrid(structures)` and two extras: `size()` = structures + 2, `staticCount()` = structures, `[i]` the structure for i < `staticCount()` and the extra after it, and `grid() == &map.structure_grid`;
  - the same map with one structure pushed after the grid was built: `grid() == nullptr`;
  - a map with no structures and an empty grid: `grid()` non-null (an empty grid covers 0).
- **`forEachSolidCandidate`:**
  - without a grid it visits 0 .. size() − 1 in order;
  - with a grid it visits exactly the static indices whose `grid.boxes[i]` meets the query (brute filter), ascending, then every extra index, ascending, each once;
  - a query far from every structure visits only the extras;
  - an empty set visits nothing;
  - a visitor that itself calls `forEachSolidCandidate` on the same set sees correct results in both loops.
- Must not be tested: the value of `k_solid_query_pad_mm` (read the constant), the private layout.

`surface_contact_test.cc` (existing file, new cases) and `grapple_step_test.cc` (existing file, new cases):
- **Equality with and without the grid:**
  - the solids are every structure of `loadMap("maps/katabatic_t2.fpsmap")` (data dep `//maps:katabatic_t2_fpsmap`) plus three deployable-like extras (a box, a sphere, a frustum) placed on a roof;
  - compare `SolidSet{map, extras}` against the same solids as a plain `std::vector` (`worldSolids`-style, no grid);
  - queries: capsules at offsets around every 8th structure and around each extra, radii 400 and 900 mm, and the degenerate sphere (bottom == top);
  - `queryStructureContacts` (sizes, `solid_index`, normal, penetration, point: `==`), `classifyStructureSupport` (all fields `==`) and `sweptStructureContacts` (contacts and `hit_t`) must be equal.
- **Boundary:** a capsule whose body sphere touches a structure's bounding sphere, and one 1 mm farther: equal results with and without the grid in both cases.
- `updateRopePivots` (grapple_step.hpp) with legs through and beside the base must return equal `RopeUpdate` and pivots with `SolidSet{map, extras}` and with the plain vector.
- **Smoke** (`structure_grid_smoke_test.cc`, `//src/unbound/physics`, deps as `kernel_identity_test` plus `//maps:katabatic_t2_fpsmap`):
  - load katabatic_t2; spawn six agents (two per suit, both teams) on and beside the highest base's roof;
  - seed one mine and one deployable box on that roof;
  - run 600 ticks of scripted inputs: forward, jet, ski, jump, fire a disc at the roof, cast the grapple at the base;
  - run the same world on a copy of the map whose `structure_grid` is cleared;
  - the full serialized state (`SnapshotSections::k_full | k_loadouts`, as `kernel_identity_test`) must be byte-equal on every tick.
- Must not be tested: a stale grid with an equal structure count (precondition violation); timings; the candidate count of a query.

## Playtest steps

None. Behaviour is unchanged by construction and pinned by the equality and smoke tests. Speed is the probes' (structure-grid-1 to -3), not a gate.

## Sequencing

1. **Carrier, no behaviour change:**
   - add `solid_set.hpp` (the class and `forEachSolidCandidate` in full) and its target;
   - replace the parameter type in the 29 physics files (headers include `solid_set.hpp`, `:types`/`:sim` deps += `:solid_set`), and `solids.subspan(i, 1)` → `solids.single(i)`;
   - the range-for loops in `surface_contact.cpp` become index loops;
   - `world_step.cpp` still builds `worldSolids` and passes the vector (it converts).
   - `bazel build //...` and the existing tests must pass. Commit.
2. **`deployableSolids`** and `worldSolids` on it. Commit.
3. **Queries on the grid:** `surface_contact.cpp` and its Doxygen, `grapple_step.cpp` `sweepLeg`. No set carries a grid yet, so behaviour is still unchanged. Commit.
4. **Attach the grid:** `world_step.cpp` builds `SolidSet{map, deployable_solids}`; the four entry points pass `SolidSet{map}`; the "`solids` is `worldSolids`" Doxygen sentences. Commit.

Steps run in order. The plan shares no files with PLAN-classic-interior-all-slopes (Python converters) and can run beside it. It must not run beside a plan that edits physics signatures.

## Out of scope / follow-ups

- **PLAN-structure-grid-callers** (next, small; must land before a converter plan raises a shipped map above about 2700 structures):
  - `app/world_overlays.cpp`, `app/preview_overlays.cpp`, `app/main.cpp:1327`, `preview/grapple_aim.cpp`, `client/remote_projectile_reconstructor.cpp` build `SolidSet{map, deployableSolids(deployables)}` instead of `worldSolids`;
  - `preview/trajectory.hpp` takes a `SolidSet`;
  - then `worldSolids` can go.
- `grapple_step.cpp`'s per-structure `structures` spans could become `SolidSet{map}` so the keep-filtered sweeps skip the O(n) keep calls; measure with ISSUE 26-10-25-07 first.
- `render/camera_arm.cpp`, `world/spawn_surface.cpp`: ISSUE 26-07-31-02 (b).
- Tight (`structureBounds`) boxes cut physics candidates from 7.4 to 2.7 per query on the 24k map with the capsule box (structure-grid-1). They are a possible second filter computed on the physics side; they cannot live in `:map_data` (cycle).

## Open questions

None. Decided:
- two plans (the developer);
- body-sphere query boxes (probe structure-grid-3, rule fixed before the run);
- 8 m cells (part 1);
- the outside callers in a follow-up plan.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
