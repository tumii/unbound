#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/physics/events.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/sync/state_history.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// Per-agent session stats, accumulated AUTHORITATIVELY (server-only) from
// stepWorld's event stream plus top-speed sampling. Keyed by the stable agent
// id, so they persist across death/respawn (resetAgent keeps the id). NOT part
// of WorldState / snapshots -- broadcast separately for the client scoreboard.
struct PlayerStats {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;  // to OTHER agents (self-damage excluded)
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
};

// The authoritative, headless game server: owns the canonical WorldState and
// advances it one fixed tick at a time via stepWorld -- the exact same
// deterministic kernel the client runs, with no SDL/render dependency.
// Clients feed per-agent inputs (latest-wins) and read serialized snapshots;
// the retained history is for a future rewind/correction consumer (unbuilt).
//
// Agent ids are server-assigned starting at 1 (0 is reserved for a client's
// local ego). Unlike the local prototype there is no never-removed "ego":
// every agent is removed on death.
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
    // stepped with a default (no-keys) input. This is the zero-latency staging
    // path (the listen-server host's own ego, scripted bots, tests).
    void setInput(std::uint64_t agent_id, PlayerInputState input);

    // The remote-client path: buffers an input to be applied at EXACTLY the
    // tick its timestamp names (GameClient::predict stamps each input with the
    // tick it produces). Applying inputs at their tagged tick -- the same tick
    // the client predicted with them -- is what makes reconciliation replay
    // converge. A tag at/before the current tick is dropped as late (counted
    // below); re-sends of an already-queued tag overwrite it, so redundant
    // input batches collapse naturally.
    void queueInput(std::uint64_t agent_id, PlayerInputState input);

    // Tick-tagged inputs that arrived too late to be applied -- a rising count
    // means the client's lead over the server is too small (or the link
    // stalled). Diagnostic; also steers the future adaptive-lead work.
    std::int64_t lateInputsDropped() const { return m_late_inputs_dropped; }

    // Session movement-mode switch: flips the authoritative world between
    // clamped and free-heading. Call between ticks only (the session
    // thread's loop top) -- the constraint must never change mid-step. When
    // the incoming constraint carries a plane, the world's `slice` (the
    // single source of truth for the clamped plane, see world_state.hpp) is
    // re-pointed at it -- how the app's "re-clamp to the plane through the
    // ego's current position" reaches the sim.
    void setConstraint(MovementConstraint const& constraint) {
        m_world.constraint = constraint;
        if (constraint.clamped()) m_world.slice = constraint.slice();
    }

    // Advances the authoritative world by one tick (assembling each agent's
    // buffered input) and records the result to history. `timing_out` (optional)
    // receives the per-phase step cost.
    WorldState const& tick(WorldStepTiming* timing_out = nullptr);

    WorldState const& state() const { return m_world; }
    StateHistory const& history() const { return m_history; }

    // The events emitted by the most recent tick() (fires/explosions for sound,
    // damage/deaths already folded into stats above). Authoritative and produced
    // exactly once per tick -- unlike a predicted client's replayed step, so a
    // caller can consume these directly without de-duping.
    WorldStepEvents const& events() const { return m_last_events; }

    // Accumulated per-agent stats (id -> stats). Grows with each new agent id
    // and is kept even after an agent leaves, so departed players keep their
    // final numbers on a scoreboard.
    std::unordered_map<std::uint64_t, PlayerStats> const& stats() const { return m_stats; }

    // Serialized authoritative snapshot of the current state -- the snapshot
    // channel's payload.
    std::vector<std::byte> snapshot() const;

   private:
    GameMap m_map;
    WorldState m_world;
    StateHistory m_history;
    // Latest applied/staged input per agent -- what a tick falls back to when
    // no tick-tagged input is queued for it (coasting on the last known input).
    std::unordered_map<std::uint64_t, PlayerInputState> m_inputs;
    // Tick-tagged future inputs per agent (tag ns -> input, ascending), fed by
    // queueInput and consumed by tick() at exactly their tagged tick.
    std::unordered_map<std::uint64_t, std::map<std::int64_t, PlayerInputState>> m_queued;
    std::int64_t m_late_inputs_dropped = 0;
    std::unordered_map<std::uint64_t, PlayerStats> m_stats;
    WorldStepEvents m_last_events;  // events from the most recent tick() (see events())
    std::uint64_t m_next_agent_id = 1;
};

}  // namespace fpsz
