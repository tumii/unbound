#include "src/fpsz/client/game_client.hpp"

#include <utility>

#include "src/fpsz/physics/constants.hpp"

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

PlayerInputState GameClient::predict(PlayerInputState local_input) {
    // Tick-tag: the tick this input produces. Whatever timestamp the caller
    // sampled (render-thread wall clock) is irrelevant to the sim and would
    // desync the server's application tick from ours -- overwrite it here, at
    // the one place the produced tick is known.
    local_input.timestamp = m_world.tick + k_physics_tick_ns * ns;
    m_world = stepWorld(m_world, buildInput(local_input), m_map);
    m_input_log.emplace_back(m_world.tick, local_input);
    while (m_input_log.size() > m_log_capacity) m_input_log.pop_front();
    return local_input;
}

void GameClient::applySnapshot(WorldState const& authoritative) {
    m_world = authoritative;
    // Reconcile by the snapshot's own tick: replay exactly the logged inputs
    // tagged after it (s+1 .. now), which advances the world back to `now`.
    // Because the server applies each input at its tagged tick (queueInput), a
    // snapshot at tick s has consumed exactly the inputs tagged <= s -- so this
    // replay re-applies the not-yet-consumed ones at the very ticks the server
    // will use, and a correct prediction reconciles as a bit-identical no-op
    // (see net_session_test's CorrectionsAreNoOps...).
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
