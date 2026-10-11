# PLAN-tapered-box: boxes whose top face is smaller (or larger) than the bottom

Status: ready (developer approved 2026-10-11; first of the skatepark chain T1-T5)
High pair: no
Backlog source: docs/backlog/add-attachment-playtest-map.md:
> * add trapezoid rectangles (i.e., with one face smaller than its opposite), test on same map, towers are 10% smaller on top than on bottom

("same map" = dangerous_crossing_t2.)
Concept sources: TARGET.md item 5 "primitive structures beyond the heightmap (buildings/half-pipes/caves)". No CSV row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## The skatepark chain (context for every plan in it)

The backlog draft is split into five plans, merged strictly in this order. They share `structure_primitive.hpp`, `map_data.cpp`, `map_compile_lib.cpp`, `structure_mesh.cpp` and the editor's `model.js`.

1. **T1 PLAN-tapered-box** (this): per-side top insets on `k_box`, plus mirror helpers that keep a primitive's local-y asymmetry.
2. **T2 PLAN-structure-cuts**: bake-time box cuts ("extrude a shape from another") that emit seam-free pieces; DC T2 flagstands rebuilt as one tower with a tunnel.
3. **T3 PLAN-pipe-slope-bend**: sloped pipes, the `k_bend` torus/bowl primitive, `bowl_ends`, joined ends without seams.
4. **T4 PLAN-region-style**: per-region wall colours with outlines (neon canyon and entrance rims).
5. **T5 PLAN-skatepark-map**: the generated map that uses all of the above.

## Goal

Map makers get towers that narrow (or widen) toward the top: one box whose top face is inset per side.
A side can stay vertical while the others lean, which T2's cuts need: a cut piece's cut face is vertical, its outer face keeps the host's lean.
Collision, spawning, rendering (3D and the 2D slice), the overview footprint, the map editor and mirroring all honour it.

## Scope

- In:
  - Four `top_inset_*` fields on `StructurePrimitive` (box only).
  - Manifest keys `top_inset_mm` and `top_scale`; export; fpsmap.
  - Containment, capsule collision, surface-contact bounds, spawn top height, footprint.
  - 3D mesh, including crease suppression through the existing `creaseContinues`; the 2D slice.
  - Editor round trip.
  - Public reflection helpers that are correct for local-y-asymmetric primitives.
  - DC T2: both flagstand towers 10 % smaller on top.
- Out:
  - Tapered wedges, arcs and frustums (the frustum already tapers).
  - Pitch/roll (issue 26-07-20-01 (a)).
  - Cuts (T2); any change to other structure kinds.

## Current state

- `src/unbound/world/structure_primitive.hpp`: `StructurePrimitive` is flat POD. A `k_box` reads `half_x/y/z_mm`, `yaw_rad` and `center_*`.
- Per-kind switches on `StructureKind`:
  - `world/structure_contains.cpp` (`structureContainsPoint`), `world/structure_footprint.cpp` (`structureFootprint`, convex quad + top z);
  - `world/map_data.cpp` (fpsmap write/read l. ~210-240 / ~420-455, and the internal `structureTopMm` behind `spawnSurfaceHeight`);
  - `world/map_compile_lib.cpp` (`parseStructure` l. ~435, `structureToJson` l. ~1140, internal `reflectX`/`reflectY` l. ~558);
  - `physics/collision.cpp` (`capsuleBoxOverlap`, dispatch l. ~730), `physics/surface_contact.cpp` (`boundingSphere`);
  - `render/structure_mesh.cpp` (`addBox` l. 279, planar faces for `creaseContinues`), `render/renderer.cpp` (2D slice l. ~815: a box cut is "an exact rectangle");
  - `world/gen_rolling_hills.cpp` and `physics/flag_hit_volume.cpp` build plain boxes (unaffected: insets default 0).
- The reflection comment (map_compile_lib.cpp l. 555) assumes every primitive is symmetric across its local x-z plane. A box with unequal `neg_y`/`pos_y` insets breaks that.
- Editor (`maps/tools/editor/`): `model.js` `structureRecordFromManifest`/`structureRecordToManifest` rebuild records per kind and drop unknown keys. `geometry.js` (extents l. ~94), `views.js` (plan drawing, handles), `editor.js` (inspector, l. ~1057 per kind).
- DC T2 source `maps/dangerous_crossing_t2_source/dangerous_crossing_t2.json`. Each flagstand is four boxes, all yaw -30 deg and `ground_relative`:
  - base: half (8000, 8000, 8500), centre z 8500;
  - roof: half (8000, 8000, 1000), centre z 23000;
  - two side walls: half (2750, 8000, 2500) at local x ±5250 from the base centre.

  Team 1's base is at (-276909, 207193), team 2's at (222192, -123443).
- `classic_maps_test.cc` `HasAPedestalBoxUnderEachFlag` wants a `k_box` centred within 1 mm (plan view) of each flag.
- STATUS "Structures" (l. 36): "yaw-only box, wedge, pipe, frustum, sphere".

## Design

### Data

`structure_primitive.hpp`, new fields after `top_radius_mm`:

```cpp
// Box: how far each side of the top face sits inward of the bottom face's side, measured
// horizontally in the yaw-local frame (negative = outward, the top overhangs). The side face at
// local -x runs from x = -half_x_mm at z = -half_z_mm to x = -half_x_mm + top_inset_neg_x_mm at
// z = +half_z_mm; likewise +x (x = half_x_mm - top_inset_pos_x_mm at the top), -y and +y. All four
// 0 = a plain box. Read only for k_box.
double top_inset_neg_x_mm = 0.0;
double top_inset_pos_x_mm = 0.0;
double top_inset_neg_y_mm = 0.0;
double top_inset_pos_y_mm = 0.0;
```

The `StructureKind::k_box` enumerator comment becomes "Oriented block, yawed about +z; its top face may be inset per side (a tapered tower)".

New pure header `src/unbound/world/box_section.hpp` with `box_section.cpp`, both added to the existing `//src/unbound/world:world` target (`structure_primitive.hpp` lives there, and `map_data.cpp`'s `structureTopMm` in the same target needs it; a separate target would cycle):

```cpp
/// \brief A box's horizontal cross-section at one local height, in its yaw-local frame (mm).
struct BoxSectionMm {
    double min_x_mm = 0.0;
    double max_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_y_mm = 0.0;
};

/// \brief The local cross-section of `box` at local height `local_z_mm`.
/// \detail With t = (local_z_mm + half_z_mm) / (2 * half_z_mm): min_x = -half_x + t *
///   top_inset_neg_x, max_x = half_x - t * top_inset_pos_x, min_y = -half_y + t * top_inset_neg_y,
///   max_y = half_y - t * top_inset_pos_y. Linear in local_z; outside [-half_z, half_z] it
///   extrapolates (callers clamp). All insets 0 -> (-half_x, half_x, -half_y, half_y) at every
///   height. Pure.
/// \pre `box.half_z_mm > 0`.
[[nodiscard]] BoxSectionMm boxSectionAt(StructurePrimitive const& box, double local_z_mm);

/// \brief Whether any of `box`'s four top insets is non-zero. Pure.
[[nodiscard]] bool boxIsTapered(StructurePrimitive const& box);

/// \brief Whether `box`'s top extents are positive: `2 * half_x_mm - top_inset_neg_x_mm -
///   top_inset_pos_x_mm > 0` and the same in y, and every half extent > 0. The bake refuses a box
///   that fails this. Pure.
[[nodiscard]] bool boxShapeValid(StructurePrimitive const& box);
```

New pure header `src/unbound/world/structure_reflect.hpp` (new target `//src/unbound/world:structure_reflect`, deps `:world`; `map_compile_lib` and the tests depend on it). It replaces the internal `reflectX`/`reflectY` in `map_compile_lib.cpp`, which now calls these:

```cpp
/// \brief `s` with its local y axis reversed in place (centre and yaw unchanged): the shape
///   mirrored across its own local x-z plane.
/// \detail k_box: swaps top_inset_neg_y_mm and top_inset_pos_y_mm. Every other kind is already
///   symmetric across its local x-z plane and comes back unchanged. (T3 extends this rule to the
///   arc's slope and the bend.) Pure.
[[nodiscard]] StructurePrimitive flipLocalY(StructurePrimitive s);

/// \brief `s` reflected across the world plane x = 0.
/// \detail centre_x negated, yaw -> pi - yaw, then flipLocalY (a world reflection is a rotation
///   plus a local-y flip). So for every point p: structureContainsPoint(reflectStructureX(s),
///   (-p.x, p.y, p.z)) == structureContainsPoint(s, p). Pure.
[[nodiscard]] StructurePrimitive reflectStructureX(StructurePrimitive s);

/// \brief `s` reflected across the world plane y = 0: centre_y negated, yaw -> -yaw, then
///   flipLocalY; the same containment relation with (p.x, -p.y, p.z). Pure.
[[nodiscard]] StructurePrimitive reflectStructureY(StructurePrimitive s);
```

### Algorithms (per switch site)

- **`structureContainsPoint`, `k_box`:** in the local frame, `|local z| <= half_z` and local (x, y) inside `boxSectionAt(box, local z)` (surface inclusive). Update the Doxygen.
- **`capsuleBoxOverlap`** (`physics/collision.hpp`): same signature, now a convex hexahedron with six planar faces. Doxygen gains:
  - "A tapered box (`boxIsTapered`) is the convex solid whose horizontal section at local height z is `boxSectionAt(box, z)`; its four side faces are planar (a side's bottom and top edges are parallel lines).
  - Outside: true when the axis segment comes closer than `radius`; penetration = radius - distance, the normal points from the nearest solid point toward the segment, the contact is that point.
  - Axis inside the solid: pushed out through the face of least depth at the midpoint of the axis's overlap with the solid; penetration = radius + depth, the normal is that face's outward normal (tilted up for a positive inset), the contact is the exit point.
  - With all insets 0 the results are exactly today's plain-box results."

  The coder may implement the tapered case separately and keep the existing plain-box code path untouched for `!boxIsTapered`. That is the simplest way to guarantee the regression clause and an unchanged kernel hash.
- **`surface_contact.cpp` `boundingSphere`, box:** half extents per axis = max(bottom, top) extent (a negative inset widens the top).
- **`structureFootprint`:** the local rectangle with per-side max of bottom and top extent, top z = centre + half_z.
- **`map_data.cpp` `structureTopMm`, box:** inside the top rectangle -> top z. Inside the larger footprint but outside the top rectangle -> the highest local z at which (x, y) is still inside `boxSectionAt`, i.e. where it meets a sloped side (for a positive inset); outside -> nullopt. A negative-inset (overhanging) side gives the top z wherever the point is under the top face.
- **`structure_mesh.cpp` `addBox`:** eight corners from `boxSectionAt(±half_z)`; six faces through `addFacetedQuad` (so every face is a `StructurePlanarFace` and `creaseContinues` keeps working). `local_position` = local (x, y, z) as today. Normals per face, outward.
- **`renderer.cpp` 2D slice, box:** a plain box keeps the exact rectangle. A tapered box draws the exact convex polygon in which the slice plane cuts the hexahedron (intersect the 12 edges with the plane, order the points around their centroid).
- **`map_compile_lib.cpp`:**
  - `parseStructure` box accepts either `"top_inset_mm": [neg_x, pos_x, neg_y, pos_y]` or `"top_scale": s` with `0 < s`. `top_scale` sets every inset to `(1 - s) * half` of its axis; `s > 1` gives negative insets.
  - Both keys -> fail "structure.top_inset_mm and structure.top_scale are exclusive". Either key on a non-box -> fail. `!boxShapeValid` -> fail "structure top face has no area".
  - `structureToJson` writes `top_inset_mm` when `boxIsTapered` (never `top_scale`).
  - Mirror expansion uses `reflectStructureX/Y`.
- **fpsmap** (`map_data.cpp` write/read): the four doubles after `top_radius_mm`. Unversioned dev format, so every map is rebaked by the genrules.
- **Editor:**
  - `model.js` carries `top_inset_mm` for boxes both ways (four numbers, default `[0,0,0,0]`, omitted when all zero; `top_scale` read from a manifest converts to insets).
  - `editor.js` inspector shows four number fields for a box.
  - `geometry.js`: box extents use the per-side max.
  - `views.js`: the plan view draws the top rectangle dashed inside the box outline.

### DC T2 (both flagstands, local frame of each base box, yaw -30 deg)

- Base box: `"top_scale": 0.9` (top half 7200 x 7200).
- Roof: half (7200, 7200, 1000), same centre.
- Side walls: local x span from ±2500 to ±7200, so half (2350, 7200, 2500) at local x ±4850 from the base centre. World centre = base centre + R(yaw) * (±4850, 0).
- Keep each box's existing z and `ground_relative`.
- The pedestal test still finds the base box.

T2 later replaces these four boxes with one cut tower.

### Dependencies and invariants

- `box_section` joins `:world` (every consumer already depends on `:world`). New target `:structure_reflect` (deps `:world`), used by `:map_compile_lib` and tests.
  - `physics -> world` and `render -> world` already exist (MAP.md), so no new module edge.
- No sim behaviour change for existing maps: every shipped box has zero insets except DC T2's flagstands, and the kernel scenario's box is plain, so `k_kernel_identity_hash` stays.
- DC T2's geometry changes. No test pins its tower shape beyond the pedestal test.

### Public API sketch

The three `box_section.hpp` functions, the three `structure_reflect.hpp` functions and the field comment above, with their Doxygen, plus the amended Doxygen of:

- `structureContainsPoint` ("Box: inside `boxSectionAt(local z)` for |local z| <= half_z; a plain box as before");
- `capsuleBoxOverlap` (as quoted in Algorithms);
- `structureFootprint` ("a box's quad is the per-side max of its bottom and top extents");
- `buildStructureMesh` ("a box emits its six planar faces from `boxSectionAt(±half_z)`; every one is a StructurePlanarFace");
- `spawnSurfaceHeight` (no signature change; its Doxygen names the tapered top rule).

## Acceptance criteria

1. Every listed switch handles tapered boxes. Plain boxes behave and render exactly as before (existing tests green unchanged).
2. `structureContainsPoint`, `capsuleBoxOverlap`, `structureFootprint`, `spawnSurfaceHeight`, the 3D mesh and the 2D slice all agree on one solid: the section at height z is `boxSectionAt(z)`. This holds for positive, negative and mixed insets and for every yaw.
3. For every kind and every point, mirroring keeps containment (`reflectStructureX/Y` relation), including a box with unequal y insets. The bake's mirror expansion uses them.
4. Manifest: `top_inset_mm` and `top_scale` parse as specified; the exclusivity, non-box and no-area errors fail the bake with the quoted messages; export writes `top_inset_mm` and re-parses to the same primitive.
5. The editor opens, shows, edits and saves the insets of DC T2 without loss.
6. DC T2 bakes. Each flagstand base is 10 % narrower at its top than at its bottom (both axes), and roof and walls sit within the top face.
7. Kernel hash unchanged. `bazel test //...`, `//:smoke`, `scripts/dependency-graph.sh --check`, `unused_deps.py --check` and `check_docs_refs.py --check` are all green.

## Test contract

- **`boxSectionAt`:** at -half_z equals the bottom rectangle; at +half_z the inset top; linear in between (midpoint is the average); zero insets constant. Precondition `half_z > 0` is undefined: do not test it.
- **`boxIsTapered` / `boxShapeValid`:** any single non-zero inset -> tapered; insets summing to the full width in x or y -> invalid; a zero half extent -> invalid.
- **`structureContainsPoint` (tapered):**
  - points just inside and outside each sloped face at three heights;
  - top-face centre inside, just above outside;
  - a negative-inset overhang point inside near the top and outside near the bottom;
  - yawed copies agree with the unyawed result in the local frame.
- **`capsuleBoxOverlap`:**
  - Regression: random-but-seeded capsules against plain boxes give identical outputs to a hand-built expectation for the classes the existing tests cover; the existing tests stay as they are.
  - Tapered:
    - resting on the top face -> normal +z;
    - against a sloped side -> normal equals that face's outward normal (relation: perpendicular to the face's two edge directions, pointing away from the centre);
    - axis inside near a side -> pushed out through that side;
    - outside -> distance = radius - penetration matches the distance to the solid computed independently from the face planes for a configuration whose nearest feature is a face.
  - Outputs untouched on a false return.
- **`flipLocalY` / `reflectStructureX/Y`:** the containment relation over sampled points for every kind (box plain, box with asymmetric insets, wedge, arc, frustum, sphere); a double reflection returns the original containment.
- **`structureFootprint`:** contains the plan projection of sampled solid points for a positive and a negative inset box.
- **`spawnSurfaceHeight`:** a map with one tapered box, a point over the top face -> top z; over the sloped rim -> strictly between bottom and top z and on the sloped face (`structureContainsPoint` at that z true, 1 mm above false).
- **`buildStructureMesh`:**
  - a tapered box has 6 faces (12 triangles); every vertex lies on the solid's surface; face normals point away from the box centre;
  - two tapered boxes sharing a coplanar sloped face region: the shared edge is `k_no_edge_mm` (via `creaseContinues`).
- **Manifest** (`map_compile_test.cc`): the parse and error classes in Acceptance 4; the export round trip.
- **DC T2:** the baked map's flagstand base boxes have `boxIsTapered` and each top extent is 0.9 x its bottom extent (relation, tolerance 1 mm); the pedestal test stays green.
- **Smoke:** none new (map tests cover the bake path).
- **Must not test:** literal DC coordinates beyond the 0.9 relation; tessellation counts of other kinds.

## Playtest steps

Area MAP. Server `map_path maps/dangerous_crossing_t2.fpsmap`, 3D, any suit.

- Fly to a flagstand: the tower visibly narrows toward the top, the roof and walls sit on it without overhang.
  - Wrong: straight tower, floating roof edge, z-fighting.
  - Over-corrected: lean visible from across the map.
- Ski off the tower top across a sloped side: you slide down the face like a steep ramp (no snag at the face edges).
- Wall-lock (ski + side key) on a tower side: the lock holds along the slanted face.
- 2D view (`view_mode` 2D) through a flagstand: the tower's cut is a trapezoid, not a rectangle.
- Editor (`./run_map_editor`, open dangerous_crossing_t2): the base box shows four inset fields and a dashed top outline; change one, save, reopen: kept.

## Sequencing

1. `structure_primitive.hpp` fields; `box_section.hpp/.cpp` in `:world`, `structure_reflect.hpp/.cpp` with its target; `map_compile_lib.cpp` mirror expansion switched to the new reflect functions. Builds green; no behaviour change.
2. fpsmap write/read of the insets. All maps rebake.
3. `structureContainsPoint`, `structureFootprint`, `structureTopMm`, `boundingSphere`.
4. `capsuleBoxOverlap` tapered path.
5. Mesh `addBox` and the 2D slice.
6. Manifest parse/export and errors.
7. Editor (`model.js`, `editor.js`, `geometry.js`, `views.js`).
8. DC T2 source edit.
9. Tester.

Steps 3-7 each build on their own after 1-2. This plan runs alone in the T chain (shared files with T2-T5).

## Out of scope / follow-ups

- Tapered wedges, and a "top_scale" kept in exported manifests.
- Issue 26-07-20-01 stays open.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (backlog 10 %; DC numbers derived from the source file).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (plain boxes unchanged; kernel hash unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
