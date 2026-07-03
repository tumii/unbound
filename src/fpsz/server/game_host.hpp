#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>

#include "src/fpsz/net/channel.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/server/game_server.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// A listen-server host that serves ONE remote joiner over a Channel while the
// host also plays locally (its own ego is k_ego_agent_id). It owns the
// authoritative GameServer and drives the wire protocol (net/messages):
//   - poll(): drain the client link. Hello just (re)sends a Welcome (the world +
//     the client's id, or the unspawned sentinel) -- it does NOT spawn a body.
//     A SpawnRequest is what actually spawns/respawns the client, server-side,
//     via the spawn factory (which resolves ground height); Input is routed to
//     the client's agent.
//   - tick(): advance one authoritative tick and broadcast a Snapshot on cadence.
// Deliberately headless (no SDL) so the whole join/spawn/step/snapshot flow is
// unit-testable over a real UdpChannel. Single joiner for now.
class GameHost {
   public:
    // Builds a spawn PlayerState for a requested suit at (x, y) mm on the plane
    // -- the host owns spawn placement (ground height, etc.).
    using SpawnFactory = std::function<PlayerState(SuitType, double x_mm, double y_mm)>;

    GameHost(GameMap map, WorldState initial, Channel* client_link, SpawnFactory spawn_factory,
             std::size_t history_capacity, int snapshot_period_ticks);

    // The host's own ego input for the next tick (routed to k_ego_agent_id).
    void setLocalInput(PlayerInputState input);

    // Respawn the host's own ego in place (server-authoritative), keeping the
    // world (bots, joiner) intact -- so the host dying doesn't disturb the joiner.
    void respawnLocal(PlayerState spawn);

    // Handle everything queued on the client link (join / spawn / inputs).
    void poll();

    // Advance one authoritative tick, then broadcast a snapshot every
    // snapshot_period_ticks (a no-op until a client is connected).
    void tick(WorldStepTiming* timing_out = nullptr);

    WorldState const& state() const { return m_server.state(); }
    // The joiner's agent id, once it has spawned.
    std::optional<std::uint64_t> clientId() const { return m_client_id; }

   private:
    GameServer m_server;
    Channel* m_link;
    SpawnFactory m_spawn_factory;
    int m_snapshot_period_ticks;
    std::uint64_t m_ticks_since_start = 0;
    std::optional<std::uint64_t> m_client_id;

    // Input jitter buffer for the client: its inputs arrive as a redundant batch
    // (net/messages k_inputs), keyed and ordered by input timestamp. Each tick we
    // apply the NEXT one in order (not latest-wins), so a single-tick event like a
    // disc-click's fire edge is never collapsed away. Bounded so a burst/backlog
    // can't grow it without limit (oldest dropped past the cap).
    std::map<std::int64_t, PlayerInputState> m_input_queue;  // ts_ns -> input, ascending
    std::int64_t m_last_input_ns = INT64_MIN;                // last applied input's timestamp
};

}  // namespace fpsz
