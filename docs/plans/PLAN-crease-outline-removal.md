# PLAN-crease-outline-removal: delete the CPU crease-edge outline machinery

Status: ready
Pair: low
Backlog source: docs/backlog/improve-outlines.md (follow-up of `PLAN-screen-space-outlines`)
Concept sources: none (render only; no `guidance/` row covers outlines).
Depends on: `PLAN-screen-space-outlines` merged. After it, nothing reads `StructureVertex::edge_mm`: no shader or pipeline attribute uses it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Once structure outlines come from the screen-space edge test (`render/structure_outline.hpp`), the per-face crease-edge data and its coplanar suppression are dead code. They are still built at every map load, and the suppression is the only all-pairs loop in `buildStructureMesh`. Deleting them shrinks the structure vertex from 64 to 48 bytes, removes about a thousand lines of code and tests, and removes the quadratic step that makes `ta_drydock` take 201 s to build its structure mesh (0.075 s without it, probe `crease-removal-1`).

## Scope

- In:
  - Remove `StructureVertex::edge_mm` and everything that computes or documents it, in `structure_mesh`, `feature_mesh` and `styled_region_wall_mesh`.
  - Remove `creaseContinues`, `StructurePlanarFace`, the suppression pass and its constants.
  - Remove `:structure_mesh`'s now-unused dep on `//src/unbound/world:structure_contains`.
  - Delete or strip the tests whose subject is crease edges (listed below).
  - Close ISSUE 26-11-10-17 and 26-11-24-21, and item (c) of ISSUE 26-10-11-09. Close ISSUE 26-11-24-09 and move `structure_mesh_test` back to the unit stage.
- Out:
  - Any behaviour change: geometry, normals, `smooth_normal`, `local_position`, batches and index order stay exactly as they are.
  - Any change to `structure_outline`, `structure_renderer` beyond what the layout change forces (none expected: attributes use `offsetof`), or the shaders.

## Current state (after PLAN-screen-space-outlines)

- `src/unbound/render/structure_mesh.hpp`:
  - `k_no_edge_mm` (line 81) and `k_outline_coplanar_normal_tol`, `k_outline_coplanar_plane_tol_mm`, `k_outline_touch_tolerance_mm`, `k_outline_edge_inset_mm` (lines 83-97);
  - `StructureVertex {position, normal, local_position, edge_mm, smooth_normal}`, 64 bytes;
  - `StructurePlanarFace` (line 147) and `creaseContinues` (line 166);
  - `buildStructureMesh`'s `\detail`, which documents crease edges per primitive and the downgrade pass (the sentences with "crease", "edge_mm", "StructurePlanarFace", "suppression");
  - the file comment, which mentions the per-face crease-edge distance (line 19).
- `src/unbound/render/structure_mesh.cpp`:
  - `distToLine`, `quadEdgeMm`, `triEdgeMm` (lines 43-89), and `makeVertex`'s `edge_mm` parameter;
  - the `crease` `std::array<bool, N>` parameter of `addQuad`/`addTri`/`addLocalQuad`/`addLocalTri`/`addArcLocalQuad`/`addFacetedQuad`/`addFacetedTri` and every call site that passes one (12 arrays);
  - `FaceEdgeSlots`, `collectPlanarQuadFace`, `collectPlanarTriFace`, the `structure_index`/`faces`/`slots` parameters threaded through `addBox`, `addWedge`, `addArcEndCap`, `addArc` and `addFrustum`;
  - `toVec3d`, `pointOnFacePlaneAndInside`, `insideAnySolid`, `sampleCoveredByAnyOtherFace`, `suppressContinuedCreases`, `creaseContinues` (lines 514-591);
  - the `planar_faces`/`planar_face_slots` vectors and the `suppressContinuedCreases` call at the end of `buildStructureMesh` (lines 1085-1172);
  - `#include "src/unbound/world/structure_contains.hpp"`, used only by `insideAnySolid`.
- `src/unbound/render/feature_mesh.cpp:293,313` writes `{k_no_edge_mm x4}`, and `feature_mesh.hpp:136` documents it.
- `src/unbound/render/styled_region_wall_mesh.cpp`: `distanceToLine` (line 22) feeds `v.edge_mm` at lines 75 and 91. `// ISSUE 26-11-10-17` sits at line 82. The header's "edge distances" bullet (lines 18-26) documents it.
- Issues:
  - `nit-26-11-10-17-styled-void-span-cap-creases.md`: void z-span caps would crease along every edge 1-2. There are no creases any more.
  - `nit-26-11-24-21-capsule-crease-test-misses-seams.md`: the capsule crease test, which is deleted here.
  - `low-26-10-11-09-box-cuts-leftovers.md` (c): an arc end cap checked against its own arc in `creaseContinues`.
  - `low-26-11-24-09-structure-mesh-superlinear-on-large-maps.md`: `buildStructureMesh` grows worse than linearly, so `structure_mesh_test` sits in the smoke stage (`tags = ["manual", "smoke"]`, `timeout = "long"`, listed in the root `BUILD.bazel` `//:smoke` suite, line 35).
- Probe `crease-removal-1` (`generated/probe/crease-removal-1/`, BASE `2030ed79`) timed `buildStructureMesh` per shipped map with and without the final `suppressContinuedCreases` call.
  - With it: ta_drydock (24312 structures) 201.4 s, ta_katabatic (1935) 0.97 s, arx_novena_ta (1669) 1.12 s.
  - Without it: ta_drydock 0.075 s, ta_arx_novena (5840) 0.011 s, and the sum over all 37 shipped maps 0.151 s.
  - Vertex counts are identical either way. So the suppression is the whole quadratic step.
  - Sanity: ta_drydock and ta_katabatic reproduce the issue's 145.8 s and 0.67 s within the issue's "loaded machine" spread. The issue's "arx_novena_ta 5840 structures" is in fact `ta_arx_novena`.

## Design

- `StructureVertex` becomes `{position, normal, local_position, smooth_normal}`, with `static_assert(sizeof(StructureVertex) == 48)`. Its Doxygen drops the `edge_mm` sentence and keeps the `smooth_normal` contract word for word. `structure_renderer.cpp`'s vertex attributes use `offsetof(StructureVertex, ...)` and pitch `sizeof`, so they follow without edits; the coder confirms with `grep -n edge_mm src/unbound/render/structure_renderer.cpp`, which must be empty.
- All helpers named in "Current state" are deleted, not stubbed. `addQuad`/`addTri` and their wrappers lose the `crease` parameter. The builders lose the `structure_index`/`faces`/`slots` parameters that only fed the face collection. Winding swaps keep moving the whole vertex.
- `buildStructureMesh`'s `\detail` keeps every geometry, normal, grid and batch sentence. It loses the crease and suppression sentences and the "(it still counts as a solid for crease suppression, and it contributes no StructurePlanarFace)" clause on feature blocks. No new behaviour is documented.
- `feature_mesh`: the aggregate inits lose the edge member, and `feature_mesh.hpp`'s sentence becomes "Every appended vertex's `local_position` is its world position and its `smooth_normal` its `normal`."
- `styled_region_wall_mesh`: delete `distanceToLine`, the two `v.edge_mm = ...` statements, the ISSUE 26-11-10-17 line and the header's "edge distances" bullet.
- BUILD: `:structure_mesh` drops `//src/unbound/world:structure_contains` (the tests keep their own deps). `structure_mesh_test` loses `timeout = "long"` and its `manual`/`smoke` tags, and its line leaves the root `BUILD.bazel` `//:smoke` suite. Building every shipped map now takes 0.15 s in total, and the probe test spent about 1.2 s outside its timed suppression runs, map loads included, so the default timeout is ample.
- No new dependency edge. No config, wire, map or shader change. No `.spv` change.

### Public API sketch

Removed declarations: `k_no_edge_mm`, `k_outline_coplanar_normal_tol`, `k_outline_coplanar_plane_tol_mm`, `k_outline_touch_tolerance_mm`, `k_outline_edge_inset_mm`, `StructurePlanarFace` and `creaseContinues`. Changed:

```cpp
/// \brief One structure mesh vertex: world position (mm), flat face normal, a structure-local grid
///   coordinate (mm) and a smooth normal.
/// \detail (the existing `local_position` paragraph, unchanged) (the `smooth_normal` contract from
///   PLAN-screen-space-outlines, unchanged)
struct StructureVertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 3> local_position{};
    std::array<float, 3> smooth_normal{};
};
static_assert(sizeof(StructureVertex) == 48);
```

`buildStructureMesh`, `appendFeatureMeshes` and `buildStyledRegionWallMesh` keep their signatures; only their Doxygen loses the crease text as described.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `structure_mesh.hpp` | `//src/unbound/render:structure_mesh` | 31 |
| `feature_mesh.hpp` (comment only) | `:feature_mesh` | 19 |
| `styled_region_wall_mesh.hpp` (comment only) | `:styled_region_wall_mesh` | 21 |

The header removal and the test edits must land in one commit, because the tests reference the removed names. No header that most of the tree includes is touched. Size: 6 source files, `src/unbound/render/BUILD.bazel` and the root `BUILD.bazel` (one line of the smoke suite), 8 test files, 4 issue files; one module (`render`, plus one test in `world`); roughly 60-80 coder turns, mostly deletion.

### Derived data

None. The mesh geometry, `.fpsmap` files, shaders, snapshot and kernel hash are unchanged; the vertex layout is built at load. `docs/status/presentation.md` already describes screen-space outlines after the previous plan (orchestrator: check that no "crease" wording is left there).

## Acceptance criteria

- `grep -rn 'edge_mm\|k_no_edge_mm\|creaseContinues\|StructurePlanarFace\|FaceEdgeSlots\|suppressContinuedCreases\|k_outline_coplanar\|k_outline_touch_tolerance\|k_outline_edge_inset' src tools` prints nothing.
- `structure_mesh.hpp` has `static_assert(sizeof(StructureVertex) == 48)`, and `StructureVertex` has exactly the four members above.
- `buildStructureMesh`'s output is unchanged in positions, normals, smooth normals, local positions, indices and batches. The kept geometry tests (`BuildingTheSameMapTwiceIsBitIdentical`, the shell, ring, cap, lip, bend, tilt and capsule shape tests) pass unmodified apart from the stripped edge assertions.
- `:structure_mesh` has no `structure_contains` dep, and `python3 scripts/unused_deps.py --check` exits 0.
- ISSUE 26-11-10-17 and 26-11-24-21 are deleted with their code links. Item (c) is removed from ISSUE 26-10-11-09, and `creaseContinues` from its "Where". ISSUE 26-11-24-09 is deleted with its code links.
- `//src/unbound/render:structure_mesh_test` has no `manual`/`smoke` tag and no `timeout`, is absent from `//:smoke`, and passes under `bazel test //...`.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` all exit 0.

## Test contract

- Tests to delete (whole test, plus helpers left unused). Their subject, crease edges and their suppression, no longer exists:
  - `structure_mesh_test.cc`: `StructureMeshTest.BoxEdgeDistancesMatchTheFacesOwnTwoSideLengths`, `WedgeTriangleFourthComponentIsNoEdgeAndNoOtherIs`, `OpenArcSweepEndAndSeamCreaseMaskPerSegment`, `ClosedRingHasNoFiniteSeamComponents`, every `CreaseContinues*` (9), `GapAboveTouchToleranceSuppressesNothing`, `GapAtOrBelowTouchToleranceSuppressesLikeTouching`, `TouchingBoxesSuppressSharedTopAndSideSeamsOnly`, `BoxOnDeckKeepsAllFourBottomEdgesFinite`, `TwoAlignedWedgesFormingOneRampSuppressTheJoint`; `StructureMeshRevolutionTest.FrustumCreasesAreOnlyItsRims`, `SphereCreaseIsOnlyItsEquator`; `StructureMeshTaperedBoxTest.CoplanarSlopedFacesSuppressTheSharedEdge`; all five `StructureMeshFrustumJoinTest.*`;
  - `structure_mesh_capsule_test.cc`: `OnlyTheRimEdgesCrease` and `finiteSlots`;
  - `region_wall_mesh_test.cc`: `StyledRegionWallMeshTest.CapBoundaryIsACreaseAndFanSpokesAreNot` and `WallRimsAreCreasesAndVerticalSeamsAreNot`;
  - `world/box_cuts_mesh_test.cc`: `CutHostMeshTest.NoOutlineLiesOnASeamBetweenPieces`, `TheHostsSilhouetteAndTheTunnelsRimsAndInsideEdgesKeepTheirOutline` and their crease-edge helper; `EveryPieceVertexIsGriddedInTheHostsFrame` stays.
- Tests to strip (remove only the `edge_mm`/`k_no_edge_mm` assertions; keep every other assertion; drop the crease clause from the name):
  - `structure_mesh_test.cc`: `DifferentStyleStructuresStillSuppressTheSeamAndBatchSeparately` → `DifferentStyleStructuresBatchSeparately`; `StructureMeshRuleTest.SphereHasHalfAsManyBandsAsLongitudesAndOnlyItsEquatorCreases` → `SphereHasHalfAsManyBandsAsLongitudes`; and any other test in the file that compares or reads `edge_mm` (`BuildingTheSameMapTwiceIsBitIdentical` keeps comparing every remaining member);
  - `structure_mesh_tilt_test.cc` `IsTheUntiltedTwinPlacedByTheFrame` (its `edge_mm` comparison block);
  - `pipe_mesh_test.cc`: `AJoinedArcEndHasNoEndRingAndNoRimCrease` → `AJoinedArcEndHasNoEndRing`, `AJoinedBendEndHasNoEndCrossSectionAndNoRimCrease` → `AJoinedBendEndHasNoEndCrossSection`, `AJoinedBowlHasNoEndCrossSectionAndNoRimCreaseAtItsJoinPlane` → `AJoinedBowlHasNoEndCrossSectionAtItsJoinPlane`; delete `hasCreaseOnPlane` and its uses; strip `BendMesh.EveryFaceNormalPointsOutOfTheSolid` if it reads `edge_mm`;
  - `feature_mesh_test.cc`: the `edge_mm` loops and comparisons in `ACapsuleCrystalIsAFacetedPrismInsideItsCapsule`, `IsDeterministic` and `FeatureBlocksEmitNoGeometryAndLeaveTheStructureAlone`. `IsDeterministic` compares `smooth_normal` where it compared `edge_mm`.
- The coder lists every deleted and renamed test under "Tests I rewrote or deleted". The tester audits that list against the headers and adds nothing new: the removed behaviour has no successor in this module, and `smooth_normal` and the outline rule are covered by PLAN-screen-space-outlines.
- `StructureMeshShippedMapsTest.EveryShippedMapBuildsInRuleModeWithOneBatchPerStructure` stays as it is and now runs in the unit stage. No timing assertion is added.
- Do not test: the vertex size beyond the header's `static_assert`, or build timings as exact numbers.

## Playtest steps

None. The plan changes no pixels; P-REN-134 from the previous plan still applies unchanged.

## Sequencing

1. One commit, which must build and pass on its own: remove the declarations from `structure_mesh.hpp` and the code from `structure_mesh.cpp`; update `feature_mesh.{hpp,cpp}`, `styled_region_wall_mesh.{hpp,cpp}` and `BUILD.bazel`; delete and strip the tests listed above. Iterate with `bazel test --config=quiet //src/unbound/render/... //src/unbound/world:box_cuts_mesh_test` untag `structure_mesh_test` in `src/unbound/render/BUILD.bazel` (drop `timeout` and `tags`) and remove its line from the root `BUILD.bazel` `//:smoke` suite, so it runs with the package.
2. Delete `docs/issues/nit-26-11-10-17-styled-void-span-cap-creases.md` and `nit-26-11-24-21-capsule-crease-test-misses-seams.md` (their code links go in step 1). Remove item (c) and `creaseContinues` in "Where" from `low-26-10-11-09-box-cuts-leftovers.md`. Delete `docs/issues/low-26-11-24-09-structure-mesh-superlinear-on-large-maps.md` and its one link, the `# ISSUE 26-11-24-09` comment above `structure_mesh_test` in `src/unbound/render/BUILD.bazel` (removed in step 1).

Files are disjoint from any plan that does not edit `structure_mesh`, `feature_mesh` or `styled_region_wall_mesh`.

## Open questions

None.
