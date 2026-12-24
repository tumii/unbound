/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

/// \brief True iff `projectile_id` is minted by an agent: neither k_deployable_projectile_id_flag
///   (a turret round or a mine blast) nor k_flag_projectile_id_flag (a flag round) is set. Pure.
[[nodiscard]] constexpr bool isAgentMintedProjectileId(std::uint64_t projectile_id) {
    return (projectile_id & (game::k_deployable_projectile_id_flag | k_flag_projectile_id_flag)) ==
           0;
}

/// \brief True iff `round` is a remote agent's round for `viewer`: its id is agent-minted
///   (isAgentMintedProjectileId) and `round.spawn.owner != viewer`. Pure.
/// \detail A joined client is sent every round for which this is false and rebuilds the others
///   from fire events. A viewer without an agent passes an id no agent has.
[[nodiscard]] constexpr bool isRemoteAgentRound(ProjectileState const& round,
                                                std::uint64_t viewer) {
    return isAgentMintedProjectileId(round.spawn.id) && round.spawn.owner != viewer;
}

}  // namespace unbound
