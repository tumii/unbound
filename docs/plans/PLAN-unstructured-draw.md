# PLAN-unstructured-draw: capsules in spawn heights, the 2D slice and the 3D structure mesh

Status: ready
Pair: normal
Backlog source: none (the draft was given in the planning session; quoted below)
Concept sources: none (no `guidance/` CSV row covers map structures; checked `guidance/deviation-*.md` and `guidance/under-playtest-*.md`: none touch structures)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, verbatim:

> add new type of map entities (next to terrain and structures): unstructured terrain.
> this encompasses rocks, cliffs, trees etc.
> they shall be able to be composed from blocks like structured terrain but usually get a mesh to make them visually more pleasing. Also, you cannot attach to them.
> We start with rocks, that default to capsule shapes, but may be tilted in a direction. next are cliffs, basically unstructured walls that are modelled as walls (with round corners) from a collision perspective, but are not skiable, though you may stand and ski on unstructured terrain, if it is horizontal and large enough.
> add a small dev test map with some rocks, tilted and not and a mini stonehenge and a cliff and a glowing crystal, tilted on the side on the cliff as mvp.

This is part 3 of the unstructured-terrain series. Parts 1 (capsule kind, surface tag, map features, world geometry) and 2 (capsule collision, rope wrap, no wall lock on unstructured faces) are on `main`. This part makes a capsule visible and spawnable. See "Out of scope / follow-ups" for parts 4 to 6.

## Goal

A `k_capsule` structure draws in both views and spawns stand on it. In 3D it is a faceted solid (two hemispheres and a side band, tilted with its axis); in 2D the slice cuts it as an exact convex outline; a spawn over a rock starts on the rock's top. Without this, the rocks and crystals of part 4's dev map would be solid but invisible.

## Scope

- In:
  - Capsule case of `structureColumnSpan` (vertical line through a capsule) and `structureSlicePoints` (vertical-plane cut of a capsule) in `src/unbound/world/structure_section.{hpp,cpp}`, and the constants `k_capsule_slice_directions`, `k_capsule_slice_gap_mm` and `k_capsule_slice_max_depth`.
  - Capsule case of `spawnSurfaceHeight` (`src/unbound/world/spawn_surface.{hpp,cpp}`): the top of its column span.
  - Capsule case of `drawStructureSlices` (`src/unbound/render/renderer.{hpp,cpp}`): the polygon of `structureSlicePoints`.
  - Capsule mesh in `buildStructureMesh` (`src/unbound/render/structure_mesh.{hpp,cpp}`), sharing one emitter with the sphere.
- Out (the coder must not touch these):
  - Manifest keys, bake, export, any map, the editor (part 4 and part 6). No map authors a capsule after this plan, so nothing changes on screen in any shipped map.
  - Procedural feature meshes, glow, light, skipping feature primitives in the structure pass (part 5). Unstructured capsules draw here exactly like structured ones, with their `style`.
  - `src/unbound/world/map_compile_lib.cpp` (it keeps its `k_capsule not handled` warnings until part 4).
  - ISSUE 26-11-24-12 (b) (`\pre half_z_mm >= 0` on the bounding-sphere, footprint and bounds headers): those headers have 334 to 772 dependents; it stays open. The new functions here state the precondition themselves.
  - Scene-script structures (`tools/scene_viewer/scene_script.hpp` knows box and wedge only).

## Current state

- `src/unbound/world/structure_section.hpp` (`//src/unbound/world:structure_section`, 86 of 1605 targets depend on it):
  - `structureColumnSpan(s, x_mm, y_mm)` returns the z interval of the vertical line inside a box or wedge, `std::nullopt` for every other kind (`structure_section.cpp:23`). Its contract: every z strictly inside is contained, every z outside is not, to 1e-3 mm.
  - `structureSlicePoints(slice, s)` returns the edge crossings of a box or wedge with the vertical plane through `slice` as (slice coordinate, world z) pairs, empty for every other kind (`structure_section.cpp:73`).
- `src/unbound/world/spawn_surface.cpp`:
  - `structureTopMm` sends a tilted box or wedge to `structureColumnSpan(...)->top_mm`.
  - Otherwise it switches over the kind; there is no `k_capsule` case (`-Wswitch` warning), so the function falls through to `std::nullopt`, and a capsule adds no spawn candidate.
  - `structureTilted` is false for every capsule (`structure_frame.cpp:21`: box and wedge only).
- `src/unbound/render/renderer.cpp:949` `drawStructureSlices`:
  - A tilted box or wedge goes to `fillSlicePolygon(structureSlicePoints(...))`; otherwise there is a switch with no capsule case, so a capsule draws nothing.
  - `fillSlicePolygon` (`renderer.cpp:804`) sorts its points by angle round their mean and fans from it. It needs points in convex position (no interior points), and draws nothing below three points.
  - `drawStructureSlices` is declared in `renderer.hpp:139` (`//src/unbound/render:backend_2d`, 14 dependents).
- `src/unbound/render/structure_mesh.cpp:1016` `buildStructureMesh`:
  - Switches over the kind, with no capsule case, so a capsule gets a batch with `index_count 0`.
  - `addSphere(mesh, s, segments, rings)` (`:658`) emits latitude bands from the south pole to the north pole by `segments` longitudes from world +x, counter-clockwise seen from +z:
    - polar bands are triangle fans, with the pole vertex at the band's mid-longitude;
    - the only crease is the equator (`rings` even);
    - `local_position` is (longitude·R, latitude·R, R);
    - normals come from `facetNormal` with the hint "facet midpoint minus centre".
  - Sphere counts:
    - with `arc_segments == nullopt`: `n = structureArcSegments(R, 2π)` rounded up to a multiple of 4 longitudes, and `n/2` bands;
    - with a value `v`: `max(3, v)` longitudes and `k_structure_fixed_sphere_rings` (12) bands.
  - The target `//src/unbound/render:structure_mesh` (27 dependents) already depends on `//src/unbound/world:structure_frame` (`structureAxes`, `structureWorldPoint`).
- The capsule geometry from part 1 (`unbound/structure/structure_primitive.hpp` `k_capsule`; `world/structure_frame.hpp` `structureAxes`):
  - axis `a = structureAxes(s).z = (cos yaw·sin pitch, sin yaw·sin pitch, cos pitch)`, roll never read;
  - ends `P± = centre ± half_z_mm·a`; the solid is every point within `radius_mm` of `[P−, P+]` (`structureContainsPoint`);
  - a baked capsule has `radius_mm > 0`, `half_z_mm >= 0`.
- `docs/status/simulation.md` (structures line): "it has no mesh, slice, spawn or authoring path yet (warnings `k_capsule not handled` at those sites)". After this plan only the authoring path remains.
- Tests that exist: `src/unbound/world/structure_section_test.cc` (its `otherKinds()` holds arc, bend, frustum and sphere, no capsule) and `src/unbound/render/structure_mesh_test.cc` (sphere rule, override and surface tests). No test asserts that a capsule draws or spawns nothing.

## Design

Modules: `src/unbound/world` (two pairs) and `src/unbound/render` (two pairs). There are no new BUILD deps and no new package edges: `spawn_surface → structure_section`, `backend_2d → structure_section` and `structure_mesh → structure_frame` exist.

No state, wire, `.fpsmap`, replay or kernel change. `spawnSurfaceHeight` runs at spawn time on the server; no map has a capsule, so no spawn moves.

### Column span of a capsule (`structure_section.cpp`)

With `h = half_z_mm`, `r = radius_mm`, `a` and `P±` as above, and `L = 2h`, the line q(z) = (x, y, z) meets three convex pieces whose union is the capsule:

1. **Sphere at each end P:** with `ρ² = (x − P.x)² + (y − P.y)²`, if `ρ² <= r²` the interval is `P.z ± sqrt(r² − ρ²)`.
2. **Slab-clipped cylinder:**
   - Let `w0 = (x − P−.x, y − P−.y, −P−.z)`, `ta = w0·a`, `v = w0 − ta·a`, `u = (0, 0, 1) − a.z·a`.
   - Solve `A z² + 2B z + C <= 0`, with `A = u·u`, `B = v·u`, `C = v·v − r²`:
     - if `A < 1e-12` (axis vertical), all z when `C <= 0`, else nothing;
     - otherwise, with `disc = B² − A·C`, nothing if `disc < 0`, else `[(−B − √disc)/A, (−B + √disc)/A]`.
   - Intersect that with the slab `0 <= ta + z·a.z <= L`:
     - if `|a.z| < 1e-12`, all z when `0 <= ta <= L`, else nothing;
     - otherwise `[(0 − ta)/a.z, (L − ta)/a.z]`, sorted.

The capsule is convex, so the line's intersection with it is one interval. That interval is `[min of the pieces' bottoms, max of their tops]` over the non-empty pieces, and `std::nullopt` when every piece is empty. With `h == 0` the slab is a single height, and the cylinder piece is at most that point, which lies inside the spheres' interval anyway.

Probe `unstructured-draw-1` checked this formula against a 1 mm brute force over 3000 random capsules (see "Probe").

### Slice of a capsule (`structure_section.cpp`)

The cut of the capsule by the vertical plane through `slice` is convex. Its boundary is sampled by support points, starting with `N = k_capsule_slice_directions` equal directions, then refined:

- **Plane coordinates:** for a world point q, its slice coordinate is `s(q) = (q.x − origin.x)·dir.x + (q.y − origin.y)·dir.y`, its height is `q.z`, and its signed plane distance is `d(q) = −(q.x − origin.x)·dir.y + (q.y − origin.y)·dir.x`.
- **The axis in the plane:** for `t ∈ [0, 1]`, the axis point `P− + t(P+ − P−)` projects to `C(t) = (s, z)`, linear in t, with plane distance `d(t) = d− + t·β`, `β = d+ − d−`. The cut is the union over t of the discs centred `C(t)` with radius `ρ(t) = sqrt(r² − d(t)²)`.
- **Range of t:**
  - Admissible t is `T = [0, 1] ∩ {|d(t)| <= r}`.
  - When `β == 0`: T is `[0, 1]` if `|d−| < r`, else the result is empty.
  - Otherwise, with `t1 = (−r − d−)/β` and `t2 = (r − d−)/β`, T is `[max(0, min(t1, t2)), min(1, max(t1, t2))]`; the result is empty when its low end is `>=` its high end.
- **Support point in direction θ** (`u = (cos θ, sin θ)` in (s, z)):
  - The point maximises `g(t) = C(t)·u + ρ(t)` over T. g is concave, so `t*` is the unconstrained optimum clamped to T.
  - When `β == 0`, `t* = 1` if `c' > 0`, else `0`, where `c' = (C(1) − C(0))·u`.
  - Otherwise `d* = r·c'·sign(β)/sqrt(c'² + β²)` and `t* = (d* − d−)/β`.
  - The point is `C(t*) + ρ(t*)·u`, with `ρ` evaluated as `sqrt(max(0, r² − d(t*)²))`.
- **Starting points:** the support points for `θ_k = 2πk/N`, `k = 0 … N−1`.

- **Refinement:** 48 directions alone leave up to 4.2% of the radius uncovered on long oblique cuts, where the boundary curves gently (probe round 1). So each edge between neighbouring points `p_a`, `p_b` is refined:
  - Take the edge's outward normal `n = (Δz, −Δs)/|Δ|`, with `Δ = p_b − p_a` (outward for counter-clockwise order).
  - Take the support point `p_m` in the direction `atan2(n.z, n.s)`; by convexity it lies between `p_a` and `p_b`.
  - If `(p_m − p_a)·n > k_capsule_slice_gap_mm`, insert `p_m` between them and refine both halves.
  - Stop when the gap is within the bound, the edge is shorter than 1e-9 mm, or the recursion is `k_capsule_slice_max_depth` levels deep below a starting edge.
  - The output is the starting points in order, with each edge's inserted points between its ends.

Each point lies on the capsule surface in the plane. Every point is a support point, so the points are in convex position, ordered counter-clockwise in (s, z), and `fillSlicePolygon` draws their polygon. Their polygon lies inside the cut, since it is the hull of points of a convex set. Below the depth cap, every edge lies within `k_capsule_slice_gap_mm` of the boundary arc it spans, so every plane point at least that far inside the capsule is covered.

Constants (engineering choices, in `structure_section.hpp`):
- `k_capsule_slice_directions = 48`: 360°/48 = 7.5°, the 3D mesh's per-facet turn bound `k_structure_turn_rad` (`render/structure_mesh.hpp`).
- `k_capsule_slice_gap_mm = 10.0`: the 3D mesh's chord gap `k_structure_gap_mm`.
- `k_capsule_slice_max_depth = 6`: a cap far above need. No probed cut reached it.

`world` cannot include `render`, so the constants are world's own and repeat the mesh's values.

### Probe

`generated/probe/unstructured-draw-1/` and `generated/probe/unstructured-draw-2/`, BASE `6458407cd2fc446a80911da87855c841ada1cbee`. Both are pure Python, comparing the formulas above with brute force (no build).

- **Sanity:** an upright capsule (centre z 2500, half_z 1500, r 1000) spans z 0..5000 on its axis and 200..4800 at offset 600. Cut through its axis, its highest point is 5000, and it gets 48 points with nothing inserted: the sagitta is 2.14 mm, below 10. All sanity lines matched.
- **Column span:** 3000 random capsules (yaw, pitch, h ∈ {0, 0..3000}, r 200..1500). Against a 1 mm brute force, the worst end error is 1.0 mm and no line is missed.
- **Slice, 48 points without refinement:** over 284 random cuts, every point is on the surface (worst 9e-13 mm). Up to 4.2% of r lies uncovered, and the decision rule's limit was 1%, so this was rejected.
- **Slice with refinement:**
  - On the same 284 cuts: worst uncovered depth 5.66 mm, no polygon point outside the capsule, depth cap never hit, at most 58 points.
  - On 300 stress cuts (long thin capsules near horizontal, cut nearly along the axis): 8.77 mm, none outside, cap never hit, at most 62 points.

### Spawn (`spawn_surface.cpp`)

In `structureTopMm`'s switch, `case StructureKind::k_capsule:` returns `structureColumnSpan(s, x_mm, y_mm)->top_mm`, or `std::nullopt` when the span is empty. That is the tilted box's rule, reused unchanged.

### 2D slice (`renderer.cpp`)

In `drawStructureSlices`'s switch, `case StructureKind::k_capsule:` calls `fillSlicePolygon(renderer, camera, structureSlicePoints(slice, sp), fill_color, outline_color, outline_thickness_px)`, exactly as the tilted branch does.

### 3D mesh (`structure_mesh.cpp`)

Replace `addSphere` with one emitter that both the sphere and the capsule call. It is internal to the `.cpp`; the name and signature are the coder's choice. Its inputs are a centre, three orthonormal axes, radius R, half length h >= 0, `segments` longitudes and `bands` latitude bands per hemisphere.

- **Point at longitude φ and latitude λ ∈ [−π/2, π/2]:** in the local frame it is `(R cos λ cos φ, R cos λ sin φ, z)`, with `z = −h + R sin λ` on the bottom hemisphere (λ <= 0) and `z = h + R sin λ` on the top one (λ >= 0). It goes to world by `centre + x·lx + y·ly + z·lz`.
- **Bands in emission order:**
  1. The bottom hemisphere's `bands` bands from the south pole to its rim (λ = 0, z = −h).
  2. The side band, one quad per longitude between the rims, only when `h > 0`.
  3. The top hemisphere's `bands` bands from its rim (z = +h) to the north pole.

  A polar band is a fan with its pole vertex at the band's mid-longitude, as the sphere does today. Longitude i is `2πi/segments`, measured from local +x toward local +y.
- **Creases:** every edge on a rim circle (z = ±h, λ = 0), and nothing else. With `h == 0` the two rims are one circle, the sphere's equator.
- **`local_position`:** `(φ·R, m, R)`, with meridian coordinate m: `λ·R − h` on the bottom hemisphere, local z on the side, `λ·R + h` on the top.
- **Latitudes:** the band boundary latitudes are the sphere's own expression, `λ_i = −π/2 + π·i/(2·bands)` for `i = 0 … 2·bands`. Boundaries `i <= bands` lie on the bottom hemisphere, `i >= bands` on the top one; `i == bands` is both rims.
- **Normals:** `facetNormal(p0, p1, p2, hint)`. The hint is the local outward direction at the facet's mid-angles, `(cos λm cos φm, cos λm sin φm, sin λm)` on a hemisphere band and `(cos φm, sin φm, 0)` on the side band, turned to world by the axes. For the sphere it is parallel to today's hint (`surface(mid) − centre`), and `facetNormal` reads the hint only for its sign.

The two callers:

- **Sphere:** world axes, `h = 0`, `bands = rings / 2`. It emits today's `addSphere` mesh to float rounding. The existing sphere tests in `structure_mesh_test.cc` guard this and must pass unmodified.
- **Capsule:** centre (`center_*_mm`), axes `structureAxes(s)` (x, y, z; z is the capsule axis, roll ignored), R = `radius_mm`, h = `half_z_mm`.
  - Counts with `arc_segments == nullopt`: `longitudes = structureArcSegments(radius_mm, 2π)` rounded up to a multiple of 4, and `bands = longitudes / 4`.
  - Counts with a value `v`: `longitudes = max(3, v)` and `bands = k_structure_fixed_sphere_rings / 2`.

  So a capsule with `h == 0` has the sphere's counts in both modes.

A capsule contributes no `StructurePlanarFace` (no crease suppression). Its batch carries its `style` like every structure.

### Public API sketch

`src/unbound/world/structure_section.hpp`, changed contracts and one constant:

```cpp
/// \brief How many equally spaced directions structureSlicePoints starts a capsule's cut with.
/// \detail 360 / 48 = 7.5 degrees, the 3D structure mesh's facet turn bound
///   (render/structure_mesh.hpp k_structure_turn_rad).
inline constexpr int k_capsule_slice_directions = 48;

/// \brief The most an edge of a capsule's slice polygon lies inside the cut it approximates (mm),
///   below the refinement depth cap: the 3D structure mesh's chord gap (k_structure_gap_mm).
inline constexpr double k_capsule_slice_gap_mm = 10.0;

/// \brief How many times structureSlicePoints halves one starting edge of a capsule's cut at most.
inline constexpr int k_capsule_slice_max_depth = 6;

/// \brief The world z interval where the vertical line through world (x_mm, y_mm) lies inside
///   `s`, a box or wedge in any orientation or a capsule; std::nullopt when the line misses it or
///   `s` is another kind.
/// \pre A box or wedge has half_x_mm, half_y_mm, half_z_mm > 0, and a box boxShapeValid. A
///   capsule has radius_mm > 0 and half_z_mm >= 0.
/// \detail Box and wedge: the solid is the convex hull of structureCorners(s) placed by
///   structureAxes. Capsule: every point within radius_mm of the segment centre -+ half_z_mm * a,
///   a = structureAxes(s).z (pitch read, roll ignored). For every kind, the solid
///   structureContainsPoint tests: every z strictly inside [bottom_mm, top_mm] at (x, y) is
///   contained, and every z outside it is not (to rounding: 1e-3 mm). A line that only touches
///   the surface (an edge or vertical face of a box or wedge, a tangent of a capsule) may return
///   a span with bottom_mm == top_mm or nothing. Pure.
[[nodiscard]] std::optional<ColumnSpan> structureColumnSpan(StructurePrimitive const& s,
                                                            double x_mm, double y_mm);

/// \brief Points on the cut of `s` by the vertical plane through `slice`'s line, as (slice
///   coordinate, world z) pairs, whose convex hull is (box, wedge) or approximates from inside
///   (capsule) the cross-section; empty when the plane misses the solid or `s` is another kind.
/// \pre As structureColumnSpan; `slice.direction` is a unit vector with z == 0.
/// \detail The slice coordinate of a world point q is (q.x - origin.x) * direction.x + (q.y -
///   origin.y) * direction.y (renderer.hpp's sliceCoordinate).
///   Box and wedge (any orientation): unordered, possibly repeated. Each point is where one edge
///   of the solid (box: 12, wedge: 9, between structureCorners placed by structureWorldPoint)
///   crosses the plane, or both ends of an edge lying in it. So every point lies on the solid's
///   surface and in the plane, and the convex hull of the points is the solid's cross-section: a
///   plane point lies inside the hull exactly when structureContainsPoint holds there (to 1e-2
///   mm).
///   Capsule: empty when the plane misses or only touches it (the axis segment's smallest
///   distance to the plane is >= radius_mm). Otherwise at least k_capsule_slice_directions
///   points in convex position, ordered counter-clockwise in (s, z), each a point of the
///   cross-section where s * cos(theta) + z * sin(theta) is largest for some direction theta:
///   first the points for theta_k = 2 pi k / k_capsule_slice_directions, then between each
///   neighbouring pair the support point in the direction of their edge's outward normal,
///   inserted while it lies more than k_capsule_slice_gap_mm beyond that edge, recursively, at
///   most k_capsule_slice_max_depth levels below a starting edge. Every point lies on the
///   capsule's surface (its distance to the axis segment is radius_mm to 1e-6 mm) and in the
///   plane, so the polygon lies inside the cross-section; below the depth cap every plane point
///   whose distance to the axis segment is at most radius_mm - k_capsule_slice_gap_mm lies inside
///   the polygon. Pure.
[[nodiscard]] std::vector<std::pair<double, double>> structureSlicePoints(
    Slice const& slice, StructurePrimitive const& s);
```

`src/unbound/world/spawn_surface.hpp` `spawnSurfaceHeight`: the `\detail` gains, after the tilted box sentence, "A capsule contributes the top of its column span at (x, y) (structureColumnSpan's top_mm), nothing where the column misses it." The `\pre` gains "A capsule has radius_mm > 0 and half_z_mm >= 0." The signature is unchanged.

`src/unbound/render/renderer.hpp` `drawStructureSlices`: the `\detail` gains, after the sphere sentence, "a capsule draws the polygon of its `structureSlicePoints` (support points on its exact cut, refined until each edge lies within `k_capsule_slice_gap_mm` of it), nothing when the plane misses it." The signature is unchanged.

`src/unbound/render/structure_mesh.hpp`:
- The file comment's revolution sentence becomes "Frustums and spheres are faceted solids of revolution about +z (yaw ignored), capsules about their own axis (structureAxes), their count around the axis picked the same way."
- `buildStructureMesh`'s `\detail` gains, after the sphere sentences:

```cpp
///   A capsule emits, in its own frame (structureAxes(s): local z its axis, pitch read, roll
///   ignored), a bottom hemisphere, a side band and a top hemisphere round local z, longitudes
///   starting at local +x and running toward local +y: with `arc_segments == nullopt`
///   `structureArcSegments(radius_mm, 2 pi)` rounded up to a multiple of 4 longitudes and a quarter
///   of that rounded count of latitude bands per hemisphere; with a value `max(3, value)`
///   longitudes and `k_structure_fixed_sphere_rings / 2` bands per hemisphere. Each hemisphere's
///   polar band is a triangle fan, its other bands quads; the side band is one quad per longitude
///   and is absent when half_z_mm is 0. So its batch's index_count is 6 * longitudes * (2 * bands -
///   1 + (half_z_mm > 0 ? 1 : 0)) (a fan triangle 3 indices, a quad 6). Its crease edges are the edges on its two rims (the circles at local z = +-
///   half_z_mm where the hemispheres meet the side; one circle when half_z_mm is 0), nothing else.
///   `local_position` is (longitude * R, m, R), m = latitude * R - half_z_mm on the bottom
///   hemisphere, the local z on the side and latitude * R + half_z_mm on the top hemisphere. Every
///   capsule vertex lies on the capsule's surface (within float rounding) and every face normal is
///   that flat facet's outward normal. A capsule with half_z_mm 0, yaw_rad 0 and pitch_rad 0 emits
///   the vertices (to float rounding) and faces of a sphere of the same centre and radius.
///   Capsules contribute no
///   StructurePlanarFaces.
```

### Blast radius

| Changed header | Target | rdeps (of 1605) |
|---|---|---|
| `world/structure_section.hpp` | `//src/unbound/world:structure_section` | 86 |
| `world/spawn_surface.hpp` | `//src/unbound/world:spawn_surface` | 85 |
| `render/renderer.hpp` | `//src/unbound/render:backend_2d` | 14 |
| `render/structure_mesh.hpp` | `//src/unbound/render:structure_mesh` | 27 |
| union | | 100 |

No header that most of the tree includes is touched. 8 files (four pairs), 2 modules, no BUILD change. Expected size: about 40 to 60 coder turns.

### Derived data

- Baked maps: none rebake; `.fpsmap` is unchanged and no map holds a capsule.
- Kernel hash, snapshot version, replays: unchanged. No sim code changes, and the spawn path has no capsule in any map.
- Structure mesh of existing maps: unchanged. The sphere emission stays bit-identical (see Design); boxes, wedges, arcs, bends and frustums are untouched.
- `docs/status/simulation.md`'s "no mesh, slice, spawn or authoring path yet" sentence: the orchestrator narrows it to "no authoring path yet" when the plan lands.

## Acceptance criteria

1. `structureColumnSpan` returns a span for a capsule wherever the vertical line passes through it, and `std::nullopt` where it misses. Box and wedge results are unchanged (`structure_section.cpp` box/wedge code untouched).
2. `structureSlicePoints` returns at least `k_capsule_slice_directions` points on the surface for a capsule cut by the plane, covering every plane point `k_capsule_slice_gap_mm` inside it, and nothing when the plane misses it. Box and wedge results are unchanged.
3. `spawnSurfaceHeight` over a capsule standing on flat ground returns the capsule's column top. Beside it, it returns the ground.
4. `drawStructureSlices` has a `k_capsule` case that fills `structureSlicePoints`; `renderer.cpp` has no remaining `k_capsule not handled` warning.
5. `buildStructureMesh` gives a capsule a non-empty batch whose face and crease structure follows the header rule for both count modes. Sphere meshes are unchanged: every existing `structure_mesh_test.cc` sphere test passes unmodified.
6. Building `structure_section.cpp`, `spawn_surface.cpp`, `renderer.cpp` and `structure_mesh.cpp` emits no `-Wswitch` warning for `k_capsule`.
7. `src/unbound/world/BUILD.bazel` and `src/unbound/render/BUILD.bazel` are unchanged. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

Capsule fixtures for every case below:
- upright: centre (0, 0, 2500), radius 1000, half_z 1500, yaw 0, pitch 0;
- tilted: the same with yaw 0.7 rad and pitch 0.6 rad;
- lying: pitch π/2;
- the sphere case: half_z 0.

Relations below are stated against `structureContainsPoint` and distances to the axis segment `centre ± half_z·structureAxes(s).z`, never against literal outputs.

`structureColumnSpan` (capsule):
- **Inside classes:** a line through the axis; a line offset by less than the radius; a tilted capsule's line through its upper end; the lying capsule; the sphere case.
  - Assert: `structureContainsPoint` holds at bottom + 1e-3 and top − 1e-3, and at sampled heights between them.
  - Assert: it fails at bottom − 1e-3 and top + 1e-3.
- **Miss:** a line at horizontal distance radius + 1 from every point of the axis segment's plan projection gives `std::nullopt`.
- **Known value:** upright fixture, line on the axis gives exactly [centre_z − half_z − r, centre_z + half_z + r] to 1e-6. This is the documented solid, not a tuning number.
- Do not add the capsule to `otherKinds()` (arc, bend, frustum, sphere); those kinds keep giving nothing.

`structureSlicePoints` (capsule):
- **Cutting planes:** a plane through the axis; a plane at perpendicular distance radius − 1 from the axis (non-empty); a plane at radius + 1 (empty); the tilted fixture with a slice direction neither along nor across its yaw; the lying fixture cut along its axis (a stadium); the sphere case.
- Assert, for every non-empty case:
  - the size is at least `k_capsule_slice_directions`;
  - every point's distance to the axis segment equals the radius to 1e-6 (the point mapped to world by the slice coordinate rule);
  - the points are in convex position and counter-clockwise: every consecutive triple turns left, or is collinear to 1e-6;
  - sampled plane points whose distance to the axis segment is at most radius − `k_capsule_slice_gap_mm` lie inside the polygon;
  - the mean of the points is contained.
- **Upright fixture cut through its axis:** the largest z among the points is centre_z + half_z + r to 1e-6.
- **Lying fixture cut along its axis at perpendicular distance 0.9·radius** (a long, gently curved cut): the coverage assertion above holds.
- Do not assert positions or the count of individual points beyond these relations, and do not pin the constants' values.

`spawnSurfaceHeight` (capsule):
- On a flat map with the upright fixture: over the axis it returns centre_z + half_z + r.
- Over a point inside the plan circle, it returns the column top from `structureColumnSpan`.
- At horizontal distance radius + 1 from the axis, it returns the ground height.
- For the tilted fixture, it returns `structureColumnSpan`'s top at a point over its raised upper end.

`buildStructureMesh` (capsule):
- **Surface:** for the upright, tilted and lying fixtures, every vertex's distance to the axis segment equals the radius within the existing `k_surface_tol_mm`. Winding and unit normals are consistent (the test file's `expectConsistentWindingAndUnitNormals`).
- **Outward normals:** every normal points away from the nearest axis point.
- **Counts** (the header's index-count rule):
  - With `arc_segments` nullopt, the longitude count L is a multiple of 4 in [n, n+4), where n = `structureArcSegments(radius, 2π)`, and `index_count == 6·L·(L/2 − 1 + 1)`.
  - With a value 16, `index_count == 6·16·(k_structure_fixed_sphere_rings − 1 + 1)`.
  - With half_z 0 the "+ 1" drops.
- **Creases:** only edges on the two rim circles (local z = ±half_z) carry finite `edge_mm`.
- **Sphere relation:** half_z 0, yaw 0, pitch 0 gives the same vertex count, index count and vertex positions (to 1e-3) as a `k_sphere` of that centre and radius, in both count modes.
- **Tilt follows the axis:** for the tilted fixture, the vertex farthest along `structureAxes(s).z` from the centre lies at half_z + r.
- **Batch:** one batch per structure in order, carrying the capsule's `style`.

`drawStructureSlices`: not unit-tested (it needs an SDL renderer); its capsule case is one call, checked by review (criterion 4).

Smoke (through the entry points the app uses): a `flatGroundMap` with the upright and the tilted fixture.
- `buildStructureMesh(map)` gives two non-empty batches, every vertex on its capsule's surface.
- `spawnSurfaceHeight` over each capsule is above the ground and equals its column top.
- `structureSlicePoints` with a slice through each centre is non-empty.

Must not be tested:
- the value of `k_capsule_slice_directions` or of any segment count;
- individual vertex positions beyond the stated relations;
- the internal emitter's name or signature;
- `drawStructureSlices` pixels.

## Playtest steps

None in this plan. No map authors a capsule until part 4, whose dev map `rock_garden` carries the visual checks: rocks in 3D and the 2D slice, spawns on a rock, P-MAP numbers taken then.

## Sequencing

Each step builds and leaves the tree green.

1. `world/structure_section.{hpp,cpp}`: the three constants, the new contracts, and the capsule cases of `structureColumnSpan` and `structureSlicePoints` as in Design (helpers in the `.cpp`'s anonymous namespace).
2. `world/spawn_surface.{hpp,cpp}`: the capsule case and doc.
3. `render/renderer.{hpp,cpp}`: the capsule case of `drawStructureSlices` and doc.
4. `render/structure_mesh.cpp`: the shared round emitter. `addSphere` goes through it first, with no capsule yet; check that `bazel test //src/unbound/render:structure_mesh_test` passes unmodified before going on.
5. `render/structure_mesh.{hpp,cpp}`: the capsule case of `buildStructureMesh`, its counts, and the header doc.

Steps 1–3 and 4–5 touch disjoint files. This plan touches no file of the other ready plans in `docs/plans/` (the backside plans live in `render/` suit meshes and `animation/`, not these four pairs).

## Out of scope / follow-ups

The rest of the series, each written after the previous one lands:

4. **PLAN-unstructured-authoring** (world `map_compile_lib`, maps):
   - The manifest `features` list:
     - rock = capsule (`tilt_deg` and `tilt_toward_deg` onto pitch and yaw);
     - cliff = stadium polyline baked to yawed boxes plus vertical round caps;
     - crystal = capsule;
     - rocks built from listed blocks for the stonehenge.
   - The bake (feature runs appended contiguously), seeds, mirroring, the `map_export` round trip, `maps/tools/README.md`.
   - The dev map `rock_garden`, and playtest steps from the next free `P-MAP-NN`, covering this plan's drawing too.
   - The capsule cases in `map_compile_lib.cpp`.
5. **PLAN-unstructured-meshes** (render, `Pair: art-ultra`): procedural feature meshes, the crystal's emissive glow and static light, and the structure pass stopping drawing feature primitives.
6. **Editor** (JS): features in `./run_map_editor`.

Noticed, not in the series: ISSUE 26-11-24-12 (b) stays open (see Scope).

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
