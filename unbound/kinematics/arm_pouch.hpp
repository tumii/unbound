/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Which live placed items an arm's pouch is tied to: the arm rules (game/arm.hpp) over the
// deployable counts (kinematics/deployable.hpp), apart from the deployable data and geometry.

#include <cstdint>
#include <span>

#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/state/deployable.hpp"

namespace unbound {

/// \brief Whether the pouch of an arm holding `item` with `arm_weapon` is tied to live placed
///   items: `armCarriesMines(item, arm_weapon) || item == ArmItem::k_marker_turret` -- exactly the
///   arms for which `livePlacedCountForArm` can be non-zero.
/// \pre `arm_weapon` is a valid `weapon::WeaponType` (below `k_count`). Pure.
[[nodiscard]] constexpr bool armPouchTiedToPlaced(ArmItem item, weapon::WeaponType arm_weapon) {
    return armCarriesMines(item, arm_weapon) || item == ArmItem::k_marker_turret;
}

/// \brief The live placed items an arm of `owner` holding `item` with `arm_weapon` is tied to:
///   `liveDeployableCountForOwner(deployables, owner, k_mine)` while `armCarriesMines(item,
///   arm_weapon)`, `liveDeployableCountForOwner(deployables, owner, k_marker_turret)` while
///   `item == ArmItem::k_marker_turret`, else 0.
/// \pre `arm_weapon` is a valid `weapon::WeaponType` (below `k_count`): `armCarriesMines` reads
///   its catalogue row.
/// \detail The one count both the arm-pouch refill cap (`stepWorld` passes it to `step` as
///   `live_owned_placed_count`) and the HUD arm row's crossed-out pips
///   (`app::HudStateInput::live_owned_placed`) read. The protector is not tied: a new protector
///   destroys the owner's old one instead. Pure.
[[nodiscard]] inline std::uint8_t livePlacedCountForArm(
    std::span<DeployableState const> deployables, std::uint64_t owner, ArmItem item,
    weapon::WeaponType arm_weapon) {
    if (armCarriesMines(item, arm_weapon)) {
        return liveDeployableCountForOwner(deployables, owner, DeployableKind::k_mine);
    }
    if (item == ArmItem::k_marker_turret) {
        return liveDeployableCountForOwner(deployables, owner, DeployableKind::k_marker_turret);
    }
    return 0;
}

}  // namespace unbound
