/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/beams.hpp"

#include <algorithm>
#include <cstddef>

#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/projectile.hpp"

namespace unbound {

std::vector<RoundBeam> roundBeams(std::span<ProjectileState const> projectiles,
                                  std::span<EndedRound const> ended_rounds) {
    std::vector<RoundBeam> beams;
    for (ProjectileState const& p : projectiles) {
        weapon::ProjectileType const kind = projectileBody(p);
        if (!isBeamProjectile(kind)) continue;
        beams.push_back(RoundBeam{p.spawn.id, p.spawn.origin, p.live.position,
                                  p.spawn.spawn_timestamp, kind, p.spawn.owner,
                                  p.spawn.owner_team});
    }
    auto const live_end = static_cast<std::ptrdiff_t>(beams.size());
    for (EndedRound const& r : ended_rounds) {
        weapon::ProjectileType const kind = weapon::projectile(r.weapon);
        if (!isBeamProjectile(kind)) continue;
        bool const emitted = std::any_of(beams.begin(), beams.begin() + live_end,
                                         [&](RoundBeam const& b) { return b.round_id == r.id; });
        if (emitted) continue;
        beams.push_back(
            RoundBeam{r.id, r.muzzle, r.end_position, r.spawn_tick, kind, r.owner, r.owner_team});
    }
    return beams;
}

}  // namespace unbound
