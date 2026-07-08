#include "src/fpsz/server/game_server.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/sync/serialization.hpp"

namespace fpsz {

namespace {
// Per-agent bound on buffered tick-tagged inputs: 64 ticks = 0.64s of lead at
// 100 Hz, far beyond any sane client lead -- past it the oldest queued entry
// is dropped so a runaway/hostile sender can't grow the buffer without limit.
constexpr std::size_t k_max_queued_inputs_per_agent = 64;
}  // namespace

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
    // Join on the server clock: an agent stamped with its own epoch (e.g. a
    // spawn state built with timestamp 0 mid-session) must not carry that
    // foreign clock into the world (netcode_fix_plan.md F2), and its first
    // collision sweep must not start from wherever the stamp-less default
    // prev_position points.
    initial.timestamp = m_world.tick;
    initial.prev_position = initial.position;
    m_world.agents.push_back(std::move(initial));
    return id;
}

void GameServer::removeAgent(std::uint64_t agent_id) {
    // Safe mid-round: owner is a stable id (not a vector index), so removing an
    // agent never invalidates any in-flight projectile's owner -- the departed
    // agent's shots simply become ownerless (hit everyone, no self-grace).
    std::erase_if(m_world.agents, [&](PlayerState const& a) { return a.agent_id == agent_id; });
    m_inputs.erase(agent_id);
    m_queued.erase(agent_id);
}

void GameServer::resetAgent(std::uint64_t agent_id, PlayerState state) {
    state.agent_id = agent_id;
    state.timestamp = m_world.tick;  // same clock discipline as addAgent
    state.prev_position = state.position;
    // The old life's inputs must not drive the fresh spawn (a stale held-fire
    // would make it shoot by itself until the next real input arrives).
    m_inputs.erase(agent_id);
    m_queued.erase(agent_id);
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

void GameServer::queueInput(std::uint64_t agent_id, PlayerInputState input) {
    std::int64_t const tag_ns = toNanos(input.timestamp);
    if (tag_ns <= toNanos(m_world.tick)) {
        // That tick has already been produced -- applying it now would place
        // the input at a different tick than the client predicted with it.
        ++m_late_inputs_dropped;
        return;
    }
    auto& queue = m_queued[agent_id];
    queue[tag_ns] = input;
    while (queue.size() > k_max_queued_inputs_per_agent) queue.erase(queue.begin());
}

WorldState const& GameServer::tick(WorldStepTiming* timing_out) {
    std::int64_t const produced_ns = toNanos(m_world.tick) + k_physics_tick_ns;
    // WorldInput is parallel to WorldState::agents by index, so assemble it in
    // agent order, looking each agent's buffered input up by its stable id.
    WorldInput input;
    input.agent_inputs.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        // A tick-tagged input for exactly the tick being produced wins and
        // becomes the new coasting input; without one, coast on the latest
        // applied/staged input (the setInput path / the last consumed tag).
        auto const queued_it = m_queued.find(agent.agent_id);
        if (queued_it != m_queued.end()) {
            auto& queue = queued_it->second;
            while (!queue.empty() && queue.begin()->first < produced_ns) {
                queue.erase(queue.begin());  // missed its tick in the buffer
                ++m_late_inputs_dropped;
            }
            if (!queue.empty() && queue.begin()->first == produced_ns) {
                m_inputs[agent.agent_id] = queue.begin()->second;
                queue.erase(queue.begin());
            }
        }
        auto const it = m_inputs.find(agent.agent_id);
        input.agent_inputs.push_back(it != m_inputs.end() ? it->second : PlayerInputState{});
    }
    std::size_t const agents_before = m_world.agents.size();
    WorldStepEvents events;
    m_world = stepWorld(m_world, input, m_map, timing_out, &events);
    m_history.record(m_world, input);

    // Authoritative stats from the tick's events + a top-speed sample. Keyed by
    // stable id (persists across respawn); m_stats[...] lazily creates entries.
    for (DamageEvent const& d : events.damage) {
        m_stats[d.target_agent].damage_taken += d.amount;
        if (d.source_owner != d.target_agent) m_stats[d.source_owner].damage_dealt += d.amount;
    }
    for (DeathEvent const& e : events.deaths) {
        m_stats[e.victim].deaths += 1;
        if (e.killer != e.victim) m_stats[e.killer].kills += 1;
    }
    for (PlayerState const& agent : m_world.agents) {
        std::int64_t const vx = agent.velocity.x.numerical_value_in(mm / s);
        std::int64_t const vy = agent.velocity.y.numerical_value_in(mm / s);
        std::int64_t const vz = agent.velocity.z.numerical_value_in(mm / s);
        auto const speed = static_cast<std::int32_t>(
            std::llround(std::sqrt(static_cast<double>(vx * vx + vy * vy + vz * vz))));
        PlayerStats& stats = m_stats[agent.agent_id];
        stats.top_speed_mm_s = std::max(stats.top_speed_mm_s, speed);
    }
    // stepWorld prunes dead agents directly (bypassing removeAgent), so sweep
    // their buffered inputs whenever the roster shrank -- otherwise the maps
    // grow one dead entry per kill. resetAgent re-clears on respawn anyway.
    if (m_world.agents.size() < agents_before) {
        auto const is_present = [&](std::uint64_t id) {
            for (PlayerState const& agent : m_world.agents) {
                if (agent.agent_id == id) return true;
            }
            return false;
        };
        std::erase_if(m_inputs, [&](auto const& entry) { return !is_present(entry.first); });
        std::erase_if(m_queued, [&](auto const& entry) { return !is_present(entry.first); });
    }
    // Retain the tick's events for consumers (sound) after stats folded them in.
    m_last_events = std::move(events);
    return m_world;
}

std::vector<std::byte> GameServer::snapshot() const { return serializeWorldState(m_world); }

}  // namespace fpsz
