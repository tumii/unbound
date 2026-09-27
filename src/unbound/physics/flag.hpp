#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"

// The flag: the map-side ObjectiveKind::k_flag_stand's runtime state -- data plus the pure
// predicates every consumer (the sim, the server, both renderers) shares. Depends only on core +
// world (GameMap/MapObjective), so it sits beside deployable.hpp on :types; the algorithm that
// steps a flag through a tick lives in flag_step.hpp/.cpp (:sim) instead.

namespace unbound {

/// \brief Where a flag is: `k_home` (at its own stand), `k_carried` (an agent holds it),
///   `k_flying` (thrown, dropped, or unearthed: a flag projectile in flight), `k_dropped` (planted
///   on the ground where it landed, not yet returned or unearthed).
enum class FlagPhase : std::uint8_t { k_home, k_carried, k_flying, k_dropped };

/// \brief Number of `FlagPhase` values -- the wire-decode range check (sync/serialization) rejects
///   any raw byte at/past this.
inline constexpr std::size_t k_flag_phase_count = 4;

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

/// \brief High bit of a flag projectile's id (`flagProjectileId`): bit 62 set, bit 63 clear.
/// \detail Disjoint from `k_deployable_projectile_id_flag` ids (bit 63 set) and from agent-minted
///   `(agent_id << 32) | n` ids with `agent_id < 2^30` (bit 62 clear); an agent id at or above
///   2^30 would reach this bit.
inline constexpr std::uint64_t k_flag_projectile_id_flag = std::uint64_t{1} << 62;

/// \brief The id of the `launch`-th projectile of flag `flag_index`:
///   `k_flag_projectile_id_flag | (flag_index << 32) | launch`.
/// \pre `flag_index < 2^30`.
/// \detail Distinct for distinct `(flag_index, launch)` within the precondition; bit 62 set, bit
///   63 clear. Pure.
[[nodiscard]] constexpr std::uint64_t flagProjectileId(std::size_t flag_index,
                                                       std::uint32_t launch) {
    return k_flag_projectile_id_flag | (static_cast<std::uint64_t>(flag_index) << 32) | launch;
}

/// \brief 3m tall pole -- draft "3m tall pole, 1m broad T-bar, 1m x 1m colored patch".
inline constexpr MilliMeterF64 k_flag_pole_height_mm = 3000.0 * mm;
/// \brief The T-bar's width -- see `k_flag_pole_height_mm`.
inline constexpr MilliMeterF64 k_flag_tbar_width_mm = 1000.0 * mm;
/// \brief The team-coloured patch's side -- see `k_flag_pole_height_mm`.
inline constexpr MilliMeterF64 k_flag_patch_mm = 1000.0 * mm;
/// \brief The pole's radius (engineering): the drawn pole and the flag projectile body's radius.
inline constexpr MilliMeterF64 k_flag_pole_radius_mm = 40.0 * mm;
static_assert(k_flag_pole_radius_mm == weapon::describe(weapon::ProjectileType::k_flag).radius,
              "the flag projectile body is the pole");
/// \brief Half the patch's thickness (engineering, visual only).
inline constexpr MilliMeterF64 k_flag_patch_half_thickness_mm = 20.0 * mm;

/// \brief The stand's disc radius -- draft "3m diameter circular plain".
inline constexpr MilliMeterF64 k_flag_stand_radius_mm = 1500.0 * mm;
/// \brief The stand disc's thickness (engineering, visual only -- the stand is NOT a solid).
inline constexpr MilliMeterF64 k_flag_stand_thickness_mm = 50.0 * mm;
/// \brief The socket's radius -- draft "0.3m high cylinder" (the socket's own radius is an
///   engineering choice, visual only).
inline constexpr MilliMeterF64 k_flag_socket_radius_mm = 150.0 * mm;
/// \brief The socket's height -- draft "0.3m high cylinder".
inline constexpr MilliMeterF64 k_flag_socket_height_mm = 300.0 * mm;

/// \brief Horizontal touch radius: an agent whose capsule centre is within this many mm of the
///   pole base (horizontally) touches the flag -- engineering choice, generous enough for a light
///   suit skiing past at 100 km/h to touch it in one 10 ms tick.
inline constexpr MilliMeterF64 k_flag_grab_radius_mm = 1500.0 * mm;
/// \brief Vertical touch half-height, the pole's own height -- see `k_flag_grab_radius_mm`.
inline constexpr MilliMeterF64 k_flag_grab_half_height_mm = 3000.0 * mm;

/// \brief The default unheld-return timer, 60 seconds -- draft ctf-stuff "flag respawn time shall
///   be raised to 60s".
inline constexpr NanosecondI64 k_flag_return_default_ns = 60'000'000'000 * ns;

/// \brief Height of a planted flag's centre of mass above its pole base -- draft ctf-stuff "center
///   of mass top heavy": the point a blast's push on a planted flag is evaluated at
///   (`physics/flag_step.hpp`'s `unearthPlantedFlags`), so a blast on the ground beside the flag
///   lifts it. Engineering value (the patch and T-bar sit in the top metre of the 3 m pole).
inline constexpr MilliMeterF64 k_flag_com_height_mm = 2000.0 * mm;
/// \brief Minimum magnitude the summed blast push of one tick must reach to unearth a planted
///   (`k_dropped`) flag (`physics/flag_step.hpp`'s `unearthPlantedFlags`) -- PLAN-flag-physics-2,
///   developer decision 2026-09-19, kept by PLAN-flag-as-projectile. Engineering value.
inline constexpr Speed k_flag_unearth_min_delta_mm_s = 3000.0 * mm / s;
/// \brief Minimum upward component the summed blast push of one tick must have to unearth a
///   planted flag (`unearthPlantedFlags`), so an unearthed flag leaves the ground instead of
///   landing again at once. Engineering value, PLAN-flag-physics-2 developer decision 2026-09-19.
inline constexpr Speed k_flag_unearth_min_lift_mm_s = 2000.0 * mm / s;
/// \brief Fraction of the velocity change a projectile or a blast would give a free body of the
///   flag's mass that the flag actually receives (developer 2026-09-26, "the 10% rule"; the
///   pre-refactor scales of PLAN-flag-physics-2). Read by `applyExplosionForce` (flying flag),
///   `unearthPlantedFlags` (planted flag) and `resolveProjectileCollisions` (pair pass).
inline constexpr double k_flag_impulse_scale = 0.1;
/// \brief How far straight back (horizontal, against the holder's own yaw) the held pole's foot
///   is pulled at full windup -- draft ctf-stuff "while charging the throw, flag should move
///   back".
inline constexpr MilliMeterF64 k_flag_charge_pullback_mm = 600.0 * mm;

/// \brief Launch speed of a thrown flag: the throwing arm does the same work on the flag it does on
///   a grenade (PLAN-flag-physics-2, developer decision 2026-09-19, "same arm energy": kinetic
///   energy `1/2 m v^2` held constant across the two masses), so
///   `launchSpeedMmPerSecond(weapon::k_default_arm_throw) * sqrt(grenade body mass / flag body
///   mass)`, both masses from `weapon::describe(ProjectileType)` (`k_grenade`, `k_flag`). Lower
///   than the arm's own throw speed whenever the flag body is heavier than the grenade body.
/// \detail Pure.
[[nodiscard]] inline Speed flagThrowSpeed() {
    double const grenade_mass_kg =
        weapon::describe(weapon::ProjectileType::k_grenade).mass.numerical_value_in(kg);
    double const flag_mass_kg =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    double const arm_launch_speed_mm_per_s = launchSpeedMmPerSecond(weapon::k_default_arm_throw);
    return arm_launch_speed_mm_per_s * std::sqrt(grenade_mass_kg / flag_mass_kg) * mm / s;
}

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

/// \brief Speed a kinetic ("conc") direct hit gives a carried flag along the hit direction (plus
///   the carrier's own velocity) -- PLAN-shock-payload-flag-drop, engineering value: 8 m/s, so a
///   conced flag lands a few metres away, "flies away" without being launched across the map. See
///   `physics/flag_step.hpp`'s `applyForcedFlagDrops`.
inline constexpr std::int64_t k_flag_conc_speed_mm_s = 8000;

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

/// \brief Whether an arm holding `item` may grab, return or capture a flag: true for `k_grenade`
///   and `k_protector_turret` (the normal arm, CSV "flag grabbing/retrieval is done with arm"),
///   false for `k_weapon`, `k_grapple` and `k_flag` itself.
[[nodiscard]] constexpr bool armCanHandleFlag(ArmItem item) {
    return item == ArmItem::k_grenade || item == ArmItem::k_protector_turret;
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
