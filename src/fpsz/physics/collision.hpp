#pragma once

#include "src/fpsz/core/types.hpp"

namespace fpsz {

// Generic, body-shape-agnostic two-body and shape-overlap primitives --
// no knowledge of PlayerState/ProjectileState here, so these are
// reusable for any future dynamic body (vehicles, debris, ...), not just
// the current player-vs-projectile case. The orchestration that knows
// *which* bodies to check against each other each tick lives in
// projectile.hpp instead.

// True if two spheres overlap; only fills `normal` (pointing from b
// toward a) and `penetration_mm` (how far apart they need to move to
// just touch) when it returns true. If the centers exactly coincide,
// `normal` arbitrarily points +z rather than being left undefined.
bool sphereSphereOverlap(Vec3d const& center_a, double radius_a_mm, Vec3d const& center_b,
                         double radius_b_mm, Vec3d* normal, double* penetration_mm);

// A body's collision shape: a sphere if segment_length_mm is 0, or a
// capsule (a line segment of that length plus the radius) otherwise --
// the two shapes every PhysicsEntity (entity.hpp) currently needs, and
// not coincidentally the same degenerate-at-zero-length relationship
// capsuleSurfacePointFromCenter/sphereCapsuleOverlap already rely on
// internally.
struct CollisionVolume {
    double radius_mm = 0.0;
    double segment_length_mm = 0.0;
};

// The capsule's central axis endpoints for a body of this volume
// centered at `center` -- assumes the body is upright (z-aligned),
// which holds for every entity in this 2D-slice prototype today. For a
// sphere (segment_length_mm == 0), bottom and top both come out equal
// to `center`.
void capsuleAxisEndpoints(Vec3d const& center, CollisionVolume const& volume, Vec3d* bottom,
                          Vec3d* top);

// The point on the capsule's surface reached by casting a ray from the
// midpoint of its axis in `direction` (a unit vector). Unlike a sphere,
// a capsule's surface isn't at a fixed radius from its center -- this
// accounts for the cylindrical body vs. the rounded end caps, so e.g.
// spawning something just outside a character's capsule along an
// arbitrary aim direction (including steep up/down angles toward the
// caps) lands exactly on the surface instead of still inside it.
Vec3d capsuleSurfacePointFromCenter(Vec3d const& capsule_bottom, Vec3d const& capsule_top,
                                    double capsule_radius_mm, Vec3d const& direction);

// True if a sphere overlaps a capsule (a line segment with a radius,
// e.g. the player's body -- see kEgoHeightMm/kEgoRadiusMm in
// constants.hpp for where that shape is defined). `capsule_bottom` and
// `capsule_top` are the segment's two end points (the *central axis*
// endpoints, not the capsule's overall top/bottom -- i.e. already
// inset from the visual extremes by capsule_radius_mm, the same way the
// rendered capsule's hemispherical caps are centered there). `normal`
// (pointing from the capsule axis toward the sphere center) and
// `penetration_mm` are only filled in when this returns true.
bool sphereCapsuleOverlap(Vec3d const& sphere_center, double sphere_radius_mm,
                          Vec3d const& capsule_bottom, Vec3d const& capsule_top,
                          double capsule_radius_mm, Vec3d* normal, double* penetration_mm);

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
int chooseSweepSubstepCount(double relative_displacement_mm, double combined_radius_mm);

// Sweeps two spheres, each linearly interpolated from its own start to
// end position over the tick. `hit_t` (the substep fraction in [0,1] at
// which the earliest overlap was found), `normal`, and `penetration_mm`
// are only filled in when this returns true; `hit_t` is 0 if already
// overlapping at the start.
bool sweptSphereSphereOverlap(Vec3d const& start_a, Vec3d const& end_a, double radius_a_mm,
                              Vec3d const& start_b, Vec3d const& end_b, double radius_b_mm,
                              double* hit_t, Vec3d* normal, double* penetration_mm);

// Sweeps a moving sphere against a capsule whose two axis endpoints
// each translate linearly from their own start to end position over the
// tick (e.g. the ego walking/falling while the ball flies past).
// `hit_t`/`normal`/`penetration_mm` have the same semantics as
// sweptSphereSphereOverlap.
bool sweptSphereCapsuleOverlap(Vec3d const& sphere_start, Vec3d const& sphere_end,
                               double sphere_radius_mm, Vec3d const& capsule_bottom_start,
                               Vec3d const& capsule_bottom_end, Vec3d const& capsule_top_start,
                               Vec3d const& capsule_top_end, double capsule_radius_mm,
                               double* hit_t, Vec3d* normal, double* penetration_mm);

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
void resolveBodyCollision(Vec3d* velocity_a, double mass_a_kg, Vec3d* velocity_b, double mass_b_kg,
                          Vec3d const& normal, double restitution);

}  // namespace fpsz
