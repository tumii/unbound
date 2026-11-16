# PLAN-deep-boot-rim: the DEEP boot's heel and toe are flat discs with a crisp rim

Status: ready
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity.md (VF series, docs/plans/PLAN-RUNWAY-visual-fidelity.md); ISSUE 26-11-16-05. Developer, 2026-11-16: CORE's and DEEP's boots need not be identical.
Concept sources: none. Presentation only.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The DEEP boot's flat heel face shades as a dome and its toe cap picks up a near-white glint, because the smooth loft shares each end ring's vertices between the wall and the cap.
DEEP is a plated, hard-surface faction: its heel and toe become flat, evenly lit discs with a crisp rim. CORE's grown boot keeps the soft ends.

## Scope

- In: a loft builder whose two end caps have vertices of their own (`buildCappedLoft`); the DEEP (`k_scale_plates`) `k_foot` base uses it; ISSUE 26-11-16-05 closed.
- Out: CORE's foot (stays `buildLoft`); MERC's boot (stays `buildFacetedLoft`); the foot profile (`k_foot_profile`) and the boot's size; every other caller of `buildLoft`; the boot shell armour.

## Current state

- `src/unbound/render/loft_mesh.hpp/.cpp`: `buildLoft(rings, segments, tone)` makes `rings * segments + 2` vertices (ring `r` point `j` at `r * segments + j`, then the two cap centres); a vertex normal is the normalised sum of the faces around it, so "an end ring's normals lean toward its cap". `buildFacetedLoft` reuses its triangles with flat normals. The `\todo ISSUE 26-11-16-05` sits on `buildLoft`.
- `src/unbound/render/suit_mesh.cpp`: `footSkinMesh(center, half, quality, tone)` (near line 177) builds the smooth foot through `footRings` with `segments = loftSegments` rounded up to a multiple of `k_boot_segments`; `footMesh` is MERC's faceted boot. `suit_mesh.hpp`'s `buildSuitMeshes` Doxygen states the plated suits' `k_foot` base as "a closed smooth `buildLoft`" (the `k_foot (every suit)` clause near line 590) and CORE's skin foot as having "the vertex positions of the `k_foot` clause's base" (near line 639).
- `suit_mesh_quality_test.cc` `TheDeepFootBaseIsTheCoreLoftAndFinerThanTheMercBoot` pins DEEP's foot vertices to CORE's.
- Scene script `tools/scene_viewer/scenes/armor_feet_a_views.sh`; stills of today's look in `generated/sv/deep-round-boot/after/`.

## Design

`buildCappedLoft` is `buildLoft`'s wall with each end closed by a cap that owns its ring vertices and carries one flat normal. The wall's end rings then take their normals from the side quads alone, so the wall meets the cap in a hard edge.
`footSkinMesh` gains a parameter that chooses the capped builder; the `k_scale_plates` style passes it for its `k_foot` base, every other caller keeps the smooth one. If the skin ring bake (`mailTone`, `bakeSkinRing`) is applied to the foot only on the grown (CORE) style, nothing else changes; check that before step 2 and keep the bake off the capped mesh.

Files: `loft_mesh.hpp`, `loft_mesh.cpp`, `suit_mesh.hpp` (Doxygen of the two foot clauses), `suit_mesh.cpp`, the issue file (deleted) and its code link.

### Public API sketch

```cpp
// loft_mesh.hpp

/// \brief As `buildLoft`, with hard-edged end caps: the wall is smooth, each end is a flat disc
///   with vertices of its own.
/// \pre as `buildLoft`; each end ring planar (it is: a ring is an ellipse). Returns an empty mesh
///   exactly when `buildLoft` does.
/// \detail `vertices = rings.size() * segments + 2 * segments + 2`: first the wall, ring `r`'s
///   point `j` at `r * segments + j` with `buildLoft`'s positions; then the first ring's points
///   again (`segments` of them, same order), the first ring's centre, the last ring's points
///   again, the last ring's centre. Triangles: `buildLoft`'s, in its order, the side quads on the
///   wall vertices and each end fan on that end's own ring copy and centre. A wall vertex's
///   normal is the normalised sum of the side quads around it (no cap face), so on a straight
///   circular tube every wall vertex, the end rings' included, has the radial normal. Every
///   vertex of a cap has that cap's normal: the unit normal of the end ring's plane pointing
///   away from the tube. Closed in the sense that every geometric edge has two faces; wound
///   counter-clockwise seen from outside for either winding of the rings; every vertex has
///   `tone`.
[[nodiscard]] EntityMeshData buildCappedLoft(std::span<LoftRing const> rings, int segments,
                                             MeshTone tone);
```

`suit_mesh.hpp`, `buildSuitMeshes`:
- the plated `k_foot` clause: "a closed smooth `buildLoft`" becomes "a `buildCappedLoft` (smooth wall, flat heel and toe discs)" for `k_scale_plates`; "the two cap centres (the closed loft's end fans) are the centres of the rear and the front ring" stays; the smooth-parts list ("the `k_foot` base are smooth") says the wall is smooth and the two caps hard-edged on `k_scale_plates`.
- CORE's skin foot clause: "its vertex positions are those of the `k_foot` clause's base" becomes "its ring vertices are the wall vertices of the `k_foot` clause's base, in the same order".

### Blast radius

`loft_mesh.hpp` (`//src/unbound/render:loft_mesh`, 51 dependents): one added declaration. `suit_mesh.hpp`: Doxygen only. 5 files, one module, about 30 coder turns.

### Derived data

None. Vertex count of the DEEP foot base rises by `2 * segments` per foot; no table or bound reads it.

## Acceptance criteria

For every suit (light, medium, heavy) and every mesh quality:

- The DEEP (`k_scale_plates`) `k_foot` base has `rings * S + 2 S + 2` vertices; its first `rings * S` positions equal CORE's foot ring vertices in order.
- Every vertex of its heel cap has one normal, every vertex of its toe cap another, each within 1e-4 of the end ring plane's outward normal; each wall vertex of the first and the last ring has the normalised sum of its adjacent side quads' normals (no cap share).
- CORE's and MERC's foot meshes are byte-identical to `main`'s.
- `docs/issues/low-26-11-16-05-deep-boot-soft-end-caps.md` is deleted and no code links ISSUE 26-11-16-05.
- `tools/run_tests.sh` and the three check scripts pass.

## Test contract

`buildCappedLoft`: empty for fewer than 2 rings, fewer than 3 segments, a zero axis (as `buildLoft`); vertex and triangle counts for 2 rings and for more, 3 segments and more; wall positions equal `buildLoft`'s; cap normals flat and outward for both ring windings; end-ring wall normals radial on a straight circular tube; every geometric edge has two faces; positive enclosed volume. An elliptical, tapering loft (the foot's shape class): cap normals along the axis, wall normals unit.

`buildSuitMeshes`: the acceptance relations above; DEEP's foot is never coarser at ultra than at high; its lowest vertices lie on the bottom face.

Do not test: segment counts as numbers, the foot profile's values, pixel colours.

## Playtest steps

- P-REN-94 DEEP boot rim. `tools/scene_viewer/scenes/armor_feet_a_views.sh` (DEEP, each suit, heel and front views), then a DEEP agent in game from 2 m. Correct: heel and toe are flat, evenly lit discs with a visible edge; the wall stays round. Wrong: a domed heel, a white glint on the toe cap, or a faceted wall. Over-corrected: the whole boot reads as a faceted MERC boot. CORE's boot unchanged.

## Sequencing

1. `loft_mesh.hpp/.cpp`: `buildCappedLoft`; move nothing else. Builds; no caller.
2. `suit_mesh.cpp`: the `k_scale_plates` `k_foot` base uses it; `suit_mesh.hpp` Doxygen.
3. Delete the issue file; remove the `\todo` on `buildLoft`.

Disjoint from `PLAN-interrupted-tube-switch`. Shares `suit_mesh.cpp` and `suit_mesh.hpp` with the tasset plan (not yet written): run before or after it, not beside it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No new numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe: none (no reach, clearance or placement changes; a normal rule on existing positions).
- [x] P-REN-94 is free; ISSUE 26-11-16-05 exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; size within the limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
