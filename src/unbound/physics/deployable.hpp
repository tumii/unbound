#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/world/structure_primitive.hpp"

namespace unbound {

/// \brief One placed, static, destructible box: the element type of WorldState::deployables.
/// \detail Fixed-point like PlayerState: `center` is an exact-mm affine point, `half_extents`
///   exact mm (> 0 on every axis), `yaw` a quantized turn (core/angle.hpp, 65536 units per
///   circle) about world +z. `hitpoints` never regenerates; `shield` regenerates toward
///   `shield_max` on the agents' own gate/rate (physics/deployable_step.hpp). `shield_max == 0`
///   means "no shield at all" -- `shield` stays 0 and never regenerates. `team_id` follows
///   world/game_mode.hpp (0 = no team). `owner` is the agent that placed it, 0 for a world-owned
///   one. `id` is server-minted (GameServer::addDeployable), stable, never 0 inside a world.
struct DeployableState {
    std::uint64_t id = 0;
    std::uint64_t owner = 0;
    std::uint8_t team_id = 0;
    Vec3Point<ExactLength> center;
    Vec3<ExactLength> half_extents;
    std::uint16_t yaw = 0;
    std::int32_t hitpoints = 1;
    std::int32_t hitpoints_max = 1;
    std::int32_t shield = 0;
    std::int32_t shield_max = 0;
    std::optional<TickPoint> last_damage;
};

/// \brief The solid a deployable presents to the kernel: a StructureKind::k_box at `center`,
///   half extents and yaw (yawFromQuantum) copied over, every arc field left default.
/// \detail Pure, exact (int mm -> double mm). This is the ONLY bridge between a deployable and
///   the structure queries; nothing else in physics reads DeployableState's geometry.
[[nodiscard]] inline StructurePrimitive deployableSolid(DeployableState const& deployable) {
    StructurePrimitive solid;
    solid.kind = StructureKind::k_box;
    solid.center_x_mm = static_cast<double>(toMillimeters(deployable.center.x));
    solid.center_y_mm = static_cast<double>(toMillimeters(deployable.center.y));
    solid.center_z_mm = static_cast<double>(toMillimeters(deployable.center.z));
    solid.yaw_rad = yawFromQuantum(deployable.yaw);
    solid.half_x_mm = static_cast<double>(toMillimeters(deployable.half_extents.x));
    solid.half_y_mm = static_cast<double>(toMillimeters(deployable.half_extents.y));
    solid.half_z_mm = static_cast<double>(toMillimeters(deployable.half_extents.z));
    return solid;
}

}  // namespace unbound
