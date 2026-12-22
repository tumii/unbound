/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/overview_log.hpp"

#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

OverviewLog::OverviewLog(int delay_s)
    : m_delay_ticks(delay_s * (1'000'000'000 / k_physics_tick_ns)) {}

void OverviewLog::tick(WorldState const& world, GameMap const& map, std::uint32_t map_generation) {
    if (m_delay_ticks == 0) return;
    ++m_calls;
    if ((m_calls - 1) % k_overview_log_period_ticks == 0) {
        m_frames.push_back(Kept{m_calls,
                                encodeOverview(buildOverviewFrame(world, map, std::nullopt)),
                                mapTerrain(map, map_generation)});
    }
    while (m_frames.size() > 1 && m_calls - m_frames[1].call >= m_delay_ticks) {
        m_frames.pop_front();
    }
}

std::vector<std::byte> OverviewLog::overview(bool delayed, WorldState const& world,
                                             GameMap const& map) const {
    if (!delayed) return encodeOverview(buildOverviewFrame(world, map, std::nullopt));
    if (Kept const* const kept = due()) return kept->frame;
    return encodeOverview(buildOverviewFrame(OverviewSource{}, map));
}

std::vector<std::byte> OverviewLog::terrain(bool delayed, GameMap const& map,
                                            std::uint32_t map_generation) {
    if (delayed) {
        if (Kept const* const kept = due()) return *kept->terrain;
    }
    return *mapTerrain(map, map_generation);
}

OverviewLog::Kept const* OverviewLog::due() const {
    if (m_frames.empty() || m_calls - m_frames.front().call < m_delay_ticks) return nullptr;
    return &m_frames.front();
}

std::shared_ptr<std::vector<std::byte> const> OverviewLog::mapTerrain(
    GameMap const& map, std::uint32_t map_generation) {
    if (m_terrain_generation != map_generation) {
        m_terrain = std::make_shared<std::vector<std::byte> const>(encodeOverviewTerrain(
            buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)));
        m_terrain_generation = map_generation;
    }
    return m_terrain;
}

}  // namespace unbound
