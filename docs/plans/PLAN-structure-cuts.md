# PLAN-structure-cuts: carve tunnels out of boxes at bake time, without seams

Status: ready (developer approved 2026-10-11; T2 of the skatepark chain, runs after PLAN-tapered-box is merged)
High pair: no
Backlog source: docs/backlog/add-attachment-playtest-map.md:
> * add extrusion tool for map making: you shall be able to extrude a shape from another to, e.g., generate tunnels. Test on dangerous_crossing_t2.

Concept sources: TARGET.md item 5 (structures beyond the heightmap). No CSV row.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The skatepark chain T1-T5 and its merge order are described at the top of PLAN-tapered-box.md. This plan needs T1's insets, `boxSectionAt` and `structure_reflect.hpp`.

## Decisions (developer, 2026-10-11)

- C1 "Extrude a shape from another" is a **bake-time box cut**. A box structure in the manifest lists `cuts`: boxes in the host's own local frame. The map compiler subtracts them and emits the remaining pieces as ordinary (possibly tapered) boxes. The sim, net and replay never see a cut. No runtime CSG.
- C2 **No new seams.** Pieces of one host must read as one structure: no outline on a seam and a continuous grid.
  - Outlines: the existing `creaseContinues` already drops an edge that continues coplanar into another structure's face, provided every piece edge is either wholly a seam or wholly a real crease. The decomposition below guarantees that.
  - Grid: a render-only grid offset per piece keeps the host's 1 m grid phase.

## Goal

A map maker writes one tower and one cut, and gets a tower with a clean tunnel. Players see one solid with crisp outlines only where the tunnel really has edges. DC T2's flagstands become one tapered tower each with the flag tunnel cut through it.

## Scope

- In:
  - `cuts` on box structures in the manifest.
  - The pure decomposition `expandBoxCuts` in `map_compile_lib`, wired into the bake before mirror expansion.
  - Its validation errors.
  - Render-only `grid_offset_*_mm` on `StructurePrimitive` (fpsmap, mesh, mirror).
  - Editor round trip of `cuts`.
  - DC T2 flagstands rebuilt as cut towers.
- Out:
  - Cuts of non-box hosts or non-box cutters (cylinder tunnels).
  - Cutting terrain.
  - Runtime CSG.
  - Re-merging pieces in `map_export`. Export writes the pieces; the manifest stays the source of truth.

## Current state

- After T1, `StructurePrimitive` boxes carry `top_inset_{neg,pos}_{x,y}_mm`. `boxSectionAt` (`world/box_section.hpp`) gives a box's local section at a height. `reflectStructureX/Y` and `flipLocalY` live in `world/structure_reflect.hpp`.
- `map_compile_lib.cpp`:
  - `parseStructure(json, StructurePlacement*)` (l. ~435).
  - `placeStructures(map, spec, axes)` (l. ~572) resolves `ground_relative` z from the terrain at the structure's centre, then pushes the structure and its mirror copies.
  - `StructurePlacement` (`map_compile_lib.hpp` l. 55): `ground_relative`, `mirror`, colour overrides.
- `render/structure_mesh.cpp`:
  - box faces go through `addFacetedQuad`, which collects `StructurePlanarFace`s;
  - `creaseContinues(face, a, b, faces)` (`structure_mesh.hpp` l. ~110) samples three points 10 mm beyond an edge (midpoint plus both ends inset 5 mm) and downgrades the edge to `k_no_edge_mm` when all three lie on a coplanar face of another structure;
  - a box vertex's `local_position` is its local (x, y, z) about the box centre, and `structure.frag` draws a line every 1 m of it.
- DC T2 after T1: each flagstand is four boxes:
  - base `top_scale 0.9`, half (8000, 8000, 8500), z centre 8500;
  - roof half (7200, 7200, 1000), z 23000;
  - two walls half (2350, 7200, 2500) at local x ±4850, yaw -30 deg, `ground_relative`.

  Flags at z 17000 ground-relative. `classic_maps_test` `HasAPedestalBoxUnderEachFlag` wants a `k_box` centred within 1 mm (plan view) of each flag.

## Design

### Data

`structure_primitive.hpp`, after the insets:

```cpp
// Render only: added to a box's or wedge's local grid coordinate (structure_mesh's
// local_position), so the pieces a cut splits one host into keep the host's 1 m grid phase.
// The bake sets it on cut pieces (piece centre minus host centre, in the shared local frame);
// 0 everywhere else. The sim never reads it.
double grid_offset_x_mm = 0.0;
double grid_offset_y_mm = 0.0;
double grid_offset_z_mm = 0.0;
```

- fpsmap write/read: three doubles after the insets.
- `flipLocalY` (T1) negates `grid_offset_y_mm`; its Doxygen gains that sentence.

`map_compile_lib.hpp`:

```cpp
/// \brief One cut of a box structure: a box in the host's yaw-local frame, centred
///   `center_mm` from the host's centre (x, y, z) with half extents `half_mm`; vertical sides,
///   no yaw of its own.
struct BoxCut {
    std::array<double, 3> center_mm{};
    std::array<double, 3> half_mm{};
};
```

`StructurePlacement` gains `std::vector<BoxCut> cuts;  // "cuts": subtracted at bake (expandBoxCuts)`.

Manifest: a box entry may carry `"cuts": [{"center_mm": [x, y, z], "half_mm": [hx, hy, hz]}, ...]` (host-local mm).
`cuts` on any other kind fails "structure.cuts: only a box can be cut". A non-positive cut half extent fails.

### Decomposition (the contract the tester pins)

```cpp
/// \brief `host` minus `cuts`, as boxes that tile exactly the remaining solid.
/// \detail Cuts are applied in order; each cut splits every current piece it overlaps (positive
///   volume overlap; touching is not overlap) and keeps the others whole. Splitting piece P by
///   cut C:
///   1. The split planes are C's six faces (x = cx0, cx1; y = cy0, cy1; z = cz0, cz1 in the
///      host-local frame), each used only if it passes strictly inside P's extent on its axis
///      (P's max over its height range for x/y).
///   2. P's z range is cut at the used z planes into bands. In each band the used x planes and
///      then the used y planes split it into a grid of cells. Every cell's x and y bounds are
///      either a cut plane (a vertical face) or P's own side (keeping P's lean, rescaled to the
///      band).
///   3. A cell inside C is dropped; every other cell becomes a piece.
///   A cut plane x = c may not cross P's own sloped x side within a band: either c lies on the
///   same side of that side over the band's whole height, or the bake fails with "structure <i>
///   cut <k>: plane x = <c> mm crosses the host's sloped side between z = <a> and <b> mm" (same
///   for y). A cut that overlaps no piece fails "structure <i> cut <k> misses its host". A host
///   that loses all its volume fails "structure <i> is cut away entirely".
///   Every piece is a k_box with the host's yaw, style and kind-independent fields, its centre
///   and half extents the cell's bottom rectangle and z range (mapped back to world), its four
///   insets such that `boxSectionAt(piece, z)` equals the cell's section at every z, and
///   `grid_offset = piece local centre - host local centre (+ host's own grid offset)`.
///   No cuts -> {host} unchanged. Pieces come in a fixed order: by band bottom-up, then x, then y.
///   Pure.
/// \pre `host.kind == StructureKind::k_box`, `boxShapeValid(host)`, every cut half extent > 0.
/// \throws std::runtime_error with the messages above (the bake's fail()).
[[nodiscard]] std::vector<StructurePrimitive> expandBoxCuts(StructurePrimitive const& host,
                                                            std::vector<BoxCut> const& cuts,
                                                            std::size_t structure_index);
```

Why the full cell grid instead of the minimum piece count: every edge of every piece then lies either entirely on the host's outer silhouette or a cut's rim (a real crease), or entirely on a seam between two coplanar piece faces (hidden by `creaseContinues`).
With one cut there are at most 26 pieces (the DC tunnel gives 8). With several cuts, T-junction seams remain hidden because each of `creaseContinues`' three samples lands on some neighbouring coplanar face.

### Bake wiring

In `placeStructures`:

1. Resolve the host's style and `ground_relative` z at the host centre (as today).
2. Call `expandBoxCuts`.
3. Push each piece, then its mirror copies (`reflectStructureX/Y`) under the host's `mirror` flag.

The seam warning stays per host. The piece count changes structure indices, so the bake's structure-index messages name the authored index.

### Render

- `structure_mesh.cpp` box/wedge `local_position` = local (x, y, z) + (grid_offset_x, y, z).
- Nothing else: seam outlines are already removed by `creaseContinues`.
- Update the `buildStructureMesh` Doxygen: "a box's or wedge's `local_position` includes its `grid_offset_*`".

### Editor

- `model.js` carries `cuts` (array of `{center_mm, half_mm}`) on box records in both directions, omitted when empty.
- `editor.js` inspector shows the cuts as an editable JSON text field (array) on a box, with a parse error shown inline.
- `views.js` plan view draws each cut's footprint dashed inside its host (yawed with it).

### DC T2

Each flagstand's four boxes become one box (yaw -30 deg, `ground_relative`, same plan-view centre as today's base):

- half (8000, 8000, 12000), centre z 12000 (0..24 m), `"top_scale": 0.9`;
- `"cuts": [{"center_mm": [0, 0, 7500], "half_mm": [2500, 9000, 2500]}]`: the 5 m wide, 5 m high tunnel from 17 m to 22 m along local y, through the tower.

The cut's x planes (±2500) never meet the sloped sides (≥ 7200 from the axis), so the bake accepts it. The pieces are 8 boxes; the bottom-middle piece is centred on the tower in plan view, so the pedestal test still holds. Flags unchanged (z 17000 ground-relative = the tunnel floor).

### Invariants

- Sim: maps change only through their baked boxes.
- Kernel hash unchanged: the kernel scenario builds its own box.
- `stepWorld` untouched.
- No new dependency edge: `map_compile_lib` already depends on `:world`; it gains `:structure_reflect` in T1.

### Public API sketch

`BoxCut`, `StructurePlacement::cuts`, `expandBoxCuts` (Doxygen above), the three `grid_offset_*` fields (comment above), the amended `flipLocalY` and `buildStructureMesh` Doxygen.

## Acceptance criteria

1. `expandBoxCuts` meets its contract.
   - For sampled points, `structureContainsPoint` of the union of pieces equals "inside host and not inside any cut" (surface excepted within 1 mm).
   - Pieces do not overlap (no sampled point strictly inside two pieces).
2. The bake errors fire with the quoted messages: non-box cut, crossing a sloped side, missing the host, cutting away everything, non-positive half.
3. In the baked mesh of a cut host, no outline lies on a seam: every edge that lies inside the host's outer face or inside a cut's face (not on its boundary) is `k_no_edge_mm` on every vertex.
   Every outer silhouette edge of the host and every rim edge of the cut keeps its outline.
4. The grid of every piece is the host's grid: `local_position` of a piece vertex equals the host-local coordinate of that point.
5. Mirror copies of pieces obey the T1 reflection relation, including `grid_offset_y` negation.
6. DC T2 bakes with one cut tower per flagstand.
   - The tunnel is open: points at the flag, 2.5 m above it, are air.
   - The tower is solid beside and above the tunnel.
   - The tower is 10 % narrower on top.
   - `classic_maps_test` stays green.
7. The editor round-trips `cuts` and draws them.
8. Kernel hash unchanged; all gates green.

## Test contract

- **`expandBoxCuts`:**
  - Classes:
    - no cuts;
    - a cut fully inside (a cavity: 26 pieces);
    - a through-tunnel along one axis (8 pieces);
    - a cut through two axes (a slot);
    - a cut overlapping a corner;
    - a cut touching the host only on a face (misses -> error);
    - a cut covering the host (error);
    - a tapered host with a tunnel whose planes stay inside;
    - a tapered host whose cut plane crosses the sloped side (error, message names the plane);
    - two cuts in sequence;
    - a yawed host.
  - Relations: the containment equality and the non-overlap from Acceptance 1 over a sampled grid; piece order as documented; every piece `boxShapeValid`; style and yaw copied.
  - Precondition violations (non-box host) are undefined at the API; the bake path tests the error text instead.
- **Mesh** (`structure_mesh_test.cc`), for the through-tunnel on a tapered host:
  - the Acceptance 3 outline rule on every vertex of every face;
  - the grid rule of Acceptance 4 (vertex `local_position` equals its host-local coordinate within 0.01 mm).
- **`flipLocalY`:** negates `grid_offset_y_mm` only.
- **Bake** (`map_compile_test.cc`): manifest with `cuts` on a box bakes the expected piece count; on a wedge fails; mirror expansion of a cut host yields 4x the pieces under `mirror: "ne"`.
- **DC T2** (`classic_maps_test.cc` or a new DC case): Acceptance 6 as relations (tunnel open, sides solid, top narrower by 0.9 within 1 mm).
- **Smoke:** none beyond the map tests.
- **Must not test:** the exact DC coordinates; piece counts of configurations not listed.

## Playtest steps

Area MAP. `map_path maps/dangerous_crossing_t2.fpsmap`, 3D, mesh suits.

- At each flagstand: one tapered tower with a tunnel at flag height; no lines across the tower faces at the tunnel's floor or roof height or at its side planes. The tunnel's own rim edges show their crease lines.
  - Wrong: seam lines, grid jumps at seams.
  - Over-corrected: tunnel edges without outline.
- Ski or fly through the tunnel and grab the flag: no snag at seams on the floor; capping from the tunnel works.
- Light and heavy: stand on the tower top and on the tunnel floor, walk across where pieces meet: no hop or jitter.
- Editor: open DC T2: each tower shows its dashed cut; edit a cut's height, save, bake, reopen: kept.

## Sequencing

1. `grid_offset_*` fields, fpsmap write/read, `flipLocalY` update. Maps rebake; no visual change.
2. Mesh `local_position` offset.
3. `BoxCut`, `StructurePlacement::cuts`, manifest parse/serialize (export writes pieces, no cuts), the errors on parse.
4. `expandBoxCuts` and its wiring into `placeStructures`.
5. Editor.
6. DC T2 source.
7. Tester.

Each step builds green on its own. This plan runs alone in the T chain.

## Out of scope / follow-ups

- Cylindrical cuts (round tunnels), cuts of frustums/wedges.
- An editor 3D preview of cut pieces.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (DC numbers derived from its source; 26/8 piece counts follow from the rule).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (bake-time only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
