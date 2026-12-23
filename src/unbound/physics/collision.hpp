/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <utility>
#include <vector>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

// Generic, body-shape-agnostic two-body and shape-overlap primitives --
// no knowledge of PlayerState/ProjectileState here, so these are reusable
// for any dynamic body. The orchestration that knows *which* bodies to
// check against each other each tick lives in projectile.hpp instead.
//
// Coordinates are typed length vectors (Vec3<Length>), radii/penetration
// are Length, normals are dimensionless Vec3<double>, velocities are
// Vec3<Speed>. Positions are plain length vectors rather than affine
// Vec3Point: this is a pure geometry kernel where the point/vector
// distinction would just fight the math -- the caller holds the affine
// state and hands displacements in here.

/// \brief Whether two spheres overlap.
/// \detail Only fills `normal` (pointing from b toward a) and `penetration` (how far apart they
///   need to move to just touch) when it returns true. If the centers exactly coincide, `normal`
///   arbitrarily points +z rather than being left undefined.
bool sphereSphereOverlap(Vec3<Length> const& center_a, Length radius_a,
                         Vec3<Length> const& center_b, Length radius_b, Vec3<double>* normal,
                         Length* penetration);

/// \brief The capsule's central axis endpoints for a body of this shape centered at `center`.
/// \detail Assumes the body is upright (z-aligned), which holds for every entity in this 2D-slice
///   prototype today. For a degenerate capsule (segment_length_mm == 0, i.e. a sphere), `bottom`
///   and `top` both come out equal to `center`.
void capsuleAxisEndpoints(Vec3<Length> const& center, Capsule const& capsule, Vec3<Length>& bottom,
                          Vec3<Length>& top);

/// \brief The point on the capsule's surface reached by casting a ray from the midpoint of its
///   axis in `direction` (a unit vector).
/// \detail Accounts for the cylindrical body vs. the rounded end caps, so e.g. spawning something
///   just outside a character's capsule along an arbitrary aim direction lands exactly on the
///   surface instead of still inside it.
Vec3<Length> capsuleSurfacePointFromCenter(Vec3<Length> const& capsule_bottom,
                                           Vec3<Length> const& capsule_top, Length capsule_radius,
                                           Vec3<double> const& direction);

/// \brief Whether a sphere overlaps a capsule (a line segment with a radius, e.g. the player's
///   body).
/// \detail `capsule_bottom`/`capsule_top` are the segment's *central axis* endpoints, not the
///   capsule's overall top/bottom -- already inset from the visual extremes by capsule_radius.
///   `normal` (pointing from the capsule axis toward the sphere center) and `penetration` are only
///   filled in when this returns true.
bool sphereCapsuleOverlap(Vec3<Length> const& sphere_center, Length sphere_radius,
                          Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                          Length capsule_radius, Vec3<double>* normal, Length* penetration);

/// \brief Whether two capsules overlap.
/// \detail Each capsule is its central-axis segment (the same `bottom`/`top` endpoints
///   capsuleAxisEndpoints produces) plus a radius. Works for arbitrarily-oriented segments (finds
///   the closest points between the two axes, then treats each as a sphere of its radius), not
///   just the upright, parallel case current agents use. `normal` (pointing from b's axis toward
///   a's) and `penetration` are only filled in when this returns true.
bool capsuleCapsuleOverlap(Vec3<Length> const& bottom_a, Vec3<Length> const& top_a, Length radius_a,
                           Vec3<Length> const& bottom_b, Vec3<Length> const& top_b, Length radius_b,
                           Vec3<double>* normal, Length* penetration);

// --- Swept (continuous) variants: a body moving fast enough can cover
// more than its own radius in one tick, so checking overlap only at the
// tick's end position can miss it (tunneling). These instead sample
// several linearly-interpolated positions across the tick (capsule
// endpoints translate but don't rotate) and report the first overlap.
// A deliberately simple technique -- not an exact analytic
// time-of-impact -- that catches tunneling as long as
// chooseSweepSubstepCount's sample count is high enough that no single
// substep's relative displacement exceeds the combined radius.

/// \brief How many linear substeps a sweep needs so no single substep's relative displacement
///   exceeds half the combined radius (a safety margin against missing a grazing hit near a
///   substep boundary).
/// \detail Clamped to a sane cap so a degenerate huge displacement can't make a sweep arbitrarily
///   expensive.
int chooseSweepSubstepCount(Length relative_displacement, Length combined_radius);

/// \brief Sweeps two spheres, each linearly interpolated from its own start to end position over
///   the tick.
/// \detail `hit_t` (the substep fraction in [0,1] at which the earliest overlap was found),
///   `normal`, and `penetration` are only filled in when this returns true; `hit_t` is 0 if already
///   overlapping at the start.
bool sweptSphereSphereOverlap(Vec3<Length> const& start_a, Vec3<Length> const& end_a,
                              Length radius_a, Vec3<Length> const& start_b,
                              Vec3<Length> const& end_b, Length radius_b, double* hit_t,
                              Vec3<double>* normal, Length* penetration);

/// \brief Sweeps a moving sphere against a capsule whose two axis endpoints each translate
///   linearly from their own start to end position over the tick (e.g. the ego walking/falling
///   while the ball flies past).
/// \detail `hit_t`/`normal`/`penetration` have the same semantics as sweptSphereSphereOverlap.
bool sweptSphereCapsuleOverlap(Vec3<Length> const& sphere_start, Vec3<Length> const& sphere_end,
                               Length sphere_radius, Vec3<Length> const& capsule_bottom_start,
                               Vec3<Length> const& capsule_bottom_end,
                               Vec3<Length> const& capsule_top_start,
                               Vec3<Length> const& capsule_top_end, Length capsule_radius,
                               double* hit_t, Vec3<double>* normal, Length* penetration);

/// \brief Sweeps two capsules, each axis endpoint translating linearly from its start to its end
///   pose over the tick, and reports the first substep at which they overlap.
/// \pre `hit_t`, `normal` and `penetration` non-null.
/// \detail Substep count from `chooseSweepSubstepCount(|relative displacement of the centres|,
///   radius_a + radius_b)` (a capsule's centre is the midpoint of its axis); samples t = 0, 1/N,
///   ..., 1 in order and stops at the first overlap by `capsuleCapsuleOverlap`. `hit_t` (0 if
///   already overlapping at the start), `normal` (from b's axis toward a's) and `penetration` are
///   filled only on a true return and equal what `capsuleCapsuleOverlap` reports for the two poses
///   at `hit_t`. Catches two capsules that pass through each other within the tick while
///   overlapping at neither end. False, outputs untouched, when no sample overlaps. A stationary
///   pair (start == end for both) returns exactly what `capsuleCapsuleOverlap` returns, with
///   `hit_t == 0` on a true return.
bool sweptCapsuleCapsuleOverlap(Vec3<Length> const& bottom_a_start,
                                Vec3<Length> const& bottom_a_end, Vec3<Length> const& top_a_start,
                                Vec3<Length> const& top_a_end, Length radius_a,
                                Vec3<Length> const& bottom_b_start,
                                Vec3<Length> const& bottom_b_end, Vec3<Length> const& top_b_start,
                                Vec3<Length> const& top_b_end, Length radius_b, double* hit_t,
                                Vec3<double>* normal, Length* penetration);

/// \brief Resolves a collision between two *dynamic* bodies along `normal` (pointing from b toward
///   a): the standard momentum-conserving, restitution-scaled impulse exchange (restitution=1
///   conserves all normal-direction kinetic energy, restitution=0 leaves both bodies with the same
///   velocity along the normal).
/// \detail No-op if already separating. Only touches the normal component -- tangential motion
///   (sliding contact, spin, friction) isn't modeled. Against *static* terrain (infinite
///   effective mass on one side) the same rule is resolveContactVelocity (physics_world.hpp); this
///   is the general two-finite-mass exchange.
void resolveBodyCollision(Vec3<Speed>* velocity_a, KilogramF64 mass_a, Vec3<Speed>* velocity_b,
                          KilogramF64 mass_b, Vec3<double> const& normal, double restitution);

// --- Broad phase: prune the O(n^2) pairwise sweep down to just the pairs
// whose swept motion could possibly overlap this tick, so the expensive
// narrow-phase sweep only runs on candidates. ---

/// \brief Axis-aligned bounding box in typed length space.
struct Aabb {
    Vec3<Length> min;
    Vec3<Length> max;
};

/// \brief The AABB of a sphere of `radius` swept linearly from `start` to `end`.
/// \detail Bounds the body's whole tick of motion, so two swept spheres whose boxes don't overlap
///   cannot possibly collide this tick.
Aabb sweptSphereAabb(Vec3<Length> const& start, Vec3<Length> const& end, Length radius);

/// \brief The AABB of a capsule of `radius` whose axis endpoints each translate linearly from
///   their start to their end position: the box of the four endpoints grown by `radius`.
Aabb sweptCapsuleAabb(Vec3<Length> const& bottom_start, Vec3<Length> const& bottom_end,
                      Vec3<Length> const& top_start, Vec3<Length> const& top_end, Length radius);

/// \brief How far a sweep's broad-phase box is grown so the interpolation rounding of the sampled
///   sweeps never puts a sample outside it, in mm.
inline constexpr double k_sweep_box_pad_mm = 1.0;

/// \brief Whether two boxes meet (closed faces). An axis whose bounds compare with a NaN never
///   separates them.
/// \detail The broad-phase contract of the sampled sweeps, for finite inputs: when
///   sweptSphereCapsuleOverlap returns true, aabbsMeet(sweptSphereAabb(sphere_start, sphere_end,
///   sphere_radius + k_sweep_box_pad_mm), sweptCapsuleAabb(capsule endpoints, capsule_radius))
///   holds; when sweptCapsuleCapsuleOverlap returns true, the two sweptCapsuleAabb boxes, one
///   grown by its radius plus k_sweep_box_pad_mm, meet. A caller may skip the sweep when they do
///   not.
[[nodiscard]] bool aabbsMeet(Aabb const& a, Aabb const& b);

/// \brief The index pairs (i < j) whose AABBs overlap, in ascending (i, then j) order -- a caller
///   iterates these exactly as it would a brute-force i<j double loop, just skipping the
///   non-overlapping majority.
/// \detail Conservative -- never omits a truly-overlapping pair. Sort-and-sweep on x: O(n log n +
///   k) for k reported pairs, versus O(n^2) brute force.
std::vector<std::pair<int, int>> sweptAabbOverlapPairs(std::vector<Aabb> const& boxes);

// --- Structure primitives: an UPRIGHT capsule (or a sphere: the degenerate
// bottom == top) vs the map's yaw-only oriented structure shapes. Pure
// geometry, body-shape-agnostic -- `querySurface` (surface_contact.hpp)
// orchestrates which structures to test each tick.
//
// Frame convention: each primitive is centred at its `center_*_mm`. An untilted one turns only
// about world +z (yaw), which leaves the upright capsule axis upright, so its test transforms the
// axis into the yaw-local frame (translate by -center, rotate by -yaw), solves against the now
// axis-aligned primitive, and rotates the outward normal / contact point back to world. A tilted
// box or wedge (structureTilted, world/structure_frame.hpp) is also turned by pitch and roll; its
// test takes the axis into the full local frame (structureLocalPoint), where it is a general
// segment, and solves exactly against the convex solid. `capsule_bottom`/`capsule_top` are the
// axis endpoints (as capsuleAxisEndpoints produces); they must share x and y (upright). `normal`
// (unit, pointing out of the surface toward the capsule), `penetration`, and `*contact_point`
// (nullable) are filled only on a true return.
//
// Axis partly or wholly inside a solid: the depth along a direction n is how far the whole axis
// must move along n to leave the solid, and `normal` and `penetration` give the least such move
// found plus the radius, so one push by normal * penetration parts the two. For a convex solid
// (box, wedge, frustum) it is the least of all moves; what the others do is stated at each test.
// `*contact_point` lies on the solid's surface, where the moved axis touches it. For an axis of
// zero length (a sphere) the move is the one through the face nearest to its centre.
//
// The frustum and the sphere are solids of revolution about a vertical axis and ignore yaw; their
// tests work in world axes directly (see each test). The bend is the arc's cross-section revolved
// about a vertical axis; its test works in the meridian half-plane (see capsuleBendOverlap).
//
// The arc is a solid thick-walled pipe: the annular sector between its inner
// and outer shells, extruded, finished with a straight or rounded lip at each
// sweep end. A capsule whose axis is inside the wall is pushed out whole, so it
// can neither fall through the ride surface, pass through the wall from behind,
// nor tunnel a sweep-end lip (arc_concave only selects the ride face for
// Phase 2 support, unused here).

/// \brief Whether the upright capsule overlaps `box` (a `StructureKind::k_box`).
/// \detail See the "Structure primitives" section comment above for the shared frame convention and
///   output-parameter semantics.
///   A tapered box (`boxIsTapered`) is the convex solid whose horizontal section at local height z
///   is `boxSectionAt(box, z)`; its four side faces are planar (a side's bottom and top edges are
///   parallel lines).
///   Outside: true when the axis segment comes closer than `radius`; penetration = radius -
///   distance, the normal points from the nearest solid point toward the segment (+z when the
///   two coincide), the contact is that point.
///   Axis partly or wholly inside the solid: pushed out by the least move, along a face normal or
///   level away from an edge, that takes the whole axis out; penetration = radius + that move, the
///   normal is its unit direction (a side face's is tilted up for a positive inset, down for a
///   negative one). With the foot 1000 mm below the top of a large box, the penetration is 1000 +
///   radius, however long the axis. The contact is, for a face crossed by the axis, the exit point
///   of the axis end deepest along the normal (end + normal * move); for a face parallel to the
///   axis, that of the middle of the axis's stretch inside the solid; for an edge, the edge's
///   point nearest the moved axis. An exact tie takes a face before an edge, and the first face in
///   the order bottom, top, -y, +x, +y, -x. An axis that only touches the surface has a move of 0.
///   A plain box (all insets 0) is solved as the x-z rectangle extruded along local y, with the
///   same rules; an exact tie takes the first in the order bottom, +x, top, -x, then the nearer y
///   face.
///   Tilted (structureTilted: pitch_rad or roll_rad non-zero): the solid is the convex hull of
///   structureCorners(box), placed by structureAxes, and the test is exact against it for the axis
///   in its tilted local direction. Axis partly or wholly inside the solid: the same least move,
///   the edge directions being the ones square to the edge and to the axis (so level in the
///   world); the normal is given in the world.
///   Otherwise true when the axis comes closer than `radius` to the solid: penetration = radius -
///   distance, the normal points from the nearest solid point toward the axis (world +z when the
///   two coincide), the contact is that point. These are the untilted rules, so at pitch = roll =
///   0 they give the untilted results.
/// \pre A tilted box has half_x_mm, half_y_mm, half_z_mm > 0 and boxShapeValid (its faces are
///   then planar polygons of positive area).
/// \pre `box.kind == StructureKind::k_box`.
/// \pre A tapered box (boxIsTapered) has `half_z_mm > 0` (boxSectionAt divides by it; the bake
///   guarantees it through boxShapeValid). A plain box has no such requirement.
bool capsuleBoxOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& box, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the upright capsule overlaps `wedge` (a `StructureKind::k_wedge`).
/// \detail See the "Structure primitives" section comment above for the shared frame convention and
///   output-parameter semantics.
///   Untilted: the ramp's triangular x-z cross-section (z = -half_z at local -x rising to +half_z
///   at +x, vertical back face at +x) extruded along local y over [-half_y, half_y], with the
///   box's outside and inside rules: an axis inside leaves by the least move, along a face normal
///   or level away from an edge (over the thin end at -x too), that takes the whole axis out.
///   Tilted (structureTilted): the convex hull of structureCorners(wedge), placed by structureAxes,
///   with the tilted box's rules (capsuleBoxOverlap).
/// \pre `wedge.kind == StructureKind::k_wedge`.
/// \pre A tilted wedge has half_x_mm, half_y_mm, half_z_mm > 0.
bool capsuleWedgeOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                         Length radius, StructurePrimitive const& wedge, Vec3<double>* normal,
                         Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the upright capsule overlaps `arc` (a `StructureKind::k_arc`, the thick-walled
///   pipe).
/// \detail See the "Structure primitives" section comment above for the shared frame convention and
///   output-parameter semantics.
///   Level arc (slope == 0): the capsule axis, at local y = py, is solved in the cross-section
///   plane at cy = clamp(py, -length/2, length/2) as a 2D vertical segment against the annular
///   sector (with its lips), the perpendicular offset py - cy folded into the distance.
///   Sloped arc (slope != 0, the sheared pipe whose cross-section at local y is lifted by slope *
///   y): the same solve with the segment shifted down by slope * cy, giving the level result's
///   local normal n = (n_x, n_y, n_z), penetration p and contact c. With the axis within the
///   extrusion (|py| <= length/2, so n_y = 0) the normal becomes (n_x, -slope * n_z, n_z) / k
///   with k = sqrt(1 + slope^2 * n_z^2) -- the sheared surface's true normal at the contact, so
///   a capsule resting on the floor of a concave pipe gets a normal component along -y *
///   sign(slope), pointing downhill -- and the penetration p / k (the push along that normal
///   that clears the 2D overlap). Beyond an end (|py| > length/2) the normal and penetration are
///   the level ones against the lifted end cross-section. Either way the contact is c lifted by
///   slope * cy. At slope 0 the outputs are exactly the level ones.
///   True when the axis comes closer than `radius` to the solid, or lies inside it. Outside:
///   penetration = radius - distance, the normal from the nearest solid point toward the axis
///   (+z in the cross-section when the two coincide within the arc's length).
///   Inside the wall, partly or wholly (any stretch of the axis in it, across a cut or a lip too):
///   penetration = radius + the move that takes the whole axis out of the cross-section, the normal
///   its direction. The cross-section is not convex: the move is the shortest of a fixed set
///   (radially or level over a shell; along a straight cut's normal or past its corners; away from
///   a rounded lip) that clears the axis, so a slightly shorter one can exist. When none of them
///   clears it, the move takes the middle of the axis's longest stretch inside to the nearest face,
///   and more pushes may be needed. The pipe's length ends are never the way out. A sphere leaves
///   through the nearest face. Past a length end, over the end's face, the nearest solid point is
///   on that face: distance |py| - length/2, normal along the pipe's axis. A rounded lip is an
///   exact half circle. On the pipe's own axis line the distance is the inner shell's radius. For a
///   sloped arc these distances are the ones in the lifted cross-section, before the division by k,
///   so one push may fall short and a few may be needed.
/// \pre `arc.kind == StructureKind::k_arc`.
bool capsuleArcOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& arc, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the upright capsule overlaps `bend` (a StructureKind::k_bend: the arc's
///   cross-section revolved about a vertical axis).
/// \detail Exact against the revolved solid. With (phi, s, in_range) = bendMeridianAt(bend,
///   axis x, axis y) (pipe_bend.hpp) and the axis's z span [bz, tz] relative to center_z:
///   In range (phi in [0, bend_rad]): solved in the meridian half-plane through the bend axis and
///   the capsule axis, where the bend's section is the arc cross-section (shells, sweep-end cuts
///   or rounded lips; a bowl's sweep end on the axis has none, bendSweepEndFaced) and the capsule
///   axis is the vertical segment at in-plane coordinate s -- exactly capsuleArcOverlap's in-plane
///   solve for a level arc at the same (s, z): true when the segment comes closer than `radius`
///   to the section (penetration = radius - distance, the in-plane normal from the nearest
///   section point toward the segment, +z when they coincide) or when any stretch of the segment
///   lies inside the section (penetration = radius + the move that takes the whole segment out,
///   the normal its in-plane direction, both as in capsuleArcOverlap). The move is judged in this
///   half-plane alone: near a bowl's axis it can lead across the bend axis into the wall on the
///   other side, and a second push is needed. The in-plane normal (n_s,
///   n_z) is lifted to (n_s * u(phi), n_z), u(phi) = (cos(yaw + phi), sin(yaw + phi)); the contact
///   is the in-plane section point (c_s, c_z) placed at centre + (bend_radius_mm + c_s) * u(phi)
///   and height center_z + c_z. So a capsule resting on a concave corner's floor gets a normal of
///   about +z, one against its outer wall a normal pointing back toward the bend axis. Out of
///   range: against the nearer (by 3D distance) of the two end cross-sections, each the planar
///   section in the vertical plane through the bend axis along u(0) or u(bend_rad): the segment is
///   projected onto that plane (in-plane s' = its distance along u minus bend_radius_mm,
///   perpendicular offset w along u rotated +90 degrees), the distance is sqrt(d2^2 + w^2) with d2
///   the in-plane distance to the section (0 when the projection lies inside it; a bowl's section
///   reaches the bend axis and stops there in a straight edge), true when that is below `radius`,
///   penetration = radius - distance, the normal pointing from the nearest section point toward the
///   segment (+z when they coincide), the contact that section point. A capsule on a bowl's axis (d
///   == 0) is solved in the phi = 0 half-plane. Outputs (normal, penetration, nullable contact) are
///   written only on a true return.
/// \pre `bend.kind == StructureKind::k_bend`; radius_mm > 0, thickness_mm >= 0, sweep_rad > 0,
///   0 < bend_rad <= 2*pi; a corner (bend_radius_mm > 0) has bend_radius_mm >= radius_mm +
///   (arc_concave ? thickness_mm : 0); a bowl (bend_radius_mm == 0) has its section angles
///   within [0, pi] or within [-pi, 0]; capsule axis upright (bottom and top share x and y).
bool capsuleBendOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                        Length radius, StructurePrimitive const& bend, Vec3<double>* normal,
                        Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the upright capsule overlaps `frustum` (a solid StructureKind::k_frustum).
/// \detail Exact, yaw ignored: solved in the meridian plane through the frustum's axis and the
///   capsule axis (a solid of revolution's nearest point to a vertical segment lies in that
///   plane), where the frustum's section is the trapezoid z in [center_z - half_z, center_z +
///   half_z], |s| <= r(z) with r linear from radius_mm (bottom) to top_radius_mm (top), and the
///   capsule axis is the vertical segment at s = d, its horizontal distance from the frustum
///   axis. Outside: true when the axis segment comes closer than `radius` to the solid;
///   `penetration = radius - distance`, the normal points from the nearest solid point toward the
///   axis (+z when the two coincide), `*contact_point` is that solid point. Axis segment partly or
///   wholly inside the solid: true, pushed out by the least move, along the normal of the side, top
///   disc or bottom disc or level away from the wider disc's rim, that takes the whole axis out;
///   `penetration = radius + that move`, the normal its direction, `*contact_point` the exit point
///   (capsuleBoxOverlap's contact rules; the rim point for a level move). The meridian
///   normal is lifted to 3D along the horizontal direction from the frustum axis to the capsule
///   axis; on the frustum's own axis (d == 0) world +x stands in for it; a level way out then leads
///   along world -x on a tapering frustum, +x on a cylinder. So a capsule resting on the top disc
///   gets normal +z, one under the bottom disc -z, and one against the side the side's outward
///   normal (horizontal for a cylinder, tilted up by the taper for a narrowing top, down for a
///   widening one). Outputs are written only on a true return.
/// \pre `frustum.kind == k_frustum`, `frustum.radius_mm > 0`, `frustum.top_radius_mm >= 0`,
///   `frustum.half_z_mm > 0`; capsule axis upright (bottom and top share x and y).
bool capsuleFrustumOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                           Length radius, StructurePrimitive const& frustum, Vec3<double>* normal,
                           Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the upright capsule overlaps `sphere` (a solid StructureKind::k_sphere).
/// \detail True when the axis segment's nearest point to the centre (the centre's z clamped into
///   the segment's z span, at the axis's x/y) is closer than `sphere.radius_mm + radius`; the
///   normal points from the centre toward that point (+z when they coincide), `penetration = R +
///   radius - distance`, and `*contact_point` is the sphere's surface point along the normal.
///   One push by normal * penetration parts the two, except when the axis passes through the
///   centre: the +z normal is then a stand-in, and the part of the axis below the centre can still
///   be inside after the push: with b the length of the axis below the centre,
///   ceil(b / (`sphere.radius_mm` + `radius`)) + 1 pushes part the two.
///   Yaw ignored. Outputs are written only on a true return.
/// \pre `sphere.kind == k_sphere`, `sphere.radius_mm > 0`; capsule axis upright.
bool capsuleSphereOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                          Length radius, StructurePrimitive const& sphere, Vec3<double>* normal,
                          Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the capsule from `capsule_bottom` to `capsule_top` (radius `radius`) overlaps
///   `capsule` (a solid StructureKind::k_capsule).
/// \detail The solid is every point within capsule.radius_mm of its axis segment [P-, P+],
///   P+- = centre +- half_z_mm * a, a = structureAxes(capsule).z (world/structure_frame.hpp). With
///   A on the body's axis segment and B on [P-, P+] the closest pair of the two segments (the pair
///   capsuleCapsuleOverlap uses; for parallel overlapping axes, where several pairs are equally
///   close, that routine's deterministic choice) and d = |A - B|: true when d < radius +
///   capsule.radius_mm; then `*normal` = (A - B) / d (world +z when d <= 1e-9 mm, the threshold
///   capsuleSphereOverlap uses), `*penetration` = radius + capsule.radius_mm - d, and
///   `*contact_point` (when non-null) = B + normal * capsule.radius_mm. For d > 1e-9 mm that is
///   the solid's surface point toward the body, so a body outside is pushed by radius minus its
///   axis's distance to the solid, and a body whose axis is inside by radius plus the depth, out
///   through the nearest surface point, as for the other kinds. For d <= 1e-9 mm (the two axes
///   meet) the +z normal is a stand-in: the contact point B + capsule.radius_mm * z need not lie
///   on the solid's surface (a tilted capsule reaches further above B), and one push along the
///   normal by the penetration need not separate the body. Any orientation of
///   either axis; a sphere body (capsule_bottom == capsule_top) included. With half_z_mm == 0 the
///   results equal capsuleSphereOverlap's for the k_sphere of the same centre and radius (to
///   1e-9 mm and 1e-12). Outputs are written only on a true return.
/// \pre `capsule.kind == StructureKind::k_capsule`, `capsule.radius_mm > 0`,
///   `capsule.half_z_mm >= 0`, all fields finite.
bool capsuleCapsuleSolidOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                                Length radius, StructurePrimitive const& capsule,
                                Vec3<double>* normal, Length* penetration,
                                Vec3<Length>* contact_point);

/// \brief Dispatches to the right per-kind test above from `structure`'s own kind tag -- the one
///   call surface_contact.hpp needs over a heterogeneous structure list.
/// \detail Returns exactly what the per-kind call returns, outputs included.
bool capsuleStructureOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                             Length radius, StructurePrimitive const& structure,
                             Vec3<double>* normal, Length* penetration,
                             Vec3<Length>* contact_point);

}  // namespace unbound
