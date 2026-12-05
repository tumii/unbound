/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstddef>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"

// Whether an agent's buckler is up and whether it blocks a hit: the one definition the sim, the
// left-hand rule and the drawing share. Pure functions of the state.
namespace unbound {

/// \brief Whether `state`'s buckler is up: `state.live.melee.deployed` and the melee slot's
///   weapon is `k_buckler`. Setup included (the buckler is up from its deploy commit on). False
///   for every other melee weapon, whatever `deployed` says. Pure.
[[nodiscard]] inline bool bucklerUp(PlayerState const& state) {
    return state.live.melee.deployed &&
           state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] ==
               weapon::WeaponType::k_buckler;
}

/// \brief Whether `state`'s buckler blocks at `now`: `bucklerUp(state)`,
///   `state.live.melee.deployed_at` set and `now - *deployed_at >= k_buckler_setup`
///   (game/buckler.hpp).
/// \detail False through the setup, true from the tick `deployed_at + k_buckler_setup` on. A `now`
/// before `deployed_at` is false; `deployed_at` unset is false.
///   Pure.
[[nodiscard]] inline bool bucklerBlocking(PlayerState const& state, TickPoint now) {
    std::optional<TickPoint> const& deployed_at = state.live.melee.deployed_at;
    return bucklerUp(state) && deployed_at.has_value() && now - *deployed_at >= k_buckler_setup;
}

/// \brief The buckler dome's centre in world mm: the feet `state.live.body.position` raised by
///   half the suit capsule's height (`suitCapsule(suit).heightMm() / 2`), the capsule centre.
///   x and y are the feet's. Pure.
[[nodiscard]] inline Vec3<double> bucklerCentreMm(PlayerState const& state) {
    double const half_height_mm =
        suitCapsule(state.spawn.suit_type).heightMm().numerical_value_in(mm) * 0.5;
    return Vec3<double>{
        static_cast<double>(state.live.body.position.x.numerical_value_in(mm)),
        static_cast<double>(state.live.body.position.y.numerical_value_in(mm)),
        static_cast<double>(state.live.body.position.z.numerical_value_in(mm)) + half_height_mm};
}

/// \brief Whether a hit arriving from `toward_source_mm` lies in `state`'s buckler half:
///   `|toward_source_mm| >= 1` and `dot(aimDirFromViewAngles(state), toward_source_mm) > 0`.
/// \detail `toward_source_mm` points from `bucklerCentreMm(state)` toward where the hit comes
///   from; its length does not matter beyond the 1 mm floor (shorter is uncovered). The boundary
///   plane (`dot == 0`) is uncovered. Reads only the view angles (pitch included: looking up
///   covers from above). Does not read `deployed`: callers combine it with `bucklerBlocking`.
///   Pure.
[[nodiscard]] inline bool bucklerCovers(PlayerState const& state,
                                        Vec3<double> const& toward_source_mm) {
    double const length_mm = std::sqrt(toward_source_mm.x * toward_source_mm.x +
                                       toward_source_mm.y * toward_source_mm.y +
                                       toward_source_mm.z * toward_source_mm.z);
    if (length_mm < 1.0) return false;
    Vec3<double> const view = aimDirFromViewAngles(state);
    return view.x * toward_source_mm.x + view.y * toward_source_mm.y + view.z * toward_source_mm.z >
           0.0;
}

}  // namespace unbound
