/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/structure/structure_primitive.hpp"

// Pure geometry and counts over the deployable datum that the sim and presentation both read,
// including the solid a deployable presents to the structure queries (a world StructurePrimitive).
namespace unbound {

/// \brief The solid half extents each kind is created with: mine {300, 300, 50} mm (a 30 cm disc
///   10 cm thick), protector {500, 500, 500} mm (50 cm tower + 50 cm hemisphere, 1 m cube),
///   marker {150, 150, 100} mm (a flat 30 x 30 x 20 cm box; its emitter ball sits on top and is
///   not part of the solid), box {0, 0, 0} (the caller decides). Pure.
[[nodiscard]] constexpr Vec3<ExactLength> deployableHalfExtents(DeployableKind kind) {
    switch (kind) {
        case DeployableKind::k_mine:
            return Vec3<ExactLength>{exactLengthFromMm(300), exactLengthFromMm(300),
                                     exactLengthFromMm(50)};
        case DeployableKind::k_protector_turret:
            return Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500),
                                     exactLengthFromMm(500)};
        case DeployableKind::k_marker_turret:
            return Vec3<ExactLength>{exactLengthFromMm(150), exactLengthFromMm(150),
                                     exactLengthFromMm(100)};
        case DeployableKind::k_box:
            return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0),
                                     exactLengthFromMm(0)};
    }
    return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0), exactLengthFromMm(0)};
}

/// \brief The marker turret's laser emitter: the centre of its emitter ball, `center + (0, 0,
///   half_extents.z + k_marker_emitter_radius_mm)` (the ball rests on the top face). Pure.
[[nodiscard]] inline Vec3<Length> markerEmitterPoint(DeployableState const& turret) {
    return Vec3<Length>{
        turret.live.center.x, turret.live.center.y,
        turret.live.center.z + turret.spawn.half_extents.z + k_marker_emitter_radius_mm};
}

/// \brief The unit direction the turret's emitter aims along: `aimDirFromYawPitch(y, p)`
///   (common/angle.hpp, `(cos p cos y, cos p sin y, sin p)`, + pitch up) with
///   `y = yawFromQuantum(aim_yaw)` and `p = pitchFromQuantum(aim_pitch)`. Pure.
[[nodiscard]] inline Vec3<double> markerAimDirection(DeployableState const& turret) {
    return aimDirFromYawPitch(yawFromQuantum(turret.live.aim_yaw),
                              pitchFromQuantum(turret.live.aim_pitch));
}

/// \brief Count of live (`hitpoints > 0`) deployables of `kind` in `deployables` owned by
///   `owner`, saturating at 255 rather than wrapping.
/// \detail Feeds two consumers off the one count: `stepWorld`'s arm-pouch refill cap (the live
///   placed items the pouch is tied to: mines, marker turrets) and the HUD arm row's own
///   crossed-out pips (`app::HudStateInput::live_owned_placed`). Pure: a plain data query, not
///   part of the simulation kernel proper.
[[nodiscard]] inline std::uint8_t liveDeployableCountForOwner(
    std::span<DeployableState const> deployables, std::uint64_t owner, DeployableKind kind) {
    std::size_t count = 0;
    for (DeployableState const& d : deployables) {
        if (d.spawn.kind == kind && d.spawn.owner == owner && d.live.hitpoints > 0) ++count;
    }
    return static_cast<std::uint8_t>(std::min<std::size_t>(count, 255));
}

/// \brief The number of live (`hitpoints > 0`) mines `owner` placed in `deployables`, saturating
///   at 255: `liveDeployableCountForOwner(deployables, owner, DeployableKind::k_mine)`. Pure.
[[nodiscard]] inline std::uint8_t liveMineCountForOwner(
    std::vector<DeployableState> const& deployables, std::uint64_t owner) {
    return liveDeployableCountForOwner(deployables, owner, DeployableKind::k_mine);
}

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
/// \todo ISSUE 26-09-26-06 Protector mine predicates and arm pouch extension
/// \todo ISSUE 26-09-20-13 Deployable/mine physics doc, include and test nits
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

/// \brief The solid a deployable presents to the kernel: a StructureKind::k_box at `center`,
///   half extents and yaw (yawFromQuantum) copied over, every arc field left default.
/// \detail Pure, exact (int mm -> double mm). The one place a deployable's solid is built: the
///   physics structure queries read deployables only through it, and render draws the same box.
[[nodiscard]] inline StructurePrimitive deployableSolid(DeployableState const& deployable) {
    StructurePrimitive solid;
    solid.kind = StructureKind::k_box;
    solid.center_x_mm = static_cast<double>(toMillimeters(deployable.live.center.x));
    solid.center_y_mm = static_cast<double>(toMillimeters(deployable.live.center.y));
    solid.center_z_mm = static_cast<double>(toMillimeters(deployable.live.center.z));
    solid.yaw_rad = yawFromQuantum(deployable.spawn.yaw);
    solid.half_x_mm = static_cast<double>(toMillimeters(deployable.spawn.half_extents.x));
    solid.half_y_mm = static_cast<double>(toMillimeters(deployable.spawn.half_extents.y));
    solid.half_z_mm = static_cast<double>(toMillimeters(deployable.spawn.half_extents.z));
    return solid;
}

}  // namespace unbound
