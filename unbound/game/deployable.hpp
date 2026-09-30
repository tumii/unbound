#pragma once

#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"

// What a deployable is: its kinds, the mine's numbers and the deployable projectile id space --
// the game definitions the sim, the server, the renderers and the serializer share. The runtime
// state (DeployableState) and the queries over it stay in physics/deployable.hpp.

namespace unbound {
inline namespace game {

/// \brief What a deployable is: `k_box` (a plain destructible block, the tutorial's), `k_mine`
///   (a settled hover mine or a placed ground mine: explodes with the grenade yield),
///   `k_protector_turret` (tracks and shoots hostile large projectiles within 10 m), or
///   `k_marker_turret` (PLAN-arm-aim-aids: lasers and marks the closest visible hostile agent
///   within 100 m).
enum class DeployableKind : std::uint8_t { k_box, k_mine, k_protector_turret, k_marker_turret };

/// \brief Number of `DeployableKind` values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_deployable_kind_count = 4;

/// \brief A 30cm-radius, 10cm-thick disc for a mine (engineering choice): CSV "model es 30cm
///   Radius disc".
inline constexpr MilliMeterF64 k_mine_radius_mm = 300.0 * mm;
/// \brief Half the mine disc's thickness -- see `k_mine_radius_mm`.
inline constexpr MilliMeterF64 k_mine_half_thickness_mm = 50.0 * mm;

/// \brief The mine's capture radius, as a percent of the grenade blast radius (draft: "once they
///   were in 80% of its blast radius"). PLAN-mine-behaviour: arming is now purely timed
///   (`k_mine_arm_delay_ns`), so this fraction no longer gates arming itself -- it gates
///   `DeployableState::mine_alert` and the retreat-detonate rule instead (see `stepMine`).
inline constexpr int k_mine_arm_fraction_percent = 80;
/// \brief Time from creation (placement or settling) until an armed mine's timer expires -- draft
///   "arm after 3s (blink red once, beep once)". See `stepMine`.
inline constexpr NanosecondI64 k_mine_arm_delay_ns = 3'000'000'000 * ns;

/// \brief A mine's hitpoints: CSV "explodes on ... damage" -- any hit destroys it.
inline constexpr std::int32_t k_mine_hitpoints = 1;

/// \brief Radius of the marker turret's emitter ball, which rests on the top face of its box
///   (developer 2026-09-30: "ball of 5cm radius ontop").
inline constexpr MilliMeterF64 k_marker_emitter_radius_mm = 50.0 * mm;
/// \brief High bit of a deployable-minted projectile id (`deployableProjectileId`), keeping that
///   id space disjoint from every agent-minted `(agent_id << 32) | n` id (agent ids stay `< 2^31`
///   in practice).
inline constexpr std::uint64_t k_deployable_projectile_id_flag = 1ull << 63;

/// \brief The stable id of the `counter`-th round deployable `deployable_id` fires:
///   `k_deployable_projectile_id_flag | (deployable_id << 32) | counter`, disjoint from every
///   agent-minted `(agent_id << 32) | n` id.
/// \pre `deployable_id < 2^31`.
[[nodiscard]] constexpr std::uint64_t deployableProjectileId(std::uint64_t deployable_id,
                                                             std::uint32_t counter) {
    return k_deployable_projectile_id_flag | (deployable_id << 32) | counter;
}

}  // namespace game
}  // namespace unbound
