#include "src/unbound/physics/projectile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"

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

// Runtime SuitType -> the suit's collision shape / mass, so every agent
// (ego + bots, mixed suits) can be treated as a projectile target uniformly.
// Local per-call-site dispatch (this project's "dispatch at call sites"
// convention), not exported from suit.hpp.
Capsule collisionVolumeForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::collisionVolume();
        case SuitType::k_medium:
            return MediumSuit::collisionVolume();
        case SuitType::k_heavy:
            return HeavySuit::collisionVolume();
    }
    return LightSuit::collisionVolume();
}

KilogramF64 massForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::mass();
        case SuitType::k_medium:
            return MediumSuit::mass();
        case SuitType::k_heavy:
            return HeavySuit::mass();
    }
    return LightSuit::mass();
}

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

}  // namespace

// weapon::describe/yieldPropertiesForWeapon now live as
// constexpr tables in projectile_properties.hpp (included above), copied
// verbatim from the entity classes' own numbers above -- no out-of-line
// definition needed here anymore.

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint) {
    return stepProjectile(prev, map, now, constraint, map.structures);
}

ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint,
                               std::span<StructurePrimitive const> solids) {
    // A stuck (sticky, past its impact) or hovering (mine, past its settle) grenade skips all
    // physics/collision entirely -- it neither moves nor falls, and this tick only advances its
    // own countdown, per chassisProperties(prev.chassis). Proximity/contact-triggered mine
    // detonation is resolveProjectileCollisions's job (only it has the agents).
    if (prev.kind == weapon::ProjectileType::k_grenade &&
        (prev.motion == ProjectileMotion::k_stuck || prev.motion == ProjectileMotion::k_hover)) {
        ChassisProperties const chassis_props = chassisProperties(prev.chassis);
        ProjectileState out = prev;
        out.prev_position = prev.position;
        out.velocity = Vec3<ExactSpeed>{};
        out.impact_solid = -1;
        if (prev.motion == ProjectileMotion::k_stuck) {
            out.armed_remaining_ns =
                std::max<NanosecondI64>(0 * ns, prev.armed_remaining_ns - k_physics_tick_ns * ns);
            out.should_despawn = out.armed_remaining_ns <= 0 * ns;
        } else {
            // 0 (every chassis today, PLAN-mine-behaviour) means "no lifetime of its own" rather
            // than "already expired" -- matching chassisProperties(...).hard_fuse's own `> 0 * ns`
            // guard below. Dead in practice for a mine: world_step.cpp removes a k_hover mine from
            // the projectile list the very tick stepProjectile sets motion_out to k_hover, so no
            // k_hover projectile ever reaches this branch on a later tick during real play.
            out.should_despawn = chassis_props.lifetime > 0 * ns &&
                                 (now - prev.spawn_timestamp) >= chassis_props.lifetime;
        }
        return out;
    }

    weapon::ProjectileDescription const physics = weapon::describe(prev.kind);
    Length const radius = physics.radius;
    // The hover chassis (k_mine, PLAN-mine-behaviour) ignores its kind's own gravity/drag numbers
    // entirely while still k_free: no gravity, and k_mine_air_drag_coeff instead of the plain
    // grenade row's -- see chassisProperties' and k_mine_air_drag_coeff's own doc comments.
    bool const is_hover_chassis =
        prev.kind == weapon::ProjectileType::k_grenade && chassisProperties(prev.chassis).hovers;

    Vec3<Length> const prev_pos = toLengthVec(prev.position);
    Vec3<Speed> const prev_v = prev.velocity;
    Speed const prev_speed = magnitude(prev_v);

    // Fully dimensioned integrator, matching step(): gravity is an
    // acceleration, drag accel = -(per-mm coeff) * speed * velocity, both
    // m/s^2; the Euler step is Speed + Acceleration * Duration.
    static constexpr Vec3<Acceleration> k_gravity_accel{0.0 * mm / (s * s), 0.0 * mm / (s * s),
                                                        -k_gravity};
    PerMilliMeterF64 const air_drag_coeff =
        is_hover_chassis ? k_mine_air_drag_coeff : physics.air_drag;
    Vec3<Acceleration> const air_drag_accel = prev_v * (-air_drag_coeff * prev_speed);
    Vec3<Acceleration> const accel = (!is_hover_chassis && physics.affected_by_gravity)
                                         ? k_gravity_accel + air_drag_accel
                                         : air_drag_accel;

    Vec3<Speed> new_v = prev_v + accel * k_physics_tick;
    Vec3<Length> new_pos = prev_pos + new_v * k_physics_tick;

    // Decide bounce-vs-despawn for this projectile kind once, then apply
    // it uniformly to whichever surface(s) it hits this tick. Test ball
    // always bounces; chaingun round/disc always despawn on first impact
    // (chaingun silently, disc flagged for an explosion by
    // yieldPropertiesForWeapon -- decided by the caller, not here);
    // grenade/mortar bounce normally until their bounce window elapses,
    // then despawn (and explode) on their next impact instead.
    bool should_bounce = bouncesOnImpact(prev.kind);
    // Chassis dispatch (grenade only -- mortar keeps its own unchanged fuseProperties rule):
    // chassis_props stays default-zero (bounces == false) for every non-grenade kind, and is only
    // ever read below inside a `prev.kind == k_grenade` guard.
    ChassisProperties chassis_props{};
    if (prev.kind == weapon::ProjectileType::k_grenade) {
        chassis_props = chassisProperties(prev.chassis);
        // The hover chassis (k_mine) may bounce off a wall/the ground for its whole k_free
        // flight, ungated by bounce_window (unused/0 for it) -- it settles by speed/backstop
        // instead, below.
        should_bounce =
            chassis_props.hovers
                ? chassis_props.bounces
                : chassis_props.bounces && now - prev.spawn_timestamp < chassis_props.bounce_window;
    } else if (prev.kind == weapon::ProjectileType::k_mortar_shell) {
        FuseProperties const fuse = fuseProperties(prev.kind);
        if (now - prev.spawn_timestamp >= fuse.bounce_window) {
            should_bounce = false;
        }
    }

    // Map edges are solid walls, same as the ego -- but a ball's
    // *surface*, not its center, is what should touch the wall.
    Length const half_width = map.width_m * 1000.0 / 2.0 * mm;
    Length const half_depth = map.depth_m * 1000.0 / 2.0 * mm;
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
    {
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

    bool should_despawn = hit_something && !should_bounce;

    // Sticky sticks on its first surface/structure contact -- overrides the generic
    // despawn-on-non-bouncing-contact decision above, since it doesn't explode on terrain contact
    // (see weapon::ImpactBehavior's own comment); the hover chassis (k_mine) instead settles once
    // this tick's post-drag speed drops below k_mine_settle_speed_mm_s, or once
    // k_mine_settle_max_ns has elapsed since spawn regardless of speed -- with no contact required
    // at all (mid-air settle), and unaffected by whether it just bounced off something this same
    // tick. Both zero the velocity and hold position where this tick's geometry resolution already
    // left it (the contact point, the post-bounce point, or -- settling mid-flight -- wherever it
    // was this tick).
    ProjectileMotion motion_out = prev.motion;
    NanosecondI64 armed_remaining_out = prev.armed_remaining_ns;
    if (prev.kind == weapon::ProjectileType::k_grenade) {
        if (prev.chassis == weapon::ImpactBehavior::k_sticky && hit_something) {
            should_despawn = false;
            motion_out = ProjectileMotion::k_stuck;
            armed_remaining_out = chassis_props.fuse_after_impact;
            new_v = Vec3<Speed>{};
        } else if (chassis_props.hovers && (magnitude(new_v).numerical_value_in(mm / s) <
                                                static_cast<double>(k_mine_settle_speed_mm_s) ||
                                            now - prev.spawn_timestamp >= k_mine_settle_max_ns)) {
            should_despawn = false;
            motion_out = ProjectileMotion::k_hover;
            new_v = Vec3<Speed>{};
        }
    }

    // Mortar hard fuse (unchanged) / grenade hard fuse (chassis-dependent, only while still
    // k_free -- a grenade that already stuck or settled this tick counts down/lifetimes via its
    // own path instead, and a chassis with no hard fuse concept at all, like the mine's 0,
    // deliberately never trips this): detonates regardless of any impact this tick, even mid-air.
    if (prev.kind == weapon::ProjectileType::k_mortar_shell) {
        FuseProperties const fuse = fuseProperties(prev.kind);
        if (now - prev.spawn_timestamp >= fuse.fuse) should_despawn = true;
    } else if (prev.kind == weapon::ProjectileType::k_grenade &&
               motion_out == ProjectileMotion::k_free && chassis_props.hard_fuse > 0 * ns) {
        if (now - prev.spawn_timestamp >= chassis_props.hard_fuse) should_despawn = true;
    }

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
    out.kind = prev.kind;
    out.prev_position = prev.position;
    out.position = toExactLengthPoint(new_pos);
    out.velocity = toExactSpeedVec(new_v);
    out.should_despawn = should_despawn;
    // Set once at spawn (spawnFiredProjectile/spawnThrownProjectile) and otherwise immutable --
    // must survive every tick's rebuild the same way owner/kind do, or a projectile's yield
    // scaling silently resets to 100 on its very first step.
    out.damage_percent = prev.damage_percent;
    out.weapon = prev.weapon;
    out.chassis = prev.chassis;
    out.payload = prev.payload;
    out.motion = motion_out;
    out.armed_remaining_ns = armed_remaining_out;
    out.impact_solid = impact_solid_out;
    return out;
}

bool isProjectileExpired(ProjectileState const& projectile_state, TickPoint now) {
    NanosecondI64 const lifetime =
        weapon::describe(firingWeapon(projectile_state.kind, projectile_state.weapon)).lifetime;
    if (lifetime == weapon::k_infinite_lifetime) return false;  // stays until removed (a mine)
    return now - projectile_state.spawn_timestamp >= lifetime;
}

std::int32_t projectileImpactDamage(ProjectileState const& projectile,
                                    Vec3<Speed> const& relative_velocity) {
    weapon::ProjectileDescription const properties = weapon::describe(projectile.kind);
    auto const impact_energy = 0.5 * properties.mass * dot(relative_velocity, relative_velocity);
    double const impact_joules = impact_energy.numerical_value_in(kg * m * m / (s * s));
    double const flat_hit_damage = weapon::describe(projectile.weapon).firing.flat_hit_damage;
    double const damage_scale = projectile.damage_percent / 100.0;
    return static_cast<std::int32_t>(std::max<std::int64_t>(
        1, std::llround((k_damage_per_joule * impact_joules + flat_hit_damage) * damage_scale)));
}

void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out, bool friendly_fire) {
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
        properties[i] = weapon::describe(p.kind);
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
        Capsule const volume = collisionVolumeForSuitType(agent.suit_type);
        agent_volumes[a] = volume;
        agent_masses[a] = massForSuitType(agent.suit_type);
        agent_radii[a] = volume.radius_mm;
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        capsuleAxisEndpoints(toLengthVec(agent.prev_position) + center_offset, volume,
                             capsule_bottom_prev[a], capsule_top_prev[a]);
        capsuleAxisEndpoints(toLengthVec(agent.position) + center_offset, volume,
                             capsule_bottom_now[a], capsule_top_now[a]);
        agent_velocities[a] = agent.velocity;
    }

    for (std::size_t i = 0; i < count; ++i) {
        weapon::ProjectileType const kind = (*projectiles)[i].kind;
        NanosecondI64 const age = now - (*projectiles)[i].spawn_timestamp;

        // Proximity detonation: order-independent (close to ANY agent, owner included,
        // detonates it), so it doesn't need the nearest-hit logic the direct pass below does.
        // Mortar and a bouncy grenade gate it by their own bounce window -- a fresh grenade/
        // mortar spawns within the spawn-clearance margin of its firer (inside the proximity
        // radius), so checking from spawn would detonate every one on its first tick (the bug
        // this guards against); past the window it applies to any agent (including the firer,
        // whose own window has by then elapsed). Impact and sticky grenades have no proximity
        // check at all: impact explodes via the generic non-bouncing contact despawn above, and
        // sticky explodes via its own armed_remaining_ns countdown (or an agent's direct contact
        // before it sticks, also the generic path below). A mine has none either -- stepWorld
        // converts a k_hover mine into a DeployableKind::k_mine deployable
        // (physics/deployable_step.hpp's mineFromProjectile) before this function ever runs that
        // tick, so no k_hover mine projectile reaches here; its actual arm/detonate rule lives in
        // stepMine instead. Skipped entirely once should_despawn[i] is already true
        // (stepProjectile's own ground/structure/fuse contact this tick) -- it is a soft "got
        // close enough" check for a projectile that is still deciding whether this tick detonates
        // it, moot for one that already has; the direct hit sweep just below still runs for it
        // regardless, unlike before this fix (see ISSUES.md "Fast projectiles can tunnel past an
        // agent above a ground hit").
        if (!should_despawn[i]) {
            MilliMeterF64 proximity_radius_mm = 0.0 * mm;
            bool proximity_active = false;
            if (kind == weapon::ProjectileType::k_mortar_shell) {
                FuseProperties const fuse = fuseProperties(kind);
                if (age >= fuse.bounce_window) {
                    proximity_active = true;
                    proximity_radius_mm = fuse.proximity_radius_mm;
                }
            } else if (kind == weapon::ProjectileType::k_grenade) {
                weapon::ImpactBehavior const chassis = (*projectiles)[i].chassis;
                ChassisProperties const chassis_props = chassisProperties(chassis);
                if (chassis == weapon::ImpactBehavior::k_bouncy &&
                    age >= chassis_props.bounce_window) {
                    proximity_active = true;
                    proximity_radius_mm = chassis_props.proximity_radius_mm;
                }
            }
            if (proximity_active) {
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
        // unscaled. A k_grenade round with a k_shock payload replaces this figure entirely with
        // an energy-proportional hit (physics/shock.hpp's shockHitpoints at fraction 1.0 -- a
        // direct/centre hit) and overcharges the target instead.
        Vec3<Speed> const impact_velocity = velocities[i] - agent_velocities[best_agent];
        weapon::PayloadType const grenade_payload = (*projectiles)[i].payload;
        bool const is_shock_grenade = kind == weapon::ProjectileType::k_grenade &&
                                      grenade_payload == weapon::PayloadType::k_shock;
        std::int32_t const direct_hit_damage =
            is_shock_grenade ? shockHitpoints(agent.energy, 1.0)
                             : projectileImpactDamage((*projectiles)[i], impact_velocity);
        std::uint64_t const owner = (*projectiles)[i].owner;
        if (damageLands(owner, teamOfAgent(*agents, owner), agent, friendly_fire)) {
            if (is_shock_grenade) {
                agent.overcharge_remaining_ns =
                    std::max(agent.overcharge_remaining_ns, k_overcharge_ns);
            }
            std::int32_t const removed = applyDamage(agent, direct_hit_damage, now);
            if (removed > 0) {
                // Where the round flew in FROM, not where it struck the capsule -- the opposite
                // of its own flight direction.
                recordDamageDirection(
                    agent, Vec3<double>{-velocities[i].x.numerical_value_in(mm / s),
                                        -velocities[i].y.numerical_value_in(mm / s), 0.0});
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
            if (kind == weapon::ProjectileType::k_grenade && owner != agent.agent_id &&
                agent.spawn_hold_remaining_ns <= 0 * ns &&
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
                damage_out->push_back(DamageEvent{
                    owner, agent.agent_id, removed, toExactLengthPoint(positions[i]),
                    toExactSpeedVec(velocities[i]), properties[i].mass, DamageSource::k_projectile,
                    kind, firingWeapon(kind, (*projectiles)[i].weapon), flag_drop});
            }
        }
        if (kind == weapon::ProjectileType::k_ball) {
            resolveBodyCollision(&velocities[i], properties[i].mass, &agent_velocities[best_agent],
                                 agent_masses[best_agent], best_normal, properties[i].restitution);
            positions[i] = positions[i] + best_normal * best_penetration;
        } else {
            should_despawn[i] = true;
        }
    }

    for (std::size_t a = 0; a < agent_count; ++a) {
        (*agents)[a].velocity = toExactSpeedVec(agent_velocities[a]);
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
    std::vector<Aabb> boxes(count);
    for (std::size_t i = 0; i < count; ++i) {
        boxes[i] = sweptSphereAabb(prev_positions[i], positions[i], properties[i].radius);
    }
    for (auto const& [i, j] : sweptAabbOverlapPairs(boxes)) {
        if (should_despawn[i] || should_despawn[j]) continue;
        // Two small rounds pass through each other -- see isSmall. Small-vs-large
        // still deflects; large-vs-large is unchanged.
        if (isSmall((*projectiles)[i].kind) && isSmall((*projectiles)[j].kind)) continue;
        Vec3<double> normal{};
        Length penetration{};
        double hit_t = 0.0;
        if (sweptSphereSphereOverlap(prev_positions[i], positions[i], properties[i].radius,
                                     prev_positions[j], positions[j], properties[j].radius, &hit_t,
                                     &normal, &penetration)) {
            positions[i] = prev_positions[i] + (positions[i] - prev_positions[i]) * hit_t;
            positions[j] = prev_positions[j] + (positions[j] - prev_positions[j]) * hit_t;
            // A bullet (isSmall) striking an explosive projectile detonates it: both despawn at
            // the hit point (the explosion pass then spawns the blast, world_step.cpp), no
            // velocity exchange -- this is a general rule (a hand chaingun round gets it too, not
            // just the protector's rounds). Exactly one of the pair must be small; two smalls
            // never reach here (skipped above) and two explosive larges keep today's bounce.
            bool const i_small = isSmall((*projectiles)[i].kind);
            bool const j_small = isSmall((*projectiles)[j].kind);
            bool const i_explosive = hasExtension<weapon::Explosion>(
                firingWeapon((*projectiles)[i].kind, (*projectiles)[i].weapon));
            bool const j_explosive = hasExtension<weapon::Explosion>(
                firingWeapon((*projectiles)[j].kind, (*projectiles)[j].weapon));
            if ((i_small && j_explosive) || (j_small && i_explosive)) {
                should_despawn[i] = true;
                should_despawn[j] = true;
                continue;
            }
            double const combined_restitution =
                std::min(properties[i].restitution, properties[j].restitution);
            resolveBodyCollision(&velocities[i], properties[i].mass, &velocities[j],
                                 properties[j].mass, normal, combined_restitution);
            positions[i] = positions[i] + normal * (penetration * 0.5);
            positions[j] = positions[j] - normal * (penetration * 0.5);
        }
    }

    for (std::size_t i = 0; i < count; ++i) {
        (*projectiles)[i].position = toExactLengthPoint(positions[i]);
        (*projectiles)[i].velocity = toExactSpeedVec(velocities[i]);
        (*projectiles)[i].should_despawn = should_despawn[i];
    }
}

namespace {

// Shared by spawnFiredProjectile/spawnThrownProjectile: both derive the same
// capsule-center-relative `aim_direction` off `state`/`input`/`constraint`, use it to place the
// spawn position (the held box's muzzle, or the eye-frame throw origin), then re-derive the
// launch direction from THAT spawn position toward the same aim point -- `target_direction` --
// since a suit's muzzle/throw offset would otherwise send the shot flying parallel to, but never
// through, the point under the crosshair. They differ only in which WeaponFiringProperties/
// weapon::ProjectileType pair drives the launch -- the hand weapon's own lookup for the former,
// ArmThrow's for the latter (see each caller). `pellet_mix` rotates `target_direction` off a
// right/up basis into `direction` (a no-op {0,0} mix for every caller but a multi-pellet shotgun
// round) for the LAUNCH VELOCITY only -- the hand-weapon spawn position below is muzzlePoint(state,
// aim_direction), the unrotated capsule-center-relative direction, since every pellet of one shot
// leaves the same held box's same muzzle. `damage_percent` is copied onto the returned
// state as-is. `out.id` is deliberately left at its default (0): a fresh,
// never-reused id is the caller's job (runPhysicsThread/stepWorld own the one
// counter for it), not something this otherwise-pure function should mint
// itself. `is_thrown` (spawnThrownProjectile only, default false) spawns at
// `throwOrigin(state, aim_direction)` (physics/weapon_pose.hpp) -- the top-right eye-frame offset
// -- instead of the hand path's `muzzlePoint`, since the arm has no held box to leave from.
// `weapon` is the firing catalogue row (or an arm throwable for a thrown item), copied onto the
// returned state's own `weapon` field -- resolveProjectileCollisions reads
// weapon::describe(weapon).firing.flat_hit_damage off it. `grenade_spec` is copied onto the
// returned state's chassis/payload fields verbatim; meaningful only when kind == k_grenade (every
// caller of a non-grenade kind passes the default {bouncy, explosive}, which simply goes unread).
template <SuitEntityType Suit>
ProjectileState spawnProjectileFromWeapon(PlayerState const& state, PlayerInputState const& input,
                                          Suit const& suit, MovementConstraint const& constraint,
                                          WeaponFiringProperties const& firing,
                                          weapon::ProjectileType kind,
                                          ShotgunPelletMix const& pellet_mix,
                                          std::uint8_t damage_percent, weapon::WeaponType weapon,
                                          GrenadeSpec const& grenade_spec = GrenadeSpec{},
                                          bool is_thrown = false) {
    Vec3<Length> const ego_position = toLengthVec(state.position);
    Capsule const ego_volume = suit.collisionVolume();
    MilliMeterF64 const ego_height_mm = ego_volume.heightMm();
    Vec3<Length> const ego_capsule_center =
        ego_position + Vec3<Length>{0.0 * mm, 0.0 * mm, ego_height_mm * 0.5};

    // aim_target is the fixed-point world point the crosshair is on; lift it to
    // a typed length vector and take the {base = ego center -> target}
    // displacement. Direction is its normalization -- one subtraction + one
    // sqrt, no trig (see PlayerInputState::aim_target).
    Vec3<Length> const aim = toLengthVec(input.aim_target);
    Vec3<Length> const to_aim = aim - ego_capsule_center;
    Length const dir_len = magnitude(to_aim);
    // Degenerate aim (target exactly on the capsule center) falls back to the
    // session's horizontal heading: the clamped plane's direction, or the
    // input's view_yaw heading when unclamped.
    auto const fallback_direction = [&]() -> Vec3<double> {
        if (constraint.clamped()) {
            Slice const& plane = constraint.slice();
            return {plane.direction.x, plane.direction.y, plane.direction.z};
        }
        double const heading = yawFromQuantum(input.view_yaw);
        return {std::cos(heading), std::sin(heading), 0.0};
    };
    Vec3<double> const aim_direction =
        dir_len > 1e-6 * mm ? normalized(to_aim) : fallback_direction();

    // A hand weapon spawns at its held box's muzzle (physics/weapon_pose.hpp's muzzlePoint), from
    // `aim_direction` -- the capsule-center-relative direction -- so the box's own basis (and
    // therefore the muzzle's lateral offset) comes out the same regardless of the correction
    // below. A thrown item (is_thrown) is the one exception: it is thrown from the body, not a
    // held box, so it spawns at `throwOrigin(state, aim_direction)` instead -- the eye-frame
    // top-right offset, suit-scaled the same way the hand/shoulder muzzles are (weapon_pose.hpp's
    // "Eye-frame poses" section).
    Vec3<Length> const spawn_position =
        is_thrown ? throwOrigin(state, aim_direction) : muzzlePoint(state, aim_direction);

    // The launch direction must pass through the aim point from the ACTUAL spawn position, not
    // from the capsule center aim_direction is relative to -- otherwise a suit whose muzzle sits
    // off to the side of (or below/above) the eye line fires parallel to, but never through, the
    // point under the crosshair (the bug this fixes: PLAN-weapon-models-2 gave every suit its own
    // muzzle/throw offset without correcting for it here). Falls back to `aim_direction` when the
    // aim point is degenerate relative to the spawn position -- behind the muzzle along
    // `aim_direction`, or within `k_degenerate_aim_from_spawn_mm` of it -- since normalizing a
    // near-zero or backward-pointing displacement would either blow up or fire back through the
    // wielder.
    Vec3<Length> const to_aim_from_spawn = aim - spawn_position;
    Length const spawn_dist = magnitude(to_aim_from_spawn);
    Length const forward_component = dot(to_aim_from_spawn, aim_direction);
    Vec3<double> const target_direction =
        (spawn_dist > k_degenerate_aim_from_spawn_mm && forward_component > 0.0 * mm)
            ? normalized(to_aim_from_spawn)
            : aim_direction;

    // Pellet spread basis, built off the corrected `target_direction` so the spread fans out
    // around the line that actually passes through the crosshair: right = normalize(target x
    // world_up), up = right x target -- degenerates for a near-vertical target (world_up parallel
    // to it), where a fixed world x/y pair stands in instead. A {0,0} mix (every non-shotgun
    // caller) leaves `direction` bit-identical to `target_direction`.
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
        Vec3<Speed>{state.velocity} + direction * (firing.launch_speed_mm_per_second * mm / s);

    ProjectileState out;
    out.spawn_timestamp = state.timestamp;
    out.position = toExactLengthPoint(spawn_position);
    out.prev_position = out.position;
    out.velocity = toExactSpeedVec(launch_velocity);
    out.kind = kind;
    out.damage_percent = damage_percent;
    out.weapon = weapon;
    out.chassis = grenade_spec.chassis;
    out.payload = grenade_spec.payload;
    return out;
}

// The GrenadeSpec a fired (not thrown) weapon's own round spawns as, per the Design: the
// thumper's round is always {impact, kinetic}; every grenade launcher row's round is always
// {bouncy, kinetic} -- neither is ever configured by the loadout screen (only the arm's own
// grenade, PlayerState::grenade, is). PLAN-night1-launcher-kinetic: every fired grenade round
// became kinetic (half damage/double rate of fire in the table, a capped push, no forced flag
// drop -- see the weapon's weapon::Explosion::push and the flag-drop gate below); explosive
// grenades are thrown-only now (the arm's own throw). Returns {bouncy, kinetic} for a non-grenade
// kind too (unread by the caller -- payload/chassis only matter when
// weapon::projectile(spec.type) == k_grenade, which is true only for the
// thumper/grenade-launcher rows this function actually serves).
GrenadeSpec grenadeSpecForFiredWeapon(weapon::WeaponType weapon_type) {
    if (weapon_type == weapon::WeaponType::k_thumper) {
        return {weapon::ImpactBehavior::k_impact, weapon::PayloadType::k_impulse};
    }
    return {weapon::ImpactBehavior::k_bouncy, weapon::PayloadType::k_impulse};
}

}  // namespace

template <SuitEntityType Suit>
ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     Suit const& suit, MovementConstraint const& constraint,
                                     std::size_t pellet_index) {
    weapon::WeaponType const weapon_type = currentWeapon(state);
    weapon::WeaponDescription const& spec = weapon::describe(weapon_type);
    ShotgunPelletMix const mix = pellet_index < k_shotgun_pattern.size()
                                     ? k_shotgun_pattern[pellet_index]
                                     : ShotgunPelletMix{};
    return spawnProjectileFromWeapon(state, input, suit, constraint,
                                     firingPropertiesForWeapon(weapon_type),
                                     weapon::projectile(spec.type), mix, damagePercent(spec.type),
                                     weapon_type, grenadeSpecForFiredWeapon(weapon_type));
}

template <SuitEntityType Suit>
ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      Suit const& suit, MovementConstraint const& constraint) {
    weapon::WeaponType const arm_weapon = armThrowWeapon(state.grenade);
    weapon::WeaponDescription const& arm_spec = weapon::describe(arm_weapon);
    WeaponFiringProperties const firing{arm_spec.cooldown, launchSpeedMmPerSecond(arm_spec.type)};
    weapon::ProjectileType const kind = projectileKindFor(state.arm_item);
    // The arm weapon's own damage_percent -- already halved for an impulse payload
    // (unbound/common/weapon/weapons.hpp), so both the direct-hit and, later, the splash damage
    // read the halved value.
    std::uint8_t const damage_percent = damagePercent(arm_spec.type);
    return spawnProjectileFromWeapon(state, input, suit, constraint, firing, kind,
                                     ShotgunPelletMix{}, damage_percent, arm_weapon, state.grenade,
                                     /*is_thrown=*/true);
}

template ProjectileState spawnFiredProjectile<LightSuit>(PlayerState const&,
                                                         PlayerInputState const&, LightSuit const&,
                                                         MovementConstraint const&, std::size_t);
template ProjectileState spawnFiredProjectile<MediumSuit>(PlayerState const&,
                                                          PlayerInputState const&,
                                                          MediumSuit const&,
                                                          MovementConstraint const&, std::size_t);
template ProjectileState spawnFiredProjectile<HeavySuit>(PlayerState const&,
                                                         PlayerInputState const&, HeavySuit const&,
                                                         MovementConstraint const&, std::size_t);
template ProjectileState spawnThrownProjectile<LightSuit>(PlayerState const&,
                                                          PlayerInputState const&, LightSuit const&,
                                                          MovementConstraint const&);
template ProjectileState spawnThrownProjectile<MediumSuit>(PlayerState const&,
                                                           PlayerInputState const&,
                                                           MediumSuit const&,
                                                           MovementConstraint const&);
template ProjectileState spawnThrownProjectile<HeavySuit>(PlayerState const&,
                                                          PlayerInputState const&, HeavySuit const&,
                                                          MovementConstraint const&);

}  // namespace unbound
