# PLAN-pipe-slope-bend: sloped half-pipes, curved connectors and bowl ends

Status: ready (developer approved 2026-10-11; T3 of the skatepark chain, runs after PLAN-structure-cuts is merged)
High pair: yes (new exact collision for a new primitive and a sim-visible change to the pipe test; the reviewer must check the geometry)
Backlog source: docs/backlog/add-attachment-playtest-map.md:
> * from the hills, there are 300m long tilted-downwards half pipes ...
> * in the ground, there are different half-pipe shapes, straight, curved, etc. => we will need an extension of the half-pipe shape to allow corners (n degrees, e.g., 90 degrees), i.e., connectors between straight parts; also the start/end shall not have a straight wall but continue the curvature to a round bowl shaped end.

Concept sources: TARGET.md item 5 ("half-pipes"). Issue `low-26-07-20-01` (a) asks for 3-axis orientation and "pipe corner primitives". This plan delivers the corner primitive and a sloped pipe, but not pitch/roll. The issue stays open for (a)'s orientation part and (b).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The skatepark chain T1-T5 is described at the top of PLAN-tapered-box.md. This plan needs T1's `flipLocalY`/`reflectStructure*` and T2's `grid_offset_*`.

## Decisions (developer, 2026-10-11)

- P1 Tilted pipes are **sheared, not pitched**. `k_arc` gains `slope`: its axis rises `slope` mm per mm along local +y, while every cross-section stays in a vertical plane (local y = const).
  An upright capsule still meets exactly one cross-section, so the existing 2D pipe test stays exact in position. The contact normal is lifted to the true 3D surface normal.
  At the skatepark's 1/3 slope the cross-section measured perpendicular to the pipe is 5 % narrower; that is accepted.
- P2 Corners and bowls are one new primitive, **`k_bend`**: the pipe's cross-section revolved about a vertical axis.
  - Centreline radius R > 0 is a corner, `bend` radians long.
  - R = 0 with the outward half of the cross-section, revolved by pi, is a bowl end.
- P3 **No seams**: an arc end and a bend end that coincide are "joined". The mesh then draws no end ring/cap there and no outline on the shell rim at that end, and the bend's along-grid continues the arc's.

## Goal

Map makers can build ski lines: long downhill half-pipes, L and U turns, and pipes that end in a rounded bowl instead of a cut wall. Riding (ski, wall lock, landing) works on all of them as on today's pipes.

## Scope

- In:
  - `k_arc` `slope`.
  - New `StructureKind::k_bend` with containment, capsule collision, contact bounds, spawn top, footprint, mesh, 2D slice, fpsmap, manifest, export, editor and mirror.
  - Bake-time joined-end detection.
  - The manifest helper `bowl_ends` on arcs.
- Out:
  - Sloped bends (helical turns) and bowl ends on sloped pipes (the bake refuses both).
  - Pitch/roll.
  - Banked turns.
  - Changing the existing arc behaviour at slope 0 (must stay bit-identical).

## Current state

- `k_arc` (`world/structure_primitive.hpp`): a thick-walled pipe whose axis runs along local y through the centre, length `length_mm`.
  - The cross-section lies in the local x-z plane: ride radius `radius_mm`, wall `thickness_mm` on the non-ride side, angles from straight below toward local +x (`sweep_start_rad`, `sweep_rad`), `arc_concave`, `arc_edge` lips.
  - Ends are the planes local y = ±length/2.
- Collision `capsuleArcOverlap` (`physics/collision.hpp/.cpp`): the upright capsule in the yaw-local frame lies in one cross-section plane, so the test is 2D in (x, z).
- `structureContainsPoint` (`world/structure_contains.cpp`), `structureFootprint`, `map_data.cpp` `structureTopMm` (an arc's top = outer ring), `surface_contact.cpp` `boundingSphere`.
- `render/structure_mesh.cpp`:
  - `addArcShell`, `addArcEndRing`, `addArcEndCap`, `arcGridLocal` (grid coordinate = arc length from sweep start, axis position, radial);
  - arc crease edges: shell rims at each end, end rings, sweep-end edges, lips.
- `render/renderer.cpp` 2D slice: an arc is drawn as its bounding cross-section.
- `map_compile_lib.cpp` `parseStructure` `"arc"` keys: `radius_mm length_mm sweep_deg sweep_start_deg concave thickness_mm edge`.
- After T1/T2: `flipLocalY`, `reflectStructureX/Y` (`world/structure_reflect.hpp`); `grid_offset_*_mm` (render only).
- Editor arc record fields in `model.js`, inspector in `editor.js`, extents in `geometry.js`, plan drawing in `views.js`.

## Design

### Data (`structure_primitive.hpp`)

- `StructureKind::k_bend = 5`, documented as: "A pipe cross-section (the arc's: ride radius, thickness, sweep, concave, edge) revolved about the vertical axis through (center_x, center_y) by `bend_rad`, its centreline a horizontal circle of radius `bend_radius_mm` at z = center_z.
  At revolution angle phi (0 at the yaw direction, counter-clockwise seen from +z) the cross-section lies in the vertical half-plane along u(phi) = (cos(yaw+phi), sin(yaw+phi)), with the arc's local +x = u(phi) and local +z = up, centred bend_radius_mm out along u.
  R > 0: a corner. R = 0: a bowl, whose cross-section must lie on the u side (angles within [0, pi])."
- New fields:

```cpp
// Arc: the axis rises `slope` mm per mm along local +y (a sheared pipe: every cross-section stays
// vertical, in its plane local y = const, lifted by slope * local y). 0 = level.
double slope = 0.0;
// Bend: centreline radius (0 = a bowl) and revolution angle in (0, 2*pi].
double bend_radius_mm = 0.0;
double bend_rad = 0.0;
// Arc and bend, render only: whether the start / end cross-section (arc: local y = -length/2 /
// +length/2; bend: phi = 0 / phi = bend_rad) is joined to another pipe's end (set by the bake):
// no end ring or cap there and no outline on the shell rims at that end.
bool start_joined = false;
bool end_joined = false;
```

- fpsmap: append these five after the grid offsets.
- `flipLocalY`:
  - arc: negate `slope`, swap the joined flags;
  - bend: `yaw -= bend_rad` (the range [0, θ] mirrored becomes [-θ, 0]), swap the joined flags.

  Its Doxygen gains these rules. `reflectStructureX/Y` keep their containment relation for every kind.
- Validity (bake-enforced; `\pre` of the geometry functions):
  - arc: as today;
  - bend: `radius_mm > 0`, `thickness_mm >= 0`, `0 < bend_rad <= 2*pi`, `sweep_rad > 0`;
  - bend with R > 0: `R >= radius_mm + (arc_concave ? thickness_mm : 0)` (the tube never crosses its own axis);
  - bend with R = 0: `sweep_start_rad >= 0` and `sweep_start_rad + sweep_rad <= pi`.

### Shared 2D cross-section kernel

Factor today's in-plane arc math out of `collision.cpp` into one internal function used by the arc and the bend. Its behaviour equals today's arc path, so at slope 0 the results are bit-identical:

```cpp
/// (internal, collision.cpp) The arc cross-section's 2D contact for a vertical segment at local
///   x = `s` spanning [z0, z1] (relative to the axis), inflated by `radius`: today's capsuleArcOverlap
///   plane math, returning in-plane normal (n_s, n_z), penetration and contact (s, z).
```

### Algorithms

**Sloped arc** (`slope != 0`). Everything works in the yaw-local frame, with the axis height at local y equal to `center_z + slope * y`.

- `structureContainsPoint`: today's test with the point's local z replaced by `z - slope * y`.
- `capsuleArcOverlap`: shift the segment by `-slope * y` and run the 2D kernel.
  - The 3D normal is (n_s, -slope * n_z, n_z) / k (local, then rotated by yaw), k = sqrt(1 + slope² n_z²).
  - Penetration = 2D penetration / k (first order in the surface's curvature along the pipe, which is zero; exact for the plane tangent at the contact).
  - Contact = the 2D contact lifted by slope * y.
  - At slope 0 the code path must produce the identical outputs (kernel hash).
- `boundingSphere`: reach = sqrt((r_out + |slope| * length/2)² + (length/2)²).
- `structureTopMm`: today's ring top + slope * local y.
- `structureFootprint`: unchanged in plan; top z + |slope| * length/2.
- Mesh: every shell, ring, cap and lip vertex z += slope * local y. Normals are recomputed per face from the lifted positions; the faces stay flat-shaded quads/triangles. Grid coordinate unchanged.
- 2D slice: the bounding cross-section at the slice's local y, lifted.

**Bend.**

- **`structureContainsPoint`:**
  - with d the horizontal distance from the bend axis and phi the point's angle from the yaw direction in [0, 2π), the point is inside iff phi ≤ bend_rad and (d - R, z - center_z) lies inside the cross-section;
  - surface inclusive;
  - d = 0 with R = 0: use u(0) as the radial direction.
- **`capsuleBendOverlap`** (new public, `physics/collision.hpp`):
  - If the capsule axis's angle phi is within [0, bend_rad]: run the 2D kernel at s = d - R on the vertical segment. The normal is (n_s * u(phi), n_z), the contact is lifted into 3D on u(phi).
  - Otherwise, take the nearer end plane (the vertical plane through the bend axis containing u(0) or u(bend_rad)):
    - project the segment onto it (a vertical segment at in-plane coordinate s' = signed distance along u minus R, perpendicular offset w);
    - solve the 2D kernel for the solid cross-section in that plane;
    - the distance is sqrt(d2² + w²). It is a hit when that is below `radius`, with penetration = radius - distance and the normal from the nearest point to the segment.
  - R = 0 and d = 0 uses u(0).
  - Outputs only on a true return.
- **`capsuleStructureOverlap`** dispatches `k_bend`.
- **`boundingSphere`:** centre = bend centre, reach = sqrt((R + r_out)² + r_out²).
- **`structureTopMm`:** inside the plan-view annulus sector [R - r_out, R + r_out] (or the disc of radius r_out for R = 0) over [0, bend_rad]: z centre + sqrt(r_out² - (d - R)²) (the outer ring, as the arc). Otherwise nullopt.
- **`structureFootprint`:** the convex quad = the bounding rectangle of the sector in the bend's yaw frame. Top z = centre + r_out.
- **Mesh:**
  - Revolve the cross-section's shells, lips and (unless joined) the end rings/caps at phi = 0 and phi = bend_rad.
  - Use `k_arc_segments` steps around the cross-section and `max(2, ceil(bend_rad / (pi/12)))` steps around the revolution (15° per step).
  - Grid coordinate = (arc length around the cross-section as the arc's, the centreline arc length max(R, radius_mm) * phi + grid_offset_y_mm, radial).
  - Crease edges as an arc's: shell rims at unjoined ends, sweep-end edges, lips. Never a revolution seam.
- **2D slice:** the bend's bounding cross-section where the slice plane crosses its footprint (like arcs today).

**Joined ends (bake)**, in `map_compile_lib.cpp` after mirror expansion, over all arcs and bends:

- Two ends join when all of these hold:
  - their end-cross-section centres coincide within 1 mm;
  - their outward travel directions are opposite within 1e-6 (arc: ∓ local y at its start/end; bend: -tangent at phi = 0, +tangent at bend_rad);
  - they have equal `radius_mm`, `thickness_mm` and `arc_concave`;
  - each one's cross-section angle range, mapped onto the other's local x, matches within 1e-6 rad. A bowl's two ends together match one arc end: the bowl's phi = 0 half-plane covers the arc's +x half and its phi = pi half-plane the -x half.
- Both ends get `*_joined = true`.
- A bend joined at its start to an arc's end gets `grid_offset_y_mm` = that arc's end axis coordinate (+length/2 + its own offset), so the along-grid continues.
- Slope ≠ 0 arcs never join (P1 Out).

**Manifest.**

- arc: `"slope": s` (default 0) and `"bowl_ends": "none" | "start" | "end" | "both"` (default none).
- `bowl_ends` requirements:
  - `slope == 0`, else fail "structure.bowl_ends needs a level pipe";
  - a cross-section symmetric about straight-down (`sweep_start == -sweep/2`), else fail "structure.bowl_ends needs a sweep centred below the axis";
  - `sweep_rad <= pi`.
- Each requested bowl is a `k_bend` with:
  - R = 0, `bend_rad = pi`;
  - cross-section `sweep_start = 0`, `sweep = sweep_rad / 2`, same radius, thickness, concave and edge;
  - centre = the arc's end axis point;
  - yaw such that the bowl's counter-clockwise half-turn sweeps beyond the end: u(0) = the arc's local +x at its end (+y end), the arc's local -x at its start (-y end).

  The join pass then joins it.
- New kind `"bend"` keys: `center_mm yaw_deg radius_mm thickness_mm concave sweep_start_deg sweep_deg edge bend_radius_mm bend_deg`, plus the common `ground_relative`, `mirror` and colours.
- Validity failures name the rule.
- Export: arcs write `slope` when non-zero (never `bowl_ends`; their bowls export as bends); bends write their keys.

**Editor:** `model.js` arc `slope`, `bowl_ends`, and the full bend record; `editor.js` inspector fields; `geometry.js` bend extents (sector bounding box) and sloped arc z extents; `views.js` plan view draws a bend as its centreline arc with the tube's half-width band.

### Invariants

- At slope 0 and with no bends, collision and containment outputs are identical, so `k_kernel_identity_hash` stays.
- Maps containing bends or sloped arcs simulate deterministically (pure double math, as existing structures do).
- `k_bend` is a new enum value: every `switch` on `StructureKind` must handle it (the compiler flags misses).

### Public API sketch

- `StructureKind::k_bend` and the five fields (comments above).
- `capsuleBendOverlap`:

```cpp
/// \brief Whether the upright capsule overlaps `bend` (a StructureKind::k_bend: the arc's
///   cross-section revolved about a vertical axis).
/// \detail Exact. Capsule axis within the revolution range [0, bend_rad] (its angle about the bend
///   axis from the yaw direction): solved in the meridian half-plane through the bend axis and the
///   capsule axis, where the bend's section is the arc cross-section centred bend_radius_mm out;
///   the in-plane normal is lifted along u(phi). Outside the range: against the nearer end
///   cross-section (a planar region), distance combined from the in-plane and perpendicular
///   offsets. Outputs (normal from the solid toward the capsule axis, penetration, nullable
///   contact) written only on a true return. R = 0 and a capsule on the bend axis use u(0).
/// \pre `bend.kind == k_bend` and the bend validity rules above; capsule axis upright.
bool capsuleBendOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                        Length radius, StructurePrimitive const& bend, Vec3<double>* normal,
                        Length* penetration, Vec3<Length>* contact_point);
```

- Amended Doxygen:
  - `capsuleArcOverlap`: the slope paragraph with the normal and penetration formulas.
  - `structureContainsPoint`: the slope and bend rules.
  - `structureFootprint`, `buildStructureMesh`: the bend tessellation, grid, creases and joined ends.
  - `flipLocalY`: arc slope and bend yaw.
- Bake-side public:

```cpp
/// \brief Marks joined ends in `structures` (arcs and bends) per the rule above, in place, and
///   sets a bend's along-grid offset from the arc it continues. Pure apart from the in-place
///   write.
void markJoinedPipeEnds(std::vector<StructurePrimitive>* structures);

/// \brief The bowl bends `bowl_ends` adds to level arc `arc` (0, 1 or 2, start first).
/// \pre `arc.kind == k_arc`, `arc.slope == 0`, sweep centred below the axis, `sweep_rad <= pi`.
[[nodiscard]] std::vector<StructurePrimitive> bowlEndsFor(StructurePrimitive const& arc,
                                                          bool at_start, bool at_end);
```

## Acceptance criteria

1. A sloped arc's containment, collision, top height, footprint, bounds, mesh and 2D slice agree on the sheared solid. Slope 0 is bit-identical to today (existing arc tests green unchanged; kernel hash unchanged).
2. `capsuleArcOverlap` on a sloped concave half-pipe: a capsule resting on the ride bottom gets a normal with a component along -y·sign(slope) (pointing downhill, so gravity accelerates a skier down the pipe). Penetration and normal follow the formulas.
3. `k_bend` (R > 0 corner and R = 0 bowl) is handled by every structure switch and meets its Doxygen in containment and collision.
4. A straight arc + corner + arc chain and an arc with `bowl_ends: both` are seamless:
   - joined ends are marked;
   - the mesh has no end ring or cap at a joined end;
   - no outline on the joined rims;
   - the along-grid is continuous (equal grid coordinate at coincident vertices within 0.01 mm).
5. A capsule skiing along the floor of a joined straight -> corner -> straight chain and into a bowl crosses each join without a contact jump. Penetration stays below 2 mm, and the normal changes continuously, within 2° per 10 ms step at 30 m/s (checked in a scripted test via the public contact queries).
6. Manifest: `slope`, `bowl_ends`, `bend` parse, export and fail as specified. Mirror expansion keeps containment for sloped arcs and bends.
7. The editor round-trips and draws them. All gates green.

## Test contract

- **Sloped arc:**
  - containment equals a level arc's containment at (x, y, z - slope*y);
  - collision normal and penetration relations from Acceptance 2 and the formulas, for slope ±1/3 and points on the floor, the wall and outside the shell;
  - slope 0 regression (the existing arc tests unchanged);
  - `boundingSphere` contains sampled solid points (through `queryStructureContacts` never missing a contact the brute force finds).
- **`capsuleBendOverlap` / containment.** Classes:
  - inside the range on the ride floor (normal ≈ up), against the outer wall, against the inner wall of a concave corner;
  - outside the range near each end plane;
  - on the axis of a bowl;
  - far away (false, outputs untouched);
  - R = 0 vs R > 0.
  
  Relations:
  - a bend with bend_rad = 2π and R > 0 equals a torus: its containment equals that of the arc cross-section at (d - R, z) for every phi;
  - rotating the bend's yaw by α and the query by α gives the same result;
  - the meridian result equals the arc's 2D result for the same (s, z).
- **`markJoinedPipeEnds`:**
  - coincident matching ends join;
  - ends 2 mm apart, different radius, same direction (not opposite), or slope ≠ 0 do not;
  - a bowl joins its arc at both its halves;
  - the grid offset rule holds.
- **`bowlEndsFor`:** count and position; a bowl's containment covers the half-ball beyond the end (sampled); the preconditions are undefined at the API, while the bake errors are tested via manifests.
- **Mesh:** Acceptance 4; every bend vertex lies on the solid's surface within 0.5 mm; face normals point out of the solid.
- **Skate test** (Acceptance 5, a gtest in `physics`):
  - step a ski-held suit down a scripted joined chain on a test map built in C++ (`testing/map_fixtures.hpp` style);
  - assert speed is kept through the corner (no stop, no launch), the normal is continuous at the joins, and the suit never ends a tick inside the solid;
  - run it for light and heavy.
- **Manifest and mirror:** parse, errors, export round trip; containment relation of `reflectStructureX/Y` for sloped arcs and bends.
- **Smoke:** the skate test doubles as the smoke.
- **Must not test:** tessellation step counts beyond "not fewer than documented", exact float vertex positions.

## Playtest steps

Area MAP. These run on a dev test map: the coder adds `maps/pipe_park_source/` (generated by `gen_pipe_park.py`, flat 200 x 200 m, one each of: a 1/3-sloped 120 m half-pipe, an L chain with a 90° corner R 20 m, a U chain with a 180° corner R 30 m, a straight with `bowl_ends: both`; radius 6 m) plus its genrule. T5 uses the same shapes at scale.

- Ski down the sloped pipe from the top without jetting: you accelerate downhill and can carve up the walls.
  - Wrong: no downhill pull, or bumps.
  - Over-corrected: thrown off the floor.
- Ride the L and U chains at speed: you follow the turn on the floor and walls with no bump at the joins. Wall lock (ski + side key) on the corner's outer wall holds through the turn.
- Ride into a bowl end: you curve up the bowl and come back, with no lip or wall at the join.
- 3D look: no rings or lines at joins; the grid continues around corners; the bowl reads round.
- 2D view: every shape draws a plausible box section.
- Light and heavy suits for each.

## Sequencing

1. Fields, `k_bend` enum, fpsmap, `flipLocalY` rules. Every switch gets a `k_bend` case that compiles: geometry functions return "no contact / outside / nullopt" until their step. Green.
2. Shared 2D kernel refactor (no behaviour change; kernel hash unchanged).
3. Sloped arc: containment, collision, bounds, top, footprint, mesh, 2D.
4. Bend: containment, `capsuleBendOverlap`, bounds, top, footprint.
5. Bend mesh and 2D slice.
6. Manifest (`slope`, `bowl_ends`, `bend`), `bowlEndsFor`, `markJoinedPipeEnds`, export, errors; mesh honours joined flags.
7. Editor.
8. `pipe_park` test map and genrule.
9. Tester (skate test included).

This plan runs alone in the T chain.

## Out of scope / follow-ups

- Sloped bends (helical), banked turns, pitch/roll (issue 26-07-20-01).
- Bowl ends on sloped pipes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (15° revolution step and the join tolerances: engineering choices; pipe park sizes: T5's scale).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (pure double math as existing structures; slope 0 bit-identical).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
