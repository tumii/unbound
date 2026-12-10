/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/projectile.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/buckler_block.hpp"
#include "src/unbound/physics/buckler_dome_hit.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/midair.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/rubber_patch.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/buckler_dome.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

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

/// \brief One vertical-face crossing point found by findGroundCrossing: the swept segment's
///   position there and the ground/ceiling plane (height + normal) it crossed.
struct GroundCrossing {
    Vec3<Length> position;
    VolumePlane plane;
};

/// \brief findGroundCrossing's bisection iteration count.
/// \detail Each iteration halves the remaining segment, so after N iterations the reported point
///   is within segment_length / 2^N of the true crossing; 20 keeps even the chaingun round's
///   ~8.3 m/tick (the fastest kind) well under a micrometre of it -- far inside the millimetre
///   stepProjectile's own fixed-point rounding keeps anyway -- for 20 bounded
///   classifyVolumeContact calls per crossing search (plus the one to test seg_end up front),
///   independent of map complexity.
constexpr int k_ground_crossing_bisection_iterations = 20;

/// \brief Bisects `seg_start` -> `seg_end` for where it first penetrates the ground (`is_ceiling ==
///   false`) or ceiling (`true`) face classifyVolumeContact reports at `seg_start.z`/`prev_face`,
///   to `k_ground_crossing_bisection_iterations` bounded iterations.
/// \detail A slope's height varies with (x, y), so the naive component-wise end-of-tick z clamp
///   (still what a caller falls back to via GroundCrossing's value_or below) leaves the wrong x/y
///   at the clamped z -- whatever the tick's END x/y happened to be, not where the sphere's surface
///   actually first touched the slope -- visibly off-target for an exploding kind's blast, and
///   skips any agent between the tick's start and the true crossing in
///   resolveProjectileCollisions's swept capsule test, since that test reads exactly this
///   function's (or the clamp's) x/y. `seg_start`/`seg_end` are the tick's segment already resolved
///   against every OTHER this-tick clamp (walls, regions, pinch), so only the vertical face is
///   left; every candidate column is queried at the fixed `seg_start.z` height with the same
///   `prev_face` classifyVolumeContact was already given for `seg_end`'s own contact, so the search
///   stays on the one bearing face throughout -- exactly the convention the single-point clamp
///   uses (see stepProjectile's own "classified at the START-of-tick z" comment).
///   `is_ceiling` selects VolumeContact::ceiling over ::ground and flips the penetration test's
///   sign.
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

/// \brief Whether two lengths hold the same double, bit for bit (so +0 and -0 differ).
bool sameBits(Length a, Length b) {
    return std::bit_cast<std::uint64_t>(a.numerical_value_in(m)) ==
           std::bit_cast<std::uint64_t>(b.numerical_value_in(m));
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
    out.live.prev_position = prev.live.position;
    out.live.position = toExactLengthPoint(pos);
    out.live.velocity = toExactSpeedVec(vel);
    out.live.motion = ProjectileMotion::k_free;
    out.live.should_despawn = false;
    out.scratch.impact_solid = -1;
    out.scratch.stuck_this_tick = false;
    out.scratch.rest_normal = Vec3<double>{};
    out.live.left_map_at = left_map_at;
    return out;
}

}  // namespace

ContactRule contactRule(ProjectileState const& p, TickPoint now) {
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(p.spawn.weapon);
    NanosecondI64 const age = now - p.spawn.spawn_timestamp;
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
                         p.live.motion == ProjectileMotion::k_free &&
                         p.live.armed_remaining_ns <= 0 * ns &&
                         behavior != weapon::ImpactBehavior::k_hover;
    rule.armed = fuse == nullptr || age >= fuse->arm_delay;
    if (!rule.armed) {
        rule.proximity_radius = 0.0 * mm;
        rule.hard_fuse_due = false;
        if (behavior == weapon::ImpactBehavior::k_bouncy) rule.bounces = true;
    }
    return rule;
}

bool triggersOnProjectileContact(ProjectileState const& p, TickPoint now) {
    return !contactRule(p, now).bounces;
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint) {
    return stepProjectile(prev, map, now, constraint, SolidSet{map});
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint, SolidSet solids,
                               std::span<RubberPatch const> rubber_patches) {
    NanosecondI64 const tick = k_physics_tick_ns * ns;
    bool const countdown_running = prev.live.armed_remaining_ns > 0 * ns;
    NanosecondI64 const counted_down =
        countdown_running ? std::max<NanosecondI64>(0 * ns, prev.live.armed_remaining_ns - tick)
                          : prev.live.armed_remaining_ns;
    if (prev.live.motion != ProjectileMotion::k_free) {
        ProjectileState out = prev;
        out.live.prev_position = prev.live.position;
        if (prev.live.motion != ProjectileMotion::k_attached)
            out.live.velocity = Vec3<ExactSpeed>{};
        out.scratch.stuck_this_tick = false;
        out.scratch.impact_solid = -1;
        out.scratch.rest_normal = Vec3<double>{};
        out.live.should_despawn = false;
        bool const rests_landed = prev.live.motion == ProjectileMotion::k_stuck &&
                                  projectileBehavior(prev) == weapon::ImpactBehavior::k_landing;
        if (prev.live.motion != ProjectileMotion::k_hover && !rests_landed) {
            out.live.armed_remaining_ns = counted_down;
            out.live.should_despawn = counted_down <= 0 * ns;
        }
        return out;
    }

    ContactRule const rule = contactRule(prev, now);
    weapon::ProjectileDescription const physics = weapon::describe(projectileBody(prev));
    bool const shockwave = projectileBody(prev) == weapon::ProjectileType::k_shockwave;
    Length const radius = shockwave ? Length{physics.radius * 0.0} : Length{physics.radius};
    Vec3<Length> new_pos;
    /// \brief The rubber reflection of `v` off `n` when the round, at the current `new_pos`, is on
    ///   an active rubber patch and fast enough to bounce; nullopt otherwise and for shockwave
    ///   parts.
    auto const rubber_response = [&](Vec3<Speed> const& v,
                                     Vec3<double> const& n) -> std::optional<Vec3<Speed>> {
        if (shockwave || rubber_patches.empty()) return std::nullopt;
        if (!touchesRubberPatch(rubber_patches, now, new_pos, new_pos, radius, n)) {
            return std::nullopt;
        }
        return rubberBounce(v, n);
    };
    auto const bounced = [&](Vec3<Speed> const& v, Vec3<double> const& n) {
        if (shockwave) {
            Speed const into = v.x * n.x + v.y * n.y + v.z * n.z;
            if (into >= 0.0 * mm / s) return v;
            return v - n * (into * 2.0);
        }
        if (std::optional<Vec3<Speed>> const rubber = rubber_response(v, n)) return *rubber;
        return resolveContactVelocity(v, n, physics.restitution);
    };

    Vec3<Length> const prev_pos = toLengthVec(prev.live.position);
    Vec3<Speed> const prev_v = prev.live.velocity;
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
    new_pos = prev_pos + new_v * k_physics_tick;

    bool const walled_by_edge = projectileBehavior(prev) == weapon::ImpactBehavior::k_landing;
    if (!walled_by_edge && prev.live.left_map_at.has_value()) {
        return flownOutOfMap(prev, new_pos, new_v, constraint, *prev.live.left_map_at);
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
    Vec3<double> rest_normal{};
    Speed max_into_face_speed = 0.0 * mm / s;
    auto const note_into_face = [&](Vec3<double> const& normal) {
        Speed const into = -(new_v.x * normal.x + new_v.y * normal.y + new_v.z * normal.z);
        if (into > max_into_face_speed) max_into_face_speed = into;
    };
    auto const note_contact_normal = [&](Vec3<double> const& normal) {
        if (should_bounce && rubber_response(new_v, normal)) return;
        if (rule.lands && normal.z >= k_walk_support_cos) {
            if (!landed || normal.z > rest_normal.z) rest_normal = normal;
            landed = true;
        }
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
    // (unclamped) values: a "nigh-hitscan" round covering tens of metres in one tick can land far
    // outside even a generously-sized map on a single step; clamping X alone (say) would leave Y/Z
    // at their full, unclamped travel, bending the post-clamp segment off the round's own straight
    // fired line -- and the ground-crossing bisection just below searches along THAT bent segment
    // instead of the real trajectory, badly distorting the round's own recorded impact point (hence
    // its drawn pitch/drift once rendered). A slow projectile's own per-tick displacement is
    // negligible next to the map extent. `axis_t` mirrors `sweepBoundaries`'s own "first crossing
    // of the segment" contract (world/volume_sample.cpp).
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
                note_into_face(wall_normal);
                new_v = bounced(new_v, wall_normal);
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
        cylinder.radius_mm = shockwave ? Length{1.0 * mm} : radius;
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
            if (should_bounce) {
                note_into_face(push.normal);
                new_v = bounced(new_v, push.normal);
            }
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
        PinchClip const clip = clipPinch(pinchDepth(map, start_contact.face->index, prev_pos.x,
                                                    prev_pos.y, body_height, prev_pos.z - radius),
                                         pinchDepth(map, start_contact.face->index, new_pos.x,
                                                    new_pos.y, body_height, prev_pos.z - radius));
        if (clip.blocked) {
            Length const lateral_x = new_pos.x - prev_pos.x;
            Length const lateral_y = new_pos.y - prev_pos.y;
            new_pos.x = prev_pos.x + lateral_x * clip.travel;
            new_pos.y = prev_pos.y + lateral_y * clip.travel;
            hit_something = true;
            double const lateral_mm =
                std::hypot(lateral_x.numerical_value_in(mm), lateral_y.numerical_value_in(mm));
            if (should_bounce && lateral_mm > 0.0) {
                Vec3<double> const pinch_normal{-lateral_x.numerical_value_in(mm) / lateral_mm,
                                                -lateral_y.numerical_value_in(mm) / lateral_mm,
                                                0.0};
                note_into_face(pinch_normal);
                new_v = bounced(new_v, pinch_normal);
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
    // The contact column is kept for the containment backstop below, which reads the same column
    // when no clamp moved the round off it.
    thread_local std::vector<SolidInterval> contact_column;
    Vec3<Length> const contact_pos = new_pos;
    VolumeContact const contact =
        classifyVolumeContact(map, FootprintDisc{new_pos.x, new_pos.y, 0.0 * mm}, prev_pos.z,
                              start_contact.face, &contact_column);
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
            note_into_face(crossing.plane.normal);
            new_v = bounced(new_v, crossing.plane.normal);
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
            note_into_face(crossing.plane.normal);
            new_v = bounced(new_v, crossing.plane.normal);
        }
    }

    // Containment backstop: a round whose settled centre is inside the column's
    // solid set has entered rock, and no clamp can put it anywhere legitimate --
    // the bearing face of a column with no void left is the top of the rock
    // itself, tens of metres away. So it is held where it started and counted as
    // a map impact (an exploding kind therefore detonates), never carried
    // through to the far side. Held, never ejected, exactly as the pinch holds a
    // body that already does not fit.
    bool const on_contact_column =
        sameBits(new_pos.x, contact_pos.x) && sameBits(new_pos.y, contact_pos.y);
    bool const buried =
        on_contact_column
            ? insideSolid(contact_column, new_pos.z, k_ground_epsilon_mm * mm)
            : insideSolid(map, new_pos.x, new_pos.y, new_pos.z, k_ground_epsilon_mm * mm);
    if (buried) {
        new_pos = prev_pos;
        hit_something = true;
        landed = rule.lands;
        rest_normal = Vec3<double>{0.0, 0.0, 1.0};
        if (should_bounce) new_v = Vec3<Speed>{};
        max_into_face_speed = 0.0 * mm / s;
    }

    if (hit_something && !prev.live.left_map_at.has_value()) {
        Vec3<double> const seg{(crossing_pos.x - prev_pos.x).numerical_value_in(mm),
                               (crossing_pos.y - prev_pos.y).numerical_value_in(mm),
                               (crossing_pos.z - prev_pos.z).numerical_value_in(mm)};
        Vec3<double> const off{(new_pos.x - prev_pos.x).numerical_value_in(mm),
                               (new_pos.y - prev_pos.y).numerical_value_in(mm),
                               (new_pos.z - prev_pos.z).numerical_value_in(mm)};
        double const seg_len_sq = seg.x * seg.x + seg.y * seg.y + seg.z * seg.z;
        double const along =
            seg_len_sq > 0.0
                ? std::clamp((off.x * seg.x + off.y * seg.y + off.z * seg.z) / seg_len_sq, 0.0, 1.0)
                : 0.0;
        double const off_path_mm =
            std::hypot(off.x - seg.x * along, off.y - seg.y * along, off.z - seg.z * along);
        if (off_path_mm > radius.numerical_value_in(mm) + k_impact_off_path_mm) {
            auto const at = [&](double t) { return prev_pos + (crossing_pos - prev_pos) * t; };
            auto const solid_at = [&](double t) {
                Vec3<Length> const q = at(t);
                return insideSolid(map, q.x, q.y, q.z, 0.0 * mm);
            };
            landed = false;
            rest_normal = Vec3<double>{};
            max_into_face_speed = 0.0 * mm / s;
            new_v = free_v;
            if (insideSolid(map, prev_pos.x, prev_pos.y, prev_pos.z, k_ground_epsilon_mm * mm) ||
                (seg_len_sq == 0.0 && solid_at(0.0))) {
                new_pos = prev_pos;
                hit_something = true;
                landed = rule.lands;
                rest_normal = Vec3<double>{0.0, 0.0, 1.0};
                if (should_bounce) new_v = Vec3<Speed>{};
            } else {
                double const seg_len = std::sqrt(seg_len_sq);
                double const step_mm = std::max(radius.numerical_value_in(mm), 10.0);
                int const steps = std::max(1, static_cast<int>(std::ceil(seg_len / step_mm)));
                double clear_t = 0.0;
                std::optional<double> solid_t;
                for (int i = 1; i <= steps && !solid_t; ++i) {
                    double const t = static_cast<double>(i) / steps;
                    if (solid_at(t)) {
                        solid_t = t;
                    } else {
                        clear_t = t;
                    }
                }
                if (!solid_t) {
                    new_pos = crossing_pos;
                    hit_something = false;
                } else {
                    double hi = *solid_t;
                    while ((hi - clear_t) * seg_len > 1.0) {
                        double const mid = (clear_t + hi) / 2.0;
                        if (solid_at(mid)) {
                            hi = mid;
                        } else {
                            clear_t = mid;
                        }
                    }
                    auto const stored_buried = [&](double t) {
                        Vec3<Length> const q = toLengthVec(toExactLengthPoint(at(t)));
                        return insideSolid(map, q.x, q.y, q.z, k_ground_epsilon_mm * mm);
                    };
                    while (clear_t > 0.0 && stored_buried(clear_t)) {
                        clear_t = std::max(0.0, clear_t - 1.0 / seg_len);
                    }
                    new_pos = at(clear_t);
                    hit_something = true;
                    Vec3<double> const path_normal{-seg.x / seg_len, -seg.y / seg_len,
                                                   -seg.z / seg_len};
                    note_contact_normal(path_normal);
                    if (should_bounce) {
                        note_into_face(path_normal);
                        new_v = bounced(new_v, path_normal);
                    }
                }
            }
        }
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
            note_into_face(n);
            new_v = bounced(new_v, n);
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

    ProjectileMotion motion_out = prev.live.motion;
    bool landed_to_rest = false;
    NanosecondI64 armed_remaining_out = counted_down;
    if (rule.sticks && hit_something) {
        motion_out = ProjectileMotion::k_stuck;
        new_v = Vec3<Speed>{};
        if (!countdown_running) {
            weapon::Fuse const* const fuse = extension<weapon::Fuse>(prev.spawn.weapon);
            armed_remaining_out = fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
        }
        should_despawn = armed_remaining_out <= 0 * ns;
    } else if (rule.hovers && (magnitude(new_v).numerical_value_in(mm / s) <
                                   static_cast<double>(k_mine_settle_speed_mm_s) ||
                               now - prev.spawn.spawn_timestamp >= k_mine_settle_max_ns)) {
        should_despawn = false;
        motion_out = ProjectileMotion::k_hover;
        new_v = Vec3<Speed>{};
    } else if (landed) {
        landed_to_rest = true;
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
    // The whole spawn record is immutable after spawn and must survive every tick's rebuild: a
    // dropped owner silently reads as the ego's id 0 (breaking the owner self-collision grace), a
    // dropped weapon resets the round's identity on its very first step.
    out.spawn = prev.spawn;
    out.live.prev_position = prev.live.position;
    out.live.position = toExactLengthPoint(new_pos);
    out.live.velocity = toExactSpeedVec(new_v);
    out.live.should_despawn = should_despawn;
    out.live.motion = motion_out;
    out.live.armed_remaining_ns = armed_remaining_out;
    out.live.attached_agent = prev.live.attached_agent;
    out.live.attach_offset = prev.live.attach_offset;
    out.live.shockwave_hits = prev.live.shockwave_hits;
    if (shockwave && hit_something && out.live.shockwave_hits.bounces < 255) {
        ++out.live.shockwave_hits.bounces;
    }
    out.scratch.impact_solid = impact_solid_out;
    out.scratch.stuck_this_tick = motion_out == ProjectileMotion::k_stuck && !countdown_running;
    out.scratch.rest_normal = landed_to_rest ? rest_normal : Vec3<double>{};
    out.scratch.bounced_this_tick =
        !shockwave && should_bounce && !should_despawn && motion_out == ProjectileMotion::k_free &&
        max_into_face_speed >= static_cast<double>(k_bounce_event_min_speed_mm_s) * mm / s;
    return out;
}

void carryAttachedProjectiles(std::vector<PlayerState> const& agents,
                              std::vector<ProjectileState>* projectiles) {
    for (ProjectileState& p : *projectiles) {
        if (p.live.motion != ProjectileMotion::k_attached) continue;
        auto const carrier = std::ranges::find_if(agents, [&](PlayerState const& agent) {
            return agent.spawn.agent_id == p.live.attached_agent;
        });
        bool const rides = carrier != agents.end() && carrier->live.vitals.armor > 0 &&
                           carrier->live.vitals.spawn_hold_remaining_ns == 0 * ns;
        if (rides) {
            p.live.prev_position = p.live.position;
            p.live.position = carrier->live.body.position + p.live.attach_offset;
            p.live.velocity = carrier->live.body.velocity;
        } else {
            p.live.motion = ProjectileMotion::k_free;
            p.live.attached_agent = 0;
            p.live.attach_offset = Vec3<ExactLength>{};
        }
    }
}

bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now) {
    if (projectile_state.live.left_map_at.has_value() &&
        now - *projectile_state.live.left_map_at >= k_out_of_map_fade) {
        return true;
    }
    if (projectile_state.live.motion != ProjectileMotion::k_free) return false;
    if (projectile_state.live.armed_remaining_ns > 0 * ns) return false;
    NanosecondI64 const lifetime = weapon::describe(projectile_state.spawn.weapon).lifetime;
    if (lifetime == weapon::k_infinite_lifetime) return false;  // stays until removed (a mine)
    return now - projectile_state.spawn.spawn_timestamp >= lifetime;
}

void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out, bool friendly_fire,
                                 std::vector<AttachEvent>* attach_out,
                                 std::span<FlagState const> flags,
                                 std::vector<BucklerBlockEvent>* block_out) {
    std::size_t const count = projectiles->size();
    std::vector<Vec3<Length>> prev_positions(count);
    std::vector<Vec3<Length>> positions(count);
    std::vector<Vec3<Speed>> velocities(count);
    std::vector<weapon::ProjectileDescription> properties(count);
    std::vector<bool> should_despawn(count);
    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].scratch.struck_agent.reset();
        ProjectileState const& p = (*projectiles)[i];
        positions[i] = toLengthVec(p.live.position);
        velocities[i] = p.live.velocity;
        prev_positions[i] = toLengthVec(p.live.prev_position);
        properties[i] = weapon::describe(projectileBody(p));
        // a round's mass is its weapon's
        properties[i].mass = weapon::roundMass(p.spawn.weapon);
        // Carries forward stepProjectile's own despawn decision (e.g. a
        // grenade's hard fuse already firing this tick) -- a projectile
        // already marked for removal doesn't get a second chance to
        // bounce off an agent or another projectile below.
        should_despawn[i] = p.live.should_despawn;
    }

    // Every agent (ego at index 0, then the bots) is a projectile target.
    // An agent is far heavier than any projectile, so it absorbs only a
    // small velocity change and none of the positional correction when a
    // bouncing ball hits it -- pushing the ball out fully is visually
    // indistinguishable from a mass-weighted split at this ratio, and avoids
    // nudging the agent off the slice/ground constraints step() maintains.
    // Non-bouncing weapon kinds despawn or stick on contact and push the agent by their
    // directImpactImpulse instead of bouncing. Each agent's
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
    std::vector<bool> dome_up(agent_count);
    std::vector<Vec3<Length>> dome_centre_prev(agent_count);
    std::vector<Vec3<Length>> dome_centre_now(agent_count);
    std::vector<Length> dome_radii(agent_count);
    std::vector<Vec3<double>> dome_poles(agent_count);
    // Each agent's swept capsule box: a round whose own swept box (grown by k_sweep_box_pad_mm)
    // misses it cannot touch the capsule at any sample (aabbsMeet), so its sweep is skipped.
    std::vector<Aabb> capsule_boxes(agent_count);
    for (std::size_t a = 0; a < agent_count; ++a) {
        PlayerState const& agent = (*agents)[a];
        Capsule const volume = suitCapsule(agent.spawn.suit_type);
        agent_volumes[a] = volume;
        agent_masses[a] = suit::describe(agent.spawn.suit_type).mass;
        agent_radii[a] = volume.radius_mm;
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        capsuleAxisEndpoints(toLengthVec(agent.live.body.prev_position) + center_offset, volume,
                             capsule_bottom_prev[a], capsule_top_prev[a]);
        capsuleAxisEndpoints(toLengthVec(agent.live.body.position) + center_offset, volume,
                             capsule_bottom_now[a], capsule_top_now[a]);
        agent_velocities[a] = agent.live.body.velocity;
        dome_up[a] = bucklerBlocking(agent, now);
        dome_centre_prev[a] = toLengthVec(agent.live.body.prev_position) + center_offset;
        dome_centre_now[a] = toLengthVec(agent.live.body.position) + center_offset;
        dome_radii[a] = bucklerDomeRadius(agent.spawn.suit_type);
        dome_poles[a] = aimDirFromViewAngles(agent);
        capsule_boxes[a] =
            sweptCapsuleAabb(capsule_bottom_prev[a], capsule_bottom_now[a], capsule_top_prev[a],
                             capsule_top_now[a], agent_radii[a]);
    }

    for (std::size_t i = 0; i < count; ++i) {
        ProjectileState const& projectile = (*projectiles)[i];
        if (projectileBehavior(projectile) == weapon::ImpactBehavior::k_landing) continue;
        if (projectileBody(projectile) == weapon::ProjectileType::k_shockwave) continue;
        bool const left_this_tick =
            projectile.live.left_map_at.has_value() && *projectile.live.left_map_at == now;
        if (projectile.live.left_map_at.has_value() && !left_this_tick) continue;
        bool const fresh_stick = projectile.live.motion == ProjectileMotion::k_stuck &&
                                 projectile.scratch.stuck_this_tick;
        if (projectile.live.motion != ProjectileMotion::k_free && !fresh_stick) continue;
        Vec3<Speed> const flight_velocity =
            fresh_stick ? (positions[i] - prev_positions[i]) / k_physics_tick : velocities[i];
        weapon::ProjectileType const kind = projectileBody(projectile);
        NanosecondI64 const age = now - projectile.spawn.spawn_timestamp;

        // Proximity detonation: order-independent (close to ANY agent, owner included,
        // detonates it), so it doesn't need the nearest-hit logic the direct pass below does.
        // Only a bouncy fused round past its bounce window has a radius (contactRule) -- a fresh
        // one spawns within the spawn-clearance margin of its firer, so checking from spawn would
        // detonate every one on its first tick. Skipped once should_despawn[i] is already true
        // (stepProjectile's own contact or fuse this tick); the direct hit sweep just below still
        // runs for it.
        ContactRule const rule = contactRule(projectile, now);
        if (!should_despawn[i] && !fresh_stick && !left_this_tick) {
            MilliMeterF64 const proximity_radius_mm = rule.proximity_radius;
            if (proximity_radius_mm > 0.0 * mm) {
                bool detonated = false;
                Aabb const proximity_box = sweptSphereAabb(
                    prev_positions[i], positions[i], proximity_radius_mm + k_sweep_box_pad_mm * mm);
                for (std::size_t a = 0; a < agent_count && !detonated; ++a) {
                    if (!aabbsMeet(proximity_box, capsule_boxes[a])) continue;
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
            !fresh_stick && rule.sticks && projectile.live.armed_remaining_ns > 0 * ns;
        if (came_loose) continue;

        // Direct hit: scan every agent, keep the one this projectile's swept
        // sphere touches earliest (smallest hit_t), and resolve against only
        // that nearest agent. Ties (equal hit_t) resolve to the lower vector
        // index -- deterministic, and irrelevant in practice for two agents at
        // literally the same distance. A blocking buckler's dome cap is a second surface of
        // its wielder; it wins a tie with a capsule.
        std::size_t best_agent = agent_count;
        double best_hit_t = 0.0;
        Vec3<double> best_normal{};
        Length best_penetration{};
        bool best_is_dome = false;
        Aabb const round_box = sweptSphereAabb(prev_positions[i], positions[i],
                                               properties[i].radius + k_sweep_box_pad_mm * mm);
        for (std::size_t a = 0; a < agent_count; ++a) {
            // Owner self-collision grace: a freshly-fired projectile ignores
            // the agent that fired it (owner == agent_id) for the first
            // k_owner_collision_grace -- it passes through (not even counted as
            // a candidate hit here). EVERY OTHER agent's capsule is hit
            // immediately (no grace). test_ball isn't weapon-fired (no owner)
            // so it's exempt and always resolves.
            bool const is_owner = (*projectiles)[i].spawn.owner == (*agents)[a].spawn.agent_id;
            if (kind != weapon::ProjectileType::k_ball && is_owner &&
                age < k_owner_collision_grace) {
                continue;
            }
            Vec3<double> normal{};
            Length penetration{};
            double hit_t = 0.0;
            if (aabbsMeet(round_box, capsule_boxes[a]) &&
                sweptSphereCapsuleOverlap(prev_positions[i], positions[i], properties[i].radius,
                                          capsule_bottom_prev[a], capsule_bottom_now[a],
                                          capsule_top_prev[a], capsule_top_now[a], agent_radii[a],
                                          &hit_t, &normal, &penetration) &&
                (best_agent == agent_count || hit_t < best_hit_t)) {
                best_agent = a;
                best_hit_t = hit_t;
                best_normal = normal;
                best_penetration = penetration;
                best_is_dome = false;
            }
            if (!dome_up[a]) continue;
            std::optional<DomeEntry> const dome = sweptSphereDomeEntry(
                prev_positions[i], positions[i], properties[i].radius, dome_centre_prev[a],
                dome_centre_now[a], dome_radii[a], dome_poles[a]);
            if (dome.has_value() && (best_agent == agent_count || dome->t < best_hit_t ||
                                     (dome->t == best_hit_t && !best_is_dome))) {
                best_agent = a;
                best_hit_t = dome->t;
                best_normal = dome->normal;
                best_penetration = 0.0 * mm;
                best_is_dome = true;
            }
        }
        if (best_agent == agent_count) continue;
        (*projectiles)[i].live.left_map_at.reset();

        PlayerState& agent = (*agents)[best_agent];
        // Stop the ball where it actually first touched the agent this tick,
        // not at its original end-of-tick position -- a fast ball can have
        // already swept through and past the agent by then, so resolving
        // against the end position alone would leave it clipped through (or
        // back outside) the wrong side.
        positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * best_hit_t;
        Vec3<Speed> const impact_velocity = flight_velocity - agent_velocities[best_agent];
        weapon::PayloadType const grenade_payload = projectilePayload((*projectiles)[i]);
        bool const is_shock_grenade = grenade_payload == weapon::PayloadType::k_shock;
        bool const bounces = alwaysBouncesOffAgents((*projectiles)[i].spawn.weapon) || !rule.armed;
        weapon::WeaponType const round_weapon = (*projectiles)[i].spawn.weapon;
        KilogramF64 const agent_mass = agent_masses[best_agent];
        Speed const closing_speed{-dot(best_normal, impact_velocity)};
        std::int32_t direct_hit_damage = 0;
        if (bounces) {
            resolveBodyCollision(&velocities[i], properties[i].mass, &agent_velocities[best_agent],
                                 agent_mass, best_normal, properties[i].restitution);
            positions[i] = positions[i] + best_normal * best_penetration;
            direct_hit_damage = bounceContactHitpoints(round_weapon, agent_mass, closing_speed);
        } else {
            double const delta_v_m_s =
                (directImpactImpulse(round_weapon, agent_mass, closing_speed) / agent_mass)
                    .numerical_value_in(m / s);
            agent_velocities[best_agent] =
                agent_velocities[best_agent] - Vec3<Speed>{best_normal * (delta_v_m_s * m / s)};
            direct_hit_damage = directImpactHitpoints(round_weapon, agent_mass, closing_speed);
        }
        if (is_shock_grenade) {
            direct_hit_damage += shockHitpoints(agent.live.vitals.energy, 1.0);
        }
        std::uint64_t const owner = (*projectiles)[i].spawn.owner;
        if (damageLands(owner, (*projectiles)[i].spawn.owner_team, agent, friendly_fire)) {
            if (is_shock_grenade) {
                agent.live.vitals.overcharge_remaining_ns =
                    std::max(agent.live.vitals.overcharge_remaining_ns, k_overcharge_ns);
            }
            std::int32_t const shield_before = agent.live.vitals.shield;
            Vec3<double> const toward_shooter_mm =
                best_is_dome ? best_normal * 1000.0
                             : Vec3<double>{-impact_velocity.x.numerical_value_in(mm / s),
                                            -impact_velocity.y.numerical_value_in(mm / s),
                                            -impact_velocity.z.numerical_value_in(mm / s)};
            FrontalDamage const frontal =
                applyFrontalDamage(agent, direct_hit_damage, toward_shooter_mm, now);
            std::int32_t const removed = frontal.removed;
            if (block_out != nullptr && frontal.absorbed > 0) {
                Vec3<double> const centre = bucklerCentreMm(agent);
                block_out->push_back(BucklerBlockEvent{
                    owner, agent.spawn.agent_id, frontal.absorbed,
                    Vec3Point<ExactLength>{std::llround(centre.x) * mm, std::llround(centre.y) * mm,
                                           std::llround(centre.z) * mm},
                    (*projectiles)[i].spawn.weapon, frontal.dropped});
            }
            bool const shield_blocked = agent.live.vitals.shield < shield_before;
            // A direct grenade hit on someone OTHER than the shooter, not currently spawn-held
            // (invulnerable, materialising), forces a carried flag out of their arm -- k_conc for
            // a kinetic payload, k_in_place for shock; see FlagDropKind's own doc and
            // physics/flag_step.hpp's applyForcedFlagDrops. Computed regardless of `removed`: a
            // zero-energy shock target still has its flag dropped (shockHitpoints(0, 1.0) == 0,
            // but a direct hit on a carrier drops the flag in place
            // and carries no energy floor). A forced flag drop is
            // exclusive to a THROWN grenade (the arm's own throw, weapon::isArmThrowable(weapon))
            // -- a fired kinetic round (the thumper, any grenade launcher) never forces a drop,
            // only the thrown kinetic/shock grenades still do.
            FlagDropKind flag_drop = FlagDropKind::k_none;
            if (owner != agent.spawn.agent_id &&
                agent.live.vitals.spawn_hold_remaining_ns <= 0 * ns &&
                weapon::isArmThrowable((*projectiles)[i].spawn.weapon)) {
                if (grenade_payload == weapon::PayloadType::k_impulse) {
                    flag_drop = FlagDropKind::k_conc;
                } else if (grenade_payload == weapon::PayloadType::k_shock) {
                    flag_drop = FlagDropKind::k_in_place;
                }
            }
            // The event itself still needs EITHER real damage OR a forced drop to be worth
            // recording -- a landing hit that does neither (a slow hit whose demand rounds to 0)
            // stays unreported.
            if (damage_out != nullptr && (removed > 0 || flag_drop != FlagDropKind::k_none)) {
                damage_out->push_back(DamageEvent{
                    owner, agent.spawn.agent_id, removed, toExactLengthPoint(positions[i]),
                    toExactSpeedVec(flight_velocity), DamageSource::k_projectile,
                    (*projectiles)[i].spawn.weapon, flag_drop,
                    removed > 0 &&
                        isMidairHit(HitDelivery::k_direct, (*projectiles)[i].spawn.weapon, owner,
                                    (*projectiles)[i].spawn.owner_team, agent),
                    shield_blocked,
                    removed > 0 ? damageYawToward(Vec3<double>{
                                      -flight_velocity.x.numerical_value_in(mm / s),
                                      -flight_velocity.y.numerical_value_in(mm / s), 0.0})
                                : std::nullopt,
                    (*projectiles)[i].spawn.id});
            }
        }
        if (bounces) continue;
        weapon::Fuse const* const fuse = extension<weapon::Fuse>(projectile.spawn.weapon);
        NanosecondI64 const attach_fuse =
            fuse != nullptr ? fuse->fuse_after_impact : NanosecondI64{0 * ns};
        if (!rule.sticks || attach_fuse <= 0 * ns) {
            (*projectiles)[i].scratch.struck_agent = agent.spawn.agent_id;
            should_despawn[i] = true;
            continue;
        }
        Vec3Point<ExactLength> const hit_point = toExactLengthPoint(positions[i]);
        Vec3<ExactLength> const offset = hit_point - agent.live.body.position;
        std::uint64_t const projectile_id = projectile.spawn.id;
        ProjectileState& attached = (*projectiles)[i];
        attached.live.motion = ProjectileMotion::k_attached;
        attached.scratch.stuck_this_tick = false;
        attached.live.attached_agent = agent.spawn.agent_id;
        attached.live.attach_offset = offset;
        attached.live.armed_remaining_ns = attach_fuse;
        positions[i] = toLengthVec(hit_point);
        velocities[i] = agent_velocities[best_agent];
        if (attach_out != nullptr) {
            attach_out->push_back(
                AttachEvent{now, owner, projectile_id, agent.spawn.agent_id, offset});
        }
    }

    for (std::size_t a = 0; a < agent_count; ++a) {
        (*agents)[a].live.body.velocity = toExactSpeedVec(agent_velocities[a]);
    }

    // Ball vs ball: each pair looks up its own radius/round mass/restitution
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
        if (projectileBody((*projectiles)[i]) == weapon::ProjectileType::k_shockwave ||
            projectileBody((*projectiles)[j]) == weapon::ProjectileType::k_shockwave) {
            continue;
        }
        if ((*projectiles)[i].live.left_map_at.has_value() ||
            (*projectiles)[j].live.left_map_at.has_value()) {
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
            bool const i_explosive =
                hasExtension<weapon::Explosion>((*projectiles)[i].spawn.weapon);
            bool const j_explosive =
                hasExtension<weapon::Explosion>((*projectiles)[j].spawn.weapon);
            if ((i_small && j_explosive) || (j_small && i_explosive)) {
                positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
                positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
                should_despawn[i] = true;
                should_despawn[j] = true;
                continue;
            }
            auto const exchanges_momentum = [](ProjectileState const& p) {
                return p.live.motion == ProjectileMotion::k_free &&
                       p.live.armed_remaining_ns <= 0 * ns;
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
        if (round.live.motion != ProjectileMotion::k_free || should_despawn[i] || is_flag[i] ||
            round.live.armed_remaining_ns > 0 * ns || round.live.left_map_at.has_value() ||
            projectileBody(round) == weapon::ProjectileType::k_shockwave) {
            continue;
        }
        std::optional<FlagContact> earliest;
        for (FlagState const& flag : flags) {
            if (flag.live.phase != FlagPhase::k_dropped) continue;
            Vec3<Length> const base = toLengthVec(flag.live.position);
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
        (*projectiles)[i].live.position = toExactLengthPoint(positions[i]);
        (*projectiles)[i].live.velocity = toExactSpeedVec(velocities[i]);
        (*projectiles)[i].live.should_despawn = should_despawn[i];
    }
}

namespace {

/// \brief The projectile `basis` launches for `weapon` along `target_direction`: position =
///   `basis.origin`, velocity = `basis.shooter_velocity` + `launch_speed` along `target_direction`
///   rotated by `pellet_mix`, `spawn_timestamp` = `spawn_tick`.
/// \detail `pellet_mix` (weapon_table.hpp's `pelletMix`) turns the direction to
///   `normalize(f + right_mix * right + up_mix * up)` with `f = target_direction`, right =
///   normalize(f x world_up) and up = right x f; for a near-vertical `f` (|f.z| > 0.999) right =
///   world +x and up = world +y. A {0, 0} mix (every pellet of a single-pellet weapon, the
///   shotgun's and the boom blaster's centre) leaves `f` unchanged.
ProjectileState projectileFromBasis(LaunchBasis const& basis, Vec3<double> const& target_direction,
                                    double launch_speed_mm_per_second,
                                    ShotgunPelletMix const& pellet_mix, weapon::WeaponType weapon,
                                    TickPoint spawn_tick) {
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
    out.spawn.spawn_timestamp = spawn_tick;
    out.live.position = basis.origin;
    out.live.prev_position = out.live.position;
    out.live.velocity = toExactSpeedVec(launch_velocity);
    out.spawn.origin = basis.origin;
    out.spawn.weapon = weapon;
    return out;
}

/// \brief The basis a spawn of `state` toward `aim_target` leaves from `origin`: the author's
///   velocity and view, `origin` rounded to mm.
LaunchBasis basisAt(PlayerState const& state, Vec3<Length> const& origin,
                    Vec3Point<ExactLength> aim_target) {
    LaunchBasis basis;
    basis.origin = toExactLengthPoint(origin);
    basis.aim_target = aim_target;
    basis.shooter_velocity = state.live.body.velocity;
    basis.yaw = state.live.look.view_yaw;
    basis.pitch = state.live.look.view_pitch;
    return basis;
}

}  // namespace

LaunchBasis fireLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                            std::uint64_t first_projectile_id, std::optional<Slice> const& clamp) {
    WeaponAim const aim =
        weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp);
    return basisAt(author, muzzlePoint(author, aim, first_projectile_id & 0xFFFF'FFFFULL),
                   aim_target);
}

LaunchBasis throwLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                             std::optional<Slice> const& clamp) {
    WeaponAim const aim =
        weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp);
    return basisAt(author, throwOrigin(author, aim.frame), aim_target);
}

ProjectileState spawnFromBasis(PlayerState const& author, AgentAction const& action,
                               std::size_t pellet_index, std::optional<Slice> const& clamp) {
    bool const thrown = action.kind == ActionKind::k_arm_throw;
    weapon::WeaponType const weapon =
        thrown ? author.spawn.arm_weapon : author.spawn.loadout.weapons[action.slot];
    ShotgunPelletMix const mix = pelletMix(weapon, pellet_index);
    WeaponAim const aim = weaponAim(
        author, toLength(action.basis.aim_target),
        aimDirFromYawPitch(yawFromQuantum(action.basis.yaw), pitchFromQuantum(action.basis.pitch)),
        clamp);
    Vec3<double> const direction = roundDirection(toLength(action.basis.origin), aim);
    ProjectileState out = projectileFromBasis(
        action.basis, direction, launchSpeedMmPerSecond(weapon), mix, weapon, action.tick);
    out.spawn.id = action.first_projectile_id + pellet_index;
    out.spawn.owner = author.spawn.agent_id;
    out.spawn.owner_team = author.spawn.team_id;
    return out;
}

ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     TickPoint spawn_tick, std::size_t pellet_index) {
    PlayerState author = state;
    author.live.look =
        AgentLook{input.controls.view_yaw, input.controls.view_pitch, input.controls.aim_target};
    AgentAction action;
    action.kind = ActionKind::k_fire;
    action.tick = spawn_tick;
    action.slot = author.live.slots.current;
    action.first_projectile_id = (author.spawn.agent_id << 32) | author.live.projectiles_spawned;
    action.basis = fireLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target),
                                   action.first_projectile_id);
    return spawnFromBasis(author, action, pellet_index);
}

ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      TickPoint spawn_tick) {
    PlayerState author = state;
    author.live.look =
        AgentLook{input.controls.view_yaw, input.controls.view_pitch, input.controls.aim_target};
    AgentAction action;
    action.kind = ActionKind::k_arm_throw;
    action.tick = spawn_tick;
    action.first_projectile_id = (author.spawn.agent_id << 32) | author.live.projectiles_spawned;
    action.basis = throwLaunchBasis(author, effectiveAimTarget(author, input.controls.aim_target));
    return spawnFromBasis(author, action, 0);
}

}  // namespace unbound
