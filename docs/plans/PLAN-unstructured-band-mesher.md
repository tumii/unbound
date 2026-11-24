# PLAN-unstructured-band-mesher: surface nets that sample only near the surface

Status: ready
Pair: low
Backlog source: none (the unstructured-terrain draft given in the planning session; see PLAN-unstructured-meshes)
Concept sources: none (render infrastructure; no `guidance/` row applies)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 5 of the unstructured-terrain series. It has no dependency on parts 3 and 4 and can run at any time. Part 6 (`PLAN-unstructured-meshes`) needs it.

## Goal

`buildSurfaceNets` samples its field at every corner of a dense grid, so its cost and memory grow with the volume of the bounding box. A 60 m cliff costs about 0.9 s at a 150 mm cell, and a longer diagonal cliff would be out of reach. `buildSurfaceNetsBand` gives the same triangles while sampling only the bricks of the grid the surface can cross. The cost then grows with the surface area, which makes procedural rock and cliff meshes affordable at map load.

## Scope

- In:
  - `buildSurfaceNetsBand` and `k_surface_nets_brick_cells` in `src/unbound/render/surface_nets.{hpp,cpp}`, sharing the existing corner and edge tables and the vertex rule with `buildSurfaceNets`.
- Out (the coder must not touch these):
  - `buildSurfaceNets`'s behaviour. Its body may be refactored into helpers both functions call, but its output must stay bit-identical (the existing `surface_nets_test` and every mannequin, boot and suit mesh test pin it).
  - ISSUE 26-11-02-16 (ambiguous faces) and ISSUE 26-10-05-00. Both stay open; the band mesher inherits the same topology.
  - Any caller. Part 6 is the first.

## Current state

- `src/unbound/render/surface_nets.hpp` (`//src/unbound/render:surface_nets`, 60 of 1605 targets depend on it, 9 directly: anatomy, boot, core muscle, helmet, mannequin, mount and suit meshes, and the tests):
  - `SurfaceNetsGrid {min_mm, cell_mm, cells}`;
  - `buildSurfaceNets(sdf, grid, tone) -> EntityMeshData`.
- `src/unbound/render/surface_nets.cpp` (166 lines):
  1. Samples `sdf` once per corner into a dense `values` array (corner index `i + C0·(j + C1·k)`).
  2. In one pass over cells (k, j, i order), gives each cell whose corners are neither all inside (`< 0`) nor all outside one vertex: the mean of the linear zero crossings on its sign-changing edges (`k_cell_edges`), with normal the unit central difference of `sdf` (step `cell/2`; `(0, 0, 1)` when it vanishes). Each vertex is recorded in a dense `cell_vertex` array.
  3. For each axis and each corner, emits a quad (two triangles, fixed diagonal, winding by the start corner's sign) for every sign-changing edge with four cells around it (edges on the grid boundary give nothing).
- Probe `generated/probe/unstructured-meshes-1/` and `-2/` (BASE `7cd48090d4eeeeef0c68f007c920a271c1f3619d`; dense `buildSurfaceNets`, `-c opt`, the feature fields of part 6):
  - The dense cost is about 140–200 ns per corner.
  - At a 150 mm cell, a 10 m × 5 m × 6 m cliff segment takes 41 ms (212 k corners).
  - Only 16–43% of corners lie within two cells of the surface on these compact shapes; a long cliff in its bounding box has far fewer.
  - Scaled by volume, the 60 m `rock_garden` cliff's box (about 4.7 M corners) costs about 0.9 s dense.

## Design

All changes are in `surface_nets.{hpp,cpp}`. There are no new targets or deps.

**Bricks.**
- The grid's cells are split along each axis into runs of `k_surface_nets_brick_cells` = 8 cells, from cell 0; the last run along an axis may be shorter. A brick is one run per axis, and owns its cells.
- A brick's corners are the corners of its cells, so neighbouring bricks share the corners on their common face.
- 8 is an engineering choice: a 1.2 m brick at the 150 mm feature cell. Bricks much larger keep too much empty volume near a curved surface; much smaller ones spend more on centre samples and bookkeeping.

**Skip rule.**
- With brick extents `n = (nx, ny, nz)` cells, its centre is `c = min_mm + cell·(i0 + nx/2, j0 + ny/2, k0 + nz/2)` and its half diagonal is `h = cell·sqrt(nx² + ny² + nz²)/2`.
- The brick is skipped when `|sdf(c)| > lipschitz·h`. Every corner of the brick is within `h` of `c`, so it has `sdf`'s sign at `c` and is not 0. No cell of a skipped brick changes sign, and no edge between two of its corners does.

**Values.**
- Every corner of a kept brick is sampled once (a corner shared by two kept bricks once). A corner owned only by skipped bricks is never sampled; its sign is its brick's centre sign.
- Two skipped bricks sharing a corner agree on its sign, because both centre signs equal the true sign there.
- Storage is sparse: values per kept brick, `(n + 1)³` doubles, keyed by brick index. Cell vertices are kept per kept brick, or in a hash map from cell index.
- No array is sized by the whole grid except one bit or byte per brick.

**Vertices and quads.**
- The vertex rule is `buildSurfaceNets`'s, run on the cells of kept bricks: same crossings, same mean, same gradient samples. It is factored into a helper both functions call.
- A sign-changing edge has every cell around it in a kept brick: a cell in a skipped brick has no sign change among its corners, but the edge's two corners are corners of that cell. So the quad rule runs over the edges of kept bricks only, with the same four-cell, boundary and winding rules.

**Result:**
- The same triangles as `buildSurfaceNets(sdf, grid, tone)`: as a set of (position, normal, tone) triples per triangle, with equal winding.
- Vertex and index order may differ, but are deterministic for the same input.

**Cost:** a call costs one `sdf` per brick, one per corner of kept bricks, and six per vertex. For the `rock_garden` cliff at 150 mm, about 1.2 m of kept bricks on each side of about 1900 m² of surface is roughly 1 M corners (about 0.2 s at the probe's rate), against 4.7 M dense. This is derived, not measured; part 6's smoke prints the measured time.

### Public API sketch

`src/unbound/render/surface_nets.hpp`, added below `buildSurfaceNets`:

```cpp
/// \brief The side of the cubic bricks buildSurfaceNetsBand groups a grid's cells into, in
///   cells (the last brick along an axis may be shorter).
inline constexpr int k_surface_nets_brick_cells = 8;

/// \brief buildSurfaceNets that samples `sdf` only in the bricks its zero set can cross: the
///   same triangles at a cost that grows with the surface's area instead of the grid's volume.
/// \pre buildSurfaceNets's preconditions; `lipschitz > 0` and finite, and `sdf` changes by at
///   most `lipschitz * |p - q|` between any two points p, q of the grid's box. A smaller
///   `lipschitz` than the field's true bound may drop parts of the surface (undefined result,
///   not an error).
/// \detail The cells are grouped into bricks of k_surface_nets_brick_cells cells per axis from
///   cell (0, 0, 0). A brick whose centre value has |sdf| > lipschitz * (half its diagonal) is
///   skipped: all its corners share that value's sign, so it holds no vertex and no
///   sign-changing edge. Every corner of a kept brick is sampled once; a corner only skipped
///   bricks own is never sampled. Vertices and quads follow buildSurfaceNets' rules exactly, so
///   the result holds the same triangles as buildSurfaceNets(sdf, grid, tone) -- each triangle
///   the same three (position, normal, tone) vertices in the same cyclic order -- with vertex and
///   index order unspecified. No sign change in any kept brick: empty mesh. Deterministic: the
///   same arguments give the same vertices and indices in the same order. `sdf` is called once
///   per brick centre, once per kept-brick corner and six times per vertex. Memory grows with the
///   kept bricks, apart from one flag per brick.
[[nodiscard]] EntityMeshData buildSurfaceNetsBand(
    std::function<double(std::array<double, 3>)> const& sdf, SurfaceNetsGrid const& grid,
    double lipschitz, MeshTone tone);
```

### Blast radius

| Changed header | Target | rdeps (of 1605) |
|---|---|---|
| `render/surface_nets.hpp` | `//src/unbound/render:surface_nets` | 60 |

It is one header and one source file, in one module. Expected size: about 30 to 45 coder turns.

### Derived data

None. `buildSurfaceNets`' output is unchanged, so every mesh built at start-up stays bit-identical. No map, kernel, snapshot or shader changes.

## Acceptance criteria

1. `buildSurfaceNetsBand` exists with the documented signature and constant.
2. For every field and grid in the tests, its triangle set equals `buildSurfaceNets`'s (canonical comparison below).
3. `buildSurfaceNets`' output is bit-identical to before: the existing `surface_nets_test`, `boot_form_test` and the mannequin and suit mesh tests pass unmodified.
4. `sdf` is never called at a point a skipped brick owns alone. A counting field in the tests shows fewer calls than `buildSurfaceNets` on a sparse surface (a small sphere in a large grid).
5. No array in `buildSurfaceNetsBand` is sized by the grid's corner or cell count, apart from the per-brick flags. The reviewer reads the `.cpp`.

## Test contract

**Canonical comparison:**
- Map each triangle to the triple of its vertices' (position, normal, tone).
- Rotate the triple so its lexicographically smallest vertex comes first; this keeps the winding.
- Sort the list and compare equal. Positions and normals are compared exactly; the same arithmetic gives the same floats.

**Equivalence classes for `buildSurfaceNetsBand` vs `buildSurfaceNets`, each with `lipschitz` 1:**
- A sphere well inside the grid, closed.
- A sphere cut by the grid boundary (open mesh).
- A box (sharp edges), and two overlapping spheres.
- A thin plate a third of a cell thick (no sign change, empty in both).
- A field with no zero set (empty).
- Grid sizes not multiples of 8 along each axis (1, 7, 8, 9 and 17 cells), so short last bricks are covered.
- A surface crossing a brick boundary exactly at a corner (sphere centred on a brick corner).

**Lipschitz bound:**
- With a field scaled by 2 (`2·(|p| − R)`) and `lipschitz` 2, the result equals the dense one.
- With `lipschitz` well below the true bound, the result is undefined: do not test it.

**Call count:** a sphere of radius 2 cells centred at the grid's middle corner (32, 32, 32) of a 64³ grid. The band version calls `sdf` fewer than a quarter as many times as the dense one. The bound follows from the brick counts:
- the 8 bricks round that corner are kept: centre sdf 6.93 − 2 = 4.93 cells, within the half diagonal of 6.93;
- the next ring is skipped: centre distance at least 13.3, so sdf 11.3 > 6.93;
- so 512 centre samples plus 8·729 corner samples are made, against 65³ ≈ 275 k dense.

**Determinism:** two calls give identical vertex and index arrays.

**Must not be tested:**
- the vertex or index order;
- the brick size's value (only the stated relations and the short-brick cases);
- timings.

**Smoke:** a 60 m × 5 m × 13 m stadium wall (the `rock_garden` cliff's union of four vertical cylinders and three yawed boxes, built in the test) at a 150 mm cell, through both functions. The triangle sets are equal, and the band version makes fewer `sdf` calls.

## Playtest steps

None (no caller yet).

## Sequencing

1. Factor `buildSurfaceNets`' per-cell vertex rule and per-edge quad rule into helpers in the `.cpp`'s anonymous namespace, without changing its output. Confirm that `bazel test //src/unbound/render:surface_nets_test //src/unbound/render:boot_form_test` passes.
2. Add the constant and the declaration to the header.
3. Implement `buildSurfaceNetsBand` (brick flags, sparse corner values, kept-brick cells and edges) with the helpers.

Disjoint from every other ready plan.

## Out of scope / follow-ups

- Part 6, `PLAN-unstructured-meshes`: the feature meshes on top of this.
- Moving the mannequin, boot or suit meshes onto the band mesher (they are small and built once; no need).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
