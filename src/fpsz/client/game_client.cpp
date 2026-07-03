#include "src/fpsz/client/game_client.hpp"

#include <utility>

namespace fpsz {

GameClient::GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
                       std::size_t input_log_capacity)
    : m_map(std::move(map)),
      m_local_agent_id(local_agent_id),
      m_world(std::move(initial)),
      m_log_capacity(input_log_capacity == 0 ? 1 : input_log_capacity) {}

WorldInput GameClient::buildInput(PlayerInputState const& local_input) const {
    WorldInput input;
    input.agent_inputs.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        input.agent_inputs.push_back(agent.agent_id == m_local_agent_id ? local_input
                                                                        : PlayerInputState{});
    }
    return input;
}

void GameClient::predict(PlayerInputState local_input) {
    m_world = stepWorld(m_world, buildInput(local_input), m_map);
    m_input_log.emplace_back(m_world.tick, local_input);
    while (m_input_log.size() > m_log_capacity) m_input_log.pop_front();
}

void GameClient::applySnapshot(WorldState const& authoritative) {
    m_world = authoritative;
    // Reconcile by the snapshot's own tick: replay exactly the inputs for the
    // ticks after it (M+1 .. now), which advances the world back to `now`. This
    // is tick-consistent. NOTE: it does NOT fix the ego "wobble" -- that needs a
    // tick-aligned input server sending world-at-ack snapshots (see
    // project_netcode_design), which the naive rewind-to-ack can't approximate
    // here because our listen-server extrapolates the ego with stale input past
    // the ack, so replaying from ack double-counts the RTT window.
    std::int64_t const snapshot_ns = toNanos(authoritative.tick);
    while (!m_input_log.empty() && toNanos(m_input_log.front().first) <= snapshot_ns) {
        m_input_log.pop_front();
    }
    for (auto const& [produced_tick, local_input] : m_input_log) {
        (void)produced_tick;
        m_world = stepWorld(m_world, buildInput(local_input), m_map);
    }
}

}  // namespace fpsz
