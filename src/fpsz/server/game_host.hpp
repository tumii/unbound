#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "src/fpsz/net/channel.hpp"
#include "src/fpsz/net/messages.hpp"
#include "src/fpsz/net/reliable_events.hpp"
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

    // Re-clamp/unclamp the served session live (the host owns its clamp). Call
    // between ticks; the next k_session_info broadcast announces the new mode to
    // the joiner, whose view gates react.
    void setConstraint(MovementConstraint const& constraint) { m_server.setConstraint(constraint); }

    // Handle everything queued on the client link (join / spawn / inputs).
    void poll();

    // Advance one authoritative tick, then broadcast a snapshot every
    // snapshot_period_ticks (a no-op until a client is connected).
    void tick(WorldStepTiming* timing_out = nullptr);

    WorldState const& state() const { return m_server.state(); }

    // The authoritative events from the most recent tick() (fires/explosions for
    // the host's local-origin sounds), forwarded from the underlying server.
    WorldStepEvents const& events() const { return m_server.events(); }

    // The joiner's agent id, once it has spawned.
    std::optional<std::uint64_t> clientId() const { return m_client_id; }

    // Join metadata (names/colors -- NOT sim state, never in a snapshot): the
    // host's own identity comes from its config; the joiner announces its own
    // via k_player_info. The known set is broadcast as k_roster on change and
    // on a slow cadence (loss heals itself); bots carry no entry -- every
    // screen derives "bot_<suit>" locally.
    void setLocalIdentity(PlayerInfoData identity);
    // The currently known id -> identity set (host ego + spawned joiner).
    std::vector<RosterEntryData> roster() const;

    // The host's own chosen spawn (its ego marker), broadcast to the joiner like
    // the roster so the joiner's map-select overlay can draw it. Join-metadata,
    // never sim state.
    void setLocalSpawnMarker(SpawnMarkerData marker);
    // The known id -> chosen-spawn set (host ego + spawned joiner) -- what the
    // k_spawn_markers broadcast carries.
    std::vector<SpawnMarkerEntryData> spawnMarkers() const;

    // Scoreboard rows (per-agent stats) from the underlying GameServer -- what
    // the k_stats broadcast carries.
    std::vector<ScoreEntryData> scores() const;

    // Server-browser info: name/map/max set once (`local_player_is_playing`
    // distinguishes a listen-server, whose host counts as a player, from the
    // dedicated `--serve` runnable, which has no ego); the player count is
    // computed live -- the transport's out-of-band query responder calls this.
    void configureServerInfo(std::string server_name, std::string map_name, int max_players,
                             bool local_player_is_playing);
    ServerInfoData serverInfo() const;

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
    // Two-tier cadence: every k_full_snapshot_period-th snapshot on cadence is
    // FULL (agents + projectiles + explosions); the others are LEAN (agents
    // only). A newly-connected client (m_snapshots_sent_to_client == 0) always
    // gets a FULL first so it has a projectile/explosion baseline.
    static constexpr int k_full_snapshot_period = 4;
    int m_snapshots_sent_to_client = 0;
    std::optional<std::uint64_t> m_client_id;
    // Snapshot delta compression: the client acks each applied snapshot's
    // tick; on cadence the host sends a byte-delta against the acked
    // baseline's cached serialized bytes when (a) that baseline is still in
    // the cache and (b) the delta actually comes out smaller -- a full
    // snapshot otherwise. No ack ever arriving simply means fulls forever, so
    // the mechanism is loss-safe by construction.
    std::optional<std::int64_t> m_last_acked_ns;
    std::deque<std::pair<std::int64_t, std::vector<std::byte>>> m_sent_snapshots;
    // Client-liveness watchdog: ticks since the last datagram arrived from the
    // served peer. A healthy client sends inputs every tick; past the timeout
    // its agent is removed (no ghost body standing on the field) and the slot
    // reopens -- a returning client Hellos and spawns fresh via the picker.
    int m_ticks_without_client_traffic = 0;
    // Join metadata (see setLocalIdentity).
    PlayerInfoData m_local_identity;
    std::optional<PlayerInfoData> m_client_identity;
    bool m_roster_dirty = false;
    // Spawn markers (see setLocalSpawnMarker): the host's own chosen spawn and
    // the joiner's, broadcast to the joiner like the roster. Never sim state.
    std::optional<SpawnMarkerData> m_local_spawn_marker;
    std::optional<SpawnMarkerData> m_client_spawn_marker;
    bool m_spawn_markers_dirty = false;
    // Server-browser info (see configureServerInfo).
    ServerInfoData m_server_info_base;
    bool m_local_player_is_playing = false;
    // Client inputs are tick-tagged (GameClient::predict stamps each with the
    // tick it produces) and go straight into GameServer::queueInput, which
    // applies each at exactly its tagged tick -- redundant batch re-sends
    // collapse on the tag.
    // Reliable event channel: accumulates game events each tick and streams
    // them to the client, included-until-acked, on the snapshot cadence.
    ReliableEventSender m_event_sender;
};

}  // namespace fpsz
