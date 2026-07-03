#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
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
    // Map half-extents in mm (grids are centered on world (0,0)), kept for
    // validating client-supplied spawn coordinates (the GameMap itself moves
    // into m_server). Members precede m_server so they initialize before the
    // map is moved from.
    double m_map_half_width_mm = 0.0;
    double m_map_half_depth_mm = 0.0;
    GameServer m_server;
    Channel* m_link;
    SpawnFactory m_spawn_factory;
    int m_snapshot_period_ticks;
    std::uint64_t m_ticks_since_start = 0;
    std::optional<std::uint64_t> m_client_id;
    // Client inputs are tick-tagged (GameClient::predict stamps each with the
    // tick it produces) and go straight into GameServer::queueInput, which
    // applies each at exactly its tagged tick -- redundant batch re-sends
    // collapse on the tag. This replaced a wall-clock-ordered jitter buffer
    // whose "apply the next one per tick" scheme put inputs on arbitrary ticks
    // (and whose epoch check locked out reconnecting clients); see
    // netcode_fix_plan.md F1/F4/F5.
};

}  // namespace fpsz
