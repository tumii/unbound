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
};

/// \brief How far straight back (horizontal, against the holder's own yaw) the held pole's foot
///   is pulled at full windup -- draft ctf-stuff "while charging the throw, flag should move
///   back".
inline constexpr MilliMeterF64 k_flag_charge_pullback_mm = 600.0 * mm;

/// \brief The velocity correction a carried flag adds to its carrier over one tick: the pair
///   moves as one body of `suit_mass + m`, the flag contributing inertia against the suit's own
///   non-gravity velocity change and its own quadratic air drag:
///   `-(m / (suit_mass + m)) * (dv_non_gravity + c * |velocity| * velocity * dt)`, with `m` and `c`
///   the `k_flag` body's mass and air drag (`weapon::describe(ProjectileType::k_flag)`,
///   PLAN-flag-carrier-load, one mass everywhere since PLAN-flag-as-projectile).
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

/// \brief The held pole's own lean direction from `pole_bottom` (unnormalized weights along the
///   YAW-ONLY frame's `forward`/`right`/`up` -- `physics/flag_pose.hpp`'s `heldFlagPose`,
///   independent of the holder's view pitch -- normalized then scaled by `k_flag_pole_height_mm`
///   to place `pole_top`) -- engineering choice (developer finding 2026-09-13: "leaning up and
///   forward"; unchanged by PLAN-flag-physics' re-anchor to the throwing arm's hand, draft
///   ctf-stuff "attach pole and decouple from view port"). PLAN-weapon-presentation retuned all
///   three (measured with a throwaway driver against `flag_pose.hpp`'s `projectedPatchFraction`,
///   the same "no closed form" situation `arm_pose.hpp`'s own pacing constants document) so the
///   patch covers ~5% of a level, 90-degree, 16:9 frame on the medium suit -- more looking up,
///   less looking down.
/// \detail Measured (and only valid) against `heldFlagPose`'s foot at the flag's own dedicated
///   carry hand, i.e. a holder with `arm_item == ArmItem::k_flag`
///   (`arm_pose.hpp`'s `armKeyframes(ArmItem::k_flag)`, "above and behind the right shoulder") --
///   `heldFlagPose`'s own `\pre`. Fed the pole foot of a DIFFERENT `arm_item`'s own hand instead
///   (e.g. the default-constructed `ArmItem::k_grenade` idle fold, well below and behind the
///   root rather than above it), these same weights place the patch two to three times closer to
///   the eye than the Numbers-table figure, since the two hands sit at very different distances
///   from the eye and no single lean direction reconciles both -- there is no shared retuning of
///   these three weights that keeps both bands (verified: a grid search over the weights' own
///   ratios found none). A caller after the plan's own pinned percentage must use the flag's own
///   carry hand, not any other item's.
inline constexpr double k_flag_held_lean_forward_weight = 0.8;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_right_weight = 0.2;
/// \brief See `k_flag_held_lean_forward_weight`.
inline constexpr double k_flag_held_lean_up_weight = 0.5;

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
