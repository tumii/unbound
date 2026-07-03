#include "src/fpsz/server/game_server.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "src/fpsz/sync/serialization.hpp"

namespace fpsz {

GameServer::GameServer(GameMap map, Slice slice, std::size_t history_capacity)
    : m_map(std::move(map)), m_history(history_capacity) {
    m_world.slice = slice;
    m_world.tick = tickFromNanos(0);
    // Baseline (tick 0, before any input) so a rewind can reach the start.
    m_history.record(m_world, WorldInput{});
}

GameServer::GameServer(GameMap map, WorldState initial, std::size_t history_capacity)
    : m_map(std::move(map)), m_world(std::move(initial)), m_history(history_capacity) {
    // Continue future id assignment past the highest id already in the world.
    for (PlayerState const& agent : m_world.agents) {
        m_next_agent_id = std::max(m_next_agent_id, agent.agent_id + 1);
    }
    m_history.record(m_world, WorldInput{});
}

std::uint64_t GameServer::addAgent(PlayerState initial) {
    std::uint64_t const id = m_next_agent_id++;
    initial.agent_id = id;
    m_world.agents.push_back(std::move(initial));
    return id;
}

void GameServer::removeAgent(std::uint64_t agent_id) {
    // Safe mid-round: owner is a stable id (not a vector index), so removing an
    // agent never invalidates any in-flight projectile's owner -- the departed
    // agent's shots simply become ownerless (hit everyone, no self-grace).
    std::erase_if(m_world.agents, [&](PlayerState const& a) { return a.agent_id == agent_id; });
    m_inputs.erase(agent_id);
}

void GameServer::resetAgent(std::uint64_t agent_id, PlayerState state) {
    state.agent_id = agent_id;
    for (PlayerState& agent : m_world.agents) {
        if (agent.agent_id == agent_id) {
            agent = std::move(state);
            return;
        }
    }
    m_world.agents.push_back(std::move(state));
}

void GameServer::setInput(std::uint64_t agent_id, PlayerInputState input) {
    m_inputs[agent_id] = input;
}

WorldState const& GameServer::tick(WorldStepTiming* timing_out) {
    // WorldInput is parallel to WorldState::agents by index, so assemble it in
    // agent order, looking each agent's buffered input up by its stable id.
    WorldInput input;
    input.agent_inputs.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        auto const it = m_inputs.find(agent.agent_id);
        input.agent_inputs.push_back(it != m_inputs.end() ? it->second : PlayerInputState{});
    }
    m_world = stepWorld(m_world, input, m_map, timing_out);
    m_history.record(m_world, input);
    return m_world;
}

std::vector<std::byte> GameServer::snapshot() const { return serializeWorldState(m_world); }

}  // namespace fpsz
