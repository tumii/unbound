# PLAN-feature-mesh-budget: feature mesh cell scaled to the feature's size

Status: ready
Pair: low
Backlog source: none (developer request in the planning session; series `PLAN-RUNWAY-classic-extract.md`, piece CX-2a)
Concept sources: none (render cost)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A rock, cliff or crystal feature draws as a surface-nets mesh on a 150 mm cell today, whatever its size, so its triangle count grows with its surface area: Drydock's 217 converted rocks (the next plan, CX-2) would cost 52.5 M triangles and 563 s of mesh build at load.
Each feature gets its own cell, 150 mm for small features and coarser for large ones, so that no feature's mesh exceeds about 20,000 triangles and a map like Drydock loads in seconds.

## Scope

- In:
  1. `render/feature_mesh.hpp/.cpp`: a per-feature surface-nets cell `featureCellMm(map, feature)` = max(`k_feature_cell_mm`, sqrt(A_f / `k_feature_cell_budget`)), A_f the summed surface area of the blocks' `structureBounds` boxes; `k_feature_cell_budget = 20000`.
  2. Everything that depends on the cell follows the feature's cell: the grid and its margin, the seating test, the seat depth, and the vertex bound (`featureMeshBoundMm(cell)`, with `k_feature_mesh_bound_mm` kept as its value at 150 mm).
- Out (non-goals and follow-ups):
  - No change to relief, blend, edge rounding, lipschitz, the crystal prism, looks or colours.
  - No manifest key, map-format change or per-map override.
  - No parallel mesh build (the budget alone brings Drydock to 8.3 s, probe below).
  - The ta_drydock conversion (CX-2, `PLAN-ta-rock-features.md`), which needs this plan first.

## Current state

- `src/unbound/render/feature_mesh.hpp`: `k_feature_cell_mm = 150.0` (l.44), `k_feature_seat_depth_mm = 80.0` (l.42), `k_feature_mesh_bound_mm = relief + blend/4 + cell/2` = 162.5 mm (l.73) with four `static_assert`s (l.75-80, among them `k_feature_seat_depth_mm > k_feature_cell_mm / 2`); `appendFeatureMeshes(map, mesh)` (l.131) promises every rock/cliff vertex within `k_feature_mesh_bound_mm` of the collision surface.
- `src/unbound/render/feature_mesh.cpp`: `featureFrames` (l.81) seats a block when it is upright (cos >= 0.99) and its bottom lies at most `k_feature_cell_mm` above the feature's lowest `structureBounds` z (l.97); `drawnBlockDistance` (l.192) moves a seated block's bottom `k_feature_seat_depth_mm` down; `appendWeatheredSolid` (l.257) builds the grid from the blocks' bounds grown by 2 cell + relief + blend, cell `k_feature_cell_mm` (l.271-277), and calls `buildSurfaceNetsBand` (l.290). `appendFeatureMeshes` (l.383) is called once at map load by `StructureRenderer` (`structure_renderer.cpp` l.188).
- Tests: `feature_mesh_test.cc` (bound check l.356, grid margin l.398, seat depth l.628-670 with `k_feature_cell_mm`, `k_feature_seat_depth_mm`), `feature_mesh_smoke_test.cc` (every feature of `rock_garden` within `k_feature_mesh_bound_mm`, l.55).
- Maps with features today: `katabatic_ta` (3), `ubd_stalactite` (158), `ubd_stalactite_s` (120), `ubdev_rock_garden` (12).

### Probe results

- `probes/ta-rock-5/` (BASE `2a845db`): Drydock's 217 rock features (5409 tilted boxes) at 150 mm: 52,542,036 triangles, 563 s; about 44 triangles per m2 of block surface, i.e. triangles ≈ area / cell².
- `probes/ta-rock-6/` (BASE `2a845db`; sanity: Drydock feature 0 reproduces 1,922,456 triangles): shipped maps at 150 mm today: `katabatic_ta` 361,208 triangles / 860 ms; `ubd_stalactite` 3,065,580 / 7511 ms; `ubd_stalactite_s` 2,318,888 / 5691 ms; `ubdev_rock_garden` 320,268 / 663 ms. Drydock with c_f = max(150, sqrt(A_f / N)): N = 20000 gives 1,635,936 triangles and 8342 ms (cells 150..2800 mm); N = 8000 gives 795,872 and 3517 ms; leaving every shipped feature at 150 mm (N = 686,440) gives 24.7 M and 227 s. The plan takes N = 20000 (the probe's fixed rule: the largest candidate meeting <= 2 M triangles and <= 20 s).
- Shipped features whose cell grows at N = 20000 (28; area m2 → cell mm): `katabatic_ta` features 0, 1, 2 (2376 → 345, 1899 → 308, 654 → 181); `ubd_stalactite` 106/152 (10605 → 728), 107/153 (2521 → 355), 108/154 (2483 → 352), 109/155 cliff (10076 → 710), 110/156 cliff (15445 → 879), 111/157 (1797 → 300); `ubd_stalactite_s` 87/114 (11656 → 763), 88/115 (2521 → 355), 89/116 (2483 → 352), 90/117 cliff (7070 → 595), 91/118 cliff (10983 → 741), 92/119 (1499 → 274); `ubdev_rock_garden` 10 cliff (4896 → 495). Every other shipped feature keeps 150 mm.

## Design

### Numbers

| Name | Value | Source |
|---|---|---|
| `k_feature_cell_mm` | 150.0 (unchanged) | the finest cell, every small feature |
| `k_feature_cell_budget` | 20000.0 | probe ta-rock-6 (rule above) |
| seat depth at cell c | `k_feature_seat_depth_mm + (c - k_feature_cell_mm) / 2` = 80 + (c − 150)/2 | keeps "seat depth > c / 2" (it equals c/2 + 5) for every c >= 150 |
| vertex bound at cell c | `k_feature_relief_mm + k_feature_blend_mm / 4 + c / 2 + (c - k_feature_cell_mm) / 2` = c + 12.5 | today's budget at 150 mm; covers a vertex half a cell beyond a seated bottom (below) |

Why: a seated bottom is drawn `featureSeatDepthMm(c)` = c/2 + 5 below the collision bottom, and a surface-nets vertex may lie up to half a cell beyond the drawn surface, so the worst case under a seated bottom is c/2 + 5 + c/2 = c + 5. The bound c + 12.5 keeps 7.5 mm over it at every cell (`featureMeshBoundMm(c) >= featureSeatDepthMm(c) + c / 2`). The tester's 120 × 80 × 60 m case (cell 1469.7 mm) measured a vertex at 844.07 mm, 104 mm below the drawn bottom; its bound is 1482.2 mm.

Checks (recomputed): at c = 150 the seat depth is 80 and the bound 162.5, today's values. For every c >= 150: bound − seat depth = c + 12.5 − (c/2 + 5) = c/2 + 7.5 >= 82.5 > (25/64)·150 = 58.6 (the seat static_assert holds at every cell); relief + (25/64)·blend = 108.6 < 162.5 <= bound (the other two hold too). Values: c = 500 → bound 512.5, seat 255; c = 1469.7 → 1482.2, 739.85; c = 3000 → 3012.5, 1505.

A_f is the sum, over every block of the feature's run (all kinds, crystal capsules included), of 2(dx·dy + dy·dz + dx·dz), (dx, dy, dz) the extents of `structureBounds(block)`, in mm². It over-counts a tilted or overlapping block's drawn surface, so the mesh stays under the budget: triangles ≈ drawn area / c² <= A_f / c² = `k_feature_cell_budget` once c > 150.

### Changes (one module, `src/unbound/render/`)

- `feature_mesh.hpp`: add `k_feature_cell_budget`, `featureCellMm`, `featureSeatDepthMm`, `featureMeshBoundMm` (API below); `k_feature_mesh_bound_mm` becomes `featureMeshBoundMm(k_feature_cell_mm)` (same value; the three bound `static_assert`s stay and the seat one is restated for the function at `k_feature_cell_mm`); `appendFeatureMeshes`' Doxygen names the per-feature cell, seat depth and bound.
- `feature_mesh.cpp`: `appendFeatureMeshes` computes `cell = featureCellMm(map, feature)` once per feature and passes it to `featureFrames` (seating: bottom at most `cell` above the lowest point), to `drawnBlockDistance` through the frame or an argument (seat depth `featureSeatDepthMm(cell)`), and to `appendWeatheredSolid` (grid cell, margin 2·cell + relief + blend). No other use of `k_feature_cell_mm` remains in the build path.
- No new dependency: `structure_bounds` is already a dep of `:feature_mesh`.

### Public API sketch

```cpp
/// \brief The cell budget of a feature mesh: a feature whose blocks' bounds area A_f (mm²)
///   exceeds k_feature_cell_budget * k_feature_cell_mm² gets the cell sqrt(A_f /
///   k_feature_cell_budget), so its mesh has about k_feature_cell_budget triangles or fewer.
inline constexpr double k_feature_cell_budget = 20000.0;

/// \brief The surface-nets cell of `feature`'s mesh, in mm: max(k_feature_cell_mm,
///   sqrt(A_f / k_feature_cell_budget)), A_f the sum over the feature's run (every block, any
///   kind) of 2 (dx dy + dy dz + dx dz) with (dx, dy, dz) the extents of structureBounds(block).
/// \pre As featureCollisionDistanceMm (the run lies in map.structures and is not empty).
/// \detail Monotone: adding a block never lowers it. Equal to k_feature_cell_mm exactly when
///   A_f <= k_feature_cell_budget * k_feature_cell_mm². Pure, deterministic.
[[nodiscard]] double featureCellMm(GameMap const& map, MapFeature const& feature);

/// \brief How far below its collision bottom a seated block's drawn bottom face lies, for a
///   feature mesh of cell `cell_mm`: k_feature_seat_depth_mm + (cell_mm - k_feature_cell_mm) / 2.
/// \pre cell_mm >= k_feature_cell_mm.
/// \detail Always more than cell_mm / 2 (it is cell_mm / 2 + 5 mm), so the drawn bottom lies
///   under the ground line by more than half a cell at every cell.
[[nodiscard]] constexpr double featureSeatDepthMm(double cell_mm);

/// \brief How far a rock or cliff mesh vertex may lie from its collision surface for a feature
///   mesh of cell `cell_mm`: k_feature_relief_mm + k_feature_blend_mm / 4 + cell_mm / 2 +
///   (cell_mm - k_feature_cell_mm) / 2 (= cell_mm + 12.5 mm).
/// \pre cell_mm >= k_feature_cell_mm.
/// \detail k_feature_mesh_bound_mm == featureMeshBoundMm(k_feature_cell_mm) (162.5 mm). A budget,
///   as k_feature_mesh_bound_mm's Doxygen explains. Always at least featureSeatDepthMm(cell_mm) +
///   cell_mm / 2: a vertex may lie half a cell beyond a seated bottom drawn at the seat depth.
[[nodiscard]] constexpr double featureMeshBoundMm(double cell_mm);

/// \brief (as today, with these changes) ... the surface-nets mesh (buildSurfaceNetsBand, cell
///   featureCellMm(map, feature), lipschitz k_feature_field_lipschitz) ... each vertex with
///   |featureCollisionDistanceMm(v)| <= featureMeshBoundMm(featureCellMm(map, feature)) ... A box,
///   wedge or frustum is seated when ... its bottom face lies at most featureCellMm(map, feature)
///   above the lowest point of the feature's blocks ... drawn flat featureSeatDepthMm(cell) below
///   the collision bottom ... The grid is the box of the blocks' structureBounds grown by 2 cell +
///   k_feature_relief_mm + k_feature_blend_mm on every side. A feature with cell >
///   k_feature_cell_mm has at most 2 k_feature_cell_budget triangles.
void appendFeatureMeshes(GameMap const& map, StructureMesh* mesh);
```

### Blast radius

- `//src/unbound/render:feature_mesh`: 24 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/render:feature_mesh)' | wc -l`); direct ones `:structure_renderer`, `:backend_3d`, `:feature_mesh_test`, `:feature_mesh_smoke_test`. The header gains declarations only; no shared header outside `render/` changes.
- Size: 2 code files; tests 2 files (tester); about 30-50 coder turns.

### Derived data

- Shipped maps: no file changes; 28 features of `katabatic_ta`, `ubd_stalactite`, `ubd_stalactite_s` and `ubdev_rock_garden` draw at a coarser cell (listed under Probe results). Their collision is unchanged.
- GPU perf gate (`tools/bench/perf_gate.py check dev --render igpu|dgpu`, runs after a `src/unbound/render/` merge): the Drydock scenes are unaffected (no features yet); a scene with the stalactite would only get cheaper. A pass needs no re-record.
- Not touched: map format, kernel hash, snapshot version, sim.

## Acceptance criteria

1. `featureCellMm`, `featureSeatDepthMm`, `featureMeshBoundMm` and `k_feature_cell_budget` exist with the contracts above; `k_feature_mesh_bound_mm == featureMeshBoundMm(k_feature_cell_mm)`.
2. `feature_mesh.cpp` uses `k_feature_cell_mm` only inside `featureCellMm` and `featureSeatDepthMm`/`featureMeshBoundMm` (grep).
3. `feature_mesh_test` and `feature_mesh_smoke_test` pass with their bounds taken from `featureMeshBoundMm(featureCellMm(map, f))` and `featureSeatDepthMm(...)` where the tester rewrites them.
4. On every shipped map, every feature with `featureCellMm > k_feature_cell_mm` has at most 2 × `k_feature_cell_budget` triangles, and every rock/cliff vertex lies within `featureMeshBoundMm(featureCellMm(map, f))` of its collision surface (smoke test over `//maps:all`).
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `featureCellMm` (threshold A_f = 20000 × 150² mm² = 450 m²): an untilted cube of side 8.6 m (A_f 443.76 m²) → exactly `k_feature_cell_mm`; a cube of side 8.7 m (A_f 454.14 m²) → sqrt(4.5414e8 / 20000) = 150.69 mm, above `k_feature_cell_mm`; a cube of side 100 m (A_f = 6e10 mm²) → sqrt(3e6) = 1732.05 mm within 1e-6 relative; adding a block never lowers it; a tilted box gets the area of its `structureBounds` (larger than its own surface), so its cell is at least the untilted box's.
- `featureSeatDepthMm(150) == 80`, `featureMeshBoundMm(150) == 162.5`, `featureMeshBoundMm(500) == 512.5`, `featureMeshBoundMm(3000) == 3012.5` (within 1e-9); for c in {150, 151, 500, 3000}: `featureSeatDepthMm(c) > c / 2`, `featureMeshBoundMm(c) - featureSeatDepthMm(c) > (25/64) k_feature_blend_mm` and `featureMeshBoundMm(c) >= featureSeatDepthMm(c) + c / 2`. The large-rock case keeps its tolerance: every vertex within `featureMeshBoundMm(cell)`, no widening.
- `appendFeatureMeshes`: the existing cases keep their expectations with bound and seat depth taken from the feature's cell (their small shapes stay at 150 mm, so their numbers do not move); a new case with one large rock (a box 120 × 80 × 60 m standing on its lowest face, A_f = 43,200 m², cell sqrt(4.32e10 / 20000) = 1469.7 mm): triangle count <= 2 × `k_feature_cell_budget`, every vertex within `featureMeshBoundMm(cell)` of the collision surface, a seated bottom drawn `featureSeatDepthMm(cell)` below within half a cell.
- Smoke (extend `feature_mesh_smoke_test` or a sibling over `//maps:all`): acceptance criterion 4 on every shipped map with features.
- Do not test: exact triangle counts, timings, `k_feature_cell_budget`'s value, which shipped features change cell.

## Playtest steps

None. The look of the 28 coarser shipped features is judged by the art critic batch below; collision is unchanged.

Art critic (scene batch after Sequencing step 2; viewer `bazel-bin/tools/scene_viewer/scene_viewer`, output `generated/sv/feature-mesh-budget/`, 1280x720, `--camera free --camera-frame world --at 100`):
- `ubd_stalactite` (`--spawn-xy -380000,-425000`): `cliff_west` `--camera-at -86000,-330000,200000 --look-at -86000,-405000,190000`; `cliff_west_side` `-130000,-350000,212000` → `-80000,-383000,200000`; `cliff_east` `330000,-220000,195000` → `400000,-220000,190000`; `cliff_e_along` `384000,-270000,212000` → `385000,-220000,203000` (cameras of `generated/sv/stalactite-rugged-walls`).
- `katabatic_ta`: `t1_a` `-246000,-400000,40000` → `-246000,-450500,15000`; `t2_b` `40000,236500,40000` → `91000,236500,15000` (cameras of `generated/sv/mapfixes-katabatic-ta-3`, the rock heaps).
- Judge: the cliffs and rocks read as weathered stone with straight bedding where the blocks are flat; no hole, crack or floating sliver; rock tops meet the ground without a visible gap; edges rounded rather than stair-stepped.

## Sequencing

1. `feature_mesh.hpp`: `k_feature_cell_budget`, `featureCellMm`, `featureSeatDepthMm`, `featureMeshBoundMm`; `k_feature_mesh_bound_mm` defined through `featureMeshBoundMm`; Doxygen of `appendFeatureMeshes`. `feature_mesh.cpp`: `featureCellMm`. Builds; behaviour unchanged.
2. `feature_mesh.cpp`: thread the feature's cell through `featureFrames`, `drawnBlockDistance` and `appendWeatheredSolid`. Existing tests stay green except where they use the constants for a feature whose cell grows (`rock_garden` feature 10 in the smoke test): the tester rewrites those.

Parallel with `PLAN-classic-rooms-t12` (disjoint files). `PLAN-ta-rock-features` waits for this plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Premises carry a probe result (ta-rock-5, ta-rock-6, BASE `2a845db`) with a passed sanity line; derived data is listed.
- [x] Playtest steps: none needed; the art critic batch covers the look.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: no sim code touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
