/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {

/// \brief How long the render side keeps a trail's history, and the app side an ended round: at
///   least the longest per-kind trail window (`render/visuals.hpp`'s `trailWindowNsForProjectile`,
///   the rail slug's 1.5 s), so a trail can always fade smoothly to its oldest edge.
inline constexpr std::int64_t k_trail_history_retention_ns = 1'500'000'000;

/// \brief A round that existed in the simulation and is gone, as the render side needs it to
///   draw its whole path: where it left, where it ended, and when.
/// \detail Filled by `session/round_ledger.hpp`'s `RoundLedger`; consumed by both renderers through
///   `FrameScene::ended_rounds` and `render/visuals.hpp`'s `mergeEndedRound`.
struct EndedRound {
    std::uint64_t id = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> muzzle;            ///< its spawn.origin (where it was fired from)
    TickPoint spawn_tick = tickFromNanos(0);  ///< its spawn_timestamp
    Vec3Point<ExactLength> end_position;      ///< position of its last observed state
    TickPoint end_tick = tickFromNanos(0);    ///< the world tick of its last observed state
    std::uint64_t owner = 0;                  ///< its `ProjectileSpawn::owner`
    std::uint8_t owner_team = 0;              ///< its `ProjectileSpawn::owner_team`
};

}  // namespace unbound
