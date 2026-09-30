#pragma once

#include <utility>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/volume.hpp"
#include "src/unbound/world/structure_primitive.hpp"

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
///   (sliding contact, spin, friction) isn't modeled. Deliberately simpler than
///   ResolveImpactVelocity (physics_world.hpp), which models the ego's specific bounce/slide feel
///   against *static* terrain (infinite effective mass on one side); this is the general
///   two-finite-mass exchange.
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
// Frame convention: each primitive is centered at its `center_*_mm` with a
// single yaw rotation about world +z. A yaw about +z leaves the upright
// (z-aligned) capsule axis upright, so each test transforms the axis into
// the primitive's yaw-local frame (translate by -center, rotate by -yaw),
// solves against the now axis-aligned primitive, and rotates the outward
// normal / contact point back to world. `capsule_bottom`/`capsule_top` are
// the axis endpoints (as capsuleAxisEndpoints produces); they must share x
// and y (upright). `normal` (unit, pointing out of the surface toward the
// capsule), `penetration`, and `*contact_point` (nullable) are filled only
// on a true return.
//
// The arc is a solid thick-walled pipe: the annular sector between its inner
// and outer shells, extruded, finished with a straight or rounded lip at each
// sweep end. The capsule is pushed out of whichever face it is nearest, so it
// can neither fall through the ride surface, pass through the wall from behind,
// nor tunnel a sweep-end lip (arc_concave only selects the ride face for
// Phase 2 support, unused here).

/// \brief Whether the upright capsule overlaps `box` (a `StructureKind::k_box`).
/// \detail See the "Structure primitives" section comment above for the shared frame convention and
///   output-parameter semantics.
/// \pre `box.kind == StructureKind::k_box`.
bool capsuleBoxOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& box, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the upright capsule overlaps `wedge` (a `StructureKind::k_wedge`).
/// \detail See the "Structure primitives" section comment above for the shared frame convention and
///   output-parameter semantics.
/// \pre `wedge.kind == StructureKind::k_wedge`.
bool capsuleWedgeOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                         Length radius, StructurePrimitive const& wedge, Vec3<double>* normal,
                         Length* penetration, Vec3<Length>* contact_point);

/// \brief Whether the upright capsule overlaps `arc` (a `StructureKind::k_arc`, the thick-walled
///   pipe).
/// \detail See the "Structure primitives" section comment above for the shared frame convention and
///   output-parameter semantics.
/// \pre `arc.kind == StructureKind::k_arc`.
bool capsuleArcOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& arc, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point);

/// \brief Dispatches to the right per-kind test above from `structure`'s own kind tag -- the one
///   call surface_contact.hpp needs over a heterogeneous structure list.
/// \todo PLAN-drop-map step B3: k_frustum and k_sphere return false until their tests land.
bool capsuleStructureOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                             Length radius, StructurePrimitive const& structure,
                             Vec3<double>* normal, Length* penetration,
                             Vec3<Length>* contact_point);

}  // namespace unbound
