/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/ballistic_aim.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"

namespace unbound {
namespace {

/// \brief `v` in raw mm.
Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief `v` in raw mm/s.
Vec3<double> toMmPerSecond(Vec3<Speed> const& v) {
    return {v.x.numerical_value_in(mm / s), v.y.numerical_value_in(mm / s),
            v.z.numerical_value_in(mm / s)};
}

/// \brief `p_mm` (raw mm) rounded to whole mm per axis.
Vec3Point<ExactLength> roundedPoint(Vec3<double> const& p_mm) {
    return Vec3Point<ExactLength>{std::llround(p_mm.x) * mm, std::llround(p_mm.y) * mm,
                                  std::llround(p_mm.z) * mm};
}

/// \brief The horizontal distance between `a` and `b`, mm.
double horizontalDistanceMm(Vec3<Length> const& a, Vec3<Length> const& b) {
    Vec3<double> const d = toMm(b - a);
    return std::hypot(d.x, d.y);
}

/// \brief Scan candidate `i`'s elevation in radians: `-k_ballistic_scan_limit_deg + i *
///   k_ballistic_scan_step_deg` degrees.
double scanElevationRad(int i) {
    int const degrees = -k_ballistic_scan_limit_deg + i * k_ballistic_scan_step_deg;
    return static_cast<double>(degrees) * std::numbers::pi / 180.0;
}

/// \brief Whether `flight` reaches the target at or above it.
bool above(BallisticFlight const& flight) {
    return flight.reaches && flight.height_error_mm >= 0.0;
}

/// \brief `origin + direction * |target - origin|` rounded to whole mm per axis: the aim point a
///   shot from `origin` along `direction` is launched toward.
Vec3Point<ExactLength> aimPointAlong(Vec3<Length> const& origin, Vec3<double> const& direction,
                                     Vec3<Length> const& target) {
    Vec3<Length> const point = origin + direction * magnitude(target - origin);
    return roundedPoint(toMm(point));
}

}  // namespace

BallisticFlight ballisticFlight(Vec3<Length> const& origin, Vec3<Length> const& target,
                                Vec3<Speed> const& shooter_velocity, Speed launch_speed,
                                weapon::ProjectileType body, double elevation_rad, int max_ticks) {
    weapon::ProjectileDescription const& physics = weapon::describe(body);
    double const drag_per_mm = physics.air_drag.numerical_value_in(mp_units::one / mm);
    double const gravity_mm_s2 =
        physics.affected_by_gravity ? k_gravity.numerical_value_in(mm / (s * s)) : 0.0;
    double const tick_s = k_physics_tick.numerical_value_in(s);

    Vec3<double> const origin_mm = toMm(origin);
    Vec3<double> const target_mm = toMm(target);
    double const dx = target_mm.x - origin_mm.x;
    double const dy = target_mm.y - origin_mm.y;
    double const distance = std::hypot(dx, dy);
    double const ax = dx / distance;
    double const ay = dy / distance;

    double const cos_e = std::cos(elevation_rad);
    double const sin_e = std::sin(elevation_rad);
    double const speed_mm_s = launch_speed.numerical_value_in(mm / s);
    Vec3<double> v =
        toMmPerSecond(shooter_velocity) + Vec3<double>{ax * cos_e, ay * cos_e, sin_e} * speed_mm_s;
    Vec3<double> p = origin_mm;

    auto const distance_to_target = [&](double along, double height) {
        return std::hypot(along - distance, height - target_mm.z);
    };

    BallisticFlight flight;
    flight.closest_mm = distance_to_target(0.0, origin_mm.z);
    double prev_along = 0.0;
    double prev_z = origin_mm.z;
    for (int tick = 0; tick < max_ticks; ++tick) {
        double const speed = std::sqrt(dot(v, v));
        Vec3<double> const accel =
            v * (-drag_per_mm * speed) + Vec3<double>{0.0, 0.0, -gravity_mm_s2};
        v = v + accel * tick_s;
        p = p + v * tick_s;
        double const along = (p.x - origin_mm.x) * ax + (p.y - origin_mm.y) * ay;
        double const z = p.z;
        flight.closest_mm = std::min(flight.closest_mm, distance_to_target(along, z));
        if (along >= distance) {
            double const fraction = (distance - prev_along) / (along - prev_along);
            double const level_z = prev_z + (z - prev_z) * fraction;
            flight.reaches = true;
            flight.height_error_mm = level_z - target_mm.z;
            flight.closest_mm = std::min(flight.closest_mm, std::abs(flight.height_error_mm));
            return flight;
        }
        if (v.z < 0.0 && z < target_mm.z - distance) return flight;
        prev_along = along;
        prev_z = z;
    }
    return flight;
}

Vec3<double> ballisticLaunchDirection(Vec3<Length> const& origin, Vec3<Length> const& target,
                                      Vec3<Speed> const& shooter_velocity, Speed launch_speed,
                                      weapon::ProjectileType body, int max_ticks) {
    auto const fly = [&](double elevation_rad) {
        return ballisticFlight(origin, target, shooter_velocity, launch_speed, body, elevation_rad,
                               max_ticks);
    };
    int const candidate_count = 2 * k_ballistic_scan_limit_deg / k_ballistic_scan_step_deg + 1;

    std::optional<int> first_above;
    int nearest = 0;
    double nearest_mm = 0.0;
    for (int i = 0; i < candidate_count; ++i) {
        BallisticFlight const flight = fly(scanElevationRad(i));
        if (above(flight)) {
            first_above = i;
            break;
        }
        if (i == 0 || flight.closest_mm < nearest_mm) {
            nearest = i;
            nearest_mm = flight.closest_mm;
        }
    }

    double elevation = scanElevationRad(nearest);
    if (first_above.has_value() && *first_above == 0) {
        elevation = scanElevationRad(0);
    } else if (first_above.has_value()) {
        double below_rad = scanElevationRad(*first_above - 1);
        double above_rad = scanElevationRad(*first_above);
        for (int step = 0; step < k_ballistic_bisect_steps; ++step) {
            double const mid = 0.5 * (below_rad + above_rad);
            if (above(fly(mid))) {
                above_rad = mid;
            } else {
                below_rad = mid;
            }
        }
        elevation = above_rad;
    }

    Vec3<double> const to_target = toMm(target - origin);
    double const distance = std::hypot(to_target.x, to_target.y);
    double const cos_e = std::cos(elevation);
    return {to_target.x / distance * cos_e, to_target.y / distance * cos_e, std::sin(elevation)};
}

bool ballisticAimApplies(PlayerState const& author, std::uint8_t slot,
                         MovementConstraint const& constraint) {
    if (author.live.look.large_laser_off) return false;
    if (author.live.look.laser_warmup_ns < k_laser_warmup_ns) return false;
    if (constraint.clamped()) return false;
    auto const inventory_slot = static_cast<InventorySlot>(slot);
    if (inventory_slot < InventorySlot::k_weapon_1 || inventory_slot > InventorySlot::k_weapon_4) {
        return false;
    }
    if (carrierClass(author.spawn.suit_type, author.spawn.loadout.weapons, inventory_slot) !=
        weapon::WeaponCategoryType::k_large) {
        return false;
    }
    weapon::WeaponType const weapon = author.spawn.loadout.weapons[slot];
    if (launchSpeedMmPerSecond(weapon) <= 0.0) return false;
    return weapon::describe(weapon::projectile(weapon)).affected_by_gravity;
}

std::optional<Vec3Point<ExactLength>> ballisticMark(std::span<PlayerState const> agents,
                                                    GameMap const& map,
                                                    MovementConstraint const& constraint,
                                                    PlayerState const& author, std::uint8_t slot) {
    if (!ballisticAimApplies(author, slot, constraint)) return std::nullopt;
    LaserRayHit const hit = castLaserRay(agents, map, author.spawn.agent_id, eyePoint(author),
                                         aimDirFromViewAngles(author), k_marker_laser_range_mm,
                                         k_marker_laser_solid_step_mm);
    if (!hit.agent_id.has_value() && !hit.solid) return std::nullopt;
    weapon::ProjectileType const body = weapon::projectile(author.spawn.loadout.weapons[slot]);
    Length const lift = hit.solid ? Length{weapon::describe(body).radius} : Length{0.0 * mm};
    return roundedPoint(toMm(hit.end + Vec3<Length>{0.0 * mm, 0.0 * mm, lift}));
}

std::optional<BallisticLaunch> ballisticLaunch(std::span<PlayerState const> agents,
                                               GameMap const& map,
                                               MovementConstraint const& constraint,
                                               PlayerState const& author, std::uint8_t slot,
                                               std::uint64_t first_projectile_id) {
    std::optional<Vec3Point<ExactLength>> const found =
        ballisticMark(agents, map, constraint, author, slot);
    if (!found.has_value()) return std::nullopt;
    Vec3Point<ExactLength> const mark = *found;
    weapon::WeaponType const weapon = author.spawn.loadout.weapons[slot];
    weapon::ProjectileType const body = weapon::projectile(weapon);
    Vec3<Length> const mark_length = toLength(mark);
    Vec3<Speed> const shooter_velocity{author.live.body.velocity};
    Speed const launch_speed = launchSpeedMmPerSecond(weapon) * mm / s;

    Vec3<Length> const first_origin = toLength(
        tickStartLaunchBasis(author, fireLaunchBasis(author, mark, first_projectile_id)).origin);
    if (horizontalDistanceMm(first_origin, mark_length) < 1.0) return std::nullopt;
    Vec3<double> const first_direction = ballisticLaunchDirection(
        first_origin, mark_length, shooter_velocity, launch_speed, body, k_ballistic_max_ticks);
    Vec3Point<ExactLength> const first_target =
        aimPointAlong(first_origin, first_direction, mark_length);

    Vec3<Length> const second_origin = toLength(
        tickStartLaunchBasis(author, fireLaunchBasis(author, first_target, first_projectile_id))
            .origin);
    if (horizontalDistanceMm(second_origin, mark_length) < 1.0) return std::nullopt;
    Vec3<double> const second_direction = ballisticLaunchDirection(
        second_origin, mark_length, shooter_velocity, launch_speed, body, k_ballistic_max_ticks);
    return BallisticLaunch{aimPointAlong(second_origin, second_direction, mark_length),
                           std::asin(std::clamp(second_direction.z, -1.0, 1.0)), mark,
                           roundedPoint(toMm(second_origin))};
}

Vec3Point<ExactLength> ballisticAimTarget(std::span<PlayerState const> agents, GameMap const& map,
                                          MovementConstraint const& constraint,
                                          PlayerState const& author, std::uint8_t slot,
                                          Vec3Point<ExactLength> aim_target,
                                          std::uint64_t first_projectile_id) {
    std::optional<BallisticLaunch> const launch =
        ballisticLaunch(agents, map, constraint, author, slot, first_projectile_id);
    return launch.has_value() ? launch->aim_point : aim_target;
}

}  // namespace unbound
