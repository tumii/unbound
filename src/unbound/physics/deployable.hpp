#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/state/deployable.hpp"

namespace unbound {

/// \brief The solid a deployable presents to the kernel: a StructureKind::k_box at `center`,
///   half extents and yaw (yawFromQuantum) copied over, every arc field left default.
/// \detail Pure, exact (int mm -> double mm). This is the ONLY bridge between a deployable and
///   the structure queries; nothing else in physics reads DeployableState's geometry.
[[nodiscard]] inline StructurePrimitive deployableSolid(DeployableState const& deployable) {
    StructurePrimitive solid;
    solid.kind = StructureKind::k_box;
    solid.center_x_mm = static_cast<double>(toMillimeters(deployable.spawn.center.x));
    solid.center_y_mm = static_cast<double>(toMillimeters(deployable.spawn.center.y));
    solid.center_z_mm = static_cast<double>(toMillimeters(deployable.spawn.center.z));
    solid.yaw_rad = yawFromQuantum(deployable.spawn.yaw);
    solid.half_x_mm = static_cast<double>(toMillimeters(deployable.spawn.half_extents.x));
    solid.half_y_mm = static_cast<double>(toMillimeters(deployable.spawn.half_extents.y));
    solid.half_z_mm = static_cast<double>(toMillimeters(deployable.spawn.half_extents.z));
    return solid;
}

}  // namespace unbound
