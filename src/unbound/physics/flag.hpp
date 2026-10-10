#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/flag.hpp"

// The flag: the map-side ObjectiveKind::k_flag_stand's runtime state -- data plus the pure
// predicates every consumer (the sim, the server, both renderers) shares. The flag's definitions
// (phases, geometry, grab/return rules, throw speed) live in unbound/game/flag.hpp; this header
// adds the world state over them and depends on core, world (GameMap/MapObjective),
// //unbound/common and //unbound/game, so it sits beside deployable.hpp on :types; the algorithm
// that steps a flag through a tick lives in flag_step.hpp/.cpp (:sim) instead.

namespace unbound {

/// \brief One flag: the element type of `WorldState::flags`, one per `ObjectiveKind::k_flag_stand`
///   objective of the map, in objective order (`initialFlags`).
/// \detail Fixed-point like `PlayerState`. `position` is the pole base: equals `stand` while
///   `k_home`, the holder's `position` while `k_carried`, its flag projectile's centre minus the
///   flag body radius in z while `k_flying` (mirrored by `physics/flag_step.hpp`'s `advanceFlags`),
///   the point it landed on while `k_dropped`. A `k_dropped` flag's `position` never changes on
///   its own; only an unearthing blast or a grapple pull makes it `k_flying` again (a new flag
///   projectile). `holder` is meaningful only while `k_carried` (0 is a valid id: the host's own
///   ego); `velocity` while `k_flying` (its projectile's); a `k_dropped` flag's `velocity` is zero;
///   `return_remaining_ns` only while `k_flying`/`k_dropped`.
/// \todo ISSUE 26-09-13-07 Flag physics header docs and include hygiene
struct FlagState {
    std::uint8_t team_id = 1;
    FlagPhase phase = FlagPhase::k_home;
    Vec3Point<ExactLength> stand;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    std::uint64_t holder = 0;
    NanosecondI64 return_remaining_ns = 0 * ns;
    /// Launches of this flag so far; while `k_flying` its projectile is
    /// `flagProjectileId(index, launches)`. Only `launchFlagProjectile` changes it (+1, wrapping
    /// at 2^32). Rides the wire.
    std::uint32_t launches = 0;
    /// The tick of this flag's last grab (`resolveFlagTouches` GRAB); `nullopt` until the first.
    /// Presentation only (the utility arm's pull-in); no sim rule reads it. Rides the wire.
    std::optional<TickPoint> grabbed_at;
    /// Where the flag stood or lay (`position`) the tick it was last grabbed; meaningful only
    /// while `grabbed_at` is set. Presentation only; rides the wire.
    Vec3Point<ExactLength> grabbed_from;
};

/// \brief Whether an agent on `agent_team` may grab or return `flag` by touch: `k_home` or
///   `k_dropped` of another team (team 0 is another team to every flag), or `k_dropped` of its
///   own team. False for `k_carried` and `k_flying`. The GRAB-or-RETURN target rule of
///   `resolveFlagTouches`. Pure.
[[nodiscard]] constexpr bool flagHandleable(FlagState const& flag, std::uint8_t agent_team) {
    bool const free = flag.phase == FlagPhase::k_home || flag.phase == FlagPhase::k_dropped;
    if (flag.team_id != agent_team) return free;
    return flag.phase == FlagPhase::k_dropped;
}

/// \brief The velocity correction a carried flag adds to its carrier over one tick: the pair
///   moves as one body of `suit_mass + m`, the flag contributing inertia against the suit's own
///   non-gravity velocity change and its own quadratic air drag:
///   `-(m / (suit_mass + m)) * (dv_non_gravity + c * |velocity| * velocity * dt)`, with `m` and `c`
///   the `k_flag` body's mass and air drag (`weapon::describe(ProjectileType::k_flag)`;
///   one mass everywhere).
/// \pre `suit_mass > 0`; `dt > 0`.
/// \detail `velocity` is the carrier's velocity at the start of the tick; `dv_non_gravity` is the
///   suit's own velocity change this tick with gravity's own `g * dt` removed whenever the
///   caller's `accel` actually carried gravity at full, uncancelled strength that tick -- the
///   caller passes the full change, unmodified, whenever gravity was instead already cancelled or
///   partly cancelled by a ground/attach reaction or an outright jetting cancel (physics_world.hpp
///   step()'s own doc names exactly which states those are). Zero `velocity` and zero
///   `dv_non_gravity` give zero. The result always opposes `dv_non_gravity` and `velocity`; its
///   magnitude never exceeds `|dv_non_gravity| + c |v|^2 dt`. Pure.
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

/// \brief One `FlagState` at home per `ObjectiveKind::k_flag_stand` objective of `map`, in the
///   objectives' own order, `team_id` and `stand` copied from the objective (x/y/z rounded to mm).
/// \detail Every other objective kind is skipped. A map with no objectives yields an empty vector.
///   Pure.
[[nodiscard]] inline std::vector<FlagState> initialFlags(GameMap const& map) {
    std::vector<FlagState> flags;
    for (MapObjective const& objective : map.objectives) {
        if (objective.kind != ObjectiveKind::k_flag_stand) continue;
        FlagState flag;
        flag.team_id = objective.team_id;
        Vec3Point<ExactLength> const point{
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.x_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.y_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(objective.z_mm)))};
        flag.stand = point;
        flag.position = point;
        flags.push_back(flag);
    }
    return flags;
}

/// \brief Whether an agent whose capsule centre is at `agent_position` touches `flag`: the
///   horizontal distance from `flag.position` is `<= k_flag_grab_radius_mm` AND the vertical
///   distance is `<= k_flag_grab_half_height_mm`. Both bounds inclusive. Pure; ignores phase.
[[nodiscard]] inline bool flagTouches(FlagState const& flag,
                                      Vec3Point<ExactLength> const& agent_position) {
    Vec3<Length> const flag_pos{flag.position.x, flag.position.y, flag.position.z};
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
        if (flags[i].phase == FlagPhase::k_carried && flags[i].holder == agent_id) return i;
    }
    return std::nullopt;
}

}  // namespace unbound
