/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

/// \brief One beam-kind round (isBeamProjectile of its body), live or ended, as a world segment:
///   from where it was fired (`start`) to where it is or ended (`end`).
struct RoundBeam {
    std::uint64_t round_id = 0;
    Vec3Point<ExactLength> start;
    Vec3Point<ExactLength> end;
    TickPoint spawn_tick = tickFromNanos(0);
    weapon::ProjectileType kind = weapon::ProjectileType::k_rail_slug;
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
    friend bool operator==(RoundBeam const&, RoundBeam const&) = default;
};

/// \brief The beams of one frame: every beam-kind round of `projectiles` and `ended_rounds`.
/// \detail First one RoundBeam per `projectiles` entry `p` with
///   isBeamProjectile(projectileBody(p)), in order: `start = p.spawn.origin`, `end =
///   p.live.position`, `spawn_tick = p.spawn.spawn_timestamp`, `kind = projectileBody(p)`,
///   `owner`/`owner_team` from `p.spawn`, whatever `p.live.should_despawn` is. Then one per
///   `ended_rounds` entry `r` with isBeamProjectile(weapon::projectile(r.weapon)) whose `r.id` is
///   not the id of a beam emitted from `projectiles`, in order: `start = r.muzzle`, `end =
///   r.end_position`, `spawn_tick = r.spawn_tick`, `kind = weapon::projectile(r.weapon)`,
///   `owner`/`owner_team` from `r`. Rounds of other kinds, flags included, give nothing. No age
///   filter and no cap (callers fade and cap). Empty inputs give an empty result. Pure.
[[nodiscard]] std::vector<RoundBeam> roundBeams(std::span<ProjectileState const> projectiles,
                                                std::span<EndedRound const> ended_rounds);

}  // namespace unbound
