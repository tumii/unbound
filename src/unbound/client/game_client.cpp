#include "src/unbound/client/game_client.hpp"

#include <algorithm>
#include <utility>

#include "src/unbound/physics/sim_constants.hpp"

namespace unbound {

GameClient::GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
                       std::size_t input_log_capacity)
    : m_map(std::move(map)),
      m_local_agent_id(local_agent_id),
      m_world(std::move(initial)),
      m_log_capacity(input_log_capacity == 0 ? 1 : input_log_capacity) {
    for (PlayerState const& agent : m_world.agents) m_loadouts[agent.agent_id] = agent.loadout;
}

void GameClient::setAgentLoadout(std::uint64_t agent_id, AgentLoadout const& loadout) {
    m_loadouts[agent_id] = loadout;
    for (PlayerState& agent : m_world.agents) {
        if (agent.agent_id == agent_id) agent.loadout = loadout;
    }
}

void GameClient::applyLoadouts() {
    for (PlayerState& agent : m_world.agents) {
        auto const it = m_loadouts.find(agent.agent_id);
        if (it != m_loadouts.end()) agent.loadout = it->second;
    }
}

WorldInput GameClient::buildInput(PlayerInputState const& local_input) const {
    WorldInput input;
    input.agent_inputs.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        if (agent.agent_id == m_local_agent_id) {
            input.agent_inputs.push_back(local_input);
            continue;
        }
        PlayerInputState fallback_input;
        fallback_input.desired_slot = agent.slots.current;
        input.agent_inputs.push_back(fallback_input);
    }
    return input;
}

PlayerInputState GameClient::predict(PlayerInputState local_input,
                                     std::vector<AgentDebugSample>* debug_out) {
    // Tick-tag: whatever timestamp the caller sampled (render-thread wall
    // clock) is irrelevant to the sim and would desync the server's
    // application tick from ours -- overwrite it with the tick this input
    // actually produces.
    local_input.timestamp = m_world.tick + k_physics_tick_ns * ns;
    WorldStepEvents events;
    m_world = stepWorld(m_world, buildInput(local_input), m_map, /*timing_out=*/nullptr, &events,
                        debug_out);
    m_last_attach_refused =
        std::ranges::find(events.attach_refused, m_local_agent_id) != events.attach_refused.end();
    m_input_log.emplace_back(m_world.tick, local_input);
    while (m_input_log.size() > m_log_capacity) m_input_log.pop_front();
    return local_input;
}

void GameClient::setConstraintOverride(MovementConstraint const& constraint) {
    m_constraint_override = constraint;
    // Takes effect immediately: the next predict() must already run in the
    // new movement mode, not wait for a snapshot to bounce it back.
    applyConstraintOverride();
}

void GameClient::applyConstraintOverride() {
    if (!m_constraint_override.has_value()) return;
    m_world.constraint = *m_constraint_override;
    // Mirror GameServer::setConstraint: a carried plane IS the clamped plane
    // (world.slice is its source of truth -- see world_state.hpp).
    if (m_constraint_override->clamped()) m_world.slice = m_constraint_override->slice();
}

void GameClient::setMatchOverride(MatchPhase phase, bool friendly_fire) {
    m_match_override = MatchOverride{phase, friendly_fire};
    // Takes effect immediately, same reasoning as setConstraintOverride.
    applyMatchOverride();
}

void GameClient::applyMatchOverride() {
    if (!m_match_override.has_value()) return;
    m_world.phase = m_match_override->phase;
    m_world.friendly_fire = m_match_override->friendly_fire;
}

void GameClient::applySnapshot(WorldState const& authoritative, bool full) {
    // For a lean snapshot, preserve own predicted projectiles/explosions and the last-known
    // deployables so they are not erased by the agents-only update.
    std::vector<ProjectileState> saved_projectiles;
    std::vector<Explosion> saved_explosions;
    std::vector<DeployableState> saved_deployables;
    if (!full) {
        saved_projectiles = std::move(m_world.projectiles);
        saved_explosions = std::move(m_world.explosions);
        saved_deployables = std::move(m_world.deployables);
    }
    m_world = authoritative;
    if (full) {
        std::erase_if(m_loadouts, [&](auto const& entry) {
            return std::ranges::none_of(authoritative.agents, [&](PlayerState const& agent) {
                return agent.agent_id == entry.first;
            });
        });
    }
    applyLoadouts();
    // Re-assert the session's movement mode before replaying: a deserialized
    // snapshot's constraint always reads clamped (deliberately not
    // serialized), so without this the replay would run against the wrong
    // movement mode and silently re-clamp the predicted world.
    applyConstraintOverride();
    applyMatchOverride();
    // Reconcile by the snapshot's own tick: replay exactly the logged inputs
    // tagged after it (s+1 .. now), which advances the world back to `now`.
    // The server applies each input at its tagged tick (queueInput), so a
    // snapshot at tick s has consumed exactly the inputs tagged <= s -- this
    // replay re-applies the not-yet-consumed ones at the very ticks the
    // server will use, and a correct prediction reconciles as a
    // bit-identical no-op (see NetSessionTest,
    // CorrectionsAreNoOpsWhenPredictionIsPerfect).
    std::int64_t const snapshot_ns = toNanos(authoritative.tick);
    while (!m_input_log.empty() && toNanos(m_input_log.front().first) <= snapshot_ns) {
        m_input_log.pop_front();
    }
    for (auto const& [produced_tick, local_input] : m_input_log) {
        (void)produced_tick;
        m_world = stepWorld(m_world, buildInput(local_input), m_map);
    }
    if (!full) {
        m_world.projectiles = std::move(saved_projectiles);
        m_world.explosions = std::move(saved_explosions);
        m_world.deployables = std::move(saved_deployables);
    }
}

}  // namespace unbound
