# PLAN-structure-grid: a structure grid on every loaded map, and clearanceAlong on it (broad phase, part 1 of 2)

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (bases "of the right footprint and height"), via docs/plans/PLAN-classic-interior-all-slopes.md goal 1 (the structure broad phase)
Concept sources: none (engine performance; `guidance/` has no row on it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Classic bases built from many small pieces will push maps from about 760 structures (katabatic_t2 today) toward 20,000. Every query that visits every structure then costs 25 times more. This plan gives every loaded `GameMap` a uniform plan-view grid over one box per structure, built once by `loadMap`. It moves `clearanceAlong` onto that grid. `clearanceAlong` is the jet ground-effect cast, the laser and melee lines, the knowledge rays and the render casts. Its results stay bit for bit the same. On a 24k-structure copy of katabatic_t2 the measured casts run 7 to 25 times faster than they do over every structure at today's 760. The 300 m diagonal cast is the exception at 1.18× (`generated/probe/structure-grid-2/`). Part 2 (PLAN-structure-grid-queries) moves the physics contact and support queries onto the same grid.

## Scope

- In:
  - `world:structure_sphere`, new: `BoundingSphere` and `boundingSphere` moved verbatim from `physics/surface_contact.{hpp,cpp}`, so `world` can file structures by the sphere physics already rejects with.
  - `world:structure_grid`, new: `StructureBox`, `StructureGrid`, `structureGridBox`, `buildStructureGrid`, `structureGridCovers`, `structureGridCandidates`, `segmentMeetsBox`.
  - `GameMap::structure_grid`, built by `loadMap`. It is not in the `.fpsmap` file.
  - `clearanceAlong` takes its structure candidates from the grid when the grid covers the map, else from every structure as today.
  - Closes ISSUE 26-11-21-01.
- Out:
  - The physics queries (`queryStructureContacts`, `classifyStructureSupport`, `sweepLeg`) and the `SolidSet` carrier they need: PLAN-structure-grid-queries (part 2, written after this plan lands).
  - `render/camera_arm.cpp` and `world/spawn_surface.cpp`, which also loop over every structure (ISSUE 26-07-31-02 (b)): follow-ups.
  - Building the grid in the hand-built maps (`flatGroundMap`, `viewerStageMap`, test fixtures, `scene_runner`'s added pole, `course_dims`). Without a grid they take today's path, which is correct, only not faster.
  - Any change to the `.fpsmap` format, a re-bake, or to `structureBounds`.

## Current state

- `physics/surface_contact.hpp` declares `struct BoundingSphere { Vec3<Length> center; Length radius; }` and `boundingSphere(StructurePrimitive const&)`, defined in `surface_contact.cpp`. They are read by `queryStructureContacts`, `classifyStructureSupport` (both reject by sphere before `capsuleStructureOverlap`) and `grapple_step.cpp` `sweepLeg`. No test calls `boundingSphere` directly. `surface_contact.hpp` is in `physics:types` and `surface_contact.cpp` in `physics:sim`.
- `world/structure_bounds.hpp` (`:structure_bounds`) gives `structureBounds(s)`, a conservative box with 1 mm slack. Its target depends on `:structure_footprint`, which depends on `:map_data`, so `:map_data` cannot depend on `:structure_bounds` (cycle). That is why the grid files structures by sphere, not by `structureBounds`.
- `world/map_data.hpp` `GameMap` holds `structures` and a baked region index (`region_index_offsets`/`region_index_ids`, written to the file, rebuilt by `buildRegionIndex`). `loadMap` (`map_data.cpp`) reads `structure_count` and every structure. Nothing changes `map.structures` after `loadMap` in the runtime paths (`app/main.cpp`, `app/server_main.cpp`, `serve/config_server.cpp`, `session/*_commands.cpp`, `session/client_session.cpp`, `tools/bench`, `tests/stress`). `tools/scene_viewer/scene_runner.cpp:263` pushes a pole after loading. No `operator==` or `sizeof` check on `GameMap`.
- `world/jet_clearance.cpp` `clearanceAlong`:
  - With fewer than `k_broad_phase_min_samples` (3) samples it tests every sample against every structure (`isSolidSample`, `structureContainsPoint`).
  - Otherwise it builds a `thread_local` span list by calling `structureBounds` and `clipSpan` on every structure (`// ISSUE 26-11-21-01`, line 284), then marches.
  - Callers: `physics/agent_drive.cpp` (jet ground effect, every jetting agent every tick), `laser_ray.cpp`, `melee_line.cpp`, `deployable_step.cpp`, `grapple.cpp`, `visibility/knowledge.cpp`, `preview/marker_laser.cpp`, `render/entity_effects.cpp`, `debris.cpp`, `contact_shadow.cpp`.
- `world/jet_clearance_test.cc` already pins `clearanceAlong` against a per-sample brute-force reference, also on real maps (`RandomRaysOnRealMapsMatchTheReference`, `StartsAboveEveryFloorOfTheRealMapsMatchTheReference`). Those maps come from `loadMap`, so after this plan they run the grid path.
- ISSUE 26-11-21-01 (`docs/issues/low-26-11-21-01-clearance-along-recomputes-bounds.md`): `structureBounds` for every structure on every call, 28 % of a 6 s overlays bench at 1352 structures. This plan closes it.
- ISSUE 26-07-31-02 stays open: (a) is about the physics queries (part 2), (b) about the camera arm and volume queries.

## Design

### Probe results this design rests on

- **`generated/probe/structure-grid-1/` (BASE e9b1d28): the grid of this plan, sphere and tight (`structureBounds`) boxes, cells of 4, 8, 16 and 32 m.**
  - Maps: katabatic_t2 (760 structures) and a copy whose 760 plain boxes are halved five times along their longest axis (24,320 structures, same volume).
  - Queries, around every 4th structure: 10,260 capsules, run through `queryStructureContacts` at 400 mm and at 900 mm, and through `classifyStructureSupport`. Around every 20th structure: 6,156 casts, a 3 m jet cast down and 300 m laser casts along x and diagonal.
  - Grid queries filter, then call the production function on the candidates.
  - Sanity: the sphere reject still changes no support result (0 of 10,260), and the split copy keeps the plain-box volume (338,292.807 m³ both).
  - **Every configuration returned exactly today's results on both maps** (0 mismatches over contacts, ski contacts, support and casts).
  - Sphere boxes: tight boxes cut the 24k map's total only from 228.3 to 196.5 ms (14 %), not the 30 % that would justify building them outside `:map_data` (dependency cycle). Sphere boxes it is.

  | ms, 24k map (sphere) | contacts | ski | support | jet | laser x | laser diag |
  |---|---|---|---|---|---|---|
  | brute, 760 (today) | 53.0 | 53.8 | 50.8 | 48.2 | 57.5 | 56.6 |
  | brute, 24k | 1370.1 | 1381.8 | 1338.0 | 1543.6 | 1798.4 | 1791.0 |
  | grid 8 m, 24k | 12.0 | 17.9 | 12.3 | 1.8 | 7.5 | 176.7 |
  | grid 16 m, 24k | 15.9 | 21.7 | 16.3 | 2.5 | 8.5 | 169.9 |

  - The diagonal laser stays 3× today's cost. Its box covers the whole base: 1332 candidates per cast (round 2), each paying `structureBounds`.
- **`generated/probe/structure-grid-2/` (BASE e9b1d28, round 1 plus a segment-vs-box prefilter).** Sanity lines and production counts reproduce round 1 exactly.
  - Before a candidate reaches `structureBounds`, the long march keeps it only if the segment meets its grid box grown by 1 mm (`segmentMeetsBox` below).
  - 0 mismatches on both maps.
  - The diagonal cast keeps 37.4 of 1332 candidates, and its time drops from 178.4 to 66.7 ms (8 m cells).
  - Totals on the 24k map with the prefilter: 121.4 ms at 8 m against 126.1 ms at 16 m, so **8 m cells**.

  | ms, 24k map, 8 m, prefilter | contacts | ski | support | jet | laser x | laser diag | total |
  |---|---|---|---|---|---|---|---|
  | brute, 760 (today) | 52.8 | 53.8 | 50.8 | 48.0 | 57.7 | 56.5 | 319.8 |
  | grid, 24k | 12.8 | 19.2 | 13.0 | 1.9 | 7.8 | 66.7 | 121.4 |

  - So at 32× today's structure count, every query kind is cheaper than today's brute force except the 300 m diagonal cast, which costs 1.18× today's.
  - The grid timings include a probe-only copy of the candidate structures into a scratch map, so they overstate the production cost.

### Modules and files

`world` only, plus a two-line move out of `physics`. New dependency edges: `world:map_data -> world:structure_grid -> world:structure_sphere`, `physics:types -> world:structure_sphere`, `world:jet_clearance -> world:structure_grid`. All are inside `world`, or `physics -> world`, which `scripts/dependency_rules.txt` allows. No cycle: `:structure_sphere` and `:structure_grid` depend only on `//unbound/structure:structure_primitive`, `//unbound/common:units` and `//unbound/common:vec3`.

| File | Change |
|---|---|
| `src/unbound/world/structure_sphere.hpp`, `.cpp` | new; `BoundingSphere`, `boundingSphere` moved verbatim (body and Doxygen) from physics |
| `src/unbound/world/structure_grid.hpp`, `.cpp` | new; the grid |
| `src/unbound/world/BUILD.bazel` | targets `:structure_sphere`, `:structure_grid`; `:map_data` and `:jet_clearance` deps |
| `src/unbound/world/map_data.hpp`, `.cpp` | `GameMap::structure_grid`; `loadMap` builds it; `loadMap`/`saveMap` Doxygen |
| `src/unbound/world/jet_clearance.hpp`, `.cpp` | candidates from the grid; Doxygen; ISSUE link removed |
| `src/unbound/physics/surface_contact.hpp`, `.cpp` | declaration and definition removed; `#include "src/unbound/world/structure_sphere.hpp"` |
| `src/unbound/physics/BUILD.bazel` | `:types` deps += `//src/unbound/world:structure_sphere` |
| `docs/issues/low-26-11-21-01-clearance-along-recomputes-bounds.md` | deleted |

### The grid

- One box per structure: the bounding sphere's centre ± (radius + `k_structure_grid_box_pad_mm`) on each axis. Two facts make this enough for every consumer:
  - Physics (part 2) already rejects every structure whose sphere misses the body's sphere. The box contains the sphere, so a box filter keeps every structure physics would test.
  - `clearanceAlong` tests `structureContainsPoint`. Every contained point lies in the sphere (`boundingSphere`: "the whole shape lies inside it"), so it lies in the box.
- The pad (2 mm) covers rounding between the sphere test, the box test and the cell index. Rounding there is under 1e-6 mm at map coordinates up to 1e7 mm.
- Cells: a uniform grid over x and y only. Classic bases stack in z, but a z cell would buy little: the 3D box test runs per candidate anyway.
- `cell_mm = max(k_structure_grid_cell_mm, extent / k_structure_grid_max_cells)`, where extent is the larger plan side of the union of all boxes. So a structure placed absurdly far never creates more than 1024 × 1024 cells.
- Cell of a coordinate: `clamp(floor((v - origin) / cell_mm), 0, cells - 1)`. This is monotone in v, so a box and a query whose closed ranges meet always share a cell. Clamping files everything beyond the grid into the edge cells.
- Lists in CSR form (`cell_offsets`, `cell_ids`), ids ascending per cell, as `region_index_offsets`/`region_index_ids` do.
- Query: walk the cells the query's x and y ranges meet. Emit an id only in the first cell of that walk that lists it, which is cell (max(first query column, box's first column), max(first query row, box's first row)). Emit it only if its 3D box meets the query box (closed). Then sort. The result is exactly the brute-force filter over `boxes`, ascending, with no duplicates.
- Validity: the grid stores one box per structure. `structureGridCovers(grid, n)` is `grid.boxes.size() == n`. A consumer uses the grid only when it covers `map.structures.size()`, else it takes today's path. A map whose structures change after `buildStructureGrid` must be rebuilt by its owner. Same count but different structures is a precondition violation, the same contract as `buildRegionIndex`.
- `k_structure_grid_cell_mm` = 8000 (structure-grid-2: the lowest total on the 24k map; the physics queries of part 2 also run fastest there, 12.8 against 16.6 ms at 16 m). The cap of 1024 cells per axis is an engineering choice: at 8 m it binds only on a map over 8.2 km wide (katabatic_t2 needs 111 × 129).

### clearanceAlong on the grid

When `structureGridCovers(map.structure_grid, map.structures.size())`:
- **Short march** (fewer than 3 samples): for each sample point p, the structures tested are `structureGridCandidates(grid, {p, p})`, in ascending order.
- **Long march:**
  - one query box: the box of `start_mm` and `start_mm + direction * t_max` (t_max as today), grown by 1 mm on every face;
  - of the candidates, keep, ascending, only those where `segmentMeetsBox(box_i grown by 1 mm per face, start_mm, direction, t_max)`;
  - only the kept ones get `structureBounds` + `clipSpan` into `spans`. The march is unchanged.
  - The 1 mm is a private constant in `jet_clearance.cpp` next to `k_span_slack_mm`.
- **Why the result is unchanged:**
  - Every sample p_k is start + direction · t_k with t_k in [0, t_max], computed with rounding far below 1 mm.
  - If p_k lay in a structure, it would lie in that structure's sphere and so in its box. Then the segment meets the box at t_k, so the box query and the slab test (both grown by 1 mm) keep the structure.
  - A structure that is left out therefore has `structureContainsPoint` false at every sample.
- The candidate vector is `thread_local`, like `spans`, so concurrent calls stay safe.

Otherwise the code runs exactly as today.

### Public API sketch

```cpp
// src/unbound/world/structure_sphere.hpp  (:structure_sphere)

/// \brief A structure's world-space bounding sphere, `radius` in mm about `center`.
struct BoundingSphere {
    Vec3<Length> center;
    Length radius;
};

/// \brief The bounding sphere of `s`: centred on the structure's centre, conservative (every point
///   of the solid, and every point for which `structureContainsPoint(s, p)` holds, lies inside it
///   or on it). Pure.
/// \detail Per kind, `reach` = radius about (center_x_mm, center_y_mm, center_z_mm):
///   box: sqrt(rx^2 + ry^2 + half_z^2) with rx = half_x + max(0, -top_inset_neg_x,
///   -top_inset_pos_x), ry likewise; wedge: sqrt(half_x^2 + half_y^2 + half_z^2) (box and wedge
///   whatever their yaw, pitch and roll); arc: sqrt(r_out^2 + length^2 / 4) with r_out = radius +
///   max(0, thickness) + |slope| * length / 2; frustum: sqrt(max(radius, top_radius)^2 +
///   half_z^2); sphere: radius; bend: sqrt(r_plan^2 + r_out^2) with r_out = radius + max(0,
///   thickness), r_plan = bend_radius + r_out.
[[nodiscard]] BoundingSphere boundingSphere(StructurePrimitive const& s);
```

```cpp
// src/unbound/world/structure_grid.hpp  (:structure_grid)

/// \brief How far every face of a structure's grid box lies outside its bounding sphere, in mm.
inline constexpr double k_structure_grid_box_pad_mm = 2.0;

/// \brief The grid's nominal cell side in mm; a map wider than k_structure_grid_max_cells cells
///   gets wider cells.
inline constexpr double k_structure_grid_cell_mm = 8000.0;

/// \brief The most cells along either plan axis.
inline constexpr std::int32_t k_structure_grid_max_cells = 1024;

/// \brief An axis-aligned world box in mm, closed on every face.
struct StructureBox {
    Vec3<double> min_mm;
    Vec3<double> max_mm;
};

/// \brief A uniform plan-view grid over one box per structure: the broad phase of the queries
///   that would otherwise visit every structure of a map.
/// \detail `boxes[i]` is structure i's box (structureGridBox). Column cx covers x in
///   [origin_x_mm + cx * cell_mm, origin_x_mm + (cx + 1) * cell_mm), row cy likewise in y; the
///   cell of a coordinate is clamped into [0, cells - 1], so the edge cells also hold everything
///   beyond the grid. Cell c = cy * cells_x + cx lists `cell_ids[cell_offsets[c] ..
///   cell_offsets[c + 1])`, ascending: every i whose box's x and y ranges meet the cell.
///   `first_cell_x[i]`/`first_cell_y[i]` are the column and row of `boxes[i].min_mm`. A
///   default-constructed grid has no boxes and no cells. Plain data; buildStructureGrid is the one
///   way to fill it.
struct StructureGrid {
    std::vector<StructureBox> boxes;
    double cell_mm = 0.0;
    double origin_x_mm = 0.0;
    double origin_y_mm = 0.0;
    std::int32_t cells_x = 0;
    std::int32_t cells_y = 0;
    std::vector<std::uint32_t> cell_offsets;
    std::vector<std::uint32_t> cell_ids;
    std::vector<std::int32_t> first_cell_x;
    std::vector<std::int32_t> first_cell_y;
};

/// \brief The box structure `s` is filed under: on each axis, boundingSphere(s)'s centre ±
///   (radius + k_structure_grid_box_pad_mm). Pure.
/// \pre every field of `s` is finite.
[[nodiscard]] StructureBox structureGridBox(StructurePrimitive const& s);

/// \brief The grid over `structures`, structure i at position i of the span. Pure and
///   deterministic.
/// \pre every field of every structure is finite.
/// \detail Empty span: the default grid. Otherwise: boxes[i] = structureGridBox(structures[i]);
///   origin = the least min_mm.x and min_mm.y over all boxes; with extent = the larger of
///   (greatest max_mm.x - origin_x_mm) and (greatest max_mm.y - origin_y_mm), cell_mm =
///   max(k_structure_grid_cell_mm, extent / k_structure_grid_max_cells); cells_x = clamp(ceil((
///   greatest max_mm.x - origin_x_mm) / cell_mm), 1, k_structure_grid_max_cells), cells_y likewise.
///   The column of x is clamp(floor((x - origin_x_mm) / cell_mm), 0, cells_x - 1), the row of y
///   likewise. Box i is listed in every cell from (column of min x, row of min y) to (column of
///   max x, row of max y). cell_offsets has cells_x * cells_y + 1 entries, the first 0.
[[nodiscard]] StructureGrid buildStructureGrid(std::span<StructurePrimitive const> structures);

/// \brief Whether `grid` was built over `structure_count` structures (one box each). A
///   default grid covers 0. Pure.
[[nodiscard]] bool structureGridCovers(StructureGrid const& grid, std::size_t structure_count);

/// \brief Replaces `*out` with every index i whose `grid.boxes[i]` meets `query`, ascending,
///   each once.
/// \pre `out` non-null; `query` finite with min_mm <= max_mm on each axis.
/// \detail Two boxes meet when their closed ranges overlap on all three axes (a shared face, edge
///   or corner counts). The result equals filtering every box, but only the cells the query's x
///   and y ranges meet are visited. A query wholly outside the grid's plan extent visits the
///   nearest edge cells and returns only boxes it meets. A default grid returns nothing. Safe to
///   call from several threads at once on one grid.
void structureGridCandidates(StructureGrid const& grid, StructureBox const& query,
                             std::vector<std::uint32_t>* out);

/// \brief Whether some point start_mm + direction * t with t in [0, t_max] lies in `box`
///   (closed). Pure.
/// \pre every argument finite; `t_max >= 0`; `box.min_mm <= box.max_mm` on each axis.
///   `direction` need not be unit.
/// \detail The slab test: on each axis with a non-zero direction component, t is narrowed to the
///   parameters inside [min, max]; on an axis with a zero component the start must lie in
///   [min, max]. True when the narrowed interval is non-empty. t_max = 0 tests the point start_mm
///   alone. Exact up to the rounding of the slab parameters. A caller that must not miss a
///   touching box grows the box first (clearanceAlong grows it by 1 mm per face).
[[nodiscard]] bool segmentMeetsBox(StructureBox const& box, Vec3<double> const& start_mm,
                                   Vec3<double> const& direction, double t_max);
```

```cpp
// src/unbound/world/map_data.hpp  (GameMap, new member after region_index_ids)

    // Structure broad phase (world/structure_grid.hpp): built by loadMap from `structures`, not
    // part of the .fpsmap file. Code that changes `structures` afterwards rebuilds it
    // (buildStructureGrid) or leaves it not covering, and every consumer then visits every
    // structure. Empty in a default or hand-built map.
    StructureGrid structure_grid;

/// \brief Loads a .fpsmap file written by saveMap().
/// \detail (existing text, plus:) `structure_grid` is `buildStructureGrid(structures)`, so it
///   covers the loaded structures.
GameMap loadMap(std::string const& path);

/// \brief Writes a GameMap to disk in the .fpsmap binary format.
/// \detail (existing text, plus:) `structure_grid` is not written: the bytes are those of the
///   same map with a default grid.
void saveMap(GameMap const& map, std::string const& path);
```

```cpp
// src/unbound/world/jet_clearance.hpp  (clearanceAlong: Doxygen only; signature unchanged)

/// \detail (existing text up to "...grown by 1 mm per face.", then:) When
///   `structureGridCovers(map.structure_grid, map.structures.size())`, a structure is tested only
///   if its grid box (structure_grid.hpp) meets the march. For a march of fewer than 3 samples,
///   that means the box contains the sample point. Otherwise the box meets the box of start_mm and
///   start_mm + direction * t_max (t_max = max(probe_mm, floor(range_mm / step_mm) * step_mm)), and
///   segmentMeetsBox holds for the segment over [0, t_max], both with the box grown by 1 mm per
///   face. Otherwise every structure is a candidate. The result is the same either way. (rest of the existing text unchanged)
```

### Blast radius

| Header | Target | rdeps | Kept small by |
|---|---|---|---|
| `world/map_data.hpp` | `//src/unbound/world:map_data` | 745 | one include and one member, in step 2 alone |
| `physics/surface_contact.hpp` | `//src/unbound/physics:types` | 295 | declaration swapped for an include, in step 1 with the new leaves |
| `world/jet_clearance.hpp` | `//src/unbound/world:jet_clearance` | 308 | Doxygen only |
| `world/structure_sphere.hpp`, `structure_grid.hpp` | new | 0 before this plan | leaves |

Size: 10 source files changed or added (4 of them new leaves) in 2 modules (`world`, `physics`), plus 2 BUILD files and one issue file deleted. About 60 to 90 coder turns. Steps 1 and 2 rebuild most of the tree once each.

### Derived data

- `.fpsmap` format: unchanged (the grid is built at load, not written). No re-bake, no map version.
- Snapshot version, kernel hash, replays: unchanged. `clearanceAlong` results are equal by construction, and `kernel_identity_test` and `replay_test` pass unedited.
- Relation tests: none touched (no body, reach or placement number changes).
- STATUS and MAP: the orchestrator adds `:structure_sphere` and `:structure_grid` to MAP.md's world line and moves `boundingSphere` out of the physics line, and adds one sentence to `docs/status/maps.md` (grid built at load, `clearanceAlong` reads it).

## Acceptance criteria

1. `src/unbound/world/structure_sphere.hpp` holds `BoundingSphere` and `boundingSphere` with the Doxygen above. `src/unbound/physics/surface_contact.{hpp,cpp}` no longer declare or define them and include `structure_sphere.hpp`. `grapple_step.cpp` compiles unchanged.
2. `src/unbound/world/structure_grid.hpp` declares the constants, types and five functions of the sketch, with that Doxygen. `:structure_grid` and `:structure_sphere` depend on nothing in `src/` but `:structure_sphere` (for `:structure_grid`).
3. `GameMap` has `structure_grid`. `loadMap` sets it to `buildStructureGrid(map.structures)` after reading the structures. `saveMap` writes no grid bytes.
4. `clearanceAlong` reads candidates through `structureGridCandidates`, and on the long march filters them with `segmentMeetsBox`, when `structureGridCovers(map.structure_grid, map.structures.size())`, and otherwise runs today's loops. The `// ISSUE 26-11-21-01` line and `docs/issues/low-26-11-21-01-clearance-along-recomputes-bounds.md` are gone.
5. Every existing test in `//src/unbound/world/...` and `//src/unbound/physics/...` passes unedited, `kernel_identity_test` and `replay_test` included.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`structure_sphere_test.cc` (`//src/unbound/world`):
- `boundingSphere`, per kind (box plain, tapered with a negative inset, tilted; wedge plain and tilted; arc concave and convex, sloped; frustum cone and cylinder; sphere; bend corner and bowl):
  - `center` equals the structure's centre;
  - every lattice point (a 9 × 9 × 9 grid over the structure's `structureBounds`) where `structureContainsPoint` holds lies within `radius` of `center`;
  - yaw, pitch and roll do not change `radius` (box, wedge).
- Do not assert the radius values of the formula's examples beyond relations; the formula itself is the documented contract, so one check per kind that `radius` equals the documented expression is allowed.

`structure_grid_test.cc` (`//src/unbound/world`):
- `structureGridBox`: for each kind, `min_mm` = centre − (radius + `k_structure_grid_box_pad_mm`) and `max_mm` = centre + (radius + pad) on each axis, with `boundingSphere`'s centre and radius.
- `buildStructureGrid`:
  - empty span: `boxes`, `cell_offsets` and `cell_ids` are empty, `cells_x == cells_y == 0`;
  - one structure: `cells_x >= 1`, `cells_y >= 1`, `cell_mm >= k_structure_grid_cell_mm`, its index listed in every cell its box spans and nowhere else;
  - two structures 1e8 mm apart in x: `cells_x <= k_structure_grid_max_cells`, `cell_mm > k_structure_grid_cell_mm`;
  - any grid: `cell_offsets.size() == cells_x * cells_y + 1`, `cell_offsets.front() == 0`, non-decreasing, ids ascending within each cell, `first_cell_x[i]`/`first_cell_y[i]` the column and row of `boxes[i].min_mm`;
  - the same span twice gives equal grids (deterministic).
- `structureGridCovers`: true for the grid of n structures and n; false for n ± 1; a default grid covers 0 and not 1.
- `structureGridCandidates` against the brute filter `{i : boxes[i] meets query}`, ascending:
  - random structures (all six kinds, random yaw/tilt) over a 2 km square and random query boxes, including boxes wholly outside the grid, one spanning every cell, a point box, and a box inside a single cell;
  - closed faces: a query whose `min_mm.x` equals a box's `max_mm.x` returns it; one whose `min_mm.x` is `std::nextafter(max_mm.x, +inf)` does not;
  - `*out` holding stale values before the call holds only the result after it;
  - a default grid returns an empty result.
- `segmentMeetsBox`, on the box [0, 1000]³ mm (integer coordinates, so the boundary cases are exact):
  - a diagonal segment through it: true;
  - a segment parallel to x at y = 500, z = 500 starting at x = -2000 with t_max 1500: false; with t_max 2000 (ends exactly on the face x = 0): true;
  - an axis-parallel segment at y = 1000 (on the face): true; at y = `std::nextafter(1000.0, +inf)`: false;
  - a zero direction component with the start outside that slab: false;
  - t_max = 0 with the start inside: true; with the start outside: false;
  - a segment pointing away from the box whose backward extension would hit it: false (t starts at 0);
  - a non-unit direction (2, 0, 0) from (-1500, 500, 500): t_max 750 (reaches x = 0 exactly): true; t_max 700: false.
- Must not be tested: the value of `k_structure_grid_cell_mm` or `k_structure_grid_max_cells` (read the constants, never literals), the cell an id lands in beyond the documented formula, the cost of a query.

`map_data_test.cc` (existing file, new cases):
- after `saveMap` + `loadMap` of a map with structures, `structureGridCovers(map.structure_grid, map.structures.size())`, and `map.structure_grid` equals `buildStructureGrid(map.structures)`;
- the file bytes of `saveMap(m)` equal those of `saveMap(m)` with `m.structure_grid = buildStructureGrid(m.structures)` (the grid is not written).

`jet_clearance_test.cc` (existing file, new cases):
- On a hand-built map with structures of every kind, plus 200 far boxes: `clearanceAlong` gives an equal `ClearanceHit` (hit and distance, `==`) for three versions of the map. The casts are random, short (fewer than 3 samples) and long, through and beside the structures. The versions:
  - (a) `structure_grid` empty (today's path);
  - (b) `structure_grid = buildStructureGrid(structures)`;
  - (c) a grid built over the structures plus one extra, which does not cover the map and so falls back.
- On every classic map the test target already loads (via `loadMap`): the same random rays as `RandomRaysOnRealMapsMatchTheReference`, with the loaded grid against a copy whose `structure_grid` is cleared, are equal.
- **Smoke:**
  - `loadMap("maps/katabatic_t2.fpsmap")`;
  - a jet ground-effect cast straight down from 2 m above the top of the map's highest structure (range `k_jet_ground_effect_range_mm`, step `k_jet_clearance_step_mm`, probe `k_jet_clearance_probe_mm`) hits that structure;
  - a horizontal cast along +x from 290 m on the -x side of that structure's centre, at the centre's height, with range 300 m and step and probe 250 mm, hits at a distance of at most 290 m;
  - both results are equal with the grid cleared.
- Must not be tested: a stale grid with an equal structure count (precondition violation, undefined); timings.

## Playtest steps

None. Behaviour is unchanged by construction and pinned by the equality tests above; the speed-up is the probes' (structure-grid-1 and -2), not a gate.

## Sequencing

1. **Leaves** (green on its own):
   - add `world/structure_sphere.{hpp,cpp}` with `boundingSphere` moved;
   - remove it from `physics/surface_contact.{hpp,cpp}`, include the new header, and add the `:types` dep;
   - add `world/structure_grid.{hpp,cpp}`;
   - add the BUILD targets for both.
   Nothing else changes in this step. Commit.
2. **Shared header, alone:** `GameMap::structure_grid` (include `structure_grid.hpp` in `map_data.hpp`, `:map_data` deps += `:structure_grid`), `loadMap` builds it, and the Doxygen of `loadMap`/`saveMap`. Commit.
3. **`clearanceAlong` on the grid:** `jet_clearance.cpp`, its Doxygen, `:jet_clearance` deps; delete the ISSUE 26-11-21-01 link and file. Commit.

Steps run in order. The plan shares no files with PLAN-classic-interior-slopes (Python converters) and can run beside it. It must not run beside a plan that edits `map_data.hpp` or `jet_clearance.cpp`.

## Out of scope / follow-ups

- **PLAN-structure-grid-queries (part 2, next):**
  - a `SolidSet` carrier (`std::span<StructurePrimitive const>` plus a nullable `StructureGrid const*` covering its prefix), replacing the bare span in about 25 physics signatures as its own first step;
  - `queryStructureContacts`, `classifyStructureSupport` and `grapple_step.cpp` `sweepLeg` on the grid;
  - `world_step.cpp` attaching `map.structure_grid` to `worldSolids`;
  - the paths that pass `map.structures` directly (`physics_world.cpp:456`, `projectile.cpp:251`, `volume_contact.cpp:257`, `grapple_step.cpp` `ropePath`);
  - rewording ISSUE 26-07-31-02 (a);
  - `nearestStructureSurface` needs nothing: every caller passes one solid.
  - Measured basis: 24k structures, contacts 12.8 / ski 19.2 / support 13.0 ms against today's brute force at 760 structures, 52.8 / 53.8 / 50.8 (structure-grid-2).
  - Tight boxes (`structureBounds`) cut physics candidates from 7.4 to 2.7 per query (structure-grid-1). Part 2 may add them as a second filter computed on the physics side. They cannot live in `:map_data` (cycle).
- `render/camera_arm.cpp` (`structureBounds` over every structure per arm sample) and `world/spawn_surface.cpp` could read the grid: ISSUE 26-07-31-02 (b).
- `worldSolids` copies every map structure each tick; at 20k structures that is an estimated 0.12 ms per tick, from `sim.solids` 0.016 ms at 2692 structures (`generated/probe/broadphase-1/`). Part 2 may drop the copy.
- `scene_runner`'s added pole leaves a loaded map's grid not covering; the viewer then runs today's path.

## Open questions

None. Decided:
- two plans (the developer);
- sphere boxes, 8 m cells and the segment prefilter (probes structure-grid-1 and -2, each with decision rules fixed before its run).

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
