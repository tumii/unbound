#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"

// What a flag is: its phases, projectile id space, geometry, grab and return rules and how hard it
// is thrown -- the game definitions the sim, the server, the renderers and the serializer share.
// The runtime state (FlagState) and the predicates over it stay in physics/flag.hpp.

namespace unbound {
inline namespace game {

/// \brief Where a flag is: `k_home` (at its own stand), `k_carried` (an agent holds it),
///   `k_flying` (thrown, dropped, or unearthed: a flag projectile in flight), `k_dropped` (planted
///   on the ground where it landed, not yet returned or unearthed).
enum class FlagPhase : std::uint8_t { k_home, k_carried, k_flying, k_dropped };

/// \brief Number of `FlagPhase` values -- the wire-decode range check (sync/serialization) rejects
///   any raw byte at/past this.
inline constexpr std::size_t k_flag_phase_count = 4;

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

/// \brief 3m tall pole (with a 1m broad T-bar and a 1m x 1m colored patch).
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

/// \brief The stand's disc radius (a 3 m diameter circular plain).
inline constexpr MilliMeterF64 k_flag_stand_radius_mm = 1500.0 * mm;
/// \brief The stand disc's thickness (engineering, visual only -- the stand is NOT a solid).
inline constexpr MilliMeterF64 k_flag_stand_thickness_mm = 50.0 * mm;
/// \brief The socket's radius (an engineering choice, visual only).
inline constexpr MilliMeterF64 k_flag_socket_radius_mm = 150.0 * mm;
/// \brief The socket's height (a 0.3m high cylinder).
inline constexpr MilliMeterF64 k_flag_socket_height_mm = 300.0 * mm;

/// \brief Horizontal touch radius: an agent whose capsule centre is within this many mm of the
///   pole base (horizontally) touches the flag -- engineering choice, generous enough for a light
///   suit skiing past at 100 km/h to touch it in one 10 ms tick.
inline constexpr MilliMeterF64 k_flag_grab_radius_mm = 1500.0 * mm;
/// \brief Vertical touch half-height, the pole's own height -- see `k_flag_grab_radius_mm`.
inline constexpr MilliMeterF64 k_flag_grab_half_height_mm = 3000.0 * mm;

/// \brief The default unheld-return timer, 60 seconds.
inline constexpr NanosecondI64 k_flag_return_default_ns = 60'000'000'000 * ns;

/// \brief Height of a flag's centre of mass above its pole base. It is the point the unearth push
///   on a planted flag aims at (`plantedFlagBlastVelocityDelta`); a flying flag's push stays at the
///   nearest hit-volume point. Engineering value (the patch and T-bar sit in the top metre of the
///   3 m pole).
inline constexpr MilliMeterF64 k_flag_com_height_mm = 2000.0 * mm;
/// \brief The magnitude the summed blast push of one tick must exceed to unearth a planted
///   (`k_dropped`) flag (`physics/flag_step.hpp`'s `unearthPlantedFlags`), and which the push then
///   spends: the unearthed flag leaves with `k_flag_unearth_excess_scale` of the push's magnitude
///   minus this value. A weapon whose peak push on the flag is at or below this value never
///   unearths a flag with a single blast. 15 m/s: a disc beside the pole unearths, a single grenade
///   does not.
inline constexpr Speed k_flag_unearth_min_delta_mm_s = 15000.0 * mm / s;
/// \brief The fraction of the push's excess over `k_flag_unearth_min_delta_mm_s` an unearthed flag
///   leaves with (`unearthPlantedFlags`). In (0, 1]; 0.25 launches the flag at 25% of the excess.
inline constexpr double k_flag_unearth_excess_scale = 0.25;
/// \brief Minimum upward component the summed blast push of one tick (before the
///   `k_flag_unearth_min_delta_mm_s` deduction) must have to unearth a planted flag
///   (`unearthPlantedFlags`): a gate on the push's direction, so a sideways blast does not unearth
///   it; it is not deducted.
inline constexpr Speed k_flag_unearth_min_lift_mm_s = 2000.0 * mm / s;
/// \brief Fraction of the velocity change a projectile or a blast would give a free body of the
///   flag's mass that the flag actually receives (a 10% share). Read by `applyExplosionForce`
///   (flying flag), `unearthPlantedFlags` (planted flag) and `resolveProjectileCollisions` (pair
///   pass).
inline constexpr double k_flag_impulse_scale = 0.1;

/// \brief Share of the velocity change a blast or a shockwave part would give a free body of the
///   flag's mass that a PLANTED (`k_dropped`) flag receives: 0.1, below the flying share, so a flag
///   stuck in the ground is sturdier. Read by `plantedFlagBlastVelocityDelta` and
///   `applyShockwavePushes` (planted flags).
inline constexpr double k_planted_flag_impulse_scale = 0.1;
/// \brief The least angle above its plant plane a planted flag's summed push must point to lift
///   it out (`plantedFlagLaunchVelocity`): 10 degrees. A push into the plane, along it or within
///   this angle above it is cancelled whole.
inline constexpr DegreeI32 k_flag_unearth_min_elevation = 10 * deg;

/// \brief Launch speed of a thrown flag: the throwing arm does the same work on the flag it does on
///   a grenade (kinetic energy
///   `1/2 m v^2` held constant across the two masses), so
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

/// \brief Speed a kinetic ("conc") direct hit gives a carried flag along the hit direction (plus
///   the carrier's own velocity) -- engineering value: 8 m/s, so a
///   conced flag lands a few metres away, "flies away" without being launched across the map. See
///   `physics/flag_step.hpp`'s `applyForcedFlagDrops`.
inline constexpr std::int64_t k_flag_conc_speed_mm_s = 8000;

/// \brief Whether an arm holding `item` may grab, return or capture a flag: true for
///   `k_grenade`, `k_protector_turret` and `k_marker_turret` (the normal arm; a deployable still
///   uses the utility arm), false for `k_weapon`, `k_grapple` and `k_flag` itself.
[[nodiscard]] constexpr bool armCanHandleFlag(ArmItem item) {
    return item == ArmItem::k_grenade || item == ArmItem::k_protector_turret ||
           item == ArmItem::k_marker_turret;
}

}  // namespace game
}  // namespace unbound
