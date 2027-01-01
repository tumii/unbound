/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/flag.hpp"

// The flag rules over the flag datum that the sim and presentation both read: whose flag a flag is,
// who may handle it, the touch test, the carried flag's drag on its carrier, the held-flag lookup
// and how hard a flag is thrown.
namespace unbound {

/// \brief Launch speed of a thrown flag: the throwing arm does the same work on the flag it does on
///   a grenade (kinetic energy `1/2 m v^2` held constant across the two masses), so
///   `launchSpeedMmPerSecond(weapon::k_default_arm_throw) * sqrt(grenade body mass / flag body
///   mass)`, both masses from `weapon::describe(ProjectileType)` (`k_grenade`, `k_flag`). Lower
///   than the arm's own throw speed whenever the flag body is heavier than the grenade body.
/// \detail Pure. With the k_flag body, a flag thrown from standstill at 45 deg above the horizontal
///   on level ground comes to rest at least 39 832 mm from the thrower's
///   feet, for every suit.
[[nodiscard]] inline Speed flagThrowSpeed() {
    double const grenade_mass_kg =
        weapon::describe(weapon::ProjectileType::k_grenade).mass.numerical_value_in(kg);
    double const flag_mass_kg =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    double const arm_launch_speed_mm_per_s = launchSpeedMmPerSecond(weapon::k_default_arm_throw);
    return arm_launch_speed_mm_per_s * std::sqrt(grenade_mass_kg / flag_mass_kg) * mm / s;
}

/// \brief Whether `flag` captures a zone: `flag.spawn.zone_index != k_flag_no_zone`. Pure.
[[nodiscard]] constexpr bool isZoneFlag(FlagState const& flag) {
    return flag.spawn.zone_index != k_flag_no_zone;
}

/// \brief The team `flag` belongs to right now: `spawn.team_id` when that is a numbered team, else
///   `live.owner_team` (0 = nobody: the MERC flag, and a zone flag no team owns). Pure; ignores
///   phase.
[[nodiscard]] constexpr std::uint8_t flagTeam(FlagState const& flag) {
    return flag.spawn.team_id != k_merc_team ? flag.spawn.team_id : flag.live.owner_team;
}

/// \brief Whether `flag` is the own flag of an agent on `agent_team`: `agent_team` is a numbered
///   team (not `k_merc_team`) and equals `flagTeam(flag)`. A team 0 agent has no own flag: to it
///   every flag, a team 0 flag included, is another team's. Pure; ignores phase.
[[nodiscard]] constexpr bool flagIsOwn(FlagState const& flag, std::uint8_t agent_team) {
    return agent_team != k_merc_team && flagTeam(flag) == agent_team;
}

/// \brief Whether an agent on `agent_team` may grab or return `flag` by touch: a flag that is not
///   its own (`!flagIsOwn`) while `k_home` or `k_dropped`; its own flag while `k_dropped`. False
///   for `k_carried` and `k_flying` whatever the team. It covers the GRAB-or-RETURN targets of
///   `resolveFlagTouches` that rest (`k_home`, `k_dropped`); a `k_flying` flag is grabbed or
///   returned there by its own catch rule (physics/flag_step.hpp). Pure.
[[nodiscard]] constexpr bool flagHandleable(FlagState const& flag, std::uint8_t agent_team) {
    bool const free =
        flag.live.phase == FlagPhase::k_home || flag.live.phase == FlagPhase::k_dropped;
    if (!flagIsOwn(flag, agent_team)) return free;
    return flag.live.phase == FlagPhase::k_dropped;
}

/// \brief The velocity correction a carried flag adds to its carrier over one tick: the pair
///   moves as one body of `suit_mass + m`, the flag contributing inertia against the suit's own
///   non-gravity velocity change and its own quadratic air drag:
///   `-(m / (suit_mass + m)) * (dv_non_gravity + c * |velocity| * velocity * dt)`, with `m` and `c`
///   the `k_flag` body's mass and air drag (`weapon::describe(ProjectileType::k_flag)`;
///   one mass everywhere).
/// \pre `suit_mass > 0`; `dt > 0`.
/// \detail `velocity` is the carrier's velocity at the start of the tick; `dv_non_gravity` is the
///   suit's own velocity change this tick with gravity's own `g * dt` removed whenever the caller's
///   `accel` actually carried gravity at full, uncancelled strength that tick -- the caller passes
///   the full change, unmodified, whenever gravity was instead already cancelled or partly
///   cancelled by a ground/attach reaction or an outright jetting cancel (physics/agent_drive.hpp
///   `flagCarryLoad`'s doc names exactly which states those are). Zero `velocity` and zero
///   `dv_non_gravity` give zero. The result always opposes `dv_non_gravity + c |v| v dt`, and
///   opposes `velocity` whenever `dv_non_gravity` does not point against it; its magnitude never
///   exceeds `|dv_non_gravity| + c |v|^2 dt`. Pure.
[[nodiscard]] inline Vec3<Speed> flagCarryVelocityCorrection(KilogramF64 suit_mass,
                                                             Vec3<Speed> const& velocity,
                                                             Vec3<Speed> const& dv_non_gravity,
                                                             NanosecondI64 dt) {
    weapon::ProjectileDescription const& body = weapon::describe(weapon::ProjectileType::k_flag);
    Speed const speed = magnitude(velocity);
    Vec3<Acceleration> const drag_accel = velocity * (body.air_drag * speed);
    Vec3<Speed> const drag_dv = drag_accel * dt;
    double const share = (body.mass / (suit_mass + body.mass)).numerical_value_in(mp_units::one);
    return (dv_non_gravity + drag_dv) * (-share);
}

/// \brief Whether an agent whose feet (`AgentBody::position`) are at `agent_position` touches
///   `flag`: the horizontal distance from `flag.live.position` is `<= k_flag_grab_radius_mm` AND
///   the vertical distance is `<= k_flag_grab_half_height_mm`. Both bounds inclusive. Pure;
///   ignores phase.
[[nodiscard]] inline bool flagTouches(FlagState const& flag,
                                      Vec3Point<ExactLength> const& agent_position) {
    Vec3<Length> const flag_pos{flag.live.position.x, flag.live.position.y, flag.live.position.z};
    Vec3<Length> const agent_pos{agent_position.x, agent_position.y, agent_position.z};
    Length const dx = agent_pos.x - flag_pos.x;
    Length const dy = agent_pos.y - flag_pos.y;
    Length const dz = agent_pos.z - flag_pos.z;
    Length const horizontal = magnitude(Vec3<Length>{dx, dy, 0.0 * mm});
    return horizontal <= k_flag_grab_radius_mm && mp_units::abs(dz) <= k_flag_grab_half_height_mm;
}

/// \brief Index into `flags` of the flag with `phase == k_carried && holder == agent_id`, or
///   `std::nullopt` when `agent_id` carries none.
[[nodiscard]] inline std::optional<std::size_t> flagIndexHeldBy(std::vector<FlagState> const& flags,
                                                                std::uint64_t agent_id) {
    for (std::size_t i = 0; i < flags.size(); ++i) {
        if (flags[i].live.phase == FlagPhase::k_carried && flags[i].live.holder == agent_id)
            return i;
    }
    return std::nullopt;
}

}  // namespace unbound
