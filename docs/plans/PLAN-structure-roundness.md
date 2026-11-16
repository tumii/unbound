# PLAN-structure-roundness: curved structures get their segment count from radius and sweep

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (runway piece VF-04, follow-up "structures")
Concept sources: none (drawn mesh only; structure collision reads the primitives, not this mesh).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every pipe, corner, bowl, cone and sphere of a map is drawn with 24 segments across its sweep, whatever its size: a full circle turns 15 degrees per facet, and on the tutorial map the drawn wall lies up to 86 mm off the surface the player collides with. Each curved structure instead gets its own count from its radius and sweep, so no facet turns more than 7.5 degrees and no chord lies more than 10 mm off the true arc. Small quarter-pipes get fewer segments than today, large and full-circle shapes more. Developer, 2026-11-16, on a roundness bound of their own for structures: "yes, please."

## Scope

- In:
  - A pure rule `structureArcSegments(radius_mm, sweep_rad)` and its use for arcs, bends (corners and bowls), frustums and spheres in `buildStructureMesh`; a sphere's latitude bands follow the same count.
  - The fixed-count argument stays available as an explicit override (tests use small counts).
- Out:
  - Flat shading, crease outlines, grid coordinates, styles, the rounded lip's `k_arc_edge_segments`, the bend limits `k_bend_step_rad` and `k_bend_max_steps`: unchanged.
  - A dependence on the `mesh_quality` key: follow-up (`StructureRenderer` does not receive it).
  - Boxes, wedges, region walls, terrain: untouched.
  - The 2D view's `k_arc_segments` in `render/renderer.cpp` (a different constant of the same name): untouched.

## Current state

Read at `2e15e04`:

- `src/unbound/render/structure_mesh.hpp/.cpp` (`//src/unbound/render:structure_mesh`): `buildStructureMesh(map, arc_segments = k_arc_segments)` and `bendRevolutionSteps(bend, arc_segments = k_arc_segments)`; `k_arc_segments` 24 quads across an arc's sweep; frustum `n = max(3, arc_segments)` facets around; sphere `k_sphere_rings` (12) bands by `n` longitudes, the equator its one crease; a bend's section `max(2, arc_segments)` segments for a corner and `(max(2, arc_segments) + 1) / 2` for a bowl, "so a bowl from bowlEndsFor places its section points exactly where its arc's end rim has them for an even count".
- The only production caller: `structure_renderer.cpp:104`, `buildStructureMesh(map)`.
- `src/unbound/world/map_compile_lib.hpp`: `bowlEndsFor(arc, ...)` builds a bowl from its arc (`arc.sweep_start_rad == -arc.sweep_rad / 2`, `arc.sweep_rad <= pi`); a corner joined to an arc shares its cross-section fields (`radius_mm`, `sweep_start_rad`, `sweep_rad`, `arc_concave`, `thickness_mm`, as `unbound/structure/structure_primitive.hpp` states for a bend).
- Tests: `structure_mesh_test.cc` (60 calls) and `pipe_mesh_test.cc` (13) call the builders, several with `k_arc_segments` or a literal count.
- STATUS.md: the structures paragraph. ISSUE 26-11-03-26 (pipe rim highlight dashes) is touched, not closed.

Probe `generated/probe/structures-round-1/` (BASE `2e15e04`, sanity passed: one sphere at 24 segments has 528 triangles; no fixes). Over the 22 shipped maps, 8 have curved structures; 24 distinct shapes, radii 1.0 to 12.5 m, sweeps 90, 180, 270 and 360 degrees.

| | Today (24 per sweep) | Rule: turn <= 7.5 degrees, gap <= 10 mm |
|---|---|---|
| Worst turn per facet | 15 degrees (every full circle), 11.25 (270-degree pipes) | 7.5 degrees |
| Worst chord gap | 85.6 mm (tutorial), 68.4 (rabbit_hole), 51.3 (drop) | 9.9 mm |
| Curved triangles, all maps | 210,744 | about 251,000 (estimate, factor 1.19) |

Per map factor on all structure triangles under the rule (probe estimate): arx_novena_ta 1.12, carve_slope 1.71, drop 2.01, pipe_park 1.24, rabbit_hole 1.08, rolling_hills 1.31, skatepark 1.11, tutorial 1.13. The other candidates cost more (gap 5 mm: 1.94; turn 5 degrees and gap 5 mm: 2.28) or keep 10-degree turns (1.08).

The probe scaled a sphere linearly (its latitude bands fixed at 12). This plan also sizes the bands, which the probe did not measure; by the planner's arithmetic the 25 shipped spheres (18 of radius 1 m, 2 of 2.5 m, 1 of 3 m at 2,208 triangles each; 4 of 8 m at 3,968) add about 34,000 triangles to the estimate: about 285,000 in all, factor 1.35; `drop` (17 spheres) about 3.3 on that map.

## Design

One target, `structure_mesh`. No new dependency edge. Mesh built once per map load on the thread that builds it today. No config, wire or map-format change (the baked primitives are unchanged; only the drawn mesh differs).

The rule, for a shell of radius `R` (mm) swept over `S` (radians):

- `theta = min(k_structure_turn_rad, 2 acos(1 - k_structure_gap_mm / R))` when `R > k_structure_gap_mm`, else `k_structure_turn_rad`;
- `n = clamp(ceil(S / theta), 2, k_structure_max_segments)`, rounded up to an even number.

Where each kind takes `R` and `S`:

- Arc: `R` = the outer shell's radius (`radius_mm + max(0, thickness_mm)` for a concave ride, else `radius_mm`), `S = min(sweep_rad, 2 pi)`. Both shells use the one count.
- Corner (bend, `bend_radius_mm > 0`): the same `R` and `S` from its own fields, so a corner joined to an arc of the same cross-section has the same count and the join stays free of T-junctions.
- Bowl (bend, `bend_radius_mm == 0`): half the count of the arc it closes: `structureArcSegments(R, S_arc) / 2`, `S_arc` the sweep of the full mirrored section. The coder expresses `S_arc` from the bowl's own fields as `bowlEndsFor` sets them (read `map_compile_lib.cpp:1128`); the count is even, so the half is exact and the bowl's section points lie on its arc's end rim points.
- Frustum: `R = max(radius_mm, top_radius_mm)`, `S = 2 pi`; `n` facets around (at least 48 by the turn bound).
- Sphere: `R = radius_mm`, `S = 2 pi`, `n` rounded up to a multiple of 4; `n` longitudes and `n / 2` latitude bands (even, so the equator stays a band boundary and the one crease).
- `bendRevolutionSteps` keeps its formula with the section count above in place of `arc_segments`.

An explicit `arc_segments` argument overrides the rule for every primitive exactly as the parameter works today (`max(2, ...)`, `max(3, ...)` for a frustum, `(n + 1) / 2` for a bowl, `k_structure_fixed_sphere_rings` bands for a sphere).

Numbers (in `structure_mesh.hpp`, engineering, fixed by the probe's decision rule: the cheapest candidate with a worst gap of at most 10 mm and a worst turn of at most 7.5 degrees):

| Constant | Value |
|---|---|
| `k_structure_turn_rad` | `7.5 * pi / 180` (the suit builders' `high` turn, `render/mesh_quality.hpp`) |
| `k_structure_gap_mm` | 10.0 |
| `k_structure_max_segments` | 192 (no shipped shape reaches it: the largest, 12.5 m over 180 degrees, takes 40) |
| `k_structure_fixed_sphere_rings` | 12 (today's `k_sphere_rings`, renamed: used only with an explicit count) |

`k_arc_segments` and `k_sphere_rings` are removed from `structure_mesh.hpp`.

### Public API sketch

```cpp
/// \brief How many flat segments a structure's shell of radius `radius_mm` gets across a sweep of
///   `sweep_rad`.
/// \pre `radius_mm > 0`, `sweep_rad > 0`, both finite. Otherwise the result is 2.
/// \detail With `theta = min(k_structure_turn_rad, 2 acos(1 - k_structure_gap_mm / radius_mm))`
///   for `radius_mm > k_structure_gap_mm`, else `k_structure_turn_rad`: `clamp(ceil(sweep_rad /
///   theta), 2, k_structure_max_segments)` rounded up to an even number. So the result is even,
///   in `[2, k_structure_max_segments]`, never falls when `radius_mm` or `sweep_rad` grows, and
///   below the cap each segment turns at most `k_structure_turn_rad` and its chord lies at most
///   `k_structure_gap_mm` inside the arc. Pure.
[[nodiscard]] int structureArcSegments(double radius_mm, double sweep_rad);

/// \brief (as today) ... `arc_segments`: nullopt takes the section count buildStructureMesh gives
///   this bend by rule (below); a value is used as today's argument was.
[[nodiscard]] int bendRevolutionSteps(StructurePrimitive const& bend,
                                      std::optional<int> arc_segments = std::nullopt);

/// \brief (as today) ...
/// \detail (changed sentences) With `arc_segments == nullopt` every curved primitive takes its own
///   count: an arc and a corner `structureArcSegments(r_hi, min(sweep_rad, 2 pi))` across the
///   sweep, `r_hi` the outer shell's radius as `bendRevolutionSteps` defines it; a bowl half the
///   count of the arc whose end it closes (`bowlEndsFor`), so its section points are that arc's
///   end rim points; a frustum `structureArcSegments(max(radius_mm, top_radius_mm), 2 pi)` side
///   facets; a sphere `n = structureArcSegments(radius_mm, 2 pi)` rounded up to a multiple of 4
///   longitudes and `n / 2` latitude bands. Two primitives with equal cross-section fields
///   (`radius_mm`, `sweep_rad`, `arc_concave`, `thickness_mm`) get equal counts. With a value
///   every primitive uses that count as before (clamped to at least 2, 3 for a frustum; a bowl
///   `(n + 1) / 2`; a sphere `k_structure_fixed_sphere_rings` bands).
[[nodiscard]] StructureMesh buildStructureMesh(GameMap const& map,
                                               std::optional<int> arc_segments = std::nullopt);
```

Everything else in the two functions' Doxygen stays, with "k_sphere_rings x n faces" reworded to the band count above.

### Blast radius

`//src/unbound/render:structure_mesh`: 25 dependents. The signature change is source-compatible for callers passing an `int` or nothing. Expected size: 2 files (`structure_mesh.hpp/.cpp`), one module, about 50 coder turns.

### Derived data

- No baked map, hash or version: the mesh is built at load from unchanged primitives.
- Structure vertex and index counts per map rise as in "Current state"; `StructureRenderer`'s buffers are sized from the mesh (no fixed cap was found in `structure_renderer.cpp:104`'s call path; the coder confirms when touching it).
- `structure_mesh_test.cc` and `pipe_mesh_test.cc` name `k_arc_segments`; those lines no longer compile after step 2 until the tester rewrites them against the new contract (pass an explicit count where the test means a fixed count).
- STATUS.md's structures paragraph (orchestrator).

## Acceptance criteria

1. `structureArcSegments` meets its Doxygen for the classes of the test contract.
2. With no explicit count, on every shipped map (`//maps:all_fpsmaps`): every arc, corner and frustum side facet turns at most 7.5 degrees and every shell chord's midpoint lies at most 10 mm inside its true arc (plus float rounding); every sphere facet likewise in both directions.
3. On every shipped map every bowl's section points at its join coincide with its arc's end rim points, and every joined corner's with its arc's (no T-junction: each rim vertex of one is a rim vertex of the other within 0.01 mm).
4. With an explicit count `buildStructureMesh(map, n)` returns the mesh it returns today for that `n`, vertex for vertex, for `n` in `{8, 24}` on `pipe_park` and `tutorial`.
5. `k_arc_segments` and `k_sphere_rings` no longer exist in `structure_mesh.hpp`; `render/renderer.cpp`'s own constant is untouched.
6. The commit message states, per shipped map with curved structures, the structure triangle count before and after (from a local run), so the estimate above is replaced by a measurement.

Not established by the planner: the measured triangle counts (the probe estimated; spheres by arithmetic), frame time on the integrated GPU, how the finer facets look with the grid lines and crease outlines.

## Test contract

`structureArcSegments`:
- Classes: non-positive or non-finite radius or sweep (2); radius at or below the gap bound (turn bound alone); small radius where the turn bound rules; large radius where the gap bound rules; a sweep so large the cap applies; sweeps of a quarter, half and full circle.
- Assert: even, in range, monotone in both arguments, and below the cap the two bounds hold for the returned count (computed from the documented formula, one part in 10^6 inside).

`buildStructureMesh`:
- Rule mode, synthetic maps of one primitive per kind: facet turn and chord gap within the bounds; sphere band count half its longitudes and the equator still the only crease; equal cross-sections give equal counts (an arc and a corner; an arc and its `bowlEndsFor` bowl share rim points).
- Override mode: a given count reproduces the documented fixed-count shapes (existing assertions, with the count passed explicitly).
- Smoke: every shipped map builds in rule mode with one batch per structure covering every index.

`bendRevolutionSteps`: nullopt equals the value for the bend's rule count; an explicit count as today.

Do not test: 7.5, 10, 192 or 12 as literals, triangle totals, the probe's factors.

## Playtest steps

**P-REN-90** (`./play`, 720p): on `tutorial`, `drop`, `rabbit_hole` and `skatepark`, stand inside a full-circle pipe, beside a sphere and a cone, and at a pipe-to-bowl and pipe-to-corner join.
- Correct: curves read round with evenly narrow facets; grid lines and outlines continue across joins; standing on a pipe wall the feet meet the drawn surface.
- Wrong: cracks or sparkling at joins, grid lines stepping at a join, a sphere with a visible band pattern different above and below the equator.
- Speed: on the integrated GPU compare `render.world` in the profile panel on `skatepark` and `drop` between the merge commit and its parent; report, no bound set.

## Sequencing

1. `structure_mesh.hpp/.cpp`: constants and `structureArcSegments`. Builds alone; nothing uses it yet.
2. `structure_mesh.hpp/.cpp`: the optional parameter on both builders, the per-primitive counts, the sphere's bands, removal of `k_arc_segments` and `k_sphere_rings`, Doxygen. The two test files stop compiling at their `k_arc_segments` uses until the tester's pass (stated above); production code builds.

Parallel: disjoint from every other ready plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; the rule was recomputed against the probe's shapes (12.5 m over 180 degrees: 40 segments; a full circle up to 4.67 m radius: 48).
- [x] Current state cited from code read for this plan.
- [x] Probe result with path, BASE and passed sanity line; the sphere band cost is marked as arithmetic, not measured.
- [x] Playtest ID free after P-REN-89; issue ID exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (render only).
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
