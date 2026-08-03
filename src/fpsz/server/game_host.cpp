#include "src/fpsz/server/game_host.hpp"

#include <algorithm>
#include <exception>
#include <utility>
#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/net/messages.hpp"
#include "src/fpsz/sync/byte_delta.hpp"
#include "src/fpsz/sync/serialization.hpp"

namespace fpsz {

namespace {
// How many cadence snapshots' serialized bytes the host retains as potential
// delta baselines. At 20 Hz this is >3s of history -- an ack older than that
// (a badly stalled client) just falls back to full snapshots.
constexpr std::size_t k_max_cached_snapshots = 64;
// Ticks of client silence before its agent is dropped (5s at 100 Hz) --
// comfortably above the client's own 3s server-timeout, so a mutual outage
// resolves as "client reconnects, then respawns via the picker".
constexpr int k_client_timeout_ticks = 500;
// Roster re-broadcast cadence (2s): a lost k_roster datagram heals itself.
constexpr std::uint64_t k_roster_rebroadcast_ticks = 200;
}  // namespace

GameHost::GameHost(GameMap map, WorldState initial, Channel* client_link,
                   SpawnFactory spawn_factory, std::size_t history_capacity,
                   int snapshot_period_ticks)
    : m_map_half_width_mm(map.width_m * 1000.0 / 2.0),
      m_map_half_depth_mm(map.depth_m * 1000.0 / 2.0),
      m_server(std::move(map), std::move(initial), history_capacity),
      m_link(client_link),
      m_spawn_factory(std::move(spawn_factory)),
      m_snapshot_period_ticks(snapshot_period_ticks < 1 ? 1 : snapshot_period_ticks) {}

void GameHost::setLocalInput(PlayerInputState input) { m_server.setInput(k_ego_agent_id, input); }

void GameHost::setLocalIdentity(PlayerInfoData identity) {
    m_local_identity = std::move(identity);
    m_roster_dirty = true;
}

void GameHost::configureServerInfo(std::string server_name, std::string map_name, int max_players,
                                   bool local_player_is_playing) {
    m_server_info_base.server_name = std::move(server_name);
    m_server_info_base.map_name = std::move(map_name);
    m_server_info_base.max_players =
        static_cast<std::uint8_t>(max_players < 0 ? 0 : (max_players > 255 ? 255 : max_players));
    m_local_player_is_playing = local_player_is_playing;
}

ServerInfoData GameHost::serverInfo() const {
    ServerInfoData info = m_server_info_base;
    info.player_count =
        static_cast<std::uint8_t>((m_local_player_is_playing ? 1 : 0) + (m_client_id ? 1 : 0));
    return info;
}

std::vector<RosterEntryData> GameHost::roster() const {
    std::vector<RosterEntryData> entries;
    if (!m_local_identity.name.empty()) {
        entries.push_back(RosterEntryData{k_ego_agent_id, m_local_identity});
    }
    if (m_client_id && m_client_identity) {
        entries.push_back(RosterEntryData{*m_client_id, *m_client_identity});
    }
    return entries;
}

void GameHost::setLocalSpawnMarker(SpawnMarkerData marker) {
    m_local_spawn_marker = marker;
    m_spawn_markers_dirty = true;
}

std::vector<SpawnMarkerEntryData> GameHost::spawnMarkers() const {
    std::vector<SpawnMarkerEntryData> entries;
    if (m_local_spawn_marker) {
        entries.push_back(SpawnMarkerEntryData{k_ego_agent_id, *m_local_spawn_marker});
    }
    if (m_client_id && m_client_spawn_marker) {
        entries.push_back(SpawnMarkerEntryData{*m_client_id, *m_client_spawn_marker});
    }
    return entries;
}

std::vector<ScoreEntryData> GameHost::scores() const {
    std::vector<ScoreEntryData> entries;
    entries.reserve(m_server.stats().size());
    for (auto const& [id, s] : m_server.stats()) {
        entries.push_back(ScoreEntryData{id, s.kills, s.deaths, s.damage_dealt, s.damage_taken,
                                         s.top_speed_mm_s});
    }
    return entries;
}

void GameHost::respawnLocal(PlayerState spawn) {
    m_server.resetAgent(k_ego_agent_id, std::move(spawn));
}

void GameHost::poll() {
    for (std::vector<std::byte> const& datagram : m_link->receive()) {
        m_ticks_without_client_traffic = 0;  // the peer is alive
        try {
            switch (messageType(datagram)) {
                case MessageType::k_hello:
                    // Register the connection; do NOT spawn a body -- the client
                    // chooses a spawn via the bird's-eye picker and follows up with
                    // a SpawnRequest. Report its id (or the unspawned sentinel) +
                    // world. A Hello also marks a client with NO delta baselines
                    // (fresh join or reconnect), so acks restart from scratch and
                    // the next snapshots go out full.
                    m_last_acked_ns.reset();
                    m_event_sender.reset();
                    m_snapshots_sent_to_client = 0;
                    m_link->send(encodeWelcome(m_client_id.value_or(k_unspawned_agent_id),
                                               m_server.state()));
                    // The session clamp rides its own message (a snapshot omits
                    // it): announce it right at join, so the joiner predicts in
                    // the right mode before its first snapshot.
                    m_link->send(encodeSessionInfo(m_server.state().constraint));
                    break;
                case MessageType::k_spawn_request: {
                    SpawnRequestData const request = decodeSpawnRequest(datagram);
                    // The requested spot is client-supplied intent: clamp it to
                    // the map before it reaches the spawn factory, so a hostile
                    // or buggy client can't spawn at absurd coordinates. Map
                    // grids are centered on world (0,0) (see sampleGround), so
                    // the valid range is +-half the extent.
                    double const x_mm = std::clamp(static_cast<double>(request.x_mm),
                                                   -m_map_half_width_mm, m_map_half_width_mm);
                    double const y_mm = std::clamp(static_cast<double>(request.y_mm),
                                                   -m_map_half_depth_mm, m_map_half_depth_mm);
                    PlayerState spawn = m_spawn_factory(request.suit, x_mm, y_mm);
                    if (!m_client_id) {
                        m_client_id = m_server.addAgent(std::move(spawn));  // first spawn: new id
                        m_roster_dirty = true;  // the joiner's identity now has an id
                    } else {
                        m_server.resetAgent(*m_client_id, std::move(spawn));  // respawn: keep id
                    }
                    m_link->send(encodeWelcome(*m_client_id, m_server.state()));
                    break;
                }
                case MessageType::k_inputs:
                    if (m_client_id) {
                        // Tick-tagged redundant batch: the server applies each at
                        // exactly its tagged tick; duplicate tags from the
                        // redundancy collapse inside queueInput.
                        for (PlayerInputState const& in : decodeInputs(datagram)) {
                            m_server.queueInput(*m_client_id, in);
                        }
                    }
                    break;
                case MessageType::k_ping:
                    // Latency probe: echo the opaque stamp straight back. The
                    // client measures RTT on the echo and adapts its
                    // prediction lead from it.
                    m_link->send(encodePong(decodePing(datagram)));
                    break;
                case MessageType::k_snapshot_ack: {
                    // The newest tick the client confirmed applying -- the
                    // delta baseline from here on (never regress on reorder).
                    std::int64_t const acked = decodeSnapshotAck(datagram);
                    if (!m_last_acked_ns || acked > *m_last_acked_ns) m_last_acked_ns = acked;
                    break;
                }
                case MessageType::k_player_info:
                    // The joiner's display identity; broadcast to every screen
                    // via the roster (the joiner's id attaches once it spawns).
                    m_client_identity = decodePlayerInfo(datagram);
                    m_roster_dirty = true;
                    break;
                case MessageType::k_spawn_marker:
                    // The joiner's chosen spawn; rebroadcast via k_spawn_markers
                    // so every screen can draw it (its id attaches once spawned).
                    m_client_spawn_marker = decodeSpawnMarker(datagram);
                    m_spawn_markers_dirty = true;
                    break;
                case MessageType::k_event_ack:
                    m_event_sender.onAck(decodeEventAck(
                        std::vector<std::byte>(datagram.begin() + 1, datagram.end())));
                    break;
                case MessageType::k_welcome:
                case MessageType::k_snapshot:
                case MessageType::k_pong:
                case MessageType::k_delta_snapshot:
                case MessageType::k_roster:
                case MessageType::k_server_info_request:
                case MessageType::k_server_info:
                case MessageType::k_stats:
                case MessageType::k_session_info:
                case MessageType::k_hit_confirm:
                case MessageType::k_spawn_markers:
                case MessageType::k_events:
                    break;  // server-authored / out-of-band: a host never receives them here
            }
        } catch (std::exception const&) {
            // Anyone can send UDP to this port: a malformed/stray datagram
            // (unknown type byte, truncated payload) must be dropped, never
            // allowed to unwind the host's thread.
        }
    }
}

void GameHost::tick(WorldStepTiming* timing_out) {
    // Client-liveness: a healthy client sends input batches every tick, so a
    // long silence means it's gone -- remove its body and reopen the slot (a
    // returning client Hellos and spawns fresh with a new id via the picker).
    if (m_client_id) {
        ++m_ticks_without_client_traffic;
        if (m_ticks_without_client_traffic > k_client_timeout_ticks) {
            m_server.removeAgent(*m_client_id);
            m_client_id.reset();
            m_client_identity.reset();
            m_last_acked_ns.reset();
            m_event_sender.reset();
            m_snapshots_sent_to_client = 0;
            m_ticks_without_client_traffic = 0;
            m_roster_dirty = true;
        }
    }
    m_server.tick(timing_out);
    ++m_ticks_since_start;
    // Tell the joiner when ITS shot damaged another agent this tick, so it can
    // flash its hit marker -- a pure client has no per-hit damage events of its
    // own (the host reads its own straight from events()). One marker per tick
    // is enough; loss-tolerant (no resend).
    if (m_client_id) {
        for (DamageEvent const& d : m_server.events().damage) {
            if (d.source_owner == *m_client_id && d.target_agent != d.source_owner) {
                m_link->send(encodeHitConfirm(d.target_agent));
                break;
            }
        }
    }
    // Feed this tick's events into the reliable event sender (only meaningful
    // once a client is connected -- before that, events are not retained).
    if (m_client_id) {
        m_event_sender.pushStepEvents(m_server.events());
    }
    // send() is a no-op until a client is latched, so broadcasting
    // unconditionally on cadence is fine -- and it lets a connected-but-unspawned
    // client render the world in its bird's-eye picker.
    if (m_ticks_since_start % static_cast<std::uint64_t>(m_snapshot_period_ticks) == 0) {
        // Two-tier cadence: the first snapshot to a newly-connected client and
        // every k_full_snapshot_period-th thereafter is FULL (agents +
        // projectiles + explosions -- the correction substrate). The others are
        // LEAN (agents only -- small, no delta needed). ~5 Hz full, ~20 Hz lean
        // at default cadence.
        bool const is_full = (m_snapshots_sent_to_client == 0) ||
                             (m_snapshots_sent_to_client % k_full_snapshot_period == 0);
        if (is_full) {
            std::vector<std::byte> const full =
                serializeWorldState(m_server.state(), SnapshotSections::k_full);
            // Delta against the acked baseline when it's cached AND smaller.
            std::vector<std::byte> const* base = nullptr;
            if (m_last_acked_ns) {
                for (auto const& [tick_ns, bytes] : m_sent_snapshots) {
                    if (tick_ns == *m_last_acked_ns) {
                        base = &bytes;
                        break;
                    }
                }
            }
            bool sent_delta = false;
            if (base != nullptr) {
                std::vector<std::byte> const delta = encodeByteDelta(*base, full);
                if (delta.size() + 9 < full.size()) {
                    m_link->send(encodeDeltaSnapshot(*m_last_acked_ns, delta));
                    sent_delta = true;
                }
            }
            if (!sent_delta) m_link->send(encodeSnapshot(m_server.state()));
            // Cache FULL bytes as future delta baselines.
            m_sent_snapshots.emplace_back(toNanos(m_server.state().tick), full);
            while (m_sent_snapshots.size() > k_max_cached_snapshots) m_sent_snapshots.pop_front();
        } else {
            // Lean snapshot: small, sent raw (no delta compression needed).
            m_link->send(encodeSnapshot(m_server.state(), SnapshotSections::k_agents_only));
        }
        ++m_snapshots_sent_to_client;
        // Reliable event batch: send all unacked events on the snapshot cadence
        // (included-until-acked). Skip when no client or when the batch is empty.
        if (m_client_id) {
            auto batch = m_event_sender.unacked(256);
            if (!batch.empty()) {
                std::vector<std::byte> payload = encodeEvents(batch);
                std::vector<std::byte> dg;
                dg.reserve(payload.size() + 1);
                dg.push_back(static_cast<std::byte>(MessageType::k_events));
                dg.insert(dg.end(), payload.begin(), payload.end());
                m_link->send(std::move(dg));
            }
        }
    }
    // Roster: on change immediately, plus a slow re-broadcast so a lost
    // datagram heals (send() is a no-op until a peer is latched).
    if (m_roster_dirty || m_ticks_since_start % k_roster_rebroadcast_ticks == 0) {
        m_link->send(encodeRoster(roster()));
        m_roster_dirty = false;
    }
    // Spawn markers on the same policy as the roster: on change immediately,
    // plus the slow re-broadcast so a lost datagram heals.
    if (m_spawn_markers_dirty || m_ticks_since_start % k_roster_rebroadcast_ticks == 0) {
        m_link->send(encodeSpawnMarkers(spawnMarkers()));
        m_spawn_markers_dirty = false;
    }
    // Stats scoreboard: broadcast on the same slow cadence (they change every
    // tick, but the scoreboard is a low-rate overlay -- no need for 100 Hz).
    if (m_ticks_since_start % k_roster_rebroadcast_ticks == 0) {
        m_link->send(encodeStats(scores()));
        // Session clamp on the same cadence: heals a lost join-time announce
        // (the constraint is fixed for the session, so re-sending is cheap).
        m_link->send(encodeSessionInfo(m_server.state().constraint));
    }
}

}  // namespace fpsz
