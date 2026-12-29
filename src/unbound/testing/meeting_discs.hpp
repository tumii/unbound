/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief The owner of the discs addMeetingDiscs adds: an agent no test world holds.
inline constexpr std::uint64_t k_meeting_discs_owner = 99;

/// \brief Adds two discs of an absent agent, high up, that meet `ticks` ticks from now. No client
///   foresees their end, since it flies each round by itself.
/// \pre `ticks` is above 0, and no round of `world` has k_meeting_discs_owner's id at an index at
///   or above the current number of rounds.
/// \detail Ids are `(k_meeting_discs_owner << 32) | <index in world.projectiles>`.
inline void addMeetingDiscs(WorldState& world, std::int64_t ticks) {
    constexpr std::int64_t k_speed_mm_s = 10'000;
    std::int64_t const reach_mm = k_speed_mm_s * ticks * k_test_tick_ns / 1'000'000'000;
    for (std::int64_t const side : {-1, 1}) {
        ProjectileState p;
        p.spawn.id = (k_meeting_discs_owner << 32) | world.projectiles.size();
        p.spawn.owner = k_meeting_discs_owner;
        p.spawn.weapon = weapon::WeaponType::k_disc_launcher_m;
        p.spawn.origin = Vec3Point<ExactLength>{(side * reach_mm - 300'000) * mm, 0 * mm,
                                                (400'000 + 1'000 * ticks) * mm};
        p.live.position = p.spawn.origin;
        p.live.prev_position = p.spawn.origin;
        p.live.velocity = Vec3<ExactSpeed>{-side * k_speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
        world.projectiles.push_back(p);
    }
}

}  // namespace unbound
