/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"

// The lead solver behind the scene scripts' `aim_lead` action: where a scripted shooter aims so
// the round of the weapon it holds meets a moving target, plus the first-order aim lag. Pure,
// doubles only; never part of the authoritative simulation.
namespace unbound::tools {

/// \brief Fixed-point iterations of the analytic intercept. Engineering choice.
inline constexpr int k_lead_fixed_point_steps = 30;
/// \brief Refinement passes against the simulated flight (probe scene-aim-lead-1: they win the
///   mortar's strafing shots the analytic solve misses).
inline constexpr int k_lead_refine_passes = 3;
/// \brief Longest flight the solver considers, ticks (10 s, as k_ballistic_max_ticks).
inline constexpr int k_lead_max_ticks = 1000;

/// \brief `agent`'s capsule centre: `position` plus half the suit's own height along +z, rounded
///   to whole mm -- the same point `resolveProjectileCollisions`/`grapple_step.cpp`'s tether
///   resolve as an agent's collidable/grabbable centre.
[[nodiscard]] Vec3Point<ExactLength> agentCapsuleCentre(PlayerState const& agent);

/// \brief The flight model of the round a weapon fires, in raw doubles.
struct RoundFlight {
    double speed_mm_s = 0.0;     ///< `weapon::describe(weapon).launch_speed`
    double drag_per_mm = 0.0;    ///< the round body's `air_drag`
    double gravity_mm_s2 = 0.0;  ///< `k_gravity` when the body is `affected_by_gravity`, else 0
};

/// \brief The flight model of `weapon`'s round: its launch speed, and its projectile body's drag
///   and gravity (`weapon::describe(weapon::projectile(weapon))`). Pure.
/// \pre `weapon::describe(weapon).launch_speed > 0`.
[[nodiscard]] RoundFlight roundFlight(weapon::WeaponType weapon);

/// \brief A launch direction toward a moving target.
struct LeadSolution {
    Vec3d direction;         ///< unit
    double flight_s = 0.0;   ///< the analytic flight time to the intercept
    double range_mm = 0.0;   ///< |intercept - origin|, at least 1000
    bool reachable = false;  ///< false: direction points at `target`
};

/// \brief The direction a round launched from `origin` (inheriting `shooter_velocity`) must take
///   to meet a target at `target` that keeps `target_velocity`.
/// \pre `flight.speed_mm_s > 0`; `|target - origin| >= 1` mm; `refine_passes >= 0`.
/// \detail Analytic without drag: `t_0 = |target - origin| / speed`, then
///   `k_lead_fixed_point_steps` times `R = target + (target_velocity - shooter_velocity) t +
///   (0, 0, gravity t² / 2) - origin`, `t = |R| / speed`; direction `R / |R|`, `flight_s = t`,
///   `range_mm = max(|target + target_velocity t - origin|, 1000)`, `reachable = true`.
///   Unreachable (`t` not finite or `t >= k_lead_max_ticks × 0.01 s`): direction toward `target`,
///   `range_mm = max(|target - origin|, 1000)`, `reachable = false`, and no refinement. Then
///   `refine_passes` times, starting from `aim = origin + direction × range_mm`: `aim +=
///   simulatedMiss(origin, shooter_velocity, direction, target, target_velocity, flight)`,
///   `direction = normalize(aim - origin)`. With zero drag, zero gravity, a still target and a
///   still shooter the direction points at the target. With zero drag and `refine_passes == 0`,
///   `origin + (shooter_velocity + direction × speed) t - (0, 0, gravity t² / 2)` equals `target +
///   target_velocity t` within 1 mm for every reachable input. Pure.
[[nodiscard]] LeadSolution interceptDirection(Vec3d origin, Vec3d shooter_velocity, Vec3d target,
                                              Vec3d target_velocity, RoundFlight const& flight,
                                              int refine_passes);

/// \brief Target minus round at the closest approach of a simulated flight, mm.
/// \pre `flight.speed_mm_s > 0`; `direction` unit.
/// \detail The round starts at `origin` with `shooter_velocity + direction × speed` and steps per
///   0.01 s tick: `a = v × (-drag × |v|) + (0, 0, -gravity)`, `v += a dt`, `x += v dt` (the model
///   of `ballisticFlight`). The target moves on `target + target_velocity × time`. Inside each tick
///   the relative motion is taken as linear and its closest point found; the result is the
///   relative vector at the overall closest point (the start counts), over at most
///   `k_lead_max_ticks` ticks, stopping once the round is more than twice the start distance plus
///   10 m from `origin`. A still target on a gravity-free, drag-free line through it gives a
///   length below 1 mm; the same line offset sideways by d gives a length within 1 mm of d. Pure.
[[nodiscard]] Vec3d simulatedMiss(Vec3d origin, Vec3d shooter_velocity, Vec3d direction,
                                  Vec3d target, Vec3d target_velocity, RoundFlight const& flight);

/// \brief An aim for one tick: the input's aim point and view.
struct SceneAim {
    Vec3Point<ExactLength> aim_target;
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;
};

/// \brief The lead aim of `shooter` holding `slot` at `target`, or nullopt when `slot` is not
///   one of `k_weapon_1..4` or its weapon launches nothing (empty, `launch_speed <= 0`).
/// \pre `slot < k_inventory_slot_count`; `shooter` and `target` are different agents of one world.
/// \detail Target point `agentCapsuleCentre(target)`, velocities the bodies'. Two muzzle passes:
///   starting from `aim = target point`, each pass sets the author (= shooter with
///   `slots.current = slot` and the view facing `aim` from `eyePoint(shooter)`), takes `origin =
///   fireLaunchBasis(author, aim rounded to mm, (agent_id << 32) | projectiles_spawned).origin`,
///   solves `interceptDirection(origin, ..., roundFlight(weapon), k_lead_refine_passes)` and sets
///   `aim = origin + direction × range_mm`. The result is that `aim` rounded to whole mm and the
///   view facing it from the eye (`yawToQuantum(atan2(dy, dx))`, `pitchToQuantum(atan2(dz,
///   hypot(dx, dy)))`). For a still target, a still shooter and a gravity-free round the view
///   equals `aim_at`'s facing of the capsule centre within one quantum; for a target moving
///   across the line of fire the aim point lies ahead of the capsule centre along the target's
///   velocity. Pure.
[[nodiscard]] std::optional<SceneAim> leadAim(PlayerState const& shooter, std::uint8_t slot,
                                              PlayerState const& target);

/// \brief `solved` reached through a first-order lag of `lag_ms` from `shooter`'s current view.
/// \pre `0 <= lag_ms <= k_scene_aim_lag_max_ms`.
/// \detail `lag_ms == 0`: `solved` unchanged. Else `α = 10 / (lag_ms + 10)`; yaw `y0 +
///   llround(α Δy)` with `Δy` the signed 16-bit difference `solved.view_yaw - y0` (the short way
///   round, wrapping mod 2^16), pitch `p0 + llround(α (solved.view_pitch - p0))`, where `y0, p0`
///   are `shooter.live.look.view_yaw`/`view_pitch`; `aim_target = eyePoint(shooter) + aimDir(yaw,
///   pitch) × |solved.aim_target - eye|` rounded to whole mm. Repeated each tick against a fixed
///   `solved`, the view converges to it until rounding stops it within `ceil(0.5 / α)` quanta.
///   Pure.
[[nodiscard]] SceneAim laggedAim(PlayerState const& shooter, SceneAim const& solved,
                                 std::int64_t lag_ms);

}  // namespace unbound::tools
