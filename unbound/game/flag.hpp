/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/arm_item.hpp"

// What a flag is: its phases, projectile id space, geometry, grab and return rules -- the game
// definitions the sim, the server, the renderers and the serializer share.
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

/// \brief `FlagSpawn::zone_index` and `FlagEvent::zone_index` of a flag that captures no zone.
inline constexpr std::int32_t k_flag_no_zone = -1;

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

/// \brief Horizontal touch radius: an agent whose feet (`AgentBody::position`) are within this many
///   mm of the pole base (horizontally) touches the flag -- engineering choice, generous enough
///   for a light suit skiing past at 100 km/h to touch it in one 10 ms tick.
inline constexpr MilliMeterF64 k_flag_grab_radius_mm = 1500.0 * mm;
/// \brief Vertical touch half-height, the pole's own height -- see `k_flag_grab_radius_mm`.
inline constexpr MilliMeterF64 k_flag_grab_half_height_mm = 3000.0 * mm;

/// \brief The default unheld-return timer, 60 seconds.
inline constexpr NanosecondI64 k_flag_return_default_ns = 60'000'000'000 * ns;

/// \brief Height of a flag's centre of mass above its pole base: the centre of the cloth (the
///   patch hangs from the pole top, so `k_flag_pole_height_mm - k_flag_patch_mm / 2`). It is the
///   point a push on a planted flag (`plantedFlagBlastVelocityDelta`) and every shockwave push on
///   a flag (`applyShockwavePushes`) aims at; a blast on a flying flag stays at the nearest
///   hit-volume point.
inline constexpr MilliMeterF64 k_flag_com_height_mm = k_flag_pole_height_mm - k_flag_patch_mm / 2.0;
/// \brief Share of the velocity change a projectile, a blast or a shockwave part would give a
///   free body of the flag's mass that a FLYING flag receives: 0.1. Read by `applyExplosionForce`,
///   `resolveProjectileCollisions` (pair pass) and `applyShockwavePushes` (free flag rounds).
inline constexpr double k_flag_impulse_scale = 0.1;
/// \brief Share of the velocity change a blast or a shockwave part would give a free body of the
///   flag's mass that a PLANTED (`k_dropped`) flag receives: 0.05, below the flying share, so a
///   flag stuck in the ground is sturdier. Read by `plantedFlagBlastVelocityDelta` and
///   `applyShockwavePushes` (planted flags).
inline constexpr double k_planted_flag_impulse_scale = 0.05;
static_assert(0.0 < k_planted_flag_impulse_scale &&
                  k_planted_flag_impulse_scale < k_flag_impulse_scale &&
                  k_flag_impulse_scale <= 1.0,
              "a planted flag takes a positive share below the flying share, which is at most 1");
/// \brief The least angle above its plant plane a planted flag's summed push must point to lift
///   it out (`plantedFlagLaunchVelocity`): 10 degrees. A push into the plane, along it or within
///   this angle above it is cancelled whole.
inline constexpr DegreeI32 k_flag_unearth_min_elevation = 10 * deg;

/// \brief Speed a kinetic ("conc") direct hit adds to a carried flag on top of the carrier's
///   velocity before the hit, at `k_flag_conc_elevation_deg` above the grenade's heading: 7200
///   mm/s, so on level ground the flag of a resting carrier lands about 5 m from where it was hit
///   (5162 mm measured). See `physics/flag_step.hpp`'s `applyForcedFlagDrops`.
inline constexpr std::int64_t k_flag_conc_speed_mm_s = 7200;

/// \brief The conc kick's elevation above the horizontal, in degrees: 45.
inline constexpr double k_flag_conc_elevation_deg = 45.0;

/// \brief Whether an arm holding `item` may grab, return or capture a flag: true for
///   `k_grenade`, `k_protector_turret` and `k_marker_turret` (the normal arm; a deployable still
///   uses the utility arm), false for `k_weapon`, `k_grapple` and `k_flag` itself.
[[nodiscard]] constexpr bool armCanHandleFlag(ArmItem item) {
    return item == ArmItem::k_grenade || item == ArmItem::k_protector_turret ||
           item == ArmItem::k_marker_turret;
}

}  // namespace game
}  // namespace unbound
