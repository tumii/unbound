/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_aim_lead.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/unbound/physics/action_gate.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound::tools {

namespace {

/// \brief The length of `v`.
double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

/// \brief `point` in raw mm.
Vec3d pointMm(Vec3Point<ExactLength> const& point) {
    return {static_cast<double>(toMillimeters(point.x)),
            static_cast<double>(toMillimeters(point.y)),
            static_cast<double>(toMillimeters(point.z))};
}

/// \brief `eye` in raw mm.
Vec3d eyeMm(Vec3<Length> const& eye) {
    return {eye.x.numerical_value_in(mm), eye.y.numerical_value_in(mm),
            eye.z.numerical_value_in(mm)};
}

/// \brief `agent`'s body velocity in raw mm/s.
Vec3d velocityMmPerSecond(PlayerState const& agent) {
    Vec3<ExactSpeed> const& v = agent.live.body.velocity;
    return {static_cast<double>(v.x.numerical_value_in(mm / s)),
            static_cast<double>(v.y.numerical_value_in(mm / s)),
            static_cast<double>(v.z.numerical_value_in(mm / s))};
}

/// \brief `p_mm` rounded to whole mm per axis.
Vec3Point<ExactLength> roundedPoint(Vec3d const& p_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(p_mm.x)),
                                  exactLengthFromMm(std::llround(p_mm.y)),
                                  exactLengthFromMm(std::llround(p_mm.z))};
}

/// \brief The view quanta facing `point` from `eye` (both raw mm): `yawToQuantum(atan2(dy, dx))`
///   and `pitchToQuantum(atan2(dz, hypot(dx, dy)))`.
SceneAim facing(Vec3d const& eye, Vec3d const& point) {
    Vec3d const d = point - eye;
    return SceneAim{.aim_target = roundedPoint(point),
                    .view_yaw = yawToQuantum(std::atan2(d.y, d.x)),
                    .view_pitch = pitchToQuantum(std::atan2(d.z, std::hypot(d.x, d.y)))};
}

}  // namespace

Vec3Point<ExactLength> agentCapsuleCentre(PlayerState const& agent) {
    std::int64_t const half_height_mm =
        std::llround(toMillimetersF64(suit::describe(agent.spawn.suit_type).height) / 2.0);
    return Vec3Point<ExactLength>{agent.live.body.position.x, agent.live.body.position.y,
                                  agent.live.body.position.z + exactLengthFromMm(half_height_mm)};
}

RoundFlight roundFlight(weapon::WeaponType weapon) {
    weapon::ProjectileDescription const& body = weapon::describe(weapon::projectile(weapon));
    return RoundFlight{
        .speed_mm_s =
            static_cast<double>(weapon::describe(weapon).launch_speed.numerical_value_in(mm / s)),
        .drag_per_mm = body.air_drag.numerical_value_in(mp_units::one / mm),
        .gravity_mm_s2 =
            body.affected_by_gravity ? k_gravity.numerical_value_in(mm / (s * s)) : 0.0};
}

Vec3d simulatedMiss(Vec3d origin, Vec3d shooter_velocity, Vec3d direction, Vec3d target,
                    Vec3d target_velocity, RoundFlight const& flight) {
    double const dt = k_physics_tick.numerical_value_in(s);
    double const stop_mm = 2.0 * length(target - origin) + 10'000.0;
    Vec3d v = shooter_velocity + direction * flight.speed_mm_s;
    Vec3d x = origin;
    Vec3d relative = target - origin;
    Vec3d best = relative;
    double best_length = length(best);
    for (int tick = 1; tick <= k_lead_max_ticks; ++tick) {
        double const speed = length(v);
        Vec3d const accel =
            v * (-flight.drag_per_mm * speed) + Vec3d{0.0, 0.0, -flight.gravity_mm_s2};
        v = v + accel * dt;
        x = x + v * dt;
        Vec3d const next = target + target_velocity * (dt * tick) - x;
        Vec3d const step = next - relative;
        double const step_sq = dot(step, step);
        double const u = step_sq > 0.0 ? std::clamp(-dot(relative, step) / step_sq, 0.0, 1.0) : 0.0;
        Vec3d const closest = relative + step * u;
        double const closest_length = length(closest);
        if (closest_length < best_length) {
            best = closest;
            best_length = closest_length;
        }
        relative = next;
        if (length(x - origin) > stop_mm) break;
    }
    return best;
}

LeadSolution interceptDirection(Vec3d origin, Vec3d shooter_velocity, Vec3d target,
                                Vec3d target_velocity, RoundFlight const& flight,
                                int refine_passes) {
    double const max_s = k_lead_max_ticks * k_physics_tick.numerical_value_in(s);
    double t = length(target - origin) / flight.speed_mm_s;
    Vec3d r = target - origin;
    for (int step = 0; step < k_lead_fixed_point_steps; ++step) {
        r = target + (target_velocity - shooter_velocity) * t +
            Vec3d{0.0, 0.0, flight.gravity_mm_s2 * t * t / 2.0} - origin;
        t = length(r) / flight.speed_mm_s;
        if (!std::isfinite(t)) break;
    }
    LeadSolution solution;
    if (!std::isfinite(t) || t >= max_s) {
        solution.direction = normalized(target - origin);
        solution.flight_s = std::isfinite(t) ? t : std::numeric_limits<double>::infinity();
        solution.range_mm = std::max(length(target - origin), 1000.0);
        solution.reachable = false;
        return solution;
    }
    solution.direction = normalized(r);
    solution.flight_s = t;
    solution.range_mm = std::max(length(target + target_velocity * t - origin), 1000.0);
    solution.reachable = true;
    Vec3d aim = origin + solution.direction * solution.range_mm;
    for (int pass = 0; pass < refine_passes; ++pass) {
        aim = aim + simulatedMiss(origin, shooter_velocity, solution.direction, target,
                                  target_velocity, flight);
        solution.direction = normalized(aim - origin);
    }
    return solution;
}

std::optional<SceneAim> leadAim(PlayerState const& shooter, std::uint8_t slot,
                                PlayerState const& target) {
    if (slot < static_cast<std::uint8_t>(InventorySlot::k_weapon_1) ||
        slot > static_cast<std::uint8_t>(InventorySlot::k_weapon_4)) {
        return std::nullopt;
    }
    weapon::WeaponType const weapon = shooter.spawn.loadout.weapons[slot];
    if (weapon::describe(weapon).launch_speed.numerical_value_in(mm / s) <= 0) return std::nullopt;

    RoundFlight const flight = roundFlight(weapon);
    Vec3d const eye = eyeMm(eyePoint(shooter));
    Vec3d const target_point = pointMm(agentCapsuleCentre(target));
    Vec3d const shooter_velocity = velocityMmPerSecond(shooter);
    Vec3d const target_velocity = velocityMmPerSecond(target);
    std::uint64_t const first_projectile_id =
        (shooter.spawn.agent_id << 32U) | shooter.live.projectiles_spawned;

    Vec3d aim = target_point;
    for (int pass = 0; pass < 2; ++pass) {
        SceneAim const view = facing(eye, aim);
        PlayerState author = shooter;
        author.live.slots.current = slot;
        author.live.look.view_yaw = view.view_yaw;
        author.live.look.view_pitch = view.view_pitch;
        Vec3d const origin =
            pointMm(fireLaunchBasis(author, roundedPoint(aim), first_projectile_id).origin);
        LeadSolution const solution = interceptDirection(
            origin, shooter_velocity, target_point, target_velocity, flight, k_lead_refine_passes);
        aim = origin + solution.direction * solution.range_mm;
    }
    return facing(eye, pointMm(roundedPoint(aim)));
}

SceneAim laggedAim(PlayerState const& shooter, SceneAim const& solved, std::int64_t lag_ms) {
    if (lag_ms == 0) return solved;
    double const alpha = 10.0 / (static_cast<double>(lag_ms) + 10.0);
    std::uint16_t const y0 = shooter.live.look.view_yaw;
    std::int16_t const p0 = shooter.live.look.view_pitch;
    auto const delta_yaw =
        static_cast<std::int16_t>(static_cast<std::uint16_t>(solved.view_yaw - y0));
    auto const yaw = static_cast<std::uint16_t>(
        y0 + static_cast<std::uint16_t>(std::llround(alpha * static_cast<double>(delta_yaw))));
    auto const pitch = static_cast<std::int16_t>(
        p0 + std::llround(alpha * static_cast<double>(solved.view_pitch - p0)));
    Vec3d const eye = eyeMm(eyePoint(shooter));
    double const distance = length(pointMm(solved.aim_target) - eye);
    Vec3<double> const dir = aimDirFromYawPitch(yawFromQuantum(yaw), pitchFromQuantum(pitch));
    Vec3d const point = eye + Vec3d{dir.x, dir.y, dir.z} * distance;
    return SceneAim{.aim_target = roundedPoint(point), .view_yaw = yaw, .view_pitch = pitch};
}

}  // namespace unbound::tools
