#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// The client-side simulation: it runs the same deterministic stepWorld kernel
// locally to *predict* ahead of the authoritative server (so input feels
// instant), then *reconciles* whenever a server snapshot arrives -- rolling the
// world back to the snapshot and replaying the client's own inputs forward, so
// the locally-controlled agent stays consistent with its own inputs from a
// corrected base. This is the "played forward locally, corrected by server
// ground-truth" model. Headless: no SDL, so it's unit-testable and the app can
// wrap it.
//
// Only the local agent's inputs are known between snapshots; every other agent
// is predicted with no input until the next snapshot corrects it. Inputs are
// logged per predicted tick and replayed on reconcile.
class GameClient {
   public:
    // `initial` is the world as of the server's tick-0 snapshot (the client and
    // server must start from the same state). `local_agent_id` is the server-
    // assigned id of the agent this client controls.
    GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
               std::size_t input_log_capacity);

    // Advances the predicted world one tick: the local agent uses `local_input`,
    // every other agent is predicted with no input. Before stepping, the input
    // is stamped with the tick it produces -- the tick-tag the server applies
    // it at (GameServer::queueInput), which is what makes reconciliation replay
    // converge. Logs the stamped input for replay and RETURNS it: the caller
    // must transmit the returned (stamped) input, not the one it passed in.
    [[nodiscard]] PlayerInputState predict(PlayerInputState local_input);

    // Server-authoritative correction: adopt `authoritative` (whose tick is <=
    // the client's current tick) and replay the logged local inputs for the
    // ticks after it, so the local agent's prediction continues from corrected
    // ground truth. Log entries at/%before the snapshot tick are dropped.
    void applySnapshot(WorldState const& authoritative);

    WorldState const& state() const { return m_world; }
    TickPoint tick() const { return m_world.tick; }
    std::uint64_t localAgentId() const { return m_local_agent_id; }

   private:
    // Places `local_input` at the local agent and a default (no-keys) input at
    // every other agent, matching the current agent set/order.
    WorldInput buildInput(PlayerInputState const& local_input) const;

    GameMap m_map;
    std::uint64_t m_local_agent_id;
    WorldState m_world;
    // (produced tick, the local input used) per predicted tick, for replay on
    // reconcile. Keyed by the local input only (other agents are always
    // no-input predictions), so replay rebuilds the WorldInput against whatever
    // agent set the snapshot has -- robust to agents joining/leaving.
    std::deque<std::pair<TickPoint, PlayerInputState>> m_input_log;
    std::size_t m_log_capacity;
};

}  // namespace fpsz
