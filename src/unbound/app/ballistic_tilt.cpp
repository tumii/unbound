#include "src/unbound/app/ballistic_tilt.hpp"

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/weapon_pose.hpp"

namespace unbound::app {

std::vector<BallisticTilt> ballisticTilts(std::span<PlayerState const> agents, GameMap const& map,
                                          MovementConstraint const& constraint) {
    std::vector<BallisticTilt> tilts;
    for (PlayerState const& agent : agents) {
        std::uint64_t const next_id = (agent.agent_id << 32) | agent.projectiles_spawned;
        std::optional<BallisticLaunch> const launch =
            ballisticLaunch(agents, map, constraint, agent, agent.slots.current, next_id);
        if (!launch.has_value()) continue;
        Vec3<Length> const point = toLength(launch->aim_point);
        tilts.push_back(
            BallisticTilt{agent.agent_id,
                          Vec3d{point.x.numerical_value_in(mm), point.y.numerical_value_in(mm),
                                point.z.numerical_value_in(mm)},
                          launch->elevation_rad});
    }
    return tilts;
}

std::vector<BallisticTilt> const& BallisticTiltCache::update(TickPoint tick,
                                                             std::span<PlayerState const> agents,
                                                             GameMap const& map,
                                                             MovementConstraint const& constraint) {
    if (m_tick.has_value() && *m_tick == tick) return m_tilts;
    m_tilts = ballisticTilts(agents, map, constraint);
    m_tick = tick;
    return m_tilts;
}

std::optional<double> crosshairLaunchElevation(std::span<BallisticTilt const> tilts,
                                               std::optional<std::uint64_t> owner_id) {
    if (!owner_id.has_value()) return std::nullopt;
    for (BallisticTilt const& tilt : tilts) {
        if (tilt.agent_id == *owner_id) return tilt.elevation_rad;
    }
    return std::nullopt;
}

}  // namespace unbound::app
