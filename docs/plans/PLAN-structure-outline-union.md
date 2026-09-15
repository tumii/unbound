# PLAN-structure-outline-union: crease outlines only on the edges of touching structures' union

Status: ready
Backlog source: docs/backlog/misc-fixes-pre-twoplayer-test.md ("map: outlines shall be the outlines of 'combined' objects")
Concept sources: none (rendering presentation of `csvs/`-independent map structures); developer decision 2026-09-13 (PLAN-structure-style: crease outline per structure)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sequence position: plan 5 of 7. Independent of every other plan (touches `render/structure_mesh.*` and its test only).

## Goal

Structures that touch read as one object: a seam where two coplanar faces continue into each other (two decks side by side, a wall made of stacked boxes) draws no outline, while the real edges of the combined shape — including concave creases where a box sits on a deck — keep theirs. Bases built from several primitives stop looking like stacked crates.

## Scope

- In: `buildStructureMesh` suppresses crease edges that continue coplanar into another structure's face (boxes and wedges; arc end faces and straight end caps too); tolerance for near-touching; `structure_mesh_test` fixtures.
- Out (non-goals and follow-ups):
  - Partial suppression along an edge (an edge half covered keeps its line — per-vertex distances cannot express a split; ISSUES follow-up).
  - Arc shells (curved) as coplanar partners; a box meeting a pipe wall keeps its edges.
  - Outlines against terrain (ISSUES "Structure style leftovers" (c)), the 2D backend, the minimap footprints.
  - Merging batches of touching structures with different styles (each edge keeps its own structure's outline colour).

## Current state

- `src/unbound/render/structure_mesh.hpp/.cpp` (`render:common`): `StructureVertex{position, normal, local_position, edge_mm[4]}`, `k_no_edge_mm`, `buildStructureMesh(map, arc_segments)` — every box/wedge face edge is a crease; arcs: rims, end-ring arcs, straight cap edges, lip rims, sweep-end edges. `structure.frag` draws a line where any `edge_mm` component is under the screen-space floor.
- `world/structure_primitive.hpp` (box / wedge / pipe(arc), yaw-only orientation about the centre); `world/structure_contains.hpp` (`structureContainsPoint`).
- STATUS "Per-structure colour, grid and outline"; ISSUES "Structure style leftovers".

## Design

### Rule

An edge `e` of a planar face `F` (outward unit normal `n_F`, structure `i`) is **suppressed** (its `edge_mm` component set to `k_no_edge_mm` on both vertices of that edge, for that face) iff for every sample point `p_k` "just beyond the edge inside F's plane" there is a planar face `G` of a structure `j ≠ i` with:
- `dot(n_G, n_F) > 1 − k_outline_coplanar_normal_tol` (`1e-4`),
- `|dot(p_k − G.vertex[0], n_G)| ≤ k_outline_coplanar_plane_tol_mm` (1 mm),
- `p_k` inside polygon `G` (2-D point-in-convex-polygon in G's plane, inclusive).

Sample points: with `m` the edge midpoint, `a`/`b` the endpoints moved `k_outline_edge_inset_mm` (5 mm) toward `m`, and `o` the in-plane outward edge normal (`normalize(cross(n_F, edge_dir))` oriented away from F's centroid): `p = {m, a, b} + o * k_outline_touch_tolerance_mm` (10 mm). All three must be covered (so a partially covered edge keeps its line).

Consequences the tests pin: two equal boxes side by side share no top seam and no front/back seam at the joint; a box on a deck keeps its four bottom edges (concave crease: the beyond-point lies inside the deck's *solid*, not in a coplanar face) and the deck's top face has no edge under it anyway; a 50 mm gap keeps every edge; a 5 mm gap suppresses like touching; a smaller box whose top is flush with a larger neighbour's top suppresses only its shared-plane edge, and only where its sample points fall inside the neighbour's face.

### Implementation

- `structure_mesh.cpp`: while building, collect `PlanarFace { std::vector<Vec3> corners (world mm, CCW), Vec3 normal, size_t structure_index }` for every box/wedge face, arc end ring's flat annulus is *not* planar-convex (skip), straight end caps (rectangles) and the lip's flat faces (skip; curved). After all structures are built, run `suppressContinuedCreases(faces, &vertices)`: for each face's edge, evaluate the rule against the faces of other structures (an O(F²) scan is fine: maps have ≤ a few hundred faces; use an axis-aligned bounds prefilter per face).
- The suppression writes `k_no_edge_mm` into the `edge_mm` slot of that edge for the face's own vertices (the builder must keep, per face, which slot index corresponds to which edge — it already assigns distances per edge; keep that mapping in a small per-face record).
- Pure, deterministic, no allocation outside vectors; runs once per map load (the existing call site).

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_outline_coplanar_normal_tol` | 1e-4 | engineering |
| `k_outline_coplanar_plane_tol_mm` | 1 | engineering (int-mm maps) |
| `k_outline_touch_tolerance_mm` | 10 | engineering: gaps under 1 cm read as touching at any range |
| `k_outline_edge_inset_mm` | 5 | engineering (endpoint samples stay off the corner) |

### Public API sketch

```cpp
// render/structure_mesh.hpp (additions)
/// \brief One planar, convex face of a structure in world mm (CCW seen from outside).
struct StructurePlanarFace {
    std::vector<std::array<float, 3>> corners;
    std::array<float, 3> normal;
    std::size_t structure_index;
};

/// \brief Whether edge (`a`→`b`) of `face` continues coplanar into a face of ANOTHER structure
///   (see Design "Rule"): every sample point `k_outline_touch_tolerance_mm` beyond the edge lies
///   within `k_outline_coplanar_plane_tol_mm` of, and inside, a face of `faces` whose
///   `structure_index != face.structure_index` and whose normal agrees within
///   `k_outline_coplanar_normal_tol`. Pure.
/// \pre `a`, `b` are consecutive corners of `face`.
[[nodiscard]] bool creaseContinues(StructurePlanarFace const& face, std::array<float, 3> const& a,
                                   std::array<float, 3> const& b,
                                   std::span<StructurePlanarFace const> faces);

/// (buildStructureMesh: \detail extended) Crease edges that `creaseContinues` for are emitted with
///   `k_no_edge_mm` in that edge's slot on the face's vertices; all other rules unchanged.
```

## Acceptance criteria

- Two equal, touching boxes: the vertices of each top face carry `k_no_edge_mm` for the shared edge; the outer top edges keep finite distances; the same for the front/back faces' shared vertical edge.
- Box on a deck: all four bottom edges of the box keep finite distances; the deck's top keeps its perimeter.
- 50 mm gap → no suppression; 5 mm gap → suppression.
- A wedge's sloped face against a box's coplanar sloped face (yawed identically) suppresses the shared edge.
- Structures with different `style` still batch separately; suppression is independent of style.
- `bazel test //...` green; `scene_viewer` shot of `dangerous_crossing_t2`'s three-box base shows one silhouette without internal seams (art-critic input).

## Test contract

- `creaseContinues`: (a) side-by-side boxes, shared top edge → true; (b) same edge with a 50 mm gap → false; (c) 5 mm gap → true; (d) neighbour's normal flipped (a bottom face) → false; (e) neighbour offset so only the midpoint sample is inside → false (all three samples required); (f) the face's own structure never counts (a box's own opposite edge) → false; (g) an edge with no neighbour → false.
- `buildStructureMesh` fixtures (in-C++ maps via `testing/map_fixtures.hpp` or local builders): the four Acceptance cases, asserting the exact `edge_mm` slots on the emitted vertices (compare against the single-box mesh for the untouched edges).
- Determinism: building the same map twice gives identical vertex bytes.
- Must not be tested: the tolerance values beyond the boundary cases above, shader output, performance.

## Playtest steps

1. `./play` on `dangerous_crossing_t2`, 3D, outline colour enabled in the map (`structure_outline_color` non-zero alpha): a base built from three boxes shows one outline around the combined shape; no line where the boxes meet on their shared top/side planes. Wrong: a seam across the roof; missing outline at the tunnel mouth (those are real edges).
2. `tutorial` map: the shore plate on its pylons keeps the plate's edges and the pylon/plate junction lines (concave crease); the two-pylon bank's flush faces show no seam.

## Sequencing

1. `StructurePlanarFace` + `creaseContinues` + tests (pure, no mesh change). Green.
2. Per-face edge-slot bookkeeping in the builder; suppression pass; fixture tests. Green.
3. Scene-viewer shots for the art critic.

Disjoint from every other plan.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge (render:common → world, already).
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
