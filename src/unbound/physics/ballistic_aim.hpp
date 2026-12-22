/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/physics/ballistic_flight.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

/// \brief Elevation scan of the ballistic solve: candidates every `k_ballistic_scan_step_deg`
///   from `-k_ballistic_scan_limit_deg` to `+k_ballistic_scan_limit_deg`. Engineering choices.
inline constexpr int k_ballistic_scan_step_deg = 2;
inline constexpr int k_ballistic_scan_limit_deg = 88;
/// \brief Bisection steps between two neighbouring candidates. Engineering choice.
inline constexpr int k_ballistic_bisect_steps = 16;
/// \brief Longest simulated flight, in physics ticks (10 s). Engineering choice.
inline constexpr int k_ballistic_max_ticks = 1000;

/// \brief Simulates the free flight of a round of `body` launched from `origin` at
///   `elevation_rad` toward `target`'s bearing and reports how it passes the target.
/// \pre The horizontal distance `D` from `origin` to `target` is at least 1 mm; `launch_speed >
///   0`; `|elevation_rad| < pi / 2`; `max_ticks >= 1`.
/// \detail `a` is the horizontal unit vector from `origin` toward `target`; the launch direction
///   is `a * cos(e) + (0, 0, 1) * sin(e)`; the initial velocity is `shooter_velocity` plus that
///   direction times `launch_speed`. Each tick applies `stepProjectile`'s free-flight step in
///   doubles (`k_none`): `accel = (0, 0, -k_gravity)` when
///   `weapon::describe(body).affected_by_gravity`, plus `v * (-air_drag * |v|)`; `v += accel *
///   tick`; `p += v * tick` (`tick` = `k_physics_tick`). Nothing collides. With `s = dot(p.xy -
///   origin.xy, a.xy)` and `z = p.z` after each tick, the flight ends at the first tick with `s >=
///   D` (`reaches = true`, `height_error_mm` = the path's z at `s == D`, linear between this tick
///   and the one before, minus `target.z`), or after `max_ticks` ticks, or at the first tick with
///   `v.z < 0` and `z < target.z - D` (both `reaches = false`). `closest_mm` is the minimum of
///   `sqrt((s - D)^2 + (z
///   - target.z)^2)` over the start point, every simulated tick and, when it reaches, the
///   interpolated point at `s == D`. Sideways drift from `shooter_velocity` is ignored (only the
///   component along `a` and z count). `range_mm`: with `z_k` and `s_k` the height and `s` after
///   tick `k` (`z_0 = origin.z`, `s_0 = 0`) over the simulated ticks (up to whichever stop ends
///   the flight), at the first tick `k` with `z_{k-1} >= target.z`, `z_k < target.z` and `v.z <
///   0` after that tick, `s` interpolated linearly to `z = target.z` between ticks `k - 1` and
///   `k`; when no such tick occurs and the last simulated point has `z >= target.z`, that
///   point's `s` (the flight ran out of ticks still at or above the target's height, e.g. an air
///   burst, or reached `D` above it); otherwise empty (the flight never came back down through
///   the target's height and ends below it: it never rose to it, or it ended by reaching `D`
///   below the target). With `k_stored` the launch point and the launch velocity are rounded to
///   whole mm and mm/s and each tick is `storedFlightStep`, so the path is the one a launched
///   round flies; `s`, `z` and every result are read from the rounded points (`D`, `a` and `s`
///   still count from `origin` as given). Pure.
[[nodiscard]] BallisticFlight ballisticFlight(Vec3<Length> const& origin,
                                              Vec3<Length> const& target,
                                              Vec3<Speed> const& shooter_velocity,
                                              Speed launch_speed, weapon::ProjectileType body,
                                              double elevation_rad, int max_ticks,
                                              FlightRounding rounding = FlightRounding::k_none);

/// \brief The launch on `target`'s bearing from `origin` whose free flight passes through
///   `target` on the lowest arc, or, out of reach, the one that throws farthest toward it.
/// \pre as `ballisticFlight` (without the elevation).
/// \detail Candidates `e_i = (-k_ballistic_scan_limit_deg + i * k_ballistic_scan_step_deg)`
///   degrees, `i = 0..N` with `N = 2 * k_ballistic_scan_limit_deg / k_ballistic_scan_step_deg`,
///   each judged by `ballisticFlight(origin, target, shooter_velocity, launch_speed, body, e_i,
///   max_ticks, FlightRounding::k_none)`. A candidate is "above" when its flight reaches with
///   `height_error_mm >= 0`. Let `j` be the smallest `i` that is above.
///   - `j == 0`: the result uses `e_0`; `reaches = true`.
///   - `j > 0`: bisect between `e_{j-1}` (not above) and `e_j` (above)
///     `k_ballistic_bisect_steps` times (midpoint above: it becomes the above end, else the other
///     end), the midpoints flown with `FlightRounding::k_stored`; the result uses the above end;
///     `reaches = true`. How the stored round (`k_stored`) then passes the target's height, with
///     "drift" the height difference at the target between the `k_none` and the `k_stored` flight
///     of one elevation, and provided the flights compared at both ends of the bracket reach:
///     - Some midpoints above, some not: at or above it, by no more than the stored height changes
///       over the final bracket (the scan step / 2^`k_ballistic_bisect_steps`), which the rounding
///       of the launch velocity to 1 mm/s and of every tick makes a jump, not a smooth change.
///     - No midpoint above: the result is `e_j`, which only the unrounded scan judged; the stored
///       round can pass below the target, by at most the drift at `e_j`.
///     - Every midpoint above: the result is the final bracket's width above `e_{j-1}`; the stored
///       round passes above the target, by at most the drift at `e_{j-1}` plus the stored height's
///       change over that bracket.
///     The drift has no fixed bound here; it grows with the flight time. Measured for the mortar,
///     marks 20 to 280 m away and up to 15 m above or below the origin: within 14 mm of the
///     target's height.
///   - No candidate is above (out of reach, `reaches = false`): among the candidates whose
///     `range_mm` has a value, the one with the largest `range_mm` (the smallest `i` among
///     equals); when no candidate has one, the one with the smallest `closest_mm` (the smallest
///     `i` among equals).
///   `direction = a * cos(e) + (0, 0, 1) * sin(e)` for the chosen `e` (`a` as in
///   `ballisticFlight`; unit, horizontal part along `a`). So with two arcs through the target the
///   lower one is returned; on level ground an out-of-reach target gets the scan's max-range
///   elevation within the scan step; a body without gravity and a shooter at rest point at the
///   target with `reaches = true`. Pure; equal inputs give equal outputs.
[[nodiscard]] BallisticDirection ballisticLaunchDirection(
    Vec3<Length> const& origin, Vec3<Length> const& target, Vec3<Speed> const& shooter_velocity,
    Speed launch_speed, weapon::ProjectileType body, int max_ticks);

/// \brief The flight cap, in physics ticks, the ballistic aim simulates a round of `weapon` for:
///   the smallest of `k_ballistic_max_ticks`, `floor(hard_fuse / k_physics_tick)` when
///   `extension<weapon::Fuse>(weapon)` exists with `hard_fuse > 0`, and `floor(lifetime /
///   k_physics_tick)` when `weapon::describe(weapon).lifetime > 0`; the terms that do not apply
///   are left out. So a grenade launcher (2 s hard fuse) gets 200, the mortar (20 s) keeps 1000,
///   a weapon with neither keeps 1000. At least 1 for every weapon with `hasBallisticAim`. Pure.
/// \pre `hasBallisticAim(weapon)`.
[[nodiscard]] int ballisticFlightTicks(weapon::WeaponType weapon);

/// \brief The launch elevation, radians in [0, `k_ballistic_scan_limit_deg` degrees], that throws
///   a round of `weapon` the farthest on level ground: launched and landing at the same height,
///   shooter at rest, flight capped at `ballisticFlightTicks(weapon)` (an air burst counts where
///   it bursts).
/// \pre `hasBallisticAim(weapon)`.
/// \detail With `R(e)` = `ballisticFlight(origin, target, zero velocity, the weapon's launch
///   speed, its projectile body, e, ballisticFlightTicks(weapon)).range_mm` (0 when empty) for
///   `origin = (0, 0, 0)` and `target = (1e9 mm, 0, 0)` (never reached): scan `e` = 0, 1, ...,
///   `k_ballistic_scan_limit_deg` degrees and keep the largest `R` (smallest `e` among equals) as
///   `b`; then scan `e = b - 1 + 0.05 k` degrees, `k = 0..40`, clamped to [0,
///   `k_ballistic_scan_limit_deg`], with the same tie rule. Returns that `e` in radians. Costs at
///   most 130 capped flights; deterministic, so callers may cache it per weapon. Pure.
[[nodiscard]] double levelMaxRangeElevation(weapon::WeaponType weapon);

/// \brief Whether a shot of `author` from `slot` gets the ballistic aim: the shoulder weapons are
///   guided (`author.live.look.guided`), the wrist laser is warm
///   (`author.live.look.laser_warmup_ns >= k_laser_warmup_ns`, kinematics/wrist_laser.hpp), the
///   session is free heading (`!constraint.clamped()`), `slot` is one of `k_weapon_1..4` or
///   `k_arm`, `guidedCarrierSlot(author, slot)` holds (the large carrier's slot, or the arm slot
///   while `author.live.arm.item == ArmItem::k_weapon`), and `hasBallisticAim(slot's weapon)`
///   (launches a projectile, `launch_speed > 0`, whose body is `affected_by_gravity`). Pure.
/// \detail An empty slot and the melee slot get false. The arm slot gets false while the arm
///   holds a grenade, a turret, the grapple or a flag, and with the railgun (no gravity). Light
///   and medium suits get true for a gravity weapon on the arm. For an admitted loadout
///   (`capacityHolds(author.spawn.suit_type, author.spawn.loadout.weapons)`) only the heavy has a
///   large carrier; for a loadout that breaks capacity, `carrierClass`' fallback gives a large
///   weapon on a light or medium suit `k_large`, and the result is true when the other
///   conditions hold.
/// \pre `slot < k_inventory_slot_count`; `author.spawn.suit_type` valid.
/// \todo ISSUE 26-09-30-32 Ballistic aim solver cost and loadout
[[nodiscard]] bool ballisticAimApplies(PlayerState const& author, std::uint8_t slot,
                                       MovementConstraint const& constraint);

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
///   while `!author.live.look.guided`); the ray `castLaserRay(agents, map,
///   author.spawn.agent_id, eyePoint(author), aimDirFromViewAngles(author),
///   k_marker_laser_range_mm, k_marker_laser_solid_step_mm)` ends on an agent or a solid; and the
///   mark `Q` is at least 1 mm away horizontally from both muzzles `O1` and `O2` below. `Q` is the
///   ray's `end`, raised by the radius of the weapon's projectile body when the ray ended on a
///   solid (not when on an agent), each component rounded to whole mm. Then, with `v =
///   author.live.body.velocity`, the weapon's launch speed and body, and the flight cap
///   `ballisticFlightTicks(weapon)`:
///   `O1 = tickStartLaunchBasis(author, fireLaunchBasis(author, Q, first_projectile_id)).origin`,
///   `d1 = ballisticLaunchDirection(O1, Q, v, ...)`, `T1 = O1 + d1 * |Q - O1|` rounded to mm; `O2 =
///   tickStartLaunchBasis(author, fireLaunchBasis(author, T1, first_projectile_id)).origin`, `d2 =
///   ballisticLaunchDirection(O2, Q, v, ...)`, and `aim_point = O2 + d2 * |Q - O2|` rounded to mm,
///   `elevation_rad = asin(d2.z)`, `reaches` = the second pass's `BallisticDirection::reaches`
///   (`d1`, `d2` are the passes' `direction`). (Two passes because the muzzle moves with the aim.)
///   So a shot launched from `O2` toward `aim_point` leaves along `d2` and, in free flight, passes
///   through `Q` on the low arc, or, when `Q` is out of reach within the flight cap, throws
///   farthest toward it (the max range at `Q`'s height, else the nearest approach). The laser ray
///   is the one the drawn beam uses, so the mark is where the player sees the beam end. `mark` is
///   `Q`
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
///   Accuracy contract, for a mark within reach of the weapon: the solve's low arc lies within
///   1 degree of the closed-form drag-free low arc for a low-drag body at short and medium range;
///   the free flight along the solved direction passes the mark's height within 0.5 % of the
///   horizontal range; and the real shot, stepped through the world, lands within
///   max(1.5 m, 5 % of the distance) of the mark and no farther from it than the plain aim's
///   shot.
[[nodiscard]] Vec3Point<ExactLength> ballisticAimTarget(
    std::span<PlayerState const> agents, GameMap const& map, MovementConstraint const& constraint,
    PlayerState const& author, std::uint8_t slot, Vec3Point<ExactLength> aim_target,
    std::uint64_t first_projectile_id);

}  // namespace unbound
