#include "src/unbound/physics/projectile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <span>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shock.hpp"

namespace unbound {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

// Read the stored authoritative state (mm-int64 affine point / mm-int64
// velocity) as the integrator/collision kernel's typed length/speed
// vectors, and round typed results back to those stored forms -- the only
// state<->math boundary conversions.
Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm)) * mm, roundToMm(v.y.numerical_value_in(mm)) * mm,
            roundToMm(v.z.numerical_value_in(mm)) * mm};
}

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.y.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.z.numerical_value_in(mm / s)) * (mm / s)};
}

// A just-fired projectile ignores its OWNER agent (the one that fired it)
// for this long after spawn, so firing back through/around yourself --
// e.g. a disc fired downward while jetting up -- doesn't immediately
// detonate on your own capsule before the projectile has cleared it (the
// spawn clearance alone isn't enough once the agent is *moving into* the
// muzzle). Owner-specific: terrain (stepProjectile), other projectiles, and
// EVERY OTHER agent's capsule still collide/detonate immediately -- only the
// firer is graced (see resolveProjectileCollisions's owner check against
// ProjectileState::owner).
constexpr NanosecondI64 k_owner_collision_grace = 100'000'000 * ns;  // ~0.1s (10 ticks @ 100Hz)

// Bounded-iteration bisection search for where a projectile's swept segment first crosses a
// ground/ceiling face -- the fix for "Fast projectiles can tunnel past an agent above a ground
// hit" (ISSUES.md): a slope's height varies with (x, y), so the naive component-wise end-of-tick z
// clamp (still what a caller falls back to via GroundCrossing's value_or below) leaves the wrong
// x/y at the clamped z -- whatever the tick's END x/y happened to be, not where the sphere's
// surface actually first touched the slope -- visibly off-target for an exploding kind's blast,
// and skips any agent between the tick's start and the true crossing in
// resolveProjectileCollisions's swept capsule test, since that test reads exactly this function's
// (or the old clamp's) x/y. `seg_start`/`seg_end` are the tick's segment already resolved against
// every OTHER this-tick clamp (walls, regions, pinch), so only the vertical face is left; every
// candidate column is queried at the fixed `seg_start.z` height with the same `prev_face`
// classifyVolumeContact was already given for `seg_end`'s own contact, so the search stays on the
// one bearing face throughout -- exactly the convention the single-point clamp it replaces already
// used (see stepProjectile's own "classified at the START-of-tick z" comment). `is_ceiling` selects
// VolumeContact::ceiling over ::ground and flips the penetration test's sign.
/// \brief One vertical-face crossing point found by findGroundCrossing: the swept segment's
///   position there and the ground/ceiling plane (height + normal) it crossed.
struct GroundCrossing {
    Vec3<Length> position;
    VolumePlane plane;
};

// Halves the remaining segment each iteration, so after N iterations the reported point is within
// segment_length / 2^N of the true crossing; 20 keeps even the chaingun round's ~8.3 m/tick (the
// fastest kind) well under a micrometre of it -- far inside the millimetre stepProjectile's own
// fixed-point rounding keeps anyway -- for 20 bounded classifyVolumeContact calls per crossing
// search (plus the one to test seg_end up front), independent of map complexity.
constexpr int k_ground_crossing_bisection_iterations = 20;

/// \brief Bisects `seg_start` -> `seg_end` for where it first penetrates the ground (`is_ceiling ==
///   false`) or ceiling (`true`) face classifyVolumeContact reports at `seg_start.z`/`prev_face`,
///   to `k_ground_crossing_bisection_iterations` bounded iterations.
/// \pre `seg_end`'s own column is expected to already penetrate that face (every call site has just
///   established this from its own classifyVolumeContact query); returns std::nullopt if it turns
///   out not to (defensive only) so the caller can fall back to the plain end-of-segment clamp.
/// \pre `seg_start` does not penetrate the face: every call site only reaches this function once
///   its own `was_grounded_at_start`/`was_at_ceiling_at_start` gate has ruled out a body that
///   started within `k_ground_epsilon_mm` of it, which is what guarantees this.
std::optional<GroundCrossing> findGroundCrossing(GameMap const& map, Vec3<Length> const& seg_start,
                                                 Vec3<Length> const& seg_end,
                                                 std::optional<FaceId> prev_face, Length radius,
                                                 bool is_ceiling) {
    auto const plane_at = [&](Vec3<Length> const& p) -> std::optional<VolumePlane> {
        VolumeContact const c =
            classifyVolumeContact(map, FootprintDisc{p.x, p.y, 0.0 * mm}, seg_start.z, prev_face);
        return is_ceiling ? c.ceiling : c.ground;
    };
    auto const penetration_of = [&](Vec3<Length> const& p, VolumePlane const& plane) -> Length {
        return is_ceiling ? p.z - (plane.height_mm - radius) : (plane.height_mm + radius) - p.z;
    };

    std::optional<VolumePlane> const end_plane = plane_at(seg_end);
    if (!end_plane.has_value() || penetration_of(seg_end, *end_plane) <= 0.0 * mm) {
        return std::nullopt;
    }

    Vec3<Length> lo = seg_start;
    Vec3<Length> hi = seg_end;
    VolumePlane hi_plane = *end_plane;
    for (int i = 0; i < k_ground_crossing_bisection_iterations; ++i) {
        Vec3<Length> const mid = lo + (hi - lo) * 0.5;
        std::optional<VolumePlane> const mid_plane = plane_at(mid);
        if (mid_plane.has_value() && penetration_of(mid, *mid_plane) > 0.0 * mm) {
            hi = mid;
            hi_plane = *mid_plane;
        } else {
            lo = mid;
        }
    }
    return GroundCrossing{hi, hi_plane};
}

/// \brief Whether `p`'s body is the flag's (`k_flag`).
bool isFlagRound(ProjectileState const& p) {
    return projectileBody(p) == weapon::ProjectileType::k_flag;
}

/// \brief The pole base of a flag round centred at `centre` with body radius `radius`.
Vec3<Length> flagRoundBase(Vec3<Length> const& centre, Length radius) {
    return centre - Vec3<Length>{0.0 * mm, 0.0 * mm, radius};
}

/// \brief A box enclosing the flag hit volume at both pole bases `base_start` and `base_end`.
Aabb flagVolumeSweptAabb(Vec3<Length> const& base_start, Vec3<Length> const& base_end) {
    Length const half_x = std::max(k_flag_patch_mm / 2.0, k_flag_pole_radius_mm);
    Length const half_y = std::max(k_flag_patch_half_thickness_mm, k_flag_pole_radius_mm);
    Length const below = k_flag_pole_radius_mm;
    Length const above = k_flag_pole_height_mm + k_flag_pole_radius_mm;
    Vec3<Length> const lo{std::min(base_start.x, base_end.x) - half_x,
                          std::min(base_start.y, base_end.y) - half_y,
                          std::min(base_start.z, base_end.z) - below};
    Vec3<Length> const hi{std::max(base_start.x, base_end.x) + half_x,
                          std::max(base_start.y, base_end.y) + half_y,
                          std::max(base_start.z, base_end.z) + above};
    return Aabb{lo, hi};
}

/// \brief `before` plus `k_flag_impulse_scale` times the change from `before` to `computed`.
Vec3<Speed> scaledFlagVelocity(Vec3<Speed> const& before, Vec3<Speed> const& computed) {
    return before + (computed - before) * k_flag_impulse_scale;
}

/// \brief The fraction of the segment `from -> to` at which the centre first leaves the map
///   rectangle `|x| <= half_width`, `|y| <= half_depth`, or empty while `to` is inside it.
/// \detail Each axis `to` exceeds contributes its own crossing fraction; the least one wins,
///   clamped to [0, 1] (0 for a `from` already outside on that axis).
std::optional<double> mapExitFraction(Vec3<Length> const& from, Vec3<Length> const& to,
                                      Length half_width, Length half_depth) {
    bool const outside_x = to.x > half_width || to.x < -half_width;
    bool const outside_y = to.y > half_depth || to.y < -half_depth;
    if (!outside_x && !outside_y) return std::nullopt;
    auto const axis_t = [](Length start, Length end, Length bound) {
        if (end == start) return 0.0;
        return static_cast<double>(
            ((bound - start) / (end - start)).numerical_value_in(mp_units::one));
    };
    double t = 1.0;
    if (outside_x)
        t = std::min(t, axis_t(from.x, to.x, to.x > 0.0 * mm ? half_width : -half_width));
    if (outside_y)
        t = std::min(t, axis_t(from.y, to.y, to.y > 0.0 * mm ? half_depth : -half_depth));
    return std::clamp(t, 0.0, 1.0);
}

/// \brief `prev` flown one contact-free tick to `pos`/`vel` outside the map, stamped `left_map_at`.
/// \detail Motion stays `k_free`, `armed_remaining_ns` is kept, `should_despawn` false,
///   `impact_solid` -1, `stuck_this_tick` false; a clamped session projects onto its slice and a
///   near-zero velocity snaps to zero, as for every free round.
ProjectileState flownOutOfMap(ProjectileState const& prev, Vec3<Length> pos, Vec3<Speed> vel,
                              MovementConstraint const& constraint, TickPoint left_map_at) {
    if (constraint.clamped()) projectOntoSlice(constraint.slice(), &pos, &vel);
    if (dot(vel, vel) < k_zero_velocity_threshold * k_zero_velocity_threshold) vel = Vec3<Speed>{};
    ProjectileState out = prev;
    out.prev_position = prev.position;
    out.position = toExactLengthPoint(pos);
    out.velocity = toExactSpeedVec(vel);
    out.motion = ProjectileMotion::k_free;
    out.should_despawn = false;
    out.impact_solid = -1;
    out.stuck_this_tick = false;
    out.left_map_at = left_map_at;
    return out;
}

}  // namespace

ContactRule contactRule(ProjectileState const& p, TickPoint now) {
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(p.weapon);
    NanosecondI64 const age = now - p.spawn_timestamp;
    weapon::ImpactBehavior const behavior = projectileBehavior(p);
    ContactRule rule;
    switch (behavior) {
        case weapon::ImpactBehavior::k_bouncy: {
            bool const window_open = fuse == nullptr || age < fuse->bounce_window;
            rule.bounces = window_open;
            if (!window_open) rule.proximity_radius = fuse->proximity_radius;
            break;
        }
        case weapon::ImpactBehavior::k_sticky:
            rule.sticks = true;
            break;
        case weapon::ImpactBehavior::k_hover:
            rule.bounces = true;
            rule.hovers = true;
            break;
        case weapon::ImpactBehavior::k_landing:
            rule.bounces = true;
            rule.lands = true;
            break;
        default:
            break;
    }
    rule.hard_fuse_due = fuse != nullptr && fuse->hard_fuse > 0 * ns && age >= fuse->hard_fuse &&
                         p.motion == ProjectileMotion::k_free && p.armed_remaining_ns <= 0 * ns &&
                         behavior != weapon::ImpactBehavior::k_hover;
    return rule;
}

bool triggersOnProjectileContact(ProjectileState const& p, TickPoint now) {
    return !contactRule(p, now).bounces;
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint) {
    return stepProjectile(prev, map, now, constraint, map.structures);
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint,
                               std::span<StructurePrimitive const> solids) {
    NanosecondI64 const tick = k_physics_tick_ns * ns;
    bool const countdown_running = prev.armed_remaining_ns > 0 * ns;
    NanosecondI64 const counted_down =
        countdown_running ? std::max<NanosecondI64>(0 * ns, prev.armed_remaining_ns - tick)
                          : prev.armed_remaining_ns;
    if (prev.motion != ProjectileMotion::k_free) {
        ProjectileState out = prev;
        out.prev_position = prev.position;
        if (prev.motion != ProjectileMotion::k_attached) out.velocity = Vec3<ExactSpeed>{};
        out.stuck_this_tick = false;
        out.impact_solid = -1;
        out.should_despawn = false;
        bool const rests_landed = prev.motion == ProjectileMotion::k_stuck &&
                                  projectileBehavior(prev) == weapon::ImpactBehavior::k_landing;
        if (prev.motion != ProjectileMotion::k_hover && !rests_landed) {
            out.armed_remaining_ns = counted_down;
            out.should_despawn = counted_down <= 0 * ns;
        }
        return out;
    }

    ContactRule const rule = contactRule(prev, now);
    weapon::ProjectileDescription const physics = weapon::describe(projectileBody(prev));
    Length const radius = physics.radius;

    Vec3<Length> const prev_pos = toLengthVec(prev.position);
    Vec3<Speed> const prev_v = prev.velocity;
    Speed const prev_speed = magnitude(prev_v);

    // Fully dimensioned integrator, matching step(): gravity is an
    // acceleration, drag accel = -(per-mm coeff) * speed * velocity, both
    // m/s^2; the Euler step is Speed + Acceleration * Duration.
    static constexpr Vec3<Acceleration> k_gravity_accel{0.0 * mm / (s * s), 0.0 * mm / (s * s),
                                                        -k_gravity};
    Vec3<Acceleration> const air_drag_accel = prev_v * (-physics.air_drag * prev_speed);
    Vec3<Acceleration> const accel =
        physics.affected_by_gravity ? k_gravity_accel + air_drag_accel : air_drag_accel;

    Vec3<Speed> new_v = prev_v + accel * k_physics_tick;
    Vec3<Length> new_pos = prev_pos + new_v * k_physics_tick;

    bool const walled_by_edge = projectileBehavior(prev) == weapon::ImpactBehavior::k_landing;
    if (!walled_by_edge && prev.left_map_at.has_value()) {
        return flownOutOfMap(prev, new_pos, new_v, constraint, *prev.left_map_at);
    }
    Length const half_width = map.width_m * 1000.0 / 2.0 * mm;
    Length const half_depth = map.depth_m * 1000.0 / 2.0 * mm;
    std::optional<double> const exit_t =
        walled_by_edge ? std::nullopt : mapExitFraction(prev_pos, new_pos, half_width, half_depth);
    Vec3<Length> const free_pos = new_pos;
    Vec3<Speed> const free_v = new_v;
    if (exit_t.has_value()) new_pos = prev_pos + (new_pos - prev_pos) * *exit_t;
    Vec3<Length> const crossing_pos = new_pos;

    bool const should_bounce = rule.bounces;
    bool landed = false;
    auto const note_contact_normal = [&](Vec3<double> const& normal) {
        if (rule.lands && normal.z >= k_walk_support_cos) landed = true;
    };

    // Map edges are solid walls for a landing round (the flag), same as the ego -- but a ball's
    // *surface*, not its center, is what should touch the wall.
    Length const min_x = -half_width + radius;
    Length const max_x = half_width - radius;
    Length const min_y = -half_depth + radius;
    Length const max_y = half_depth - radius;
    bool hit_something = false;
    // Scales the WHOLE segment back to the fraction where it first crosses a map edge, rather
    // than clamping only the one out-of-bounds axis while leaving the other two at their full-tick
    // (unclamped) values -- 2026-09-08 art-critic fix round 3 (railgun beam builder): a
    // "nigh-hitscan" round covering tens of metres in one tick can land far outside even a
    // generously-sized map on a single step; clamping X alone (say) then left Y/Z at their full,
    // unclamped travel, bending the post-clamp segment off the round's own straight fired line --
    // and the ground-crossing bisection just below searches along THAT bent segment instead of the
    // real trajectory, badly distorting the round's own recorded impact point (hence its drawn
    // pitch/drift once rendered). A slow projectile's own per-tick displacement is negligible next
    // to the map extent, so this never visibly mattered before the railgun. `axis_t` mirrors
    // `sweepBoundaries`'s own "first crossing of the segment" contract (world/volume_sample.cpp).
    if (walled_by_edge) {
        double t = 1.0;
        Vec3<double> wall_normal{};
        bool any_wall_hit = false;
        auto const consider = [&](double axis_t, Vec3<double> const& normal) {
            if (axis_t < t) {
                t = axis_t;
                wall_normal = normal;
            }
            any_wall_hit = true;
        };
        auto const axis_t = [](Length prev_axis, Length new_axis, Length bound) {
            return static_cast<double>(
                ((bound - prev_axis) / (new_axis - prev_axis)).numerical_value_in(mp_units::one));
        };
        if (new_pos.x < min_x) {
            consider(axis_t(prev_pos.x, new_pos.x, min_x), Vec3<double>{1.0, 0.0, 0.0});
        } else if (new_pos.x > max_x) {
            consider(axis_t(prev_pos.x, new_pos.x, max_x), Vec3<double>{-1.0, 0.0, 0.0});
        }
        if (new_pos.y < min_y) {
            consider(axis_t(prev_pos.y, new_pos.y, min_y), Vec3<double>{0.0, 1.0, 0.0});
        } else if (new_pos.y > max_y) {
            consider(axis_t(prev_pos.y, new_pos.y, max_y), Vec3<double>{0.0, -1.0, 0.0});
        }
        if (any_wall_hit) {
            t = std::clamp(t, 0.0, 1.0);
            new_pos = prev_pos + (new_pos - prev_pos) * t;
            // The interpolation above lands ON the crossing axis in exact arithmetic, but re-clamp
            // both anyway (the other axis may still poke out by a sub-millimetre residual, and a
            // corner crossing needs both bounds enforced regardless of which one picked `t`).
            new_pos.x = std::clamp(new_pos.x, min_x, max_x);
            new_pos.y = std::clamp(new_pos.y, min_y, max_y);
            hit_something = true;
            note_contact_normal(wall_normal);
            if (should_bounce) {
                new_v = resolveWallImpact(new_v, wall_normal, physics.restitution);
            }
        }
    }

    // Region boundaries stop a round laterally the way the faces below stop it
    // vertically, so a shot fired across a shaft buries itself in the rim
    // instead of passing through solid rock. Swept in closed form, so a chaingun
    // tracer (metres per tick) cannot cross one between ticks. Resolved BEFORE
    // the vertical clamps so those read the column the round actually ends in:
    // clamping first would depenetrate a round against rock it never reaches. A
    // region-free map never enters here.
    if (mapHasRegionBoundaries(map)) {
        FootprintCylinder cylinder;
        cylinder.x_mm = prev_pos.x;
        cylinder.y_mm = prev_pos.y;
        cylinder.radius_mm = radius;
        cylinder.z_bottom_mm = std::min(prev_pos.z, new_pos.z) - radius;
        cylinder.z_top_mm = std::max(prev_pos.z, new_pos.z) + radius;
        BoundarySweep const sweep = sweepBoundaries(map, cylinder, new_pos.x, new_pos.y);
        // A vertical face constrains horizontal motion only; the fall stays with
        // the ground/ceiling resolution below.
        if (sweep.hit && sweep.travel > 0.0) {
            new_pos.x = prev_pos.x + (new_pos.x - prev_pos.x) * sweep.travel;
            new_pos.y = prev_pos.y + (new_pos.y - prev_pos.y) * sweep.travel;
        }
        cylinder.x_mm = new_pos.x;
        cylinder.y_mm = new_pos.y;
        cylinder.z_bottom_mm = new_pos.z - radius;
        cylinder.z_top_mm = new_pos.z + radius;
        for (BoundaryPush const& push : boundaryPushOuts(map, cylinder)) {
            new_pos = new_pos + push.normal * push.penetration;
            hit_something = true;
            note_contact_normal(push.normal);
            if (should_bounce) new_v = resolveWallImpact(new_v, push.normal, physics.restitution);
        }
    }

    // Its own centre column, with no footprint: footprint-aware support is a
    // rule about a body STANDING, and would leave a round hovering beside a rim.
    VolumeContact const start_contact =
        classifyVolumeContact(map, FootprintDisc{prev_pos.x, prev_pos.y, 0.0 * mm}, prev_pos.z);

    // A cavern converging shut is a wedge, and a wedge has no push-out -- the
    // same rule step() applies to the capsule, read here against the round's own
    // vertical extent (a sphere's diameter), so a small round is stopped exactly
    // where the void closes to less than IT rather than where it closes to less
    // than a player. Clipped ahead of the vertical clamps below, which therefore
    // only ever run on a column the round fits as well as it did at tick start.
    if (start_contact.face.has_value() && start_contact.face->origin == FaceOrigin::k_layer) {
        MilliMeterF64 const body_height = radius * 2.0;
        PinchClip const clip = clipPinch(
            pinchDepth(map, start_contact.face->index, prev_pos.x, prev_pos.y, body_height),
            pinchDepth(map, start_contact.face->index, new_pos.x, new_pos.y, body_height));
        if (clip.blocked) {
            Length const lateral_x = new_pos.x - prev_pos.x;
            Length const lateral_y = new_pos.y - prev_pos.y;
            new_pos.x = prev_pos.x + lateral_x * clip.travel;
            new_pos.y = prev_pos.y + lateral_y * clip.travel;
            hit_something = true;
            double const lateral_mm =
                std::hypot(lateral_x.numerical_value_in(mm), lateral_y.numerical_value_in(mm));
            if (should_bounce && lateral_mm > 0.0) {
                new_v = resolveWallImpact(
                    new_v,
                    Vec3<double>{-lateral_x.numerical_value_in(mm) / lateral_mm,
                                 -lateral_y.numerical_value_in(mm) / lateral_mm, 0.0},
                    physics.restitution);
            }
        }
    }

    // The solid volume of the column: the interval top below stops a falling
    // round and the interval bottom above a rising one, so a shot at a slab
    // detonates on it instead of flying through solid rock. Classified at the
    // START-of-tick z, so a fast round is judged against the faces bounding the
    // gap it was travelling in rather than the ones it ended up between, and
    // against the face that already bore it, so a round carried over higher
    // ground is not read as being under the slab above it.
    VolumeContact const contact = classifyVolumeContact(
        map, FootprintDisc{new_pos.x, new_pos.y, 0.0 * mm}, prev_pos.z, start_contact.face);
    // A body already resting against the face at the START of this tick (a settled/sliding ball,
    // re-clamped onto the same surface every tick) skips the crossing search entirely and keeps
    // the plain single-point clamp below: the search's own linear z-vs-height crossing test would
    // otherwise find "penetrating" at essentially t=0 for a body that started with zero clearance
    // (gravity's one-tick nudge alone is already a "crossing"), collapsing new_pos back onto
    // prev_pos and freezing a sliding/rolling body in place instead of letting it advance -- see
    // ARoundIsPinchedByItsOwnExtentNotTheCapsules (volume_contact_test.cc). The search is only
    // needed, and only correct, for a body that was genuinely airborne this tick (the crossing it
    // then finds is between two columns whose ground/ceiling heights can legitimately differ).
    bool const was_grounded_at_start =
        start_contact.ground.has_value() &&
        prev_pos.z <= start_contact.ground->height_mm + radius + k_ground_epsilon_mm * mm;
    bool const was_at_ceiling_at_start =
        start_contact.ceiling.has_value() &&
        prev_pos.z >= start_contact.ceiling->height_mm - radius - k_ground_epsilon_mm * mm;
    if (contact.ceiling && new_pos.z > contact.ceiling->height_mm - radius) {
        // Bisect the true crossing point rather than clamping z alone: a slope's height varies
        // with (x, y), so the tick's END x/y is generally NOT where the sphere's surface actually
        // first touched the face -- see findGroundCrossing's own doc comment.
        GroundCrossing const crossing =
            was_at_ceiling_at_start
                ? GroundCrossing{new_pos, *contact.ceiling}
                : findGroundCrossing(map, prev_pos, new_pos, start_contact.face, radius, true)
                      .value_or(GroundCrossing{new_pos, *contact.ceiling});
        new_pos = crossing.position;
        new_pos.z = crossing.plane.height_mm - radius;
        hit_something = true;
        note_contact_normal(crossing.plane.normal);
        if (should_bounce) {
            new_v = resolveImpactVelocity(new_v, crossing.plane.normal, physics.restitution);
        }
    }
    if (contact.ground && new_pos.z < contact.ground->height_mm + radius) {
        GroundCrossing const crossing =
            was_grounded_at_start
                ? GroundCrossing{new_pos, *contact.ground}
                : findGroundCrossing(map, prev_pos, new_pos, start_contact.face, radius, false)
                      .value_or(GroundCrossing{new_pos, *contact.ground});
        new_pos = crossing.position;
        new_pos.z = crossing.plane.height_mm + radius;
        hit_something = true;
        note_contact_normal(crossing.plane.normal);
        if (should_bounce) {
            new_v = resolveImpactVelocity(new_v, crossing.plane.normal, physics.restitution);
        }
    }

    // Containment backstop: a round whose settled centre is inside the column's
    // solid set has entered rock, and no clamp can put it anywhere legitimate --
    // the bearing face of a column with no void left is the top of the rock
    // itself, tens of metres away. So it is held where it started and counted as
    // a map impact (an exploding kind therefore detonates), never carried
    // through to the far side. Held, never ejected, exactly as the pinch holds a
    // body that already does not fit.
    if (insideSolid(map, new_pos.x, new_pos.y, new_pos.z, k_ground_epsilon_mm * mm)) {
        new_pos = prev_pos;
        hit_something = true;
        landed = rule.lands;
        if (should_bounce) new_v = Vec3<Speed>{};
    }

    // Solid structures/deployables collide like terrain: sweep the sphere (bottom == top)
    // from its pre-step center to new_pos and stop at the first face it hits.
    // Swept so a fast round (a chaingun tracer covers metres per tick) can't
    // tunnel a thin wall. Bounces (with the kind's restitution) or despawns
    // exactly as a ground/wall hit does -- an exploding kind's despawn flag is
    // what later spawns its blast. No solids => the sweep never runs.
    std::int32_t impact_solid_out = -1;
    if (!solids.empty()) {
        // A bouncing kind reflects only the into-face velocity component (both
        // helpers no-op when moving along/away), so a ball come to rest on a
        // top/edge can still be rolled or blasted off. Non-bouncing kinds carry
        // no velocity response -- their `hit_something` flag despawns them.
        auto const resolve_against_face = [&](Vec3<double> const& n) {
            note_contact_normal(n);
            if (!should_bounce) return;
            if (std::abs(n.z) < k_structure_wall_max_normal_z) {
                new_v = resolveWallImpact(new_v, n, physics.restitution);
            } else {
                new_v = resolveImpactVelocity(new_v, n, physics.restitution);
            }
        };

        double hit_t = 0.0;
        std::vector<SurfaceContact> const contacts =
            sweptStructureContacts(solids, prev_pos, prev_pos, new_pos, new_pos, radius, &hit_t);
        if (!contacts.empty() && hit_t > 0.0) {
            // Genuine mid-sweep hit: stop at first contact (no tunnelling), push
            // out, and bounce/despawn exactly as a wall/ground hit does.
            new_pos = prev_pos + (new_pos - prev_pos) * hit_t;
            hit_something = true;
            impact_solid_out = static_cast<std::int32_t>(contacts.front().solid_index);
            for (SurfaceContact const& c : contacts) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        } else if (!contacts.empty()) {
            // Already overlapping at tick start (a bouncing ball resting on a
            // top/edge): don't snap back -- let the motion proceed, de-penetrate
            // at the END pose, and reflect only into-face velocity so a +z or
            // lateral kick sends it off. One-tick approximation, as in step().
            hit_something = true;
            std::vector<SurfaceContact> const end_contacts =
                queryStructureContacts(solids, new_pos, new_pos, radius);
            if (!end_contacts.empty()) {
                impact_solid_out = static_cast<std::int32_t>(end_contacts.front().solid_index);
            }
            for (SurfaceContact const& c : end_contacts) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        }
    }

    if (exit_t.has_value()) {
        Length const held_x = new_pos.x - crossing_pos.x;
        Length const held_y = new_pos.y - crossing_pos.y;
        bool const reached_crossing = held_x * held_x + held_y * held_y <=
                                      (k_ground_epsilon_mm * mm) * (k_ground_epsilon_mm * mm);
        Length const out_x = free_pos.x - prev_pos.x;
        Length const out_y = free_pos.y - prev_pos.y;
        bool const still_outward = new_v.x * out_x + new_v.y * out_y > 0.0 * (mm * mm / s);
        if (!hit_something || (reached_crossing && still_outward)) {
            return flownOutOfMap(prev, free_pos, free_v, constraint, now);
        }
    }

    bool should_despawn =
        (hit_something && !should_bounce) || (countdown_running && counted_down <= 0 * ns);

    ProjectileMotion motion_out = prev.motion;
    NanosecondI64 armed_remaining_out = counted_down;
    if (rule.sticks && hit_something) {
        motion_out = ProjectileMotion::k_stuck;
        new_v = Vec3<Speed>{};
        if (!countdown_running) {
            weapon::Fuse const* const fuse = extension<weapon::Fuse>(prev.weapon);
            armed_remaining_out = fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
        }
        should_despawn = armed_remaining_out <= 0 * ns;
    } else if (rule.hovers && (magnitude(new_v).numerical_value_in(mm / s) <
                                   static_cast<double>(k_mine_settle_speed_mm_s) ||
                               now - prev.spawn_timestamp >= k_mine_settle_max_ns)) {
        should_despawn = false;
        motion_out = ProjectileMotion::k_hover;
        new_v = Vec3<Speed>{};
    } else if (landed) {
        should_despawn = false;
        motion_out = ProjectileMotion::k_stuck;
        new_v = Vec3<Speed>{};
        armed_remaining_out = 0 * ns;
    }

    if (rule.hard_fuse_due && motion_out == ProjectileMotion::k_free) should_despawn = true;

    // Clamped sessions keep projectiles on the playable plane; unclamped
    // (free-heading) rounds fly their true 3D trajectory.
    if (constraint.clamped()) projectOntoSlice(constraint.slice(), &new_pos, &new_v);

    if (dot(new_v, new_v) < k_zero_velocity_threshold * k_zero_velocity_threshold) {
        new_v = Vec3<Speed>{};
    }

    ProjectileState out;
    out.id = prev.id;
    // Owner must survive stepping (the owner self-collision grace depends on
    // it): a dropped owner silently reads as the ego's id 0 and only shows up
    // once a server assigns real ids from 1.
    out.owner = prev.owner;
    out.owner_team = prev.owner_team;
    out.spawn_timestamp = prev.spawn_timestamp;
    out.prev_position = prev.position;
    out.position = toExactLengthPoint(new_pos);
    out.velocity = toExactSpeedVec(new_v);
    out.should_despawn = should_despawn;
    // Set once at spawn (spawnFiredProjectile/spawnThrownProjectile) and otherwise immutable --
    // must survive every tick's rebuild the same way owner/weapon do, or a projectile's yield
    // scaling silently resets to 100 on its very first step.
    out.damage_percent = prev.damage_percent;
    out.weapon = prev.weapon;
    out.motion = motion_out;
    out.armed_remaining_ns = armed_remaining_out;
    out.attached_agent = prev.attached_agent;
    out.attach_offset = prev.attach_offset;
    out.impact_solid = impact_solid_out;
    out.stuck_this_tick = motion_out == ProjectileMotion::k_stuck && !countdown_running;
    return out;
}

void carryAttachedProjectiles(std::vector<PlayerState> const& agents,
                              std::vector<ProjectileState>* projectiles) {
    for (ProjectileState& p : *projectiles) {
        if (p.motion != ProjectileMotion::k_attached) continue;
        auto const carrier = std::ranges::find_if(
            agents, [&](PlayerState const& agent) { return agent.agent_id == p.attached_agent; });
        bool const rides = carrier != agents.end() && carrier->vitals.armor > 0 &&
                           carrier->vitals.spawn_hold_remaining_ns == 0 * ns;
        if (rides) {
            p.prev_position = p.position;
            p.position = carrier->body.position + p.attach_offset;
            p.velocity = carrier->body.velocity;
        } else {
            p.motion = ProjectileMotion::k_free;
            p.attached_agent = 0;
            p.attach_offset = Vec3<ExactLength>{};
        }
    }
}

bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now) {
    if (projectile_state.left_map_at.has_value() &&
        now - *projectile_state.left_map_at >= k_out_of_map_fade) {
        return true;
    }
    if (projectile_state.motion != ProjectileMotion::k_free) return false;
    if (projectile_state.armed_remaining_ns > 0 * ns) return false;
    NanosecondI64 const lifetime = weapon::describe(projectile_state.weapon).lifetime;
    if (lifetime == weapon::k_infinite_lifetime) return false;  // stays until removed (a mine)
    return now - projectile_state.spawn_timestamp >= lifetime;
}

std::int32_t projectileImpactDamage(ProjectileState const& projectile,
                                    Vec3<Speed> const& relative_velocity) {
    weapon::ProjectileDescription const properties = weapon::describe(projectileBody(projectile));
    auto const impact_energy = 0.5 * properties.mass * dot(relative_velocity, relative_velocity);
    double const impact_joules = impact_energy.numerical_value_in(kg * m * m / (s * s));
    double const flat_hit_damage = weapon::describe(projectile.weapon).firing.flat_hit_damage;
    double const damage_scale = projectile.damage_percent / 100.0;
    return static_cast<std::int32_t>(std::max<std::int64_t>(
        1, std::llround((k_damage_per_joule * impact_joules + flat_hit_damage) * damage_scale)));
}

void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out, bool friendly_fire,
                                 std::vector<AttachEvent>* attach_out,
                                 std::span<FlagState const> flags) {
    std::size_t const count = projectiles->size();
    std::vector<Vec3<Length>> prev_positions(count);
    std::vector<Vec3<Length>> positions(count);
    std::vector<Vec3<Speed>> velocities(count);
    std::vector<weapon::ProjectileDescription> properties(count);
    std::vector<bool> should_despawn(count);
    for (std::size_t i = 0; i < count; ++i) {
        ProjectileState const& p = (*projectiles)[i];
        positions[i] = toLengthVec(p.position);
        velocities[i] = p.velocity;
        prev_positions[i] = toLengthVec(p.prev_position);
        properties[i] = weapon::describe(projectileBody(p));
        // Carries forward stepProjectile's own despawn decision (e.g. a
        // grenade's hard fuse already firing this tick) -- a projectile
        // already marked for removal doesn't get a second chance to
        // bounce off an agent or another projectile below.
        should_despawn[i] = p.should_despawn;
    }

    // Every agent (ego at index 0, then the bots) is a projectile target.
    // An agent is far heavier than any projectile, so it absorbs only a
    // small velocity change and none of the positional correction when a
    // bouncing ball hits it -- pushing the ball out fully is visually
    // indistinguishable from a mass-weighted split at this ratio, and avoids
    // nudging the agent off the slice/ground constraints step() maintains.
    // Non-bouncing weapon kinds despawn on contact instead of bouncing (only
    // their explosion, applied separately, imparts knockback). Each agent's
    // own swept capsule (prev_position -> position, both set by step() this
    // tick) is checked, so a fast agent walking into a shot is caught too.
    //
    // Precompute every agent's collision geometry up front, then iterate
    // projectile-outer / agent-inner and resolve each projectile against the
    // NEAREST agent it hits (smallest hit_t along its own trajectory) rather
    // than the first by vector index. A fast round can sweep through a near
    // capsule *and* a farther one in a single tick; picking by vector index
    // let it "hit the capsule behind" the nearer one whenever the far agent
    // happened to sit earlier in the (randomly ordered) agents vector.
    std::size_t const agent_count = agents->size();
    std::vector<Capsule> agent_volumes(agent_count);
    std::vector<KilogramF64> agent_masses(agent_count);
    std::vector<Length> agent_radii(agent_count);
    std::vector<Vec3<Length>> capsule_bottom_prev(agent_count);
    std::vector<Vec3<Length>> capsule_top_prev(agent_count);
    std::vector<Vec3<Length>> capsule_bottom_now(agent_count);
    std::vector<Vec3<Length>> capsule_top_now(agent_count);
    std::vector<Vec3<Speed>> agent_velocities(agent_count);
    for (std::size_t a = 0; a < agent_count; ++a) {
        PlayerState const& agent = (*agents)[a];
        Capsule const volume = suitCapsule(agent.suit_type);
        agent_volumes[a] = volume;
        agent_masses[a] = suit::describe(agent.suit_type).mass;
        agent_radii[a] = volume.radius_mm;
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        capsuleAxisEndpoints(toLengthVec(agent.body.prev_position) + center_offset, volume,
                             capsule_bottom_prev[a], capsule_top_prev[a]);
        capsuleAxisEndpoints(toLengthVec(agent.body.position) + center_offset, volume,
                             capsule_bottom_now[a], capsule_top_now[a]);
        agent_velocities[a] = agent.body.velocity;
    }

    for (std::size_t i = 0; i < count; ++i) {
        ProjectileState const& projectile = (*projectiles)[i];
        if (projectileBehavior(projectile) == weapon::ImpactBehavior::k_landing) continue;
        bool const left_this_tick =
            projectile.left_map_at.has_value() && *projectile.left_map_at == now;
        if (projectile.left_map_at.has_value() && !left_this_tick) continue;
        bool const fresh_stick =
            projectile.motion == ProjectileMotion::k_stuck && projectile.stuck_this_tick;
        if (projectile.motion != ProjectileMotion::k_free && !fresh_stick) continue;
        Vec3<Speed> const flight_velocity =
            fresh_stick ? (positions[i] - prev_positions[i]) / k_physics_tick : velocities[i];
        weapon::ProjectileType const kind = projectileBody(projectile);
        NanosecondI64 const age = now - projectile.spawn_timestamp;

        // Proximity detonation: order-independent (close to ANY agent, owner included,
        // detonates it), so it doesn't need the nearest-hit logic the direct pass below does.
        // Only a bouncy fused round past its bounce window has a radius (contactRule) -- a fresh
        // one spawns within the spawn-clearance margin of its firer, so checking from spawn would
        // detonate every one on its first tick. Skipped once should_despawn[i] is already true
        // (stepProjectile's own contact or fuse this tick); the direct hit sweep just below still
        // runs for it (see ISSUES.md "Fast projectiles can tunnel past an agent above a ground
        // hit").
        ContactRule const rule = contactRule(projectile, now);
        if (!should_despawn[i] && !fresh_stick && !left_this_tick) {
            MilliMeterF64 const proximity_radius_mm = rule.proximity_radius;
            if (proximity_radius_mm > 0.0 * mm) {
                bool detonated = false;
                for (std::size_t a = 0; a < agent_count && !detonated; ++a) {
                    Vec3<double> proximity_normal{};
                    Length proximity_penetration{};
                    double proximity_hit_t = 0.0;
                    detonated = sweptSphereCapsuleOverlap(
                        prev_positions[i], positions[i], 0.0 * mm, capsule_bottom_prev[a],
                        capsule_bottom_now[a], capsule_top_prev[a], capsule_top_now[a],
                        agent_radii[a] + proximity_radius_mm, &proximity_hit_t, &proximity_normal,
                        &proximity_penetration);
                }
                if (detonated) {
                    should_despawn[i] = true;
                    continue;
                }
            }
        }
        bool const came_loose =
            !fresh_stick && rule.sticks && projectile.armed_remaining_ns > 0 * ns;
        if (came_loose) continue;

        // Direct hit: scan every agent, keep the one this projectile's swept
        // sphere touches earliest (smallest hit_t), and resolve against only
        // that nearest agent. Ties (equal hit_t) resolve to the lower vector
        // index -- deterministic, and irrelevant in practice for two agents at
        // literally the same distance.
        std::size_t best_agent = agent_count;
        double best_hit_t = 0.0;
        Vec3<double> best_normal{};
        Length best_penetration{};
        for (std::size_t a = 0; a < agent_count; ++a) {
            Vec3<double> normal{};
            Length penetration{};
            double hit_t = 0.0;
            if (!sweptSphereCapsuleOverlap(prev_positions[i], positions[i], properties[i].radius,
                                           capsule_bottom_prev[a], capsule_bottom_now[a],
                                           capsule_top_prev[a], capsule_top_now[a], agent_radii[a],
                                           &hit_t, &normal, &penetration)) {
                continue;
            }
            // Owner self-collision grace: a freshly-fired projectile ignores
            // the agent that fired it (owner == agent_id) for the first
            // k_owner_collision_grace -- it passes through (not even counted as
            // a candidate hit here). EVERY OTHER agent's capsule is hit
            // immediately (no grace). test_ball isn't weapon-fired (no owner)
            // so it's exempt and always resolves.
            bool const is_owner = (*projectiles)[i].owner == (*agents)[a].agent_id;
            if (kind != weapon::ProjectileType::k_ball && is_owner &&
                age < k_owner_collision_grace) {
                continue;
            }
            if (best_agent == agent_count || hit_t < best_hit_t) {
                best_agent = a;
                best_hit_t = hit_t;
                best_normal = normal;
                best_penetration = penetration;
            }
        }
        if (best_agent == agent_count) continue;
        (*projectiles)[i].left_map_at.reset();

        PlayerState& agent = (*agents)[best_agent];
        // Stop the ball where it actually first touched the agent this tick,
        // not at its original end-of-tick position -- a fast ball can have
        // already swept through and past the agent by then, so resolving
        // against the end position alone would leave it clipped through (or
        // back outside) the wrong side.
        positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * best_hit_t;
        // Direct-hit damage scales with the impact's kinetic energy
        // (½·m·v_rel², using the projectile's velocity relative to the agent), PLUS the firing
        // weapon's own flat_hit_damage (weapon_table.hpp's weapon::WeaponDescription, 0 for every
        // exploding kind) added before damage_percent scales the sum -- separate from (and, for the
        // exploding kinds, on top of) the larger splash damage applyExplosionForce deals once
        // should_despawn triggers an explosion. Floored at 1 so any real contact registers. See
        // projectileImpactDamage/k_damage_per_joule for the calibration. Scaled by the firing
        // weapon's own damage_percent (ProjectileState::damage_percent, set at spawn) -- 100 is
        // unscaled. A round whose weapon's payload is k_shock replaces this figure entirely with
        // an energy-proportional hit (physics/shock.hpp's shockHitpoints at fraction 1.0 -- a
        // direct/centre hit) and overcharges the target instead.
        Vec3<Speed> const impact_velocity = flight_velocity - agent_velocities[best_agent];
        weapon::PayloadType const grenade_payload = projectilePayload((*projectiles)[i]);
        bool const is_shock_grenade = grenade_payload == weapon::PayloadType::k_shock;
        std::int32_t const direct_hit_damage =
            is_shock_grenade ? shockHitpoints(agent.vitals.energy, 1.0)
                             : projectileImpactDamage((*projectiles)[i], impact_velocity);
        std::uint64_t const owner = (*projectiles)[i].owner;
        if (damageLands(owner, teamOfAgent(*agents, owner), agent, friendly_fire)) {
            if (is_shock_grenade) {
                agent.vitals.overcharge_remaining_ns =
                    std::max(agent.vitals.overcharge_remaining_ns, k_overcharge_ns);
            }
            std::int32_t const removed = applyDamage(agent, direct_hit_damage, now);
            if (removed > 0) {
                // Where the round flew in FROM, not where it struck the capsule -- the opposite
                // of its own flight direction.
                recordDamageDirection(
                    agent, Vec3<double>{-flight_velocity.x.numerical_value_in(mm / s),
                                        -flight_velocity.y.numerical_value_in(mm / s), 0.0});
            }
            // A direct grenade hit on someone OTHER than the shooter, not currently spawn-held
            // (invulnerable, materialising), forces a carried flag out of their arm -- k_conc for
            // a kinetic payload, k_in_place for shock; see FlagDropKind's own doc and
            // physics/flag_step.hpp's applyForcedFlagDrops. Computed regardless of `removed`: a
            // zero-energy shock target still has its flag dropped (shockHitpoints(0, 1.0) == 0,
            // but the developer's decision -- "direct hit on a carrier drops the flag in place"
            // -- carries no energy floor). PLAN-night1-launcher-kinetic: forced flag drop is
            // exclusive to a THROWN grenade (the arm's own throw, weapon::isArmThrowable(weapon))
            // -- a fired kinetic round (the thumper, any grenade launcher) never forces a drop,
            // only the thrown kinetic/shock grenades still do.
            FlagDropKind flag_drop = FlagDropKind::k_none;
            if (owner != agent.agent_id && agent.vitals.spawn_hold_remaining_ns <= 0 * ns &&
                weapon::isArmThrowable((*projectiles)[i].weapon)) {
                if (grenade_payload == weapon::PayloadType::k_impulse) {
                    flag_drop = FlagDropKind::k_conc;
                } else if (grenade_payload == weapon::PayloadType::k_shock) {
                    flag_drop = FlagDropKind::k_in_place;
                }
            }
            // The event itself still needs EITHER real damage OR a forced drop to be worth
            // recording -- a landing hit that does neither (an explosive/other-kind hit dealing 0,
            // which floors at 1 and so never actually happens today, but kept as the general rule)
            // stays unreported, exactly as before this addition.
            if (damage_out != nullptr && (removed > 0 || flag_drop != FlagDropKind::k_none)) {
                damage_out->push_back(
                    DamageEvent{owner, agent.agent_id, removed, toExactLengthPoint(positions[i]),
                                toExactSpeedVec(flight_velocity), DamageSource::k_projectile,
                                (*projectiles)[i].weapon, flag_drop});
            }
        }
        if (kind == weapon::ProjectileType::k_ball) {
            resolveBodyCollision(&velocities[i], properties[i].mass, &agent_velocities[best_agent],
                                 agent_masses[best_agent], best_normal, properties[i].restitution);
            positions[i] = positions[i] + best_normal * best_penetration;
            continue;
        }
        weapon::Fuse const* const fuse = extension<weapon::Fuse>(projectile.weapon);
        NanosecondI64 const attach_fuse =
            fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
        if (!rule.sticks || attach_fuse <= 0 * ns) {
            should_despawn[i] = true;
            continue;
        }
        Vec3Point<ExactLength> const hit_point = toExactLengthPoint(positions[i]);
        Vec3<ExactLength> const offset = hit_point - agent.body.position;
        std::uint64_t const projectile_id = projectile.id;
        ProjectileState& attached = (*projectiles)[i];
        attached.motion = ProjectileMotion::k_attached;
        attached.stuck_this_tick = false;
        attached.attached_agent = agent.agent_id;
        attached.attach_offset = offset;
        attached.armed_remaining_ns = attach_fuse;
        positions[i] = toLengthVec(hit_point);
        velocities[i] = agent_velocities[best_agent];
        if (attach_out != nullptr) {
            attach_out->push_back(AttachEvent{now, owner, projectile_id, agent.agent_id, offset});
        }
    }

    for (std::size_t a = 0; a < agent_count; ++a) {
        (*agents)[a].body.velocity = toExactSpeedVec(agent_velocities[a]);
    }

    // Ball vs ball: each pair looks up its own radius/mass/restitution
    // independently (rather than a single shared value), since the vector can
    // hold a live mix of every weapon::ProjectileType at once. Combined restitution is
    // the lesser of the two (the less bouncy material dominates the contact); a
    // despawning projectile is skipped here too, same as the ball-vs-agent loop.
    //
    // Broad phase first: only pairs whose swept AABBs overlap can possibly hit,
    // and they come back in ascending (i, j) order -- so this resolves
    // identically to a brute-force i<j double loop, just without its O(n^2)
    // scan (see collision.hpp's sweptAabbOverlapPairs).
    std::vector<bool> is_flag(count);
    std::vector<Aabb> boxes(count);
    for (std::size_t i = 0; i < count; ++i) {
        is_flag[i] = isFlagRound((*projectiles)[i]);
        boxes[i] = is_flag[i]
                       ? flagVolumeSweptAabb(flagRoundBase(prev_positions[i], properties[i].radius),
                                             flagRoundBase(positions[i], properties[i].radius))
                       : sweptSphereAabb(prev_positions[i], positions[i], properties[i].radius);
    }
    for (auto const& [i, j] : sweptAabbOverlapPairs(boxes)) {
        if (should_despawn[i] || should_despawn[j]) continue;
        if ((*projectiles)[i].left_map_at.has_value() ||
            (*projectiles)[j].left_map_at.has_value()) {
            continue;
        }
        if (isSmall(projectileBody((*projectiles)[i])) &&
            isSmall(projectileBody((*projectiles)[j]))) {
            continue;
        }
        if (is_flag[i] && is_flag[j]) continue;
        bool const has_flag = is_flag[i] || is_flag[j];
        Vec3<double> normal{};
        Length penetration{};
        double hit_t = 0.0;
        bool hit = false;
        if (has_flag) {
            std::size_t const flag = is_flag[i] ? i : j;
            std::size_t const other = is_flag[i] ? j : i;
            std::optional<FlagContact> const contact = sweptSphereFlagHit(
                prev_positions[other], positions[other], properties[other].radius,
                flagRoundBase(prev_positions[flag], properties[flag].radius),
                flagRoundBase(positions[flag], properties[flag].radius));
            if (contact.has_value()) {
                hit = true;
                hit_t = contact->hit_t;
                normal = flag == j ? contact->normal : contact->normal * -1.0;
            }
        } else {
            hit = sweptSphereSphereOverlap(prev_positions[i], positions[i], properties[i].radius,
                                           prev_positions[j], positions[j], properties[j].radius,
                                           &hit_t, &normal, &penetration);
        }
        if (hit) {
            // A bullet (isSmall) striking an explosive projectile detonates it: both despawn at
            // the hit point (the explosion pass then spawns the blast, world_step.cpp), no
            // velocity exchange -- this is a general rule (a hand chaingun round gets it too, not
            // just the protector's rounds). Exactly one of the pair must be small; two smalls
            // never reach here (skipped above).
            bool const i_small = isSmall(projectileBody((*projectiles)[i]));
            bool const j_small = isSmall(projectileBody((*projectiles)[j]));
            bool const i_explosive = hasExtension<weapon::Explosion>((*projectiles)[i].weapon);
            bool const j_explosive = hasExtension<weapon::Explosion>((*projectiles)[j].weapon);
            if ((i_small && j_explosive) || (j_small && i_explosive)) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
                should_despawn[i] = true;
                should_despawn[j] = true;
                continue;
            }
            auto const exchanges_momentum = [](ProjectileState const& p) {
                return p.motion == ProjectileMotion::k_free && p.armed_remaining_ns <= 0 * ns;
            };
            if (!exchanges_momentum((*projectiles)[i]) || !exchanges_momentum((*projectiles)[j])) {
                continue;
            }
            Vec3<double> const up{0.0, 0.0, 1.0};
            if (dot(normal, normal) <= 0.0) normal = up;
            bool const i_triggers = triggersOnProjectileContact((*projectiles)[i], now);
            bool const j_triggers = triggersOnProjectileContact((*projectiles)[j], now);
            if (i_triggers) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                should_despawn[i] = true;
            }
            if (j_triggers) {
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
                should_despawn[j] = true;
            }
            if (i_triggers && j_triggers) continue;
            Vec3<Speed> const before_i = velocities[i];
            Vec3<Speed> const before_j = velocities[j];
            if (i_triggers || j_triggers) {
                Vec3<Speed> velocity_i = velocities[i];
                Vec3<Speed> velocity_j = velocities[j];
                resolveBodyCollision(&velocity_i, properties[i].mass, &velocity_j,
                                     properties[j].mass, normal, 0.0);
                if (i_triggers) {
                    velocities[j] =
                        is_flag[j] ? scaledFlagVelocity(before_j, velocity_j) : velocity_j;
                } else {
                    velocities[i] =
                        is_flag[i] ? scaledFlagVelocity(before_i, velocity_i) : velocity_i;
                }
                continue;
            }
            double const combined_restitution =
                has_flag ? properties[is_flag[i] ? j : i].restitution
                         : std::min(properties[i].restitution, properties[j].restitution);
            resolveBodyCollision(&velocities[i], properties[i].mass, &velocities[j],
                                 properties[j].mass, normal, combined_restitution);
            if (is_flag[i]) velocities[i] = scaledFlagVelocity(before_i, velocities[i]);
            if (is_flag[j]) velocities[j] = scaledFlagVelocity(before_j, velocities[j]);
            if (hit_t > 0.0) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
            }
            if (has_flag) continue;
            Vec3<Length> const offset = positions[i] - positions[j];
            Length const distance = magnitude(offset);
            Length const overlap = properties[i].radius + properties[j].radius - distance;
            if (overlap > 0.0 * mm) {
                Vec3<double> const push_normal = distance < 1e-6 * mm ? up : normalized(offset);
                positions[i] = positions[i] + push_normal * (overlap * 0.5);
                positions[j] = positions[j] - push_normal * (overlap * 0.5);
            }
        }
    }

    for (std::size_t i = 0; i < count && !flags.empty(); ++i) {
        ProjectileState const& round = (*projectiles)[i];
        if (round.motion != ProjectileMotion::k_free || should_despawn[i] || is_flag[i] ||
            round.armed_remaining_ns > 0 * ns || round.left_map_at.has_value()) {
            continue;
        }
        std::optional<FlagContact> earliest;
        for (FlagState const& flag : flags) {
            if (flag.phase != FlagPhase::k_dropped) continue;
            Vec3<Length> const base = toLengthVec(flag.position);
            std::optional<FlagContact> const contact = sweptSphereFlagHit(
                prev_positions[i], positions[i], properties[i].radius, base, base);
            if (contact.has_value() &&
                (!earliest.has_value() || contact->hit_t < earliest->hit_t)) {
                earliest = contact;
            }
        }
        if (!earliest.has_value()) continue;
        Vec3<Length> const contact_position =
            prev_positions[i] + (positions[i] - prev_positions[i]) * earliest->hit_t;
        if (triggersOnProjectileContact(round, now)) {
            positions[i] = contact_position;
            should_despawn[i] = true;
            continue;
        }
        Speed const into = dot(earliest->normal, velocities[i]);
        if (into >= 0.0 * (mm / s)) continue;
        positions[i] = contact_position;
        velocities[i] =
            velocities[i] - earliest->normal * (into * (1.0 + properties[i].restitution));
    }

    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].position = toExactLengthPoint(positions[i]);
        (*projectiles)[i].velocity = toExactSpeedVec(velocities[i]);
        (*projectiles)[i].should_despawn = should_despawn[i];
    }
}

namespace {

/// \brief The projectile `basis` launches for `weapon`: position = `basis.origin`, velocity =
///   `basis.shooter_velocity` + `launch_speed` along the corrected aim direction rotated by
///   `pellet_mix`, `spawn_timestamp` = `spawn_tick`.
/// \detail The launch direction passes through `basis.aim_target` from the spawn position itself
///   (a suit's muzzle/throw offset would otherwise send the shot parallel to, never through, the
///   point under the crosshair); it falls back to `fallback_direction` (the capsule-centre-relative
///   aim) when the aim point is within `k_degenerate_aim_from_spawn_mm` of the origin or behind it
///   along the fallback -- normalizing a near-zero or backward displacement would blow up or fire
///   back through the wielder. `pellet_mix` rotates that direction off a right/up basis (a no-op
///   {0,0} mix for every weapon but a multi-pellet shotgun): right = normalize(target x world_up),
///   up = right x target, a fixed world x/y pair for a near-vertical target.
ProjectileState projectileFromBasis(LaunchBasis const& basis,
                                    Vec3<double> const& fallback_direction,
                                    double launch_speed_mm_per_second,
                                    ShotgunPelletMix const& pellet_mix, std::uint8_t damage_percent,
                                    weapon::WeaponType weapon, TickPoint spawn_tick) {
    Vec3<Length> const spawn_position = toLengthVec(basis.origin);
    Vec3<Length> const to_aim_from_spawn = toLengthVec(basis.aim_target) - spawn_position;
    Length const spawn_dist = magnitude(to_aim_from_spawn);
    Length const forward_component = dot(to_aim_from_spawn, fallback_direction);
    Vec3<double> const target_direction =
        (spawn_dist > k_degenerate_aim_from_spawn_mm && forward_component > 0.0 * mm)
            ? normalized(to_aim_from_spawn)
            : fallback_direction;

    Vec3<double> const world_up{0.0, 0.0, 1.0};
    bool const near_vertical = std::abs(target_direction.z) > 0.999;
    Vec3<double> const right =
        near_vertical ? Vec3<double>{1.0, 0.0, 0.0} : normalized(cross(target_direction, world_up));
    Vec3<double> const up =
        near_vertical ? Vec3<double>{0.0, 1.0, 0.0} : cross(right, target_direction);
    Vec3<double> const direction =
        (pellet_mix.right_mix == 0.0 && pellet_mix.up_mix == 0.0)
            ? target_direction
            : normalized(Vec3<double>{
                  target_direction.x + right.x * pellet_mix.right_mix + up.x * pellet_mix.up_mix,
                  target_direction.y + right.y * pellet_mix.right_mix + up.y * pellet_mix.up_mix,
                  target_direction.z + right.z * pellet_mix.right_mix + up.z * pellet_mix.up_mix});

    Vec3<Speed> const launch_velocity =
        Vec3<Speed>{basis.shooter_velocity} + direction * (launch_speed_mm_per_second * mm / s);

    ProjectileState out;
    out.spawn_timestamp = spawn_tick;
    out.position = basis.origin;
    out.prev_position = out.position;
    out.velocity = toExactSpeedVec(launch_velocity);
    out.damage_percent = damage_percent;
    out.weapon = weapon;
    return out;
}

/// \brief The basis a spawn of `state` toward `aim_target` leaves from `origin`: the author's
///   velocity and view, `origin` rounded to mm.
LaunchBasis basisAt(PlayerState const& state, Vec3<Length> const& origin,
                    Vec3Point<ExactLength> aim_target) {
    LaunchBasis basis;
    basis.origin = toExactLengthPoint(origin);
    basis.aim_target = aim_target;
    basis.shooter_velocity = state.body.velocity;
    basis.yaw = state.look.view_yaw;
    basis.pitch = state.look.view_pitch;
    return basis;
}

}  // namespace

Vec3<double> spawnAimDirection(PlayerState const& state, Vec3Point<ExactLength> aim_target,
                               std::uint16_t view_yaw, MovementConstraint const& constraint) {
    Capsule const volume = suitCapsule(state.suit_type);
    Vec3<Length> const capsule_center = toLengthVec(state.body.position) +
                                        Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
    Vec3<Length> const to_aim = toLengthVec(aim_target) - capsule_center;
    if (magnitude(to_aim) > 1e-6 * mm) return normalized(to_aim);
    if (constraint.clamped()) {
        Slice const& plane = constraint.slice();
        return {plane.direction.x, plane.direction.y, plane.direction.z};
    }
    double const heading = yawFromQuantum(view_yaw);
    return {std::cos(heading), std::sin(heading), 0.0};
}

LaunchBasis fireLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                            MovementConstraint const& constraint) {
    Vec3<double> const aim_direction =
        spawnAimDirection(author, aim_target, author.look.view_yaw, constraint);
    return basisAt(author, muzzlePoint(author, aim_direction), aim_target);
}

LaunchBasis throwLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                             MovementConstraint const& constraint) {
    Vec3<double> const aim_direction =
        spawnAimDirection(author, aim_target, author.look.view_yaw, constraint);
    return basisAt(author, throwOrigin(author, aim_direction), aim_target);
}

ProjectileState spawnFromBasis(PlayerState const& author, AgentAction const& action,
                               std::size_t pellet_index, MovementConstraint const& constraint) {
    bool const thrown = action.kind == ActionKind::k_arm_throw;
    weapon::WeaponType const weapon =
        thrown ? author.arm.weapon : author.loadout.weapons[action.slot];
    ShotgunPelletMix const mix = !thrown && pellet_index < k_shotgun_pattern.size()
                                     ? k_shotgun_pattern[pellet_index]
                                     : ShotgunPelletMix{};
    Vec3<double> const fallback =
        spawnAimDirection(author, action.basis.aim_target, action.basis.yaw, constraint);
    ProjectileState out =
        projectileFromBasis(action.basis, fallback, launchSpeedMmPerSecond(weapon), mix,
                            damagePercent(weapon), weapon, action.tick);
    out.id = action.first_projectile_id + pellet_index;
    out.owner = author.agent_id;
    out.owner_team = author.team_id;
    return out;
}

ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     TickPoint spawn_tick, MovementConstraint const& constraint,
                                     std::size_t pellet_index) {
    PlayerState author = state;
    author.look =
        AgentLook{input.controls.view_yaw, input.controls.view_pitch, input.controls.aim_target};
    AgentAction action;
    action.kind = ActionKind::k_fire;
    action.tick = spawn_tick;
    action.slot = author.slots.current;
    action.basis =
        fireLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target), constraint);
    return spawnFromBasis(author, action, pellet_index, constraint);
}

ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      TickPoint spawn_tick, MovementConstraint const& constraint) {
    PlayerState author = state;
    author.look =
        AgentLook{input.controls.view_yaw, input.controls.view_pitch, input.controls.aim_target};
    AgentAction action;
    action.kind = ActionKind::k_arm_throw;
    action.tick = spawn_tick;
    action.basis =
        throwLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target), constraint);
    return spawnFromBasis(author, action, 0, constraint);
}

}  // namespace unbound
