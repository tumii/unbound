# PLAN-bend-arc-length-steps: a bend's revolution step comes from its arc length

Status: ready
Pair: low (one pure function and one call site in one render file pair, plus a scene script; the formula and every number are written below; no sim, wire, map or threading change)
Backlog source: docs/backlog/open-decisions-review.md, line 20: "[26-10-11-12](../issues/low-26-10-11-12-bend-faceting.md): Decide: corners and bowls look faceted at the 15° step". Developer verdict (planning session): "arc length", the issue's second option, "a step from arc length (outer radius x step under the cross-section's chord)". Recorded in docs/plans/PLAN-runway.md, plan E.
Concept sources: none. Mesh tessellation is a render detail with no `guidance/` row, and no deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Pipe corners and bowls stop looking faceted.
- Today every bend revolves in steps of at most 15°. On `pipe_park`'s U corner (centreline radius 30 m, pipe radius 6 m plus a 0.3 m wall), that makes flat bands about 9.5 m wide on the outer wall, with kinked rims every 15°. The cross-section across the pipe is cut into pieces of about 0.8 m.
- After this plan, a bend takes as many steps as it needs, so each step's run along the outer wall is no longer than one cross-section piece. The facets come out about square, and the corners read as smooth as the straights.

## Scope

- In:
  - `bendRevolutionSteps` and `k_bend_max_steps` in `render/structure_mesh.hpp`;
  - `addBend` using it;
  - the Doxygen of `k_bend_step_rad` and `buildStructureMesh`;
  - a scene script for the art critic;
  - closing issue 26-10-11-12.
- Out:
  - The cross-section's own segment count (`k_arc_segments`, `k_arc_edge_segments`).
  - Arcs, frustums and spheres.
  - The map editor's drawing.
  - Collision. It uses the analytic primitives, not this mesh.
  - Issue 26-10-11-11, the pipe join leftovers linked in `addBend`.

## Current state

- `src/unbound/render/structure_mesh.hpp` (`//src/unbound/render:structure_mesh`):
  - `k_arc_segments = 24`;
  - `k_arc_edge_segments = 6`;
  - `inline constexpr double k_bend_step_rad = std::numbers::pi / 12.0;`, documented "A bend's revolution is split into equal steps of at most this angle (radians), at least two", carrying `/// \todo ISSUE 26-10-11-12 …` on line 50.
  - `buildStructureMesh(map, arc_segments = k_arc_segments)`'s Doxygen says a bend revolves "over [0, bend_rad] in max(2, ceil(bend_rad / k_bend_step_rad)) equal steps".
- `src/unbound/render/structure_mesh.cpp` `addBend(mesh, b, segments)` (~line 876):
  - `arc_segs = max(2, segments)`;
  - `segs = b.bend_radius_mm > 0 ? arc_segs : (arc_segs + 1) / 2` (a corner, or a bowl);
  - `steps = max(2, ceil(b.bend_rad / k_bend_step_rad))`;
  - `r_lo` is `b.arc_concave ? b.radius_mm : max(0, b.radius_mm - thickness)`;
  - `r_hi` is `b.arc_concave ? b.radius_mm + thickness : b.radius_mm`, with `thickness = max(0, b.thickness_mm)`;
  - every shell, cut and lip profile is revolved with the same `steps` (`revolveBendProfile`).
  - `bendShellProfile(b, radius, segs, …)` places `segs + 1` points at equal angles `b.sweep_rad / segs` on a circle of `radius`, so every shell segment's chord is `2 * radius * sin(b.sweep_rad / (2 * segs))`.
  - A section point at `s` along u(phi) sits `b.bend_radius_mm + s` from the bend axis, with `|s| <= r_hi` on the shells.
- The step count changes nothing at the joins: a bend's end profile at phi = 0 or bend_rad is the same for any count.
- Maps with bends (`maps/*_source/*.json`), each a 180° section of radius 6 m and a 0.3 m wall unless noted:

  | Map | Bend | Steps now | Steps after |
  |---|---|---|---|
  | `pipe_park` | L corner, R 20 m, 90° | 6 | 51 |
  | `pipe_park` | U corner, R 30 m, 180° | 12 | 139 |
  | `pipe_park` | two bowls from `bowl_ends` | 12 | 25 |
  | `skatepark` | two U corners, R 40 m, 180° | 12 | 177 |
  | `skatepark` | four corners, R 20 m, 90° | 6 | 51 |
  | `tutorial` | two corners, R 3 m, 90°, section radius 2 m | 6 | 28 |

  Every section here is concave (the parse default `"concave": true`), so r_hi = radius + 0.3 m. A bowl from `bowlEndsFor` has `sweep_rad` = the arc's / 2 = 90° over 12 segments, so c is the same 0.824 m as on a corner.

- Tests: `src/unbound/render/pipe_mesh_test.cc` (surface, normals, joins) and `structure_mesh_test.cc` pin no step count (searched for `k_bend_step_rad`, `ceil` and `steps`).
- No scene shoots a `pipe_park` corner or bowl. `rubber_a_patch.sh` uses `--map pipe_park`, and `ski_board_d_half_pipe.sh` shows the free world camera flags (`--camera free --camera-frame world --camera-at x,y,z --look-at x,y,z --size 1280x720`).
- `pipe_park` geometry (`maps/pipe_park_source/gen_pipe_park.py`, `pipe_park.json`):
  - floor z = 0;
  - every level pipe's axis at z = 6.3 m;
  - the U corner's bend centre at (-20000, 10000, 6300) mm, yaw 0, so its outer rim at phi = 90° is at (-20000, 46300, 6300);
  - the bowl straight's arc centre at (75000, 0, 6300), yaw 0, length 60 m, with bowls at y = ±30000.

## Design

- Rule: steps = the smallest count with both of these, but at least 2 and at most `k_bend_max_steps`:
  - a step angle of at most `k_bend_step_rad`, kept as the coarsest step for small bends;
  - an outer arc length per step, `R * bend_rad / steps`, of at most the shell chord `c`.

  R is `bend_radius_mm + r_hi`. That bounds every shell point's distance from the bend axis, so it may over-count by a step, never under-count. c is the chord of the outer shell segment, `2 * r_hi * sin(sweep_rad / (2 * segs))`, with `segs` as `addBend` already computes it for a corner or a bowl. Both are closed forms, so the tester can compute them from the primitive.
- `k_bend_max_steps = 256`. Engineering bound, so a malformed or enormous bend cannot explode the mesh. The largest bend in the shipped maps needs 177 (skatepark's U corners).
- Mesh size: a revolved step adds one quad per profile segment, about 60 for a 0.3 m-wall halfpipe with lips. At 139 steps the U corner is about 8 300 quads, about 33 000 vertices of 52 bytes (1.7 MB), uploaded once at map load. Skatepark's six bends together come to about 33 000 quads. The renderer's index type is `uint32`, and the outline pass reads no bend face (bends contribute no `StructurePlanarFace`), so nothing grows quadratically.
- The bowl's centre-line ring kink in the issue comes from interpolating the bowl's nonlinear grid coordinate across wide facets. It shrinks with the facet width. If the art critic still sees it after this plan, the orchestrator files it as its own issue. This plan does not change the bowl grid formula.

### Public API sketch

`src/unbound/render/structure_mesh.hpp`:

```cpp
/// \brief A bend's revolution is split into equal steps of at most this angle (radians): the
///   coarsest step, used where the arc-length rule of bendRevolutionSteps asks for fewer.
inline constexpr double k_bend_step_rad = std::numbers::pi / 12.0;

/// \brief The most steps a bend's revolution is split into, whatever its size.
inline constexpr int k_bend_max_steps = 256;

/// \brief How many equal steps buildStructureMesh revolves `bend` over [0, bend_rad] in.
/// \pre `bend.kind == StructureKind::k_bend`, `bend.sweep_rad > 0`, `bend.bend_rad > 0`,
///   `bend.radius_mm > 0`, `bend.bend_radius_mm >= 0`.
/// \detail With thickness = max(0, thickness_mm), r_hi = (arc_concave ? radius_mm + thickness :
///   radius_mm), segs = max(2, arc_segments) for a corner (bend_radius_mm > 0) and
///   (max(2, arc_segments) + 1) / 2 for a bowl (bend_radius_mm == 0), the outer shell's segment
///   chord c = 2 * r_hi * sin(sweep_rad / (2 * segs)) and the outer reach R = bend_radius_mm +
///   r_hi, the result is
///   min(k_bend_max_steps, max(2, ceil(bend_rad / k_bend_step_rad), ceil(bend_rad * R / c))):
///   the fewest steps whose angle is at most k_bend_step_rad and whose outer arc length
///   R * bend_rad / steps is at most c, so a facet on the outer wall is no longer along the bend
///   than across it -- unless that needs more than k_bend_max_steps. Pure.
[[nodiscard]] int bendRevolutionSteps(StructurePrimitive const& bend,
                                      int arc_segments = k_arc_segments);
```

`StructureKind::k_bend` is the enumerator in `unbound/structure/structure_primitive.hpp`, which `structure_mesh.hpp` already reaches through `map_data.hpp`.

`buildStructureMesh` Doxygen: replace "over [0, bend_rad] in max(2, ceil(bend_rad / k_bend_step_rad)) equal steps" with "over [0, bend_rad] in bendRevolutionSteps(bend, arc_segments) equal steps".

`structure_mesh.cpp`:
- `addBend` sets `int const steps = bendRevolutionSteps(b, segments);`.
- Its Doxygen "revolved in max(2, ceil(bend_rad / k_bend_step_rad)) steps" becomes "revolved in bendRevolutionSteps(b, segments) steps".
- `bendRevolutionSteps` computes `segs` and `r_hi` with the same expressions `addBend` uses, so the two cannot drift.

Scene `tools/scene_viewer/scenes/bend_a_facets.sh` (new; header comment in the style of `ski_board_d_half_pipe.sh`, saying what correct and wrong look like):
- `--map pipe_park`, `--size 1280x720`, `--camera free --camera-frame world`, one `--at` frame.
- The suit spawned out of every frame, e.g. `--spawn-xy 0,-90000,300`.
- One `scene_viewer` invocation per camera, each writing to `"$out/<name>"`:
  - `u_outer_10`, `u_outer_20`, `u_outer_40`: `--camera-at -20000,<46300 - d>,8000 --look-at -20000,46300,6300` for d = 10000, 20000 and 40000. That shows the U corner's outer wall and rim at 10, 20 and 40 m.
  - `bowl_behind_10`, `bowl_behind_20`, `bowl_behind_40`: `--camera-at 75000,<30000 + d>,9000 --look-at 75000,30000,3000` for the same d. That shows the north bowl from above and behind, the grazing view of the issue.
- Out dir default: `/tmp/unbound_sv/bend_a_facets`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/render/structure_mesh.hpp` | `//src/unbound/render:structure_mesh` | 18 (render backend and its tests, `app:main`, `app:model_shot`, `app:offscreen_renderer`, the scene viewer, three `world` mesh tests, the Windows dist) |

Size: 2 production files plus one scene script, one module, about 30 coder turns.

### Derived data

None. Maps store primitives, not meshes, so no map rebake is needed. No kernel hash, wire, replay or layout change. Mesh vertex counts per bend grow as tabled above.

## Acceptance criteria

1. Every bend's step count equals `bendRevolutionSteps` of it, and the counts for the shipped maps are as tabled.
2. The `bend_a_facets.sh` shots at 1280x720 (10, 20 and 40 m) show the U corner's outer wall and rim, and the bowl's outside, without visible flat bands or kinked rims.
   - Art critic, compared against the same script run before the change.
   - Remaining faint shading steps at 10 m are accepted only if they are no larger than the straights' cross-section facets.
3. Joins stay closed: the existing `pipe_mesh_test` join and surface tests pass unchanged.
4. `rg -n 'ISSUE 26-10-11-12'` is empty and the issue file is deleted.
5. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`bendRevolutionSteps` (new tests in `structure_mesh_test.cc` or `pipe_mesh_test.cc`), with bends built in the test:
- Arc-length regime: a corner with a large bend radius against its section. The result r satisfies `R * bend_rad / r <= c`, and `R * bend_rad / (r - 1) > c`, with R and c computed from the Doxygen formulas.
- Angle regime: a small bend whose arc-length count is below `ceil(bend_rad / k_bend_step_rad)` (e.g. `arc_segments` 2, a large section, a tiny bend radius). The result is that ceil.
- Floor: a tiny `bend_rad` gives 2.
- Cap: a bend needing more than `k_bend_max_steps` gives `k_bend_max_steps`.
- Bowl vs corner: the same section with `bend_radius_mm` 0 uses the bowl's halved segment count. Check it against the formula with `(max(2, n) + 1) / 2`.
- Wall: a concave section with a wall uses `radius_mm + thickness_mm` as r_hi; a zero wall uses `radius_mm`. A negative `thickness_mm` counts as 0.
- Monotonic: a larger `bend_radius_mm`, same section, never gives fewer steps.

`buildStructureMesh` (relation, not counts):
- Two bends that differ only in `bend_radius_mm`, with both ends joined, so that every emitted face is revolved. Each built alone has `batches[0].index_count / bendRevolutionSteps(bend)` equal for the two.

Do not test: `k_bend_max_steps`'s or `k_bend_step_rad`'s values, vertex counts of the shipped maps, pixels.

## Playtest steps

- `bazel build //tools/scene_viewer`, then run `tools/scene_viewer/scenes/bend_a_facets.sh` on `main` before the change and on the branch after it, and compare the six shots in pairs. Correct: the U's outer wall and rim curve smoothly at 10, 20 and 40 m, and the bowl's outside shows no stair-steps near its lowest point. Wrong: bands of about 9.5 m on the U, rim kinks, a gap or crack at a join.
- `./play` local, server `map_path maps/pipe_park.fpsmap` (after `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`), 1280x720 and 1920x1080: ski through the U corner and the L corner, then look at the bowls from their rims. No frame-rate drop compared with the straights (the HUD frame time, if shown, stays within 1 ms of the straight's), and no faceting visible while riding.
- `skatepark`: ride one 40 m U corner; same checks.

## Sequencing

1. `bend_a_facets.sh` (new scene script). Shoot it once on this commit for the "before" shots, and keep them in the coder's report directory for the art critic. Commit.
2. `structure_mesh.hpp`/`.cpp`: `k_bend_max_steps` and `bendRevolutionSteps`. `addBend` uses it, and the three Doxygen passages are updated. Remove the `\todo ISSUE 26-10-11-12` line and delete `docs/issues/low-26-10-11-12-bend-faceting.md`. Builds alone. Commit.

Disjoint from every other ready plan: no other plan edits `structure_mesh.*` or the scene scripts it adds.

## Out of scope / follow-ups

- If the bowl's centre-line ring kink survives the finer step, it gets an issue of its own (the bowl grid's interpolation; orchestrator).
- The map editor's own drawing of bends, if it shows the same faceting.

## Open questions

(none)

## Ready checklist (planner)

- [x] The new function has `\brief`, `\pre`, and `\detail` with the full formula; the changed Doxygen passages are given.
- [x] Numbers sourced: the arc-length rule (developer's choice, the issue's wording); `k_bend_max_steps` engineering, above the largest shipped need (177); step counts computed from the map JSON.
- [x] Every "Current state" claim cited from code (`addBend`, `bendShellProfile`, `revolveBendProfile`, the header constants and Doxygen) and from the map sources.
- [x] No new dependency edge.
- [x] Blast radius counted (18).
- [x] Simulation invariants untouched (render only; collision uses the analytic shapes).
- [x] Acceptance criteria and test contract cover every "In" line; the visual criterion names its shots and distances.
- [x] Open questions empty.
