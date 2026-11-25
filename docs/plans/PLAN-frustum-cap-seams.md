# PLAN-frustum-cap-seams: a frustum's flat caps join the coplanar seam suppression

Status: ready
Pair: low (one `.cpp` function threaded into the existing suppression pass, Doxygen in one header; every decision below; no sim, wire, threading or map-format change)
Backlog source: docs/backlog/mapfixes-raindance.md ("the base shall be from ONE piece, the straight part being one block that seemlessly goes into the round back part of the building")
Concept sources: none (renderer outline rule)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A building authored as a box that runs into a cylinder (a `frustum` with equal radii) of the same height reads as one piece: no outline where the box's top ends on the cylinder's top, and no circle drawn across the box's top where the cylinder's cap lies inside it. The raindance plans (PLAN-mapfixes-raindance-t1, -t2) author their round backs exactly that way; their geometry does not depend on this plan, only their look does.

## Scope

- In:
  - Every cap triangle `addFrustum` emits (the top fan when `top_radius_mm > 0`, the bottom fan always) is collected as a `StructurePlanarFace` with its `FaceEdgeSlots`, like a box face.
  - So (a) a box/wedge/arc-cap edge whose outward samples land on a coplanar, visible frustum cap is suppressed, and (b) a frustum cap's rim edge whose outward samples land on another structure's coplanar, visible face is suppressed.
  - Doxygen of `StructurePlanarFace` and `buildStructureMesh` in `src/unbound/render/structure_mesh.hpp` says so.
- Out:
  - Frustum side facets do not become planar faces. The vertical line where a box side meets the round side at the tangent stays; it is the real start of the curve.
  - Spheres and capsules: unchanged (no planar faces).
  - Z-fighting of the coplanar caps where a cylinder's cap lies inside a box's top: both faces stay; they are the same colour and normal.
  - No change to `creaseContinues` itself, to its tolerances, or to the arc and box paths.

## Current state

- `src/unbound/render/structure_mesh.cpp`:
  - `addFrustum(StructureMesh&, StructurePrimitive const&, int segments)` (around line 606). It emits per segment one side quad (crease flags `{true, false, true, false}`: bottom rim and top rim), one top cap triangle `addTri(mesh, top_center, t0, t1, +z, ..., {false, true, false})` when `r_t > 0`, and one bottom cap triangle `addTri(mesh, bottom_center, b0, b1, -z, ..., {false, true, false})`. Edge 1 of each cap triangle is its rim segment.
  - `addTri` returns whether it swapped the winding (line 160); `collectPlanarTriFace(mesh, base, swapped, structure_index, faces, slots)` (around line 262) turns the just-emitted triangle into a `StructurePlanarFace` plus its `FaceEdgeSlots`. `addFacetedTri` (around line 292) is the box/wedge wrapper of both.
  - `buildStructureMesh` (around line 1068) calls `addFrustum(mesh, s, segments)` without the face lists, and after the loop runs `suppressContinuedCreases(planar_faces, map.structures, planar_face_slots, &mesh.vertices)` (line 1148) over every collected face.
- `src/unbound/render/structure_mesh.hpp`:
  - `StructurePlanarFace` (line 141), `\detail`: "Collected by buildStructureMesh from every box/wedge face and every arc straight end cap (never an arc shell, end ring or rounded lip -- curved or non-convex)".
  - `buildStructureMesh` `\detail`: "Once every structure's geometry is built, a crease edge of a box/wedge face or an arc straight end cap for which creaseContinues holds ... is downgraded to `k_no_edge_mm`" and, for frustums and spheres, "Neither kind contributes StructurePlanarFaces."
- Tests: `src/unbound/render/structure_mesh_test.cc` has `frustumPrim(bottom, top)` (line 729, centre (1000, 2000, 3000), half_z 1500), `FrustumCreasesAreOnlyItsRims` (line 843, a lone frustum) and the box suppression cases (`TouchingBoxesSuppressSharedTopAndSideSeamsOnly`, line 528).

## Design

One change in `structure_mesh.cpp`:

- `addFrustum` gains `std::size_t structure_index, std::vector<StructurePlanarFace>* faces, std::vector<FaceEdgeSlots>* slots`.
- For each cap triangle: `auto const base = static_cast<std::uint32_t>(mesh.vertices.size());`, `bool const swapped = addTri(...)` with the arguments it has today, then `collectPlanarTriFace(mesh, base, swapped, structure_index, faces, slots);`. Side quads are not collected.
- `buildStructureMesh` passes `s_idx, &planar_faces, &planar_face_slots` to `addFrustum`.

Nothing else changes: `suppressContinuedCreases` already walks every collected face's edges. A cap's spokes carry no crease, so suppressing them is a no-op; its rim edge follows `creaseContinues` like a box edge. A lone frustum has no other structure's face next to it, so all its rims keep their crease (the existing `FrustumCreasesAreOnlyItsRims` stays green).

Why it works for a box that ends at a cylinder's centre line with the same top (the raindance case): the box top's back edge has its three samples 10 mm beyond it, on the cylinder's top cap (coplanar, normal +z, visible). The cap's rim segments over the box's top have their samples 10 mm outside the circle, on the box's top. The rim segments over open ground keep their outline.

### Public API sketch

No signature changes. Doxygen in `structure_mesh.hpp`:

```cpp
/// \brief One planar, convex face of a structure, in world millimetres, corners ordered CCW as seen
///   from the side `normal` points toward.
/// \detail Collected by buildStructureMesh from every box/wedge face, every arc straight end cap
///   and every frustum cap triangle (top fan and bottom fan; never a frustum side facet, an arc
///   shell, end ring or rounded lip, a sphere or a capsule) so creaseContinues can test one
///   structure's edge against another's face.
struct StructurePlanarFace { ... };
```

In `buildStructureMesh`'s `\detail`, the suppression sentence becomes: "Once every structure's geometry is built, a crease edge of a box/wedge face, an arc straight end cap or a frustum cap triangle for which creaseContinues holds (against the collected StructurePlanarFace set of every OTHER structure, with `solids` = `map.structures`) is downgraded to `k_no_edge_mm` on that edge's slot, on every vertex of that face". The frustum/sphere sentence "Neither kind contributes StructurePlanarFaces." becomes: "A frustum contributes each of its cap triangles as a StructurePlanarFace (so a cap's rim segment loses its crease where another structure's coplanar visible face continues it, and another structure's edge loses its crease where it continues onto the cap); a sphere contributes none."

### Blast radius

- `//src/unbound/render:structure_mesh`: 28 reverse dependencies, 15 of them tests (`bazel query 'rdeps(//..., //src/unbound/render:structure_mesh)'`). The header edit is Doxygen only.
- Files: `structure_mesh.cpp`, `structure_mesh.hpp` (coder); `structure_mesh_test.cc` (tester). One module. About 15 coder turns.

### Derived data

None: meshes are built at load; no baked data, kernel hash or snapshot depends on outline flags.

## Acceptance criteria

- `addFrustum` collects every cap triangle it emits through `collectPlanarTriFace`, and no side quad.
- `buildStructureMesh` passes the frustum's structure index and the two face lists.
- The two Doxygen texts read as in the API sketch.
- `tools/run_tests.sh` passes, including the existing `FrustumCreasesAreOnlyItsRims` and the new cases below.

## Test contract

Through `buildStructureMesh(map, 16)` on a hand-built `GameMap` (as the existing frustum tests do). "Crease" on an edge means the edge's `edge_mm` component is finite on that face's vertices; "no crease" means `k_no_edge_mm`.

Scene J (the join): frustum F, centre (0, 0, 1500), radius = top radius = 2000, half_z 1500; box B, centre (0, -1500, 1500), half (2000, 1500, 1500), yaw 0. B ends at F's centre line, with the same top (z 3000) and bottom (z 0), and reaches 1 m past F's front (y -3000), so every rim sample of F's front half lies on B's top.

1. B's top face (normal +z, z 3000): its edge on the line y = 0 has no crease. Its edges at y = -3000 and x = ±2000 keep their crease.
2. F's top cap triangles: each one whose rim segment has both ends at y ≤ -20 mm has no crease on its rim. Each one whose rim segment has both ends at y ≥ +20 mm keeps its rim crease.
3. F's bottom cap behaves the same way against B's bottom face (classes as in 2, normal -z).

Variations:

4. Not coplanar: F's top raised by 2 mm (half_z 1501, centre z 1501). Then B's edge at y = 0 keeps its crease, and every top rim segment of F keeps its crease. The bottoms still join as in 3.
5. Buried: a third box C covers F's whole top (centre (0, 0, 3500), half (2500, 2500, 500)). Then B's top edge at y = 0 keeps its crease, because the cap is not visible there.
6. Lone frustum: unchanged; every rim segment keeps its crease (existing test).

Smoke: `raindance_t1` and `raindance_t2` load and mesh without failure. This is already covered by the shipped-map mesh tests that load every map.

Do not test: the exact segment count (16 is passed explicitly), the tolerances' values, or vertex order.

## Playtest steps

The look is judged in P-MAP-87 and P-MAP-88 (the raindance plans' playtests: the base tops). This plan's own step:

P-REN-125 Box-into-cylinder joins (after `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`; `./play --host`, `/force map raindance_t1`, `bots 0`, 3D at 1280x720 and 1920x1080):
- Fly over a base's flat top. Correct: one flat surface with no line where the block ends and no circle across the block; the round back's rim is outlined only along its exposed half.
- Wrong: a straight line across the top at the round back's centre, or a half circle drawn on the block's top.
- Over-corrected: the exposed rim at the back has no outline at all.

## Sequencing

1. `structure_mesh.cpp`: thread the indices and face lists into `addFrustum`, and collect the cap triangles. Update the Doxygen in `structure_mesh.hpp`. Build `//src/unbound/render/...`.
2. Tester: scenes J and 4–5 in `structure_mesh_test.cc`.

Independent of the raindance map plans (disjoint files); either may land first.

## Open questions

None.

## Ready checklist (planner)

- [x] No signature change; the changed contract is in the Doxygen sketch.
- [x] Numbers: the test scene's extents are chosen so B's back-edge endpoint samples (±1995, 10) lie inside the 16-gon cap (the polygon edge from angle 0 passes x 1998.0 at y 10), and F's front rim samples (radius about 2010) lie on B's top (y down to -3000, |x| ≤ 2000 wherever y ≤ -20).
- [x] Current state cited from `structure_mesh.cpp` (`addFrustum`, `addTri`, `collectPlanarTriFace`, the suppression call) and `structure_mesh.hpp`.
- [x] No geometric premise beyond the existing `creaseContinues` rule; no probe needed.
- [x] P-REN-125 is the next free ID.
- [x] No new dependency edge.
- [x] Blast radius filled; header edit is Doxygen only.
- [x] Simulation untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
