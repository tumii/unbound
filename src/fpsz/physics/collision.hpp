#pragma once

#include <utility>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/core/vec3.hpp"
#include "src/fpsz/physics/volume.hpp"

namespace fpsz {

// Generic, body-shape-agnostic two-body and shape-overlap primitives --
// no knowledge of PlayerState/ProjectileState here, so these are
// reusable for any future dynamic body (vehicles, debris, ...), not just
// the current player-vs-projectile case. The orchestration that knows
// *which* bodies to check against each other each tick lives in
// projectile.hpp instead.
//
// Coordinates here are typed length vectors (Vec3<Length>), radii/
// penetration are Length, normals are dimensionless Vec3<double>, and the
// body solver's velocities are Vec3<Speed>. Positions are plain length
// vectors rather than affine Vec3Point: this is a pure geometry kernel
// (midpoints, lerps, centroids) where the point/vector distinction that
// matters at the state/API level would just fight the math -- the caller
// holds the affine Vec3Point state and hands displacements in here.

// True if two spheres overlap; only fills `normal` (pointing from b
// toward a) and `penetration` (how far apart they need to move to just
// touch) when it returns true. If the centers exactly coincide, `normal`
// arbitrarily points +z rather than being left undefined.
bool sphereSphereOverlap(Vec3<Length> const& center_a, Length radius_a,
                         Vec3<Length> const& center_b, Length radius_b, Vec3<double>* normal,
                         Length* penetration);

// The capsule's central axis endpoints for a body of this shape centered
// at `center` -- assumes the body is upright (z-aligned), which holds for
// every entity in this 2D-slice prototype today. For a degenerate capsule
// (segment_length_mm == 0, i.e. a sphere), bottom and top both come out
// equal to `center`.
void capsuleAxisEndpoints(Vec3<Length> const& center, Capsule const& capsule, Vec3<Length>& bottom,
                          Vec3<Length>& top);

// The point on the capsule's surface reached by casting a ray from the
// midpoint of its axis in `direction` (a unit vector). Unlike a sphere,
// a capsule's surface isn't at a fixed radius from its center -- this
// accounts for the cylindrical body vs. the rounded end caps, so e.g.
// spawning something just outside a character's capsule along an
// arbitrary aim direction (including steep up/down angles toward the
// caps) lands exactly on the surface instead of still inside it.
Vec3<Length> capsuleSurfacePointFromCenter(Vec3<Length> const& capsule_bottom,
                                           Vec3<Length> const& capsule_top, Length capsule_radius,
                                           Vec3<double> const& direction);

// True if a sphere overlaps a capsule (a line segment with a radius,
// e.g. the player's body -- see kEgoHeightMm/kEgoRadiusMm in
// constants.hpp for where that shape is defined). `capsule_bottom` and
// `capsule_top` are the segment's two end points (the *central axis*
// endpoints, not the capsule's overall top/bottom -- i.e. already
// inset from the visual extremes by capsule_radius, the same way the
// rendered capsule's hemispherical caps are centered there). `normal`
// (pointing from the capsule axis toward the sphere center) and
// `penetration` are only filled in when this returns true.
bool sphereCapsuleOverlap(Vec3<Length> const& sphere_center, Length sphere_radius,
                          Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                          Length capsule_radius, Vec3<double>* normal, Length* penetration);

// True if two capsules overlap. Each capsule is its central-axis segment
// (the same `bottom`/`top` endpoints capsuleAxisEndpoints produces --
// already inset from the visual extremes by the radius) plus a radius.
// Works for arbitrarily-oriented segments (finds the closest points
// between the two axes, then treats each as a sphere of its radius), so
// it isn't limited to the upright, parallel case the current agents
// happen to be -- future non-upright bodies reuse it unchanged. `normal`
// (pointing from b's axis toward a's) and `penetration` are only filled
// in when this returns true.
bool capsuleCapsuleOverlap(Vec3<Length> const& bottom_a, Vec3<Length> const& top_a, Length radius_a,
                           Vec3<Length> const& bottom_b, Vec3<Length> const& top_b, Length radius_b,
                           Vec3<double>* normal, Length* penetration);

// --- Swept (continuous) variants: a body moving fast enough can cover
// more than its own radius in a single tick, so checking overlap only
// at the tick's *end* position can miss it entirely -- it was never
// caught at any sampled instant, even though its path passed straight
// through the target (tunneling). These instead sample several
// linearly-interpolated positions across the tick (both bodies can be
// moving; capsule endpoints translate but don't rotate, which holds for
// the ego since it's always upright) and report the first one that
// overlaps. This is a deliberately simple technique -- not an exact
// analytic time-of-impact -- but it's shape-agnostic (reuses the
// instantaneous overlap tests above unchanged) and catches tunneling as
// long as chooseSweepSubstepCount's sample count is high enough that no
// single substep's relative displacement exceeds the combined radius.

// How many linear substeps a sweep needs so no single substep's
// relative displacement exceeds half the combined radius (a safety
// margin against missing a grazing hit near a substep boundary).
// Clamped to a sane cap so a degenerate huge displacement can't make a
// sweep arbitrarily expensive.
int chooseSweepSubstepCount(Length relative_displacement, Length combined_radius);

// Sweeps two spheres, each linearly interpolated from its own start to
// end position over the tick. `hit_t` (the substep fraction in [0,1] at
// which the earliest overlap was found), `normal`, and `penetration`
// are only filled in when this returns true; `hit_t` is 0 if already
// overlapping at the start.
bool sweptSphereSphereOverlap(Vec3<Length> const& start_a, Vec3<Length> const& end_a,
                              Length radius_a, Vec3<Length> const& start_b,
                              Vec3<Length> const& end_b, Length radius_b, double* hit_t,
                              Vec3<double>* normal, Length* penetration);

// Sweeps a moving sphere against a capsule whose two axis endpoints
// each translate linearly from their own start to end position over the
// tick (e.g. the ego walking/falling while the ball flies past).
// `hit_t`/`normal`/`penetration` have the same semantics as
// sweptSphereSphereOverlap.
bool sweptSphereCapsuleOverlap(Vec3<Length> const& sphere_start, Vec3<Length> const& sphere_end,
                               Length sphere_radius, Vec3<Length> const& capsule_bottom_start,
                               Vec3<Length> const& capsule_bottom_end,
                               Vec3<Length> const& capsule_top_start,
                               Vec3<Length> const& capsule_top_end, Length capsule_radius,
                               double* hit_t, Vec3<double>* normal, Length* penetration);

// Resolves a collision between two *dynamic* bodies along `normal`
// (pointing from b toward a): the standard momentum-conserving,
// restitution-scaled impulse exchange (a coefficient-of-restitution
// model -- restitution=1 conserves all normal-direction kinetic energy,
// restitution=0 leaves both bodies with the same velocity along the
// normal). No-op if the bodies are already separating along the normal.
// Only ever touches the normal component of each velocity -- tangential
// motion (sliding contact, spin, friction) isn't modeled here. This is
// deliberately a different, simpler formula than ResolveImpactVelocity
// (physics_world.hpp): that one models the ego's specific "barely
// bounce, redirect leftover energy into existing sliding" feel against
// *static* terrain (infinite effective mass on one side); this one is
// the general two-finite-mass exchange, for when both sides actually
// move.
void resolveBodyCollision(Vec3<Speed>* velocity_a, KilogramF64 mass_a, Vec3<Speed>* velocity_b,
                          KilogramF64 mass_b, Vec3<double> const& normal, double restitution);

// --- Broad phase: prune the O(n^2) pairwise sweep down to just the pairs
// whose swept motion could possibly overlap this tick, so the expensive
// narrow-phase sweep only runs on candidates. ---

// Axis-aligned bounding box in typed length space.
struct Aabb {
    Vec3<Length> min;
    Vec3<Length> max;
};

// The AABB of a sphere of `radius` swept linearly from `start` to `end` -- it
// bounds the body's whole tick of motion, so two swept spheres whose boxes
// don't overlap cannot possibly collide this tick.
Aabb sweptSphereAabb(Vec3<Length> const& start, Vec3<Length> const& end, Length radius);

// The index pairs (i < j) whose AABBs overlap, returned in ascending (i, then
// j) order -- the only pairs a narrow-phase sweep can report a hit for. A
// caller iterates these exactly as it would a brute-force i<j double loop, just
// skipping the non-overlapping majority: identical results, no O(n^2) scan.
// Conservative -- never omits a truly-overlapping pair (it may include extra
// ones the narrow phase then rejects). Sort-and-sweep on x: O(n log n + k) for
// k reported pairs, versus O(n^2) brute force.
std::vector<std::pair<int, int>> sweptAabbOverlapPairs(std::vector<Aabb> const& boxes);

}  // namespace fpsz
