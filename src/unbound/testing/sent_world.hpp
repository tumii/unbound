/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief `w` with only what a joined client with agent id `viewer` is sent of it (GameHost,
///   "Snapshots"): no explosions, and the turret and flag rounds, then the viewer's own rounds
///   (none without a viewer), each group in world order. Test-only.
/// \detail Tells the rounds apart by the id flags themselves, not through
///   unbound/kinematics/remote_round.hpp, so a test does not check that rule against itself. Every
///   agent keeps every field.
[[nodiscard]] inline WorldState sentWorld(WorldState const& w,
                                          std::optional<std::uint64_t> viewer) {
    auto const agent_minted = [](ProjectileState const& p) {
        return (p.spawn.id & game::k_deployable_projectile_id_flag) == 0 &&
               (p.spawn.id & k_flag_projectile_id_flag) == 0;
    };
    WorldState sent = w;
    sent.explosions.clear();
    sent.projectiles.clear();
    for (ProjectileState const& p : w.projectiles) {
        if (!agent_minted(p)) sent.projectiles.push_back(p);
    }
    for (ProjectileState const& p : w.projectiles) {
        if (agent_minted(p) && viewer && p.spawn.owner == *viewer) sent.projectiles.push_back(p);
    }
    return sent;
}

}  // namespace unbound
