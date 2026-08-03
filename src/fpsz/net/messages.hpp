#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/sync/serialization.hpp"

namespace fpsz {

// A Welcome carrying this agent id means "connected but not spawned yet": the
// client has the world (to render) but no body -- it must send a SpawnRequest
// (from the bird's-eye picker) to get one. Also what a client reports as its
// local id while dead/unspawned, so the app shows the respawn screen.
inline constexpr std::uint64_t k_unspawned_agent_id = 0xFFFFFFFFFFFFFFFFULL;

// The tiny wire protocol layered on the datagram Channel: every datagram is one
// message, tagged by a leading type byte, with a serialized payload (from
// sync/serialization) after it. Just enough for a single joiner to connect to a
// listen-server host, choose a spawn, and exchange inputs/snapshots.
enum class MessageType : std::uint8_t {
    k_hello = 1,                 // client -> server: request to join (no body yet)
    k_welcome = 2,               // server -> client: assigned agent id + WorldState
    k_inputs = 3,                // client -> server: a redundant batch of recent inputs
    k_snapshot = 4,              // server -> client: authoritative WorldState
    k_spawn_request = 5,         // client -> server: spawn/respawn me here (server owns spawn)
    k_ping = 6,                  // client -> server: latency probe (opaque i64 stamp)
    k_pong = 7,                  // server -> client: the ping's stamp echoed verbatim
    k_snapshot_ack = 8,          // client -> server: tick of the last snapshot it applied
    k_delta_snapshot = 9,        // server -> client: byte-delta vs the acked baseline
    k_player_info = 10,          // client -> server: display name + color (join metadata)
    k_roster = 11,               // server -> client: agent_id -> name/color for known players
    k_server_info_request = 12,  // anyone -> server: out-of-band browser query
    k_server_info = 13,          // server -> querier: name/map/players (never latches)
    k_stats = 14,                // server -> client: per-agent scoreboard stats
    k_session_info = 15,         // server -> client: the session's movement clamp
    k_hit_confirm = 16,          // server -> client: your shot damaged another agent
    k_spawn_marker = 17,         // client -> server: my chosen spawn point/dir (join metadata)
    k_spawn_markers = 18,        // server -> client: agent_id -> chosen spawn for known players
    k_events = 19,               // server -> client: reliable game-event batch
    k_event_ack = 20,            // client -> server: highest contiguous event seq
};

// A client's requested spawn: which suit, and where on the (shared, uniform)
// plane. The server owns the actual spawn -- it resolves the ground height and
// assigns the agent id -- so this only carries intent.
struct SpawnRequestData {
    SuitType suit = SuitType::k_light;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
};

// Join-time display metadata -- deliberately NOT part of the 100 Hz sim state
// (never rides a snapshot): a client announces it once via k_player_info, and
// the server broadcasts the known set as a k_roster so every screen shows the
// same names/colors. Name is capped at k_max_player_name_bytes on the wire.
inline constexpr std::size_t k_max_player_name_bytes = 32;

struct PlayerInfoData {
    std::string name;
    std::uint8_t color_r = 0;
    std::uint8_t color_g = 0;
    std::uint8_t color_b = 0;
    // Skiing-glow / jet-trail tint, carried through the roster like the body
    // color above.
    std::uint8_t effect_r = 0;
    std::uint8_t effect_g = 0;
    std::uint8_t effect_b = 0;
};

struct RosterEntryData {
    std::uint64_t agent_id = 0;
    PlayerInfoData info;
};

// One agent's scoreboard line -- accumulated authoritatively server-side
// (GameServer stats) and broadcast to every client on cadence, like the
// roster. Never part of the sim/snapshot. Names/colors come from the roster;
// this carries only the numbers, keyed by agent id.
struct ScoreEntryData {
    std::uint64_t agent_id = 0;
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
};

// A player's chosen spawn -- deliberately NOT sim state (never rides a
// snapshot): a client announces it via k_spawn_marker and the server broadcasts
// the known set as k_spawn_markers, so every screen can draw every player's
// spawn marker (name + colors from the roster). Loss-tolerant / rebroadcast on
// the roster cadence, exactly like k_player_info / k_roster. Direction is a
// horizontal unit vector carried as milli-units (component * 1000, rounded);
// position is integer world millimetres, matching the sim's fixed-point rule.
struct SpawnMarkerData {
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int32_t dir_x_milli = 1000;  // unit direction x * 1000
    std::int32_t dir_y_milli = 0;     // unit direction y * 1000
    SuitType suit = SuitType::k_light;
    // Transient: true only while the player is mid respawn-countdown, so other
    // clients render a "spawning in" ghost sphere at the point; cleared to false
    // the moment the player actually spawns.
    bool spawning_now = false;
};

struct SpawnMarkerEntryData {
    std::uint64_t agent_id = 0;
    SpawnMarkerData marker;
};

// What a server browser shows about a running server, answered OUT-OF-BAND
// at the transport (UdpChannel's query responder) so a stranger's query can
// never latch/disturb the served session. Strings capped like player names.
struct ServerInfoData {
    std::string server_name;
    std::string map_name;
    std::uint8_t player_count = 0;
    std::uint8_t max_players = 0;
};

std::vector<std::byte> encodeHello();
std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world);
std::vector<std::byte> encodeInputs(std::vector<PlayerInputState> const& inputs);
std::vector<std::byte> encodeSnapshot(WorldState const& world,
                                      SnapshotSections sections = SnapshotSections::k_full);
std::vector<std::byte> encodeSpawnRequest(SpawnRequestData const& request);
// The stamp is opaque to the server (the client uses its own monotonic clock
// and measures RTT when the echo returns) -- the server just echoes it.
std::vector<std::byte> encodePing(std::int64_t stamp);
std::vector<std::byte> encodePong(std::int64_t stamp);
// Snapshot delta compression: the client acks each applied snapshot's tick;
// the server may then send later snapshots as a byte-delta (sync/byte_delta)
// against the acked baseline's serialized bytes instead of the full world.
// The delta names its base tick explicitly, so loss/reorder of acks can never
// desync the two ends -- worst case the server falls back to full snapshots.
std::vector<std::byte> encodeSnapshotAck(std::int64_t tick_ns);
std::vector<std::byte> encodeDeltaSnapshot(std::int64_t base_tick_ns,
                                           std::vector<std::byte> const& delta);
std::vector<std::byte> encodePlayerInfo(PlayerInfoData const& info);
std::vector<std::byte> encodeRoster(std::vector<RosterEntryData> const& entries);
std::vector<std::byte> encodeServerInfoRequest();
std::vector<std::byte> encodeServerInfo(ServerInfoData const& info);
std::vector<std::byte> encodeStats(std::vector<ScoreEntryData> const& scores);
// The session clamp the server announces to every client (present plane =>
// clamped; absent => free heading). Sent at join and re-broadcast on cadence,
// so late joiners and reconnects converge; the client feeds it to
// GameClient::setConstraintOverride (a snapshot never carries the constraint).
std::vector<std::byte> encodeSessionInfo(MovementConstraint const& constraint);
// A cosmetic one-shot: the host tells a joiner one of ITS shots landed on
// another agent this tick, so the joiner can flash its hit marker (a pure
// client has no per-hit damage events of its own). Carries the target agent's
// id; loss-tolerant (no ack/resend -- a dropped one just misses one flash).
std::vector<std::byte> encodeHitConfirm(std::uint64_t target_agent);

// The datagram's message type. Throws std::runtime_error on an empty datagram or
// an unrecognized type byte.
MessageType messageType(std::vector<std::byte> const& datagram);

// Decoders. Each throws std::runtime_error if the datagram's type doesn't match
// or its payload is truncated.
std::uint64_t decodeWelcomeAgentId(std::vector<std::byte> const& datagram);
WorldState decodeWelcomeWorld(std::vector<std::byte> const& datagram);
std::vector<PlayerInputState> decodeInputs(std::vector<std::byte> const& datagram);
WorldState decodeSnapshot(std::vector<std::byte> const& datagram,
                          SnapshotSections* sections_out = nullptr);
SpawnRequestData decodeSpawnRequest(std::vector<std::byte> const& datagram);
std::int64_t decodePing(std::vector<std::byte> const& datagram);
std::int64_t decodePong(std::vector<std::byte> const& datagram);
std::int64_t decodeSnapshotAck(std::vector<std::byte> const& datagram);
std::int64_t decodeDeltaSnapshotBaseTick(std::vector<std::byte> const& datagram);
std::vector<std::byte> decodeDeltaSnapshotDelta(std::vector<std::byte> const& datagram);
PlayerInfoData decodePlayerInfo(std::vector<std::byte> const& datagram);
std::vector<RosterEntryData> decodeRoster(std::vector<std::byte> const& datagram);
ServerInfoData decodeServerInfo(std::vector<std::byte> const& datagram);
std::vector<ScoreEntryData> decodeStats(std::vector<std::byte> const& datagram);
MovementConstraint decodeSessionInfo(std::vector<std::byte> const& datagram);
std::uint64_t decodeHitConfirm(std::vector<std::byte> const& datagram);

// Spawn-marker join-metadata, mirroring encodePlayerInfo/encodeRoster: a single
// client-announced marker, and the server's broadcast of the known set (capped
// at 255 rows, one datagram). Both bounds-checked on decode.
std::vector<std::byte> encodeSpawnMarker(SpawnMarkerData const& marker);
SpawnMarkerData decodeSpawnMarker(std::vector<std::byte> const& datagram);
std::vector<std::byte> encodeSpawnMarkers(std::vector<SpawnMarkerEntryData> const& entries);
std::vector<SpawnMarkerEntryData> decodeSpawnMarkers(std::vector<std::byte> const& datagram);

}  // namespace fpsz
