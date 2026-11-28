#include "src/unbound/physics/deployable_step.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/world/floor_under.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/structure_section.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactPointMm(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

// The highest floor below `z_mm` in the vertical line through (`x_mm`, `y_mm`): the terrain and
// region floor `floorUnder` finds, or the top of a structure whose whole span at that line lies at
// or below `z_mm`. Nullopt when neither exists.
std::optional<double> floorBelowMm(GameMap const& map, double x_mm, double y_mm, double z_mm) {
    std::optional<double> best;
    std::optional<IntervalBound> const floor = floorUnder(map, x_mm * mm, y_mm * mm, z_mm * mm);
    if (floor.has_value()) best = floor->height_mm.numerical_value_in(mm);
    for (StructurePrimitive const& s : map.structures) {
        std::optional<ColumnSpan> const span = structureColumnSpan(s, x_mm, y_mm);
        if (!span.has_value() || span->bottom_mm > z_mm || span->top_mm > z_mm) continue;
        if (!best.has_value() || span->top_mm > *best) best = span->top_mm;
    }
    return best;
}

// The distance from `point` to the capsule axis segment `bottom` -> `top` -- the same clamped-
// projection `sphereCapsuleOverlap` (collision.cpp) computes internally to find its own closest
// point on the axis, duplicated here since that function only reports overlap/penetration, never
// a bare distance.
Length distanceToCapsuleAxis(Vec3<Length> const& point, Vec3<Length> const& bottom,
                             Vec3<Length> const& top) {
    Vec3<Length> const axis = top - bottom;
    auto const axis_len_sq = dot(axis, axis);
    double t = axis_len_sq > 1e-9 * (mm * mm)
                   ? (dot(point - bottom, axis) / axis_len_sq).numerical_value_in(mp_units::one)
                   : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    Vec3<Length> const closest = bottom + axis * t;
    return magnitude(point - closest);
}

/// \brief The signed shortest angular distance from `from_rad` to `to_rad`, in (-pi, pi] -- the
///   turn `turnYawLimited` needs to know which way (and how far) is the short way around.
/// \todo ISSUE 26-09-07-11 armPose/updateTrails comment blocks and missing brief on angle helpers
double wrappedAngleDelta(double from_rad, double to_rad) {
    double const two_pi = 2.0 * std::numbers::pi_v<double>;
    double delta = std::fmod(to_rad - from_rad, two_pi);
    if (delta > std::numbers::pi_v<double>) delta -= two_pi;
    if (delta < -std::numbers::pi_v<double>) delta += two_pi;
    return delta;
}

/// \brief The projectile a protector's own round becomes, fired from `center` toward the unit
///   direction `dir`.
/// \detail Shared by `stepProtector`'s live-target branch and its burst-fire-at-the-last-
///   hittable-point branch, which build the identical round from two different `dir`/
///   `turret.live.rounds_fired` sources; `spec` is the `weapon::Protector::gun` catalogue row the
///   round's own launch speed/damage read from. Pure.
ProjectileState protectorRound(DeployableState const& turret, Vec3<double> const& center,
                               Vec3<double> const& dir, weapon::WeaponDescription const& spec,
                               TickPoint now) {
    double const muzzle_mm =
        toMillimetersF64(extension<weapon::Protector>(weapon::WeaponType::k_protector)->muzzle);
    ProjectileState fired;
    fired.spawn.id = deployableProjectileId(turret.spawn.id, turret.live.rounds_fired);
    fired.spawn.owner = turret.spawn.owner;
    fired.spawn.owner_team = turret.spawn.team_id;
    fired.spawn.spawn_timestamp = now;
    fired.live.position = toExactPointMm(center.x + dir.x * muzzle_mm, center.y + dir.y * muzzle_mm,
                                         center.z + dir.z * muzzle_mm);
    fired.live.prev_position = fired.live.position;
    Vec3<double> const velocity_mm_s = dir * launchSpeedMmPerSecond(spec.type);
    fired.live.velocity =
        Vec3<ExactSpeed>{static_cast<Millimeters>(std::llround(velocity_mm_s.x)) * (mm / s),
                         static_cast<Millimeters>(std::llround(velocity_mm_s.y)) * (mm / s),
                         static_cast<Millimeters>(std::llround(velocity_mm_s.z)) * (mm / s)};
    fired.spawn.weapon = spec.type;
    return fired;
}

}  // namespace

std::vector<StructurePrimitive> deployableSolids(std::vector<DeployableState> const& deployables) {
    std::vector<StructurePrimitive> solids;
    solids.reserve(deployables.size());
    for (DeployableState const& deployable : deployables) {
        solids.push_back(deployableSolid(deployable));
    }
    return solids;
}

std::vector<StructurePrimitive> worldSolids(GameMap const& map,
                                            std::vector<DeployableState> const& deployables) {
    std::vector<StructurePrimitive> solids;
    solids.reserve(map.structures.size() + deployables.size());
    solids.insert(solids.end(), map.structures.begin(), map.structures.end());
    std::vector<StructurePrimitive> const extras = deployableSolids(deployables);
    solids.insert(solids.end(), extras.begin(), extras.end());
    return solids;
}

std::int32_t applyDeployableDamage(DeployableState& deployable, std::int32_t damage,
                                   TickPoint now) {
    if (damage <= 0) return 0;
    std::int32_t const shield_absorbed = std::min(deployable.live.shield, damage);
    deployable.live.shield -= shield_absorbed;
    std::int32_t const overflow = damage - shield_absorbed;
    std::int32_t const hitpoints_before = deployable.live.hitpoints;
    deployable.live.hitpoints = std::max(0, deployable.live.hitpoints - overflow);
    deployable.live.last_damage = now;
    return shield_absorbed + (hitpoints_before - deployable.live.hitpoints);
}

DeployableState stepDeployableShield(DeployableState const& deployable, TickPoint now) {
    if (deployable.spawn.shield_max == 0) return deployable;

    double seconds_since_gate_opened;
    if (deployable.live.last_damage.has_value()) {
        NanosecondI64 const time_since_damage = now - *deployable.live.last_damage;
        if (time_since_damage < k_shield_regen_delay) return deployable;
        seconds_since_gate_opened =
            mp_units::value_cast<double>(time_since_damage - k_shield_regen_delay)
                .numerical_value_in(s);
    } else {
        // Never damaged: the gate has been open since tick 0, so the ramp grows with `now`
        // itself. Pinning this at a constant (e.g. treating "never damaged" as "damaged exactly
        // k_shield_regen_delay ago, forever") freezes seconds_since_gate_opened at 0 on every
        // call -- shieldRegenRateHpPerSecond(0) is a small but nonzero rate whose one-tick delta
        // truncates to 0 under the int32 narrowing below, so the shield would never leave 0.
        seconds_since_gate_opened =
            mp_units::value_cast<double>(now - tickFromNanos(0)).numerical_value_in(s);
    }

    double new_shield_hp = static_cast<double>(deployable.live.shield) +
                           shieldRegenRateHpPerSecond(seconds_since_gate_opened) *
                               k_physics_tick.numerical_value_in(s);
    new_shield_hp =
        std::clamp(new_shield_hp, 0.0, static_cast<double>(deployable.spawn.shield_max));

    DeployableState out = deployable;
    out.live.shield = static_cast<std::int32_t>(new_shield_hp);
    return out;
}

Vec3Point<ExactLength> deployPlacement(PlayerState const& placer, Vec3Point<ExactLength> aim_target,
                                       std::uint16_t view_yaw, GameMap const& map,
                                       DeployableKind kind) {
    double const feet_x = static_cast<double>(toMillimeters(placer.live.body.position.x));
    double const feet_y = static_cast<double>(toMillimeters(placer.live.body.position.y));
    double const feet_z = static_cast<double>(toMillimeters(placer.live.body.position.z));
    // The capsule centre's x/y equal the feet's (only z is offset by half the suit height), so
    // the horizontal aim below needs no z term at all -- only the ground probe (which starts
    // from the feet, not the capsule centre) reads feet_z directly.
    double const aim_x = static_cast<double>(toMillimeters(aim_target.x)) - feet_x;
    double const aim_y = static_cast<double>(toMillimeters(aim_target.y)) - feet_y;
    double const horizontal_len = std::sqrt(aim_x * aim_x + aim_y * aim_y);

    double dir_x;
    double dir_y;
    if (horizontal_len < 1.0) {
        double const heading = yawFromQuantum(view_yaw);
        dir_x = std::cos(heading);
        dir_y = std::sin(heading);
    } else {
        dir_x = aim_x / horizontal_len;
        dir_y = aim_y / horizontal_len;
    }

    Vec3<ExactLength> const half_extents = deployableHalfExtents(kind);
    double const reach_min = toMillimetersF64(suit::describe(placer.spawn.suit_type).radius) +
                             static_cast<double>(toMillimeters(half_extents.x)) +
                             toMillimetersF64(k_deploy_clearance_mm);
    double const reach =
        std::clamp(horizontal_len, reach_min, toMillimetersF64(k_deploy_reach_max_mm));

    double const spot_x = feet_x + dir_x * reach;
    double const spot_y = feet_y + dir_y * reach;

    Vec3<double> const probe_start{spot_x, spot_y, feet_z + toMillimetersF64(k_deploy_probe_up_mm)};
    Vec3<double> const probe_dir{0.0, 0.0, -1.0};
    ClearanceHit const hit =
        clearanceAlong(map, probe_start, probe_dir, toMillimetersF64(k_deploy_probe_range_mm),
                       toMillimetersF64(k_deploy_probe_step_mm), 0.0);
    double ground_z = feet_z;
    if (!hit.hit) {
        ground_z = floorBelowMm(map, spot_x, spot_y, probe_start.z).value_or(feet_z);
    } else if (hit.distance_mm > 0.0) {
        ground_z = probe_start.z - hit.distance_mm;
    }

    double const half_height_mm = static_cast<double>(toMillimeters(half_extents.z));
    return toExactPointMm(spot_x, spot_y, ground_z + half_height_mm);
}

DeployableState placedDeployable(DeployableKind kind, PlayerState const& placer, std::uint16_t yaw,
                                 Vec3Point<ExactLength> center, std::uint64_t id) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.owner = placer.spawn.agent_id;
    d.spawn.team_id = kind == DeployableKind::k_mine ? 0 : placer.spawn.team_id;
    d.spawn.center = center;
    d.spawn.half_extents = deployableHalfExtents(kind);
    d.spawn.yaw = yaw;
    d.spawn.kind = kind;
    d.live.aim_yaw = yaw;
    d.live.aim_pitch = 0;
    d.live.aim_yaw_rate = 0;

    switch (kind) {
        case DeployableKind::k_mine: {
            d.live.hitpoints = k_mine_hitpoints;
            d.spawn.hitpoints_max = k_mine_hitpoints;
            d.live.shield = 0;
            d.spawn.shield_max = 0;
            d.spawn.payload = weapon::payload(placer.spawn.arm_weapon);
            // already halved for an impulse payload (unbound/common/weapon/weapons.hpp)
            d.live.mine_arm_remaining_ns = k_mine_arm_delay_ns;
            d.live.mine_armed = false;
            break;
        }
        case DeployableKind::k_protector_turret: {
            d.live.hitpoints =
                extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
            d.spawn.hitpoints_max =
                extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
            d.live.shield = extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield;
            d.spawn.shield_max =
                extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield;
            break;
        }
        case DeployableKind::k_marker_turret: {
            weapon::Marker const& marker = *extension<weapon::Marker>(weapon::WeaponType::k_marker);
            d.live.hitpoints = marker.hitpoints;
            d.spawn.hitpoints_max = marker.hitpoints;
            d.live.shield = marker.shield;
            d.spawn.shield_max = marker.shield;
            d.live.marked_agent = std::nullopt;
            d.live.tracked_agent = std::nullopt;
            break;
        }
        case DeployableKind::k_box:
            break;
    }
    return d;
}

DeployableState mineFromProjectile(ProjectileState const& projectile, std::uint64_t id) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.owner = projectile.spawn.owner;
    d.spawn.team_id = 0;
    d.spawn.center = projectile.live.position;
    d.spawn.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    d.spawn.yaw = 0;
    d.spawn.kind = DeployableKind::k_mine;
    d.live.hitpoints = k_mine_hitpoints;
    d.spawn.hitpoints_max = k_mine_hitpoints;
    d.live.shield = 0;
    d.spawn.shield_max = 0;
    d.spawn.payload = projectilePayload(projectile);
    d.live.mine_arm_remaining_ns = k_mine_arm_delay_ns;
    d.live.mine_armed = false;
    d.spawn.mine_hovers = contactRule(projectile, projectile.spawn.spawn_timestamp).hovers;
    return d;
}

std::int32_t mineSurfaceDistanceMm(Vec3Point<ExactLength> const& mine_center,
                                   PlayerState const& agent) {
    Capsule const volume = suitCapsule(agent.spawn.suit_type);
    Vec3<Length> const feet = toLengthVec(agent.live.body.position);
    Vec3<Length> const center = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
    Vec3<Length> bottom;
    Vec3<Length> top;
    capsuleAxisEndpoints(center, volume, bottom, top);
    Length const axis_dist = distanceToCapsuleAxis(toLengthVec(mine_center), bottom, top);
    double const surface_mm =
        std::max(0.0, axis_dist.numerical_value_in(mm) -
                          toMillimetersF64(suit::describe(agent.spawn.suit_type).radius));
    return static_cast<std::int32_t>(std::llround(surface_mm));
}

MineTick stepMine(DeployableState const& mine, std::vector<PlayerState> const& agents,
                  TickPoint now, NanosecondI64 dt) {
    DeployableState next = mine;

    if (!mine.live.mine_armed) {
        next.live.mine_arm_remaining_ns =
            std::max<NanosecondI64>(0 * ns, mine.live.mine_arm_remaining_ns - dt);
        next.live.mine_alert = false;
        next.live.mine_nearest_mm = 0;
        if (next.live.mine_arm_remaining_ns <= 0 * ns) {
            next.live.mine_armed = true;
            next.live.mine_armed_at = now;
        }
        return {next, false};
    }

    std::int32_t nearest_mm = 0;
    bool contact = false;
    bool have_agent = false;
    for (PlayerState const& agent : agents) {
        if (agent.live.vitals.armor <= 0 || agent.live.vitals.spawn_hold_remaining_ns > 0 * ns)
            continue;
        std::int32_t const surface_mm = mineSurfaceDistanceMm(mine.spawn.center, agent);
        if (!have_agent || surface_mm < nearest_mm) {
            have_agent = true;
            nearest_mm = surface_mm;
        }
        // Evaluated per agent, independent of which agent ends up nearest overall: a closer
        // agent that isn't touching (its own, smaller, suit radius) must never mask a farther
        // agent that IS touching (its own, larger, suit radius) -- "an armed mine detonates on
        // contact" is a per-agent test, not a function of the single tracked nearest distance.
        // Mathematically identical to an axis-distance <= suitRadius + k_mine_radius_mm test,
        // since mineSurfaceDistanceMm only subtracts that same suit radius before clamping at 0.
        if (static_cast<double>(surface_mm) <= toMillimetersF64(k_mine_radius_mm)) contact = true;
    }

    if (!have_agent) {
        next.live.mine_alert = false;
        next.live.mine_nearest_mm = 0;
        return {next, false};
    }

    if (contact) {
        next.live.mine_nearest_mm = nearest_mm;
        return {next, true};
    }
    if (mine.live.mine_alert && nearest_mm > mine.live.mine_nearest_mm) {
        next.live.mine_nearest_mm = nearest_mm;
        return {next, true};
    }

    double const blast_radius_mm =
        toMillimetersF64(yieldPropertiesForWeapon(weapon::k_default_arm_throw).explosion_radius_mm);
    double const capture_radius_mm = blast_radius_mm * k_mine_arm_fraction_percent / 100.0;
    bool const alert = static_cast<double>(nearest_mm) <= capture_radius_mm;
    next.live.mine_alert = alert;
    next.live.mine_nearest_mm = alert ? nearest_mm : 0;
    return {next, false};
}

Vec3<double> protectorAimDirection(Vec3<double> const& origin, Vec3<double> const& target_pos,
                                   Vec3<double> const& target_vel, double round_speed) {
    Vec3<double> const r = target_pos - origin;
    Vec3<double> const& v = target_vel;
    double const a = dot(v, v) - round_speed * round_speed;
    double const b = 2.0 * dot(r, v);
    double const c = dot(r, r);

    double t = 0.0;
    if (std::abs(a) < 1e-9) {
        if (std::abs(b) > 1e-9) {
            double const candidate = -c / b;
            t = candidate > 0.0 ? candidate : 0.0;
        }
    } else {
        double const discriminant = b * b - 4.0 * a * c;
        if (discriminant >= 0.0) {
            double const sqrt_disc = std::sqrt(discriminant);
            double const t1 = (-b - sqrt_disc) / (2.0 * a);
            double const t2 = (-b + sqrt_disc) / (2.0 * a);
            double best = -1.0;
            if (t1 > 0.0) best = t1;
            if (t2 > 0.0 && (best < 0.0 || t2 < best)) best = t2;
            t = best > 0.0 ? best : 0.0;
        }
    }

    Vec3<double> const aim_at = r + v * t;
    double const len = std::sqrt(dot(aim_at, aim_at));
    if (len < 1e-9) return {1.0, 0.0, 0.0};
    return aim_at * (1.0 / len);
}

ProtectorTick stepProtector(DeployableState const& turret,
                            std::vector<ProjectileState> const& projectiles, TickPoint now,
                            NanosecondI64 dt) {
    DeployableState next = turret;
    next.live.fire_cooldown_remaining_ns =
        std::max<NanosecondI64>(0 * ns, turret.live.fire_cooldown_remaining_ns - dt);

    Vec3<double> const center{static_cast<double>(toMillimeters(turret.spawn.center.x)),
                              static_cast<double>(toMillimeters(turret.spawn.center.y)),
                              static_cast<double>(toMillimeters(turret.spawn.center.z))};
    double const track_radius_mm = toMillimetersF64(
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->track_radius);
    double const track_radius_sq = track_radius_mm * track_radius_mm;

    std::size_t best_index = projectiles.size();
    double best_dist_sq = 0.0;
    for (std::size_t i = 0; i < projectiles.size(); ++i) {
        ProjectileState const& p = projectiles[i];
        if (isSmall(projectileBody(p))) continue;
        if (projectileBody(p) == weapon::ProjectileType::k_shockwave) continue;
        if (projectileBehavior(p) == weapon::ImpactBehavior::k_landing) continue;
        if (p.live.should_despawn) continue;
        if (p.live.motion != ProjectileMotion::k_free) continue;
        if (!hostileToDeployable(p, turret)) continue;

        Vec3<double> const p_pos{static_cast<double>(toMillimeters(p.live.position.x)),
                                 static_cast<double>(toMillimeters(p.live.position.y)),
                                 static_cast<double>(toMillimeters(p.live.position.z))};
        Vec3<double> const delta = p_pos - center;
        double const dist_sq = dot(delta, delta);
        if (dist_sq > track_radius_sq) continue;

        if (best_index == projectiles.size() || dist_sq < best_dist_sq) {
            best_index = i;
            best_dist_sq = dist_sq;
        }
    }

    std::optional<ProjectileState> round;
    weapon::WeaponDescription const& spec =
        weapon::describe(extension<weapon::Protector>(weapon::WeaponType::k_protector)->gun);
    if (best_index != projectiles.size()) {
        ProjectileState const& target = projectiles[best_index];
        Vec3<double> const target_pos{static_cast<double>(toMillimeters(target.live.position.x)),
                                      static_cast<double>(toMillimeters(target.live.position.y)),
                                      static_cast<double>(toMillimeters(target.live.position.z))};
        Vec3<double> const target_vel{
            static_cast<double>(target.live.velocity.x.numerical_value_in(mm / s)),
            static_cast<double>(target.live.velocity.y.numerical_value_in(mm / s)),
            static_cast<double>(target.live.velocity.z.numerical_value_in(mm / s))};
        Vec3<double> const dir = protectorAimDirection(center, target_pos, target_vel,
                                                       launchSpeedMmPerSecond(spec.type));

        double const desired_yaw = std::atan2(dir.y, dir.x);
        YawStep const turn = turnYawLimited(
            turret.live.aim_yaw, turret.live.aim_yaw_rate, yawToQuantum(desired_yaw),
            extension<weapon::Protector>(weapon::WeaponType::k_protector)->turn_rate_max_rad_per_s,
            extension<weapon::Protector>(weapon::WeaponType::k_protector)
                ->turn_accel_max_rad_per_s2,
            dt);
        next.live.aim_yaw = turn.yaw;
        next.live.aim_yaw_rate = turn.yaw_rate;
        next.live.aim_pitch = pitchToQuantum(std::asin(std::clamp(dir.z, -1.0, 1.0)));
        next.live.burst_remaining = extension<weapon::Protector>(weapon::WeaponType::k_protector)
                                        ->burst_shots_after_target_lost;

        bool const aimed_at_target =
            std::abs(wrappedAngleDelta(yawFromQuantum(turn.yaw), desired_yaw)) <=
            extension<weapon::Protector>(weapon::WeaponType::k_protector)->fire_cone_rad;
        if (aimed_at_target && next.live.fire_cooldown_remaining_ns <= 0 * ns) {
            round = protectorRound(turret, center, dir, spec, now);
            next.live.rounds_fired = turret.live.rounds_fired + 1;
            next.live.fire_cooldown_remaining_ns = spec.cooldown;
        }
    } else if (turret.live.burst_remaining > 0 && next.live.fire_cooldown_remaining_ns <= 0 * ns) {
        double const yaw_rad = yawFromQuantum(turret.live.aim_yaw);
        double const pitch_rad = pitchFromQuantum(turret.live.aim_pitch);
        Vec3<double> const dir{std::cos(pitch_rad) * std::cos(yaw_rad),
                               std::cos(pitch_rad) * std::sin(yaw_rad), std::sin(pitch_rad)};
        round = protectorRound(turret, center, dir, spec, now);
        next.live.rounds_fired = turret.live.rounds_fired + 1;
        next.live.fire_cooldown_remaining_ns = spec.cooldown;
        next.live.burst_remaining = static_cast<std::uint8_t>(turret.live.burst_remaining - 1);
    }

    return {next, round};
}

bool placementBlocked(DeployableKind kind, Vec3Point<ExactLength> center,
                      std::vector<DeployableState> const& deployables,
                      std::optional<std::uint64_t> replaced_owner) {
    Vec3<ExactLength> const h = deployableHalfExtents(kind);
    double const own_radius_mm = std::hypot(toMillimetersF64(h.x), toMillimetersF64(h.y));
    return std::ranges::any_of(deployables, [&](DeployableState const& d) {
        if (d.live.hitpoints <= 0) return false;
        if (replaced_owner.has_value() && d.spawn.kind == DeployableKind::k_protector_turret &&
            d.spawn.owner == *replaced_owner) {
            return false;
        }
        double const dx_mm = toMillimetersF64(center.x - d.spawn.center.x);
        double const dy_mm = toMillimetersF64(center.y - d.spawn.center.y);
        double const reach_mm =
            own_radius_mm + std::hypot(toMillimetersF64(d.spawn.half_extents.x),
                                       toMillimetersF64(d.spawn.half_extents.y));
        bool const overlaps_in_plan = std::hypot(dx_mm, dy_mm) < reach_mm;
        bool const overlaps_in_height = std::abs(toMillimeters(center.z - d.spawn.center.z)) <
                                        toMillimeters(h.z) + toMillimeters(d.spawn.half_extents.z);
        return overlaps_in_plan && overlaps_in_height;
    });
}

YawStep turnYawLimited(std::uint16_t yaw, std::int32_t yaw_rate,
                       std::optional<std::uint16_t> target_yaw, double rate_max, double accel_max,
                       NanosecondI64 dt) {
    double const current_yaw_rad = yawFromQuantum(yaw);
    double const current_rate = radiansFromAngleUnitsPerSecond(yaw_rate);
    double const dt_s = static_cast<double>(toNanos(dt)) / 1e9;
    double const max_rate_delta = accel_max * dt_s;
    double desired_rate = 0.0;
    if (target_yaw.has_value()) {
        double const error = wrappedAngleDelta(current_yaw_rad, yawFromQuantum(*target_yaw));
        bool const lands =
            std::abs(current_rate) <= max_rate_delta && std::abs(error) <= max_rate_delta * dt_s;
        if (lands) return YawStep{*target_yaw, 0};
        double const target_rate = error > 0.0 ? rate_max : (error < 0.0 ? -rate_max : 0.0);
        bool const moving_toward_target =
            (current_rate > 0.0 && error > 0.0) || (current_rate < 0.0 && error < 0.0);
        double const braking_distance = (current_rate * current_rate) / (2.0 * accel_max);
        double const error_next_toward_target =
            (error - current_rate * dt_s) * (error > 0.0 ? 1.0 : -1.0);
        desired_rate = (moving_toward_target && error_next_toward_target <= braking_distance)
                           ? 0.0
                           : target_rate;
    }
    double const rate_delta =
        std::clamp(desired_rate - current_rate, -max_rate_delta, max_rate_delta);
    double const new_rate = std::clamp(current_rate + rate_delta, -rate_max, rate_max);
    double const new_yaw = current_yaw_rad + new_rate * dt_s;
    return YawStep{
        yawToQuantum(new_yaw),
        static_cast<std::int32_t>(std::llround(angleUnitsPerSecondFromRadians(new_rate)))};
}

DeployableState stepMarker(DeployableState const& turret, std::vector<PlayerState> const& agents,
                           GameMap const& map, NanosecondI64 dt) {
    weapon::Marker const& marker = *extension<weapon::Marker>(weapon::WeaponType::k_marker);
    double const range_mm = toMillimetersF64(marker.range);
    Vec3<Length> const emitter = markerEmitterPoint(turret);
    auto const cast = [&](Vec3<double> const& dir) {
        return castLaserRay(agents, map, std::nullopt, emitter, dir, range_mm,
                            k_marker_laser_solid_step_mm);
    };

    std::optional<std::size_t> best;
    double best_distance_mm = 0.0;
    Vec3<double> best_offset_mm{};
    for (std::size_t i = 0; i < agents.size(); ++i) {
        PlayerState const& agent = agents[i];
        if (agent.live.vitals.armor <= 0 || agent.live.vitals.spawn_hold_remaining_ns > 0 * ns)
            continue;
        if (!hostileToDeployable(agent, turret)) continue;
        Vec3<Length> const centre =
            toLengthVec(agent.live.body.position) +
            Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(agent.spawn.suit_type).height * 0.5};
        Vec3<Length> const offset = centre - emitter;
        Vec3<double> const offset_mm{offset.x.numerical_value_in(mm),
                                     offset.y.numerical_value_in(mm),
                                     offset.z.numerical_value_in(mm)};
        double const distance_mm = std::sqrt(dot(offset_mm, offset_mm));
        if (distance_mm <= 0.0 || distance_mm > range_mm) continue;
        bool const nearer = !best.has_value() || distance_mm < best_distance_mm ||
                            (distance_mm == best_distance_mm &&
                             agent.spawn.agent_id < agents[*best].spawn.agent_id);
        if (!nearer) continue;
        if (cast(offset_mm * (1.0 / distance_mm)).agent_id != agent.spawn.agent_id) continue;
        best = i;
        best_distance_mm = distance_mm;
        best_offset_mm = offset_mm;
    }

    DeployableState next = turret;
    std::optional<std::uint16_t> target_yaw;
    next.live.tracked_agent = std::nullopt;
    if (best.has_value()) {
        next.live.tracked_agent = agents[*best].spawn.agent_id;
        target_yaw = yawToQuantum(std::atan2(best_offset_mm.y, best_offset_mm.x));
        next.live.aim_pitch =
            pitchToQuantum(std::asin(std::clamp(best_offset_mm.z / best_distance_mm, -1.0, 1.0)));
    }
    YawStep const turn =
        turnYawLimited(turret.live.aim_yaw, turret.live.aim_yaw_rate, target_yaw,
                       marker.turn_rate_max_rad_per_s, marker.turn_accel_max_rad_per_s2, dt);
    next.live.aim_yaw = turn.yaw;
    next.live.aim_yaw_rate = turn.yaw_rate;

    next.live.marked_agent = std::nullopt;
    std::optional<std::uint64_t> const beam_agent = cast(markerAimDirection(next)).agent_id;
    if (beam_agent.has_value()) {
        for (PlayerState const& agent : agents) {
            if (agent.spawn.agent_id == *beam_agent && agent.live.vitals.armor > 0 &&
                agent.live.vitals.spawn_hold_remaining_ns <= 0 * ns &&
                hostileToDeployable(agent, turret)) {
                next.live.marked_agent = beam_agent;
                break;
            }
        }
    }
    return next;
}

}  // namespace unbound
