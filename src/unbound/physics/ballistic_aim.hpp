/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

/// \brief Elevation scan of the ballistic solve: candidates every `k_ballistic_scan_step_deg`
///   from `-k_ballistic_scan_limit_deg` to `+k_ballistic_scan_limit_deg`. Engineering choices.
/// \todo ISSUE 26-09-30-16 Ballistic aim nits: data placement, tolerances, Doxygen pointer
inline constexpr int k_ballistic_scan_step_deg = 2;
inline constexpr int k_ballistic_scan_limit_deg = 88;
/// \brief Bisection steps between two neighbouring candidates. Engineering choice.
inline constexpr int k_ballistic_bisect_steps = 16;
/// \brief Longest simulated flight, in physics ticks (10 s). Engineering choice.
inline constexpr int k_ballistic_max_ticks = 1000;

/// \brief One simulated free flight, judged against a target.
struct BallisticFlight {
    /// The round came level with the target horizontally (see `ballisticFlight`).
    bool reaches = false;
    /// Height of the path above the target where it comes level, mm; 0 when `!reaches`.
    double height_error_mm = 0.0;
    /// Smallest distance to the target in the vertical launch plane over the flight, mm.
    double closest_mm = 0.0;
};

/// \brief Simulates the free flight of a round of `body` launched from `origin` at
///   `elevation_rad` toward `target`'s bearing and reports how it passes the target.
/// \pre The horizontal distance `D` from `origin` to `target` is at least 1 mm; `launch_speed >
///   0`; `|elevation_rad| < pi / 2`; `max_ticks >= 1`.
/// \detail `a` is the horizontal unit vector from `origin` toward `target`; the launch direction
///   is `a * cos(e) + (0, 0, 1) * sin(e)`; the initial velocity is `shooter_velocity` plus that
///   direction times `launch_speed`. Each tick applies `stepProjectile`'s free-flight step in
///   doubles: `accel = (0, 0, -k_gravity)` when `weapon::describe(body).affected_by_gravity`,
///   plus `v * (-air_drag * |v|)`; `v += accel * tick`; `p += v * tick` (`tick` =
///   `k_physics_tick`). Nothing collides. With `s = dot(p.xy - origin.xy, a.xy)` and `z = p.z`
///   after each tick, the flight ends at the first tick with `s >= D` (`reaches = true`,
///   `height_error_mm` = the path's z at `s == D`, linear between this tick and the one before,
///   minus `target.z`), or after `max_ticks` ticks, or at the first tick with `v.z < 0` and `z <
///   target.z - D` (both `reaches = false`). `closest_mm` is the minimum of `sqrt((s - D)^2 + (z
///   - target.z)^2)` over the start point, every simulated tick and, when it reaches, the
///   interpolated point at `s == D`. Sideways drift from `shooter_velocity` is ignored (only the
///   component along `a` and z count). Pure.
[[nodiscard]] BallisticFlight ballisticFlight(Vec3<Length> const& origin,
                                              Vec3<Length> const& target,
                                              Vec3<Speed> const& shooter_velocity,
                                              Speed launch_speed, weapon::ProjectileType body,
                                              double elevation_rad, int max_ticks);

/// \brief The unit launch direction, on `target`'s bearing from `origin`, whose free flight
///   passes through `target` on the lowest arc, or comes nearest to it when none does.
/// \pre as `ballisticFlight` (without the elevation).
/// \detail Candidates `e_i = (-k_ballistic_scan_limit_deg + i * k_ballistic_scan_step_deg)`
///   degrees, `i = 0..N` with `N = 2 * k_ballistic_scan_limit_deg / k_ballistic_scan_step_deg`,
///   each judged by `ballisticFlight(origin, target, shooter_velocity, launch_speed, body, e_i,
///   max_ticks)`. A candidate is "above" when its flight reaches with `height_error_mm >= 0`.
///   Let `j` be the smallest `i` that is above.
///   - No candidate is above (out of reach): the result uses the candidate with the smallest
///     `closest_mm` (the smallest `i` among equals).
///   - `j == 0`: the result uses `e_0`.
///   - Otherwise bisect between `e_{j-1}` (not above) and `e_j` (above)
///     `k_ballistic_bisect_steps` times (midpoint above: it becomes the above end, else the other
///     end); the result uses the above end.
///   The result is `a * cos(e) + (0, 0, 1) * sin(e)` for that `e` (`a` as in `ballisticFlight`;
///   unit, horizontal part along `a`). So with two arcs through the target the lower one is
///   returned; for a body without gravity and a shooter at rest the result points at the target.
///   Pure; equal inputs give equal outputs.
[[nodiscard]] Vec3<double> ballisticLaunchDirection(Vec3<Length> const& origin,
                                                    Vec3<Length> const& target,
                                                    Vec3<Speed> const& shooter_velocity,
                                                    Speed launch_speed, weapon::ProjectileType body,
                                                    int max_ticks);

/// \brief Whether a shot of `author` from `slot` gets the ballistic aim: the large laser is not
///   switched off (`!author.live.look.large_laser_off`, the dumb-fire latch), the wrist laser is
///   warm (`author.live.look.laser_warmup_ns >= k_laser_warmup_ns`, kinematics/wrist_laser.hpp),
///   the session is free heading (`!constraint.clamped()`), `slot` is one of `k_weapon_1..4`,
///   `carrierClass( author.spawn.suit_type, author.spawn.loadout.weapons, slot)` is `k_large`, and
///   the slot's weapon launches a projectile (`launch_speed > 0`) whose body is
///   `affected_by_gravity`. Pure.
/// \detail An empty slot, the melee slot and the arm slot get false. For an admitted loadout
///   (`capacityHolds(author.spawn.suit_type, author.spawn.loadout.weapons)`) only the heavy suit
///   has a large carrier, so every light and medium suit gets false; for a loadout that breaks
///   capacity, `carrierClass`' fallback gives a large weapon on a light or medium suit `k_large`,
///   and the result is true when the other conditions hold.
/// \pre `slot < k_inventory_slot_count`; `author.spawn.suit_type` valid.
/// \todo ISSUE 26-09-30-32 Ballistic aim solver reachability, pick, cost and loadout
[[nodiscard]] bool ballisticAimApplies(PlayerState const& author, std::uint8_t slot,
                                       MovementConstraint const& constraint);

/// \brief A solved ballistic launch: the aim point a shot is launched toward and the elevation
///   of its launch direction.
/// \todo ISSUE 26-09-30-33 Laser and ballistic test gaps
struct BallisticLaunch {
    /// `O2 + d2 * |Q - O2|` rounded to mm (see `ballisticLaunch`).
    Vec3Point<ExactLength> aim_point;
    /// `asin(d2.z)`, radians in (-pi/2, pi/2): the solved launch elevation above the horizontal.
    double elevation_rad = 0.0;
    /// The mark `Q` the launch aims onto (`ballisticMark`).
    Vec3Point<ExactLength> mark;
    /// The second-pass muzzle `O2` (at the tick's start, `tickStartLaunchBasis`), whole mm.
    Vec3Point<ExactLength> muzzle;
};

/// \brief The mark `Q` a ballistic launch of `author`'s shot from `slot` aims onto, or `nullopt`
///   when `ballisticAimApplies(author, slot, constraint)` is false or the laser ray ends on
///   neither an agent nor a solid.
/// \pre as `ballisticAimApplies`.
/// \detail The ray is `castLaserRay(agents, map, author.spawn.agent_id, eyePoint(author),
///   aimDirFromViewAngles(author), k_marker_laser_range_mm, k_marker_laser_solid_step_mm)`; `Q`
///   is its `end`, raised by the radius of the weapon's projectile body when it ended on a solid
///   (not on an agent), each component rounded to whole mm. No flight is simulated, so this is
///   cheap next to `ballisticLaunch`. Pure.
[[nodiscard]] std::optional<Vec3Point<ExactLength>> ballisticMark(
    std::span<PlayerState const> agents, GameMap const& map, MovementConstraint const& constraint,
    PlayerState const& author, std::uint8_t slot);

/// \brief The ballistic launch of `author`'s shot from `slot` onto the wrist laser's mark, or
///   `nullopt` when the ballistic aim does not apply.
/// \pre as `ballisticAimApplies`; `author` is the stepped state of the agent (its `look` is this
///   tick's).
/// \detail `nullopt` unless all of: `ballisticAimApplies(author, slot, constraint)` (so never
///   while `author.live.look.large_laser_off`); the ray `castLaserRay(agents, map,
///   author.spawn.agent_id, eyePoint(author), aimDirFromViewAngles(author),
///   k_marker_laser_range_mm, k_marker_laser_solid_step_mm)` ends on an agent or a solid; and the
///   mark `Q` is at least 1 mm away horizontally from both muzzles `O1` and `O2` below. `Q` is the
///   ray's `end`, raised by the radius of the weapon's projectile body when the ray ended on a
///   solid (not when on an agent), each component rounded to whole mm. Then, with `v =
///   author.live.body.velocity`, the weapon's launch speed and body, and `k_ballistic_max_ticks`:
///   `O1 = tickStartLaunchBasis(author, fireLaunchBasis(author, Q, first_projectile_id)).origin`,
///   `d1 = ballisticLaunchDirection(O1, Q, v, ...)`, `T1 = O1 + d1 * |Q - O1|` rounded to mm; `O2 =
///   tickStartLaunchBasis(author, fireLaunchBasis(author, T1, first_projectile_id)).origin`, `d2 =
///   ballisticLaunchDirection(O2, Q, v, ...)`, and `aim_point = O2 + d2 * |Q - O2|` rounded to mm,
///   `elevation_rad = asin(d2.z)`. (Two passes because the muzzle moves with the aim.) So a shot
///   launched from `O2` toward `aim_point` leaves along `d2` and, in free flight, passes through
///   `Q` on the low arc, or comes nearest to it when `Q` is out of reach. The laser ray is the one
///   the drawn beam uses, so the mark is where the player sees the beam end. `mark` is `Q`
///   (`ballisticMark`) and `muzzle` is `O2`. Pure; costs up to two full solves.
[[nodiscard]] std::optional<BallisticLaunch> ballisticLaunch(
    std::span<PlayerState const> agents, GameMap const& map, MovementConstraint const& constraint,
    PlayerState const& author, std::uint8_t slot, std::uint64_t first_projectile_id);

/// \brief The aim point a deciding agent's `k_fire` from `slot` is launched toward:
///   `ballisticLaunch(agents, map, constraint, author, slot, first_projectile_id)->aim_point` when
///   that has a value, else `aim_target` unchanged.
/// \pre as `ballisticLaunch`.
/// \detail The shot's real origin is `tickStartLaunchBasis(author, fireLaunchBasis(author, result,
///   first_projectile_id)).origin`, a third muzzle point near `O2`, so the real flight passes the
///   mark only approximately. Pure.
[[nodiscard]] Vec3Point<ExactLength> ballisticAimTarget(
    std::span<PlayerState const> agents, GameMap const& map, MovementConstraint const& constraint,
    PlayerState const& author, std::uint8_t slot, Vec3Point<ExactLength> aim_target,
    std::uint64_t first_projectile_id);

}  // namespace unbound
