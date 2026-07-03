#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/sync/state_history.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// The authoritative, headless game server: it owns the canonical WorldState and
// advances it one fixed tick at a time via stepWorld -- the exact same
// deterministic kernel the client runs, but with NO SDL/render dependency, so
// the same simulation runs server-side. Clients feed per-agent inputs
// (latest-wins) and read serialized snapshots + the retained history the
// snapshot-correction path (Phase 4 cont.) replays from.
//
// Agent ids are server-assigned starting at 1 (0 is reserved for a client's
// local ego -- see the netcode-identity note), so unlike the local prototype
// there is no never-removed "ego": every agent is removed on death.
class GameServer {
   public:
    // Empty world (just the slice); populate it with addAgent -- the dedicated-
    // server "players join over time" flow.
    GameServer(GameMap map, Slice slice, std::size_t history_capacity);

    // Pre-composed world -- the listen-server/host flow, where the world already
    // holds the host's ego (conventionally k_ego_agent_id) plus any bots. Future
    // addAgent ids continue past the highest id already present.
    GameServer(GameMap map, WorldState initial, std::size_t history_capacity);

    // Adds an agent (e.g. on connect) with a server-assigned stable id, which
    // is returned and also written into the stored agent's `agent_id`.
    std::uint64_t addAgent(PlayerState initial);
    void removeAgent(std::uint64_t agent_id);

    // Server-authoritative (re)spawn: overwrite the agent with this id (keeping
    // the id), or add it if absent. Used for respawn -- an agent keeps its id
    // across death even though stepWorld prunes its dead body.
    void resetAgent(std::uint64_t agent_id, PlayerState state);

    // Buffers an agent's latest input, consumed on the next tick(). Latest-wins
    // (like the render-side SnapshotBuffer); an agent with no buffered input is
    // stepped with a default (no-keys) input.
    void setInput(std::uint64_t agent_id, PlayerInputState input);

    // Advances the authoritative world by one tick (assembling each agent's
    // buffered input) and records the result to history. `timing_out` (optional)
    // receives the per-phase step cost.
    WorldState const& tick(WorldStepTiming* timing_out = nullptr);

    WorldState const& state() const { return m_world; }
    StateHistory const& history() const { return m_history; }

    // Serialized authoritative snapshot of the current state -- the snapshot
    // channel's payload.
    std::vector<std::byte> snapshot() const;

   private:
    GameMap m_map;
    WorldState m_world;
    StateHistory m_history;
    std::unordered_map<std::uint64_t, PlayerInputState> m_inputs;
    std::uint64_t m_next_agent_id = 1;
};

}  // namespace fpsz
