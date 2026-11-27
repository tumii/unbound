#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/structure_style.hpp"

// Pure structure mesh builder for the 3D render path.
//
// Self-contained geometry kernel (no SDL, no ImGui, no mp-units, no I/O): turns
// a GameMap's structure primitives into one interleaved vertex/index buffer of
// its own StructureVertex layout (position float3 mm + normal float3 + a
// structure-local grid coordinate float3 + a per-face crease-edge distance
// float4 + a smooth normal float3, tightly packed), ready for GPU upload, plus one StructureBatch
// per structure so the renderer can draw each run of equal style with its own colours.
//
// ISSUE 26-11-03-26 Pipe rim highlight lines break into dashes.
//
// Shading is flat: every face carries its own outward normal on all of its
// vertices (no shared/averaged vertices between faces). Winding is CCW as seen
// from the side the face normal points toward -- the geometric face normal
// (cross of the first two edges in index order) agrees with the stored vertex
// normal.
//
// Yaw-only orientation is applied about the primitive's center in world mm.
// Arcs are thick-walled pipes: an inner and an outer shell (each tessellated
// into quads across the sweep, the count from structureArcSegments unless
// buildStructureMesh is given one), the two annular end faces, and a finished
// edge (flat cut or rounded lip) at each sweep end. Frustums and spheres are
// ISSUE 26-11-24-23 a ring drawn where grid lines meet at a capsule pole reads as a "0"
// faceted solids of revolution about +z (yaw ignored), capsules about their own
// axis (structureAxes), their count around the axis picked the same way.

namespace unbound::render3d {

/// \brief A sphere's latitude bands (pole to pole) when buildStructureMesh is given an explicit
///   count; its longitudes use that count.
/// \detail Even, so a band boundary lies on the equator (the sphere's one crease ring).
inline constexpr int k_structure_fixed_sphere_rings = 12;

/// \brief The most a structure shell's flat segment turns across its sweep (radians): an upper
///   bound on the facet angle structureArcSegments picks.
inline constexpr double k_structure_turn_rad = 7.5 * std::numbers::pi / 180.0;

/// \brief The most a structure shell's segment chord lies inside its true arc (mm): an upper bound
///   on the chord gap structureArcSegments picks.
inline constexpr double k_structure_gap_mm = 10.0;

/// \brief The most segments structureArcSegments gives any shell, whatever its radius and sweep.
inline constexpr int k_structure_max_segments = 192;

/// \brief How many flat segments a structure's shell of radius `radius_mm` gets across a sweep of
///   `sweep_rad`.
/// \pre `radius_mm > 0`, `sweep_rad > 0`, both finite. Otherwise the result is 2.
/// \detail With `theta = min(k_structure_turn_rad, 2 acos(1 - k_structure_gap_mm / radius_mm))`
///   for `radius_mm > k_structure_gap_mm`, else `k_structure_turn_rad`: `clamp(ceil(sweep_rad /
///   theta), 2, k_structure_max_segments)` rounded up to an even number. So the result is even,
///   in `[2, k_structure_max_segments]`, never falls when `radius_mm` or `sweep_rad` grows, and
///   below the cap each segment turns at most `k_structure_turn_rad` and its chord lies at most
///   `k_structure_gap_mm` inside the arc. Pure.
[[nodiscard]] int structureArcSegments(double radius_mm, double sweep_rad);

/// \brief A rounded pipe lip's semicircular profile is split into this many quads.
inline constexpr int k_arc_edge_segments = 6;

/// \brief A bend's revolution is split into equal steps of at most this angle (radians): the
///   coarsest step, used where the arc-length rule of bendRevolutionSteps asks for fewer.
inline constexpr double k_bend_step_rad = std::numbers::pi / 12.0;

/// \brief The most steps a bend's revolution is split into, whatever its size.
inline constexpr int k_bend_max_steps = 256;

/// \brief Distance value marking "no crease edge here" in StructureVertex::edge_mm.
inline constexpr float k_no_edge_mm = 1.0e9f;

/// \brief Minimum dot product of two face normals for creaseContinues to treat them as coplanar
///   (agreeing in direction, not merely parallel).
inline constexpr float k_outline_coplanar_normal_tol = 1.0e-4f;

/// \brief Maximum perpendicular distance (mm) from a sample point to a candidate face's plane for
///   creaseContinues to treat the point as lying on that plane.
inline constexpr float k_outline_coplanar_plane_tol_mm = 1.0f;

/// \brief How far beyond an edge (mm, along its face's outward in-plane normal) creaseContinues
///   places its sample points -- gaps at or under this read as touching.
inline constexpr float k_outline_touch_tolerance_mm = 10.0f;

/// \brief How far in from each endpoint (mm, toward the edge midpoint) creaseContinues moves its
///   two endpoint sample points, keeping them off the corner shared with the adjacent edge.
inline constexpr float k_outline_edge_inset_mm = 5.0f;

/// \brief One structure mesh vertex: world position (mm), flat face normal, a structure-local grid
///   coordinate (mm), the distance (mm) to each of its face's up-to-four edges -- 0 on the two
///   edges the vertex lies on, the perpendicular distance to the others, k_no_edge_mm for an edge
///   that is not a crease (an arc tessellation seam) or does not exist (a triangle's fourth
///   component) -- and `smooth_normal`. `edge_mm` is not a vertex attribute of any pipeline: the
///   drawn outline is the screen-space rule of render/structure_outline.hpp.
/// \detail `local_position` is the coordinate structure.frag grids every 1 m along, in each
///   primitive's own frame (fixes the grid to a yawed structure's edges instead of world x/y): for
///   a box or wedge it is the vertex's own pre-yaw, pre-translate local (x, y, z); for an arc it is
///   (arc length in mm from the primitive's sweep start, the local axis position plus
///   grid_offset_y_mm, the radial distance from the axis), for a bend the same three around and
///   along its revolved tube (buildStructureMesh) -- so gridding it on x reads as lines along the
///   pipe's length, on z as rings around it, and the shader's existing axis-parallel guard
///   (evaluated on the local normal `structure_mesh.cpp` derives from `local_position`'s own
///   screen-space derivatives) skips whichever of the three is aligned with the face's own normal.
///   `smooth_normal` is unit length and on the same side as `normal` (positive dot product). On a
///   planar face (box, wedge, tapered box, every cap, end ring and flat cut of an arc, frustum
///   caps) it equals `normal`. On a curved surface (arc shell, rounded lip, frustum side, sphere,
///   capsule, every revolved surface of a bend) it is the untessellated surface's normal at the
///   vertex's position, so vertices at one position on adjacent facets of one curved surface carry
///   equal smooth normals: an arc shell's is perpendicular to the arc axis along the radial line
///   through the vertex; a rounded lip's points from the lip profile's centre; a frustum side's is
///   perpendicular to the side line from the bottom rim to the top rim at the vertex's angle,
///   pointing outward (an apex vertex takes its facet's normal); a sphere's is parallel to the
///   vertex minus the centre; a capsule's to the vertex minus the closest point of its axis
///   segment; a bend's lies in the section plane at the vertex's revolution angle, pointing from
///   the tube's centre circle on a shell, from the lip profile's centre on a rounded lip and
///   perpendicular to the cut line on a revolved flat cut. Feature meshes and styled region walls
///   carry `normal`.
struct StructureVertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 3> local_position{};
    std::array<float, 4> edge_mm{};
    std::array<float, 3> smooth_normal{};
};
static_assert(sizeof(StructureVertex) == 64);

/// \brief The index range of one map structure or one feature mesh (render/feature_mesh.hpp)
///   inside StructureMesh, and its effective style.
struct StructureBatch {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    StructureStyle style;
    bool feature = false;   ///< a feature mesh (appendFeatureMeshes), not a map structure
    std::uint8_t look = 0;  ///< FeatureLook of a feature batch, 0 otherwise
    float emissive = 0.0f;  ///< emission peak of a feature batch (crystal), 0 otherwise
};

/// \brief A standalone mesh: interleaved StructureVertex buffer, triangle-list indices, and one
///   batch per map structure (map order, contiguous, covering every index), followed by one batch
///   per feature once appendFeatureMeshes (render/feature_mesh.hpp) has run.
struct StructureMesh {
    std::vector<StructureVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle
    std::vector<StructureBatch> batches;
};

/// \brief One planar, convex face of a structure, in world millimetres, corners ordered CCW as seen
///   from the side `normal` points toward.
/// \detail Collected by buildStructureMesh from every box/wedge face, every arc straight end cap
///   and every frustum cap triangle (top fan and bottom fan; never a frustum side facet, an arc
///   shell, end ring or rounded lip, a sphere or a capsule) so creaseContinues can test one
///   structure's edge against another's face.
struct StructurePlanarFace {
    std::vector<std::array<float, 3>> corners;
    std::array<float, 3> normal{};
    std::size_t structure_index = 0;
};

/// \brief Whether edge `a`-`b` of `face` continues coplanar into a face of ANOTHER structure: every
///   sample point placed `k_outline_touch_tolerance_mm` beyond the edge (the midpoint and the two
///   endpoints inset `k_outline_edge_inset_mm` toward the midpoint) lies within
///   `k_outline_coplanar_plane_tol_mm` of, and inside (inclusive), some face in `faces` whose
///   `structure_index` differs from `face.structure_index` and whose normal agrees with `face`'s
///   within `k_outline_coplanar_normal_tol`, and that face is visible there: the sample moved
///   `k_outline_touch_tolerance_mm` along `face`'s normal lies inside (structureContainsPoint,
///   surface inclusive) no primitive of `solids`. A face in `faces` with the same `structure_index`
///   as `face` (including `face` itself) never counts, and a buried coplanar face (one another
///   solid sits on) never continues the crease -- so where pieces of a cut box meet on a shared
///   visible face the seam is suppressed, while a tunnel's concave inside edges (floor or ceiling
///   meeting a wall) keep their outline. Empty `solids` = no visibility check. Pure.
/// \pre `a` and `b` are consecutive corners of `face` (an edge of it).
[[nodiscard]] bool creaseContinues(StructurePlanarFace const& face, std::array<float, 3> const& a,
                                   std::array<float, 3> const& b,
                                   std::span<StructurePlanarFace const> faces,
                                   std::span<StructurePrimitive const> solids = {});

/// \brief How many equal steps buildStructureMesh revolves `bend` over [0, bend_rad] in.
///   `arc_segments`: nullopt takes the section count buildStructureMesh gives this bend by rule
///   (corner `structureArcSegments(r_hi, min(sweep_rad, 2 pi))`, bowl
///   `structureArcSegments(r_hi, min(2 sweep_rad, 2 pi)) / 2`); a value is used as given (segs
///   below).
/// \pre `bend.kind == StructureKind::k_bend`, `bend.sweep_rad > 0`, `bend.bend_rad > 0`,
///   `bend.radius_mm > 0`, `bend.bend_radius_mm >= 0`.
/// \detail With thickness = max(0, thickness_mm), r_hi = (arc_concave ? radius_mm + thickness :
///   radius_mm), with a value segs = max(2, arc_segments) for a corner (bend_radius_mm > 0) and
///   (max(2, arc_segments) + 1) / 2 for a bowl (bend_radius_mm == 0) and with nullopt the rule
///   count above, the outer shell's segment chord c = 2 * r_hi * sin(sweep_rad / (2 * segs)) and
///   the outer reach R = bend_radius_mm + r_hi, the result is min(k_bend_max_steps, max(2,
///   ceil(bend_rad / k_bend_step_rad), ceil(bend_rad * R / c))): the fewest steps whose angle is at
///   most k_bend_step_rad and whose outer arc length R * bend_rad / steps is at most c, so a facet
///   on the outer wall is no longer along the bend than across it -- unless that needs more than
///   k_bend_max_steps. Pure.
[[nodiscard]] int bendRevolutionSteps(StructurePrimitive const& bend,
                                      std::optional<int> arc_segments = std::nullopt);

/// \brief Builds the combined mesh for every primitive in `map.structures`. Returns an empty mesh
///   (no vertices, no indices, no batches) when there are none.
/// \detail One StructureBatch per structure in `map.structures` order, `style` copied from the
///   primitive. A structure inside a run of `map.features` emits no geometry: its batch has
///   `index_count` 0 and keeps its place in the batch list; it still counts as a solid for crease
///   suppression, and it contributes no StructurePlanarFace (the feature meshes of
///   render/feature_mesh.hpp draw it). A box emits its six planar faces (four sides, top, bottom)
///   from the eight corners of `boxSectionAt(±half_z)`, so a tapered box's sides lean; every one is
///   a StructurePlanarFace, each face normal is that face's outward unit normal, and
///   `local_position` is the corner's local (x, y, z) (structureLocalPoint's frame: the yaw-local
///   frame for an untilted structure) plus (grid_offset_x_mm, grid_offset_y_mm,
///   grid_offset_z_mm) -- a box's or wedge's `local_position` includes its `grid_offset_*`; an
///   arc's and a bend's include only grid_offset_y_mm (added to the along coordinate, see
///   StructureVertex and the bend rule below); frustums, spheres and capsules read none. A tilted
///   box or wedge (structureTilted) emits the same faces with the same local corners and
///   `local_position`, placed in world by structureWorldPoint, each face normal its local outward
///   normal turned by structureAxes. Crease edges (finite `edge_mm`): every edge of a box or wedge
///   face; on an arc the two rims of each shell, the inner/outer arcs of each end ring, every edge
///   of a straight end cap, the rims of a rounded lip and the sweep-end edges of shells/rings/lips;
///   never a tessellation seam; a closed ring (sweep >= 2*pi) has no sweep-end edges, and its end
///   rings are full annuli between the two shells. An arc end that is joined (start_joined: local y
///   = -length/2, end_joined: +length/2) has no end ring, and none of its shell, lip or straight
///   cap rims at that end is a crease. An arc with `sweep_rad <= 0` contributes no geometry (its
///   batch has `index_count 0`). A sloped arc (slope != 0) emits the level arc's faces with every
///   vertex's local z raised by slope * local y before the yaw (each face stays planar), each face
///   normal the outward normal of the sheared face, and the level arc's `local_position`. With
///   `arc_segments == nullopt` every curved primitive takes its own count: an arc and a corner
///   `structureArcSegments(r_hi, min(sweep_rad, 2 pi))` across the sweep, `r_hi` the outer shell's
///   radius as `bendRevolutionSteps` defines it; a bowl half the count of the arc whose end it
///   closes (`bowlEndsFor`: `structureArcSegments(r_hi, min(2 sweep_rad, 2 pi)) / 2`), so its
///   section points are that arc's end rim points; a frustum `structureArcSegments(max(radius_mm,
///   top_radius_mm), 2 pi)` side facets; a sphere `structureArcSegments(radius_mm, 2 pi)` rounded
///   up to a multiple of 4 longitudes and half that rounded longitude count latitude bands. An arc
///   swept past 2 pi spreads its count over its whole sweep, so its facets turn more than
///   `k_structure_turn_rad`. Two arcs or corners with equal cross-section fields (`radius_mm`,
///   `sweep_rad`, `arc_concave`, `thickness_mm`) get equal counts. With a value every primitive
///   uses that count (clamped to a minimum of 2, 3 for a frustum; a bowl `(n + 1) / 2`; a sphere
///   `k_structure_fixed_sphere_rings` bands). Once every structure's geometry is built, a crease
///   edge of a box/wedge face, an arc straight end cap or a frustum cap triangle for which
///   creaseContinues holds (against
///   the collected StructurePlanarFace set of every OTHER structure, with `solids` =
///   `map.structures`) is downgraded to `k_no_edge_mm` on that edge's slot, on every vertex of that
///   face -- so two touching structures read as one silhouette instead of two. A frustum (yaw
///   ignored) emits `n` side facets (the frustum count above) (quads; triangles up to the apex when
///   top_radius_mm is 0) starting at world +x, CCW seen from +z, plus a bottom cap and a top cap
///   fan of n triangles each, a cap of radius 0 omitted; its crease edges are the bottom rim and
///   the top rim (when top_radius_mm > 0), never a side seam or cap spoke; `local_position` is
///   (theta * (radius_mm + top_radius_mm) / 2, rho, z - bottom z) on the side and (x - cx, y - cy,
///   z - bottom z) on the caps. A sphere (yaw ignored) emits (band count) x (longitudes) faces (the
///   two polar bands triangles, the rest quads); its only crease is the equator; `local_position`
///   is (longitude * R, latitude * R, R), latitude 0 at the equator. Every frustum/sphere vertex
///   lies on the primitive's surface (within float rounding) and every face normal is that flat
///   facet's outward normal. A frustum contributes each of its cap triangles as a
///   StructurePlanarFace (so a cap's rim segment loses its crease where another structure's
///   coplanar visible face continues it, and another structure's edge loses its crease where it
///   continues onto the cap); a sphere contributes none. A capsule emits, in its own frame
///   (structureAxes(s): local z its axis, pitch read, roll ignored), a bottom hemisphere, a side
///   band and a top hemisphere round local z, longitudes starting at local +x and running toward
///   local +y: with `arc_segments == nullopt` `structureArcSegments(radius_mm, 2 pi)` rounded up to
///   a multiple of 4 longitudes and a quarter of that rounded count of latitude bands per
///   hemisphere; with a value `max(3, value)` longitudes and `k_structure_fixed_sphere_rings / 2`
///   bands per hemisphere. Each hemisphere's polar band is a triangle fan, its other bands quads;
///   the side band is one quad per longitude and is absent when half_z_mm is 0. So its batch's
///   index_count is 6 * longitudes * (2 * bands - 1 + (half_z_mm > 0 ? 1 : 0)) (a fan triangle 3
///   indices, a quad 6). Its crease edges are the edges on its two rims (the circles at local z =
///   +- half_z_mm where the hemispheres meet the side; one circle when half_z_mm is 0), nothing
///   else. `local_position` is (longitude * R, m, R), m = latitude * R - half_z_mm on the bottom
///   hemisphere, the local z on the side and latitude * R + half_z_mm on the top hemisphere. Every
///   capsule vertex lies on the capsule's surface (within float rounding) and every face normal is
///   that flat facet's outward normal. A capsule with half_z_mm 0, yaw_rad 0 and pitch_rad 0 emits
///   the vertices (to float rounding) and faces of a sphere of the same centre and radius. Capsules
///   contribute no StructurePlanarFaces. A bend (k_bend) revolves its cross-section -- inner and
///   outer shell (a single ride shell for a zero wall), each split into the corner or bowl count
///   above across the sweep (a bowl half its arc's count over half the mirrored section, so a bowl
///   from bowlEndsFor places its section points exactly where its arc's end rim has them for an
///   even count, the join free of T-junctions), and a straight cut or a rounded lip of
///   k_arc_edge_segments segments at each faced sweep end (bendSweepEndFaced: a bowl's sweep end on
///   its axis has none) -- over [0, bend_rad] in bendRevolutionSteps(bend, arc_segments) equal
///   steps, one flat quad per segment and step (a triangle where a profile point lies on the bend
///   axis), plus the planar end cross-section (the ring between the shells across the sweep) at phi
///   = 0 and at phi = bend_rad unless that end is joined. Every bend vertex lies on the solid's
///   surface and every face normal points out of the solid. Crease edges: the shell and lip rims at
///   an unjoined end (the profile edges at phi = 0 and bend_rad), the faced sweep-end edges where
///   shells meet a cut or lip, and the end cross-section's inner/outer arcs and faced sweep-end
///   radials; never a revolution or profile seam. `local_position` of a corner (bend_radius_mm >
///   0): (r * (angle - ref), bend_radius_mm * phi + grid_offset_y_mm, r), r and angle the vertex's
///   radial distance and arc angle about the tube's centreline in its meridian plane (as an arc's),
///   ref the sweep start for shells and end cross-sections and the sweep-end angle for that end's
///   cut or lip -- so a corner whose start is joined to a level arc's end with grid_offset_y_mm =
///   that arc's end coordinate (length/2 + its grid_offset_y_mm) continues the arc's grid. Of a
///   bowl (bend_radius_mm == 0), with h = bend_rad / 2, the vertex's horizontal offset p from the
///   axis, e1 = u(h - pi/2), e2 = u(h) and angle = atan2(p . e1, -z): (r * (angle - ref),
///   grid_offset_y_mm + p . e2, r), ref = min(sweep_start_rad, -(sweep_start_rad + sweep_rad)) for
///   shells and end cross-sections and the lip's end angle times sin(h - phi) for a cut or lip --
///   with bend_rad = pi exactly the grid of the level arc whose cross-section is the bowl's
///   mirrored about its axis, continued past the bowl's join plane. Bends contribute no
///   StructurePlanarFaces. A bend with sweep_rad
///   <= 0 or bend_rad <= 0 contributes no geometry.
/// \pre Every tapered box in `map.structures` (boxIsTapered) has `half_z_mm > 0` (boxSectionAt
/// divides by it; the bake
///   guarantees it through boxShapeValid). A plain box has no such requirement. Every capsule has
///   radius_mm > 0 and half_z_mm >= 0.
/// \todo ISSUE 26-11-16-07 Structure shading leftovers seen on the roundness stills
[[nodiscard]] StructureMesh buildStructureMesh(GameMap const& map,
                                               std::optional<int> arc_segments = std::nullopt);

}  // namespace unbound::render3d
