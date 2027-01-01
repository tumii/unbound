/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/net/reliable_ack.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief A Welcome carrying this agent id means "connected but not spawned
///   yet": the client has the world (to render) but no body -- it must send a
///   SpawnRequest (from the bird's-eye picker) to get one.
/// \detail Also what a client reports as its local id while dead/unspawned, so
///   the app shows the respawn screen.
inline constexpr std::uint64_t k_unspawned_agent_id = 0xFFFFFFFFFFFFFFFFULL;

/// \brief The tiny wire protocol layered on the datagram Channel: every
///   datagram is one message, tagged by a leading type byte, with a serialized
///   payload (from sync/serialization) after it.
/// \detail Just enough for a joiner to connect to a listen-server host, choose a
///   spawn, and exchange inputs/snapshots; who a datagram is from/for is the
///   transport's PeerId, never part of the message.
///   Values are dense: every byte in [k_hello, k_num_messages) names a member. k_hello (1),
///   k_server_info_request (12), k_server_info (13) and k_join_refused (29) are read across game
///   versions and never change. A wire change that retires a member moves the highest-valued
///   member into the freed value, in a change that cuts a game version.
enum class MessageType : std::uint8_t {
    k_hello = 1,    ///< client -> server: request to join (no body yet)
    k_welcome = 2,  ///< server -> client: assigned agent id + WorldState (may arrive more than
                    ///< once per connection -- a server-administered map change re-sends it,
                    ///< keeping the id but with the body gone; see GameHost::changeMap)
    /// \todo ISSUE 26-07-06-00 Sub-tick fire offsets and late-input client lead
    k_inputs = 3,                ///< client -> server: a redundant batch of recent inputs, the
                                 ///< unacked actions and the client's acks (UplinkAcks)
    k_snapshot = 4,              ///< server -> client: authoritative WorldState
    k_spawn_request = 5,         ///< client -> server: spawn/respawn me here (server owns spawn)
    k_ping = 6,                  ///< client -> server: latency probe (opaque i64 stamp)
    k_pong = 7,                  ///< server -> client: the ping's stamp echoed verbatim
    k_beam_hit = 8,              ///< client -> server: my prediction ended my beam round on an
                                 ///< agent (reliable)
    k_poll_action = 9,           ///< client -> server: one PollAction (reliable)
    k_player_info = 10,          ///< client -> server: display name + color (join metadata)
    k_roster = 11,               ///< the whole roster, in recordings and the record feed; the
                                 ///< wire carries k_roster_batch
    k_server_info_request = 12,  ///< anyone -> server: out-of-band browser query
    k_server_info = 13,          ///< server -> querier: name/map/players (never latches)
    k_stats = 14,                ///< the whole scoreboard table, in recordings and the record feed;
                                 ///< the wire carries k_stats_batch
    k_session_info = 15,         ///< server -> client: movement clamp + shared respawn delay
    k_hit_confirm = 16,          ///< server -> client: your shot damaged another agent
    k_leave = 17,          ///< client -> server: this connection ends (u32 stream epoch), plain
    k_spawn_markers = 18,  ///< the whole spawn-marker list, in recordings and the record feed;
                           ///< the wire carries k_spawn_markers_batch
    k_stats_batch = 19,    ///< server -> client: one batch of scoreboard rows (net/row_batches.hpp)
    k_roster_batch = 20,   ///< server -> client: one batch of roster rows (net/row_batches.hpp)
    k_reliable = 21,       ///< both ways: a bundle of reliable payload copies with the sender's
                           ///< cumulative ack, net/reliable_bundle.hpp
    k_spawn_markers_batch = 22,  ///< server -> client: one batch of spawn-marker rows
    k_match_state = 23,          ///< server -> client: mode/phase/scores/round (convergent)
    k_sim_rules = 24,        ///< server -> client: phase + friendly_fire + shockwave damage percent
    k_team_request = 25,     ///< client -> server: join a team, or spectate (reliable)
    k_chat = 26,             ///< client -> server: scope + text (reliable)
    k_chat_line = 27,        ///< server -> recipients: from_agent + scope + text (reliable)
    k_match_event = 28,      ///< server -> clients: one match announcement (reliable)
    k_join_refused = 29,     ///< server -> client: your join was declined, and why
    k_suicide_request = 30,  ///< client -> server: kill my body now (reliable, no payload)
    k_team_assigned = 31,    ///< server -> client: the team it is on (reliable)
    k_overview_request = 32,  ///< anyone -> server: out-of-band overview query (browser watch)
    k_overview = 33,          ///< server -> querier: OverviewFrame (never latches)
    k_overview_terrain_request = 34,  ///< anyone -> server: out-of-band terrain-shading query
    k_overview_terrain = 35,          ///< server -> querier: OverviewTerrain (never latches)
    k_agent_loadouts = 36,            ///< server -> client: agent_id -> loadout rows (reliable)
    k_actions = 37,                   ///< own authored actions in k_high client recordings only
                                      ///< (replay::Recorder::recordOwnActions); clients send
                                      ///< actions in k_inputs
    k_action_verdicts = 38,           ///< server -> one client: its action verdicts (reliable)
    k_game_events = 39,               ///< server -> client: one batch of game events (reliable)
    k_spawn_release = 40,  ///< client -> server: release my held spawn (reliable, no payload)
    k_damage_taken = 41,   ///< server -> the damaged joiner: DamageTakenData (reliable)
    k_voice_call = 42,     ///< client -> server: one VoiceCall (reliable)
    k_voice_line = 43,     ///< server -> one recipient: one VoiceDelivery (reliable)
    k_match_summary = 44,  ///< server -> clients: one MatchSummary (reliable)
    k_snapshot_part = 45,  ///< server -> client: one part of a snapshot tick (record delta)
    k_poll_state = 46,     ///< server -> one client: its PollState (reliable)
    k_respawn_refused =
        47,  ///< server -> one client: no body for its spawn request, death or hold (reliable)
    k_delay_batch = 48,    ///< server -> a delayed joiner: one DelayBatch (reliable)
    k_delay_state = 49,    ///< server -> client: whether it watches delayed (reliable)
    k_spectators = 50,     ///< server -> client: who watches (net/spectator_message.hpp)
    k_round_listing = 51,  ///< server -> client: the rounds in flight (reliable,
                           ///< net/round_listing.hpp)
    k_num_messages,        ///< always keep unnumbered at back
};
static_assert(toUnderlying(MessageType::k_hello) == 1);
static_assert(toUnderlying(MessageType::k_server_info_request) == 12);
static_assert(toUnderlying(MessageType::k_server_info) == 13);
static_assert(toUnderlying(MessageType::k_join_refused) == 29);

/// \brief Why a server declined a join.
/// \detail A refusal is the answer to a Hello the server will not serve -- the
///   client must be able to say why rather than sit in a silent connect loop.
enum class JoinRefusalReason : std::uint8_t {
    k_server_full = 1,       ///< no place left (serverFull), or no transport peer
    k_kicked = 2,            ///< a /kick removed this client
    k_version_mismatch = 3,  ///< the Hello named no game version or another one than the server's
};

/// \brief Why the server gave a player no body for a non-reserve spawn request or after a death,
///   or took its body out of its spawn hold.
enum class RespawnRefusalReason : std::uint8_t {
    /// No spot to spawn at: a death with no spawn request on record, or a request or held spawn in
    /// a flag zone the team does not own.
    k_no_spot = 0,
    k_no_lives = 1,   ///< SpawnRefusalKind::k_no_lives: the team is out of lives
    k_suit_full = 2,  ///< SpawnRefusalKind::k_suit_full: the team's cap for the suit is reached
    k_round = 3,      ///< GameServer::resetAgent refused off the spectator team (out of the round)
};

/// \brief A client's requested spawn: which loadout (suit + per-slot weapons), where on the
///   (shared, uniform) plane, which way it should face, and whether to actually spawn a body.
/// \detail The server owns the actual spawn -- it validates the loadout (loadout.hpp's
///   validateLoadout, falling back to defaultLoadout on a rejected one), resolves the ground
///   height, and assigns the agent id -- so this only carries intent. This message IS the
///   Reservation announcement: the server records (x_mm, y_mm) as this
///   player's spawn-marker/reservation regardless of `reserve_only`. `reserve_only = true` is the
///   M-while-alive re-pick: the reservation and marker update, the body (if any) is left alone.
///   `dir_x_milli`/`dir_y_milli` is the unit facing direction, milli-units like SpawnMarkerData's.
///   `hold_until_release` asks for a re-spawn whose hold waits for a
///   k_spawn_release (`AgentSpawn::hold_until_release`); the server honours it on a
///   re-spawn of an agent that already has an id, never on a first spawn or a promotion replay.
struct SpawnRequestData {
    Loadout loadout;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int32_t dir_x_milli = 1000;
    std::int32_t dir_y_milli = 0;
    bool reserve_only = false;
    bool hold_until_release = false;
};

/// \brief The longest name (bytes) an `AgentIdentity` carries on the wire (k_player_info,
///   k_roster); a longer name is truncated on encode and rejected on decode.
inline constexpr std::size_t k_max_player_name_bytes = 32;

/// \brief The most rows a k_match_summary carries (GameServer builds at most this many).
inline constexpr std::size_t k_max_summary_rows = 64;

/// \brief One agent's scoreboard line -- accumulated authoritatively
///   server-side (GameServer stats) and broadcast to every client on cadence,
///   like the roster.
/// \detail Never part of the sim/snapshot. Names/colors come from the roster;
///   this carries only the numbers, keyed by agent id. `score` is the mode's own SCORE column
///   (`GameServer::scoreboardScore`), computed authoritatively by the host -- a client never
///   recomputes it.
struct ScoreEntryData {
    std::uint64_t agent_id = 0;
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
    std::int64_t captures = 0;
    std::int64_t returns = 0;
    std::int64_t score = 0;
    // The team the server has this agent on (0 = MERC) -- so a team-grouped
    // scoreboard groups dead players too, whose bodies carry no team_id.
    std::uint8_t team_id = 0;
    /// \brief GameServer::agentRole(agent_id).value_or(PlayerRole::k_flex): the role the
    ///   scoreboard shows in a mode with roles.
    PlayerRole role = PlayerRole::k_flex;
    /// \brief The server's `GameServer::nameOf` for this row, at most k_max_player_name_bytes
    ///   bytes; may be empty (the client then names the row from its roster, `nameFor`).
    std::string name;
    /// \brief `GameServer::isPresent`: false = the agent left, the row is history.
    bool present = true;
    /// \brief The other counts of the match-end table (scoreEntries fills them).
    MatchCounts counts;
};

/// \brief A player's reserved spawn -- deliberately NOT sim state (never rides a snapshot): a
///   client's k_spawn_request IS the reservation announcement, and the server
///   broadcasts the known set as k_spawn_markers, so every screen can draw every player's spawn
///   marker (name + colors from the roster) and, for a same-side one, its exclusion ring.
/// \detail Loss-tolerant: re-broadcast every k_roster_rebroadcast_ticks (server/game_host.hpp).
///   Direction is a horizontal unit vector carried as milli-units (component * 1000,
///   rounded); position is integer world millimetres, matching the sim's fixed-point rule.
///   Reservations are permanent and carry no "spawning now" flag: the spawn orb
///   (AgentLive::vitals.spawn_hold_remaining_ns) is drawn from the snapshot's own hold field,
///   not from this join-metadata message.
struct SpawnMarkerData {
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int32_t dir_x_milli = 1000;  // unit direction x * 1000
    std::int32_t dir_y_milli = 0;     // unit direction y * 1000
    suit::SuitType suit = suit::SuitType::k_light;
};

/// \brief One k_agent_loadouts row: `agent_id`'s current loadout.
struct AgentLoadoutEntryData {
    std::uint64_t agent_id = 0;
    AgentLoadout loadout;
};

/// One k_spawn_markers row: `marker` for `agent_id`, held by `team_id` (0 = MERC) -- what a
///   receiving client compares against its own picking team to decide whether to draw an
///   exclusion ring around it (rules/spawn_select.hpp's sameSide).
struct SpawnMarkerEntryData {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    SpawnMarkerData marker;
};

/// \brief What a server browser shows about a running server, answered
///   OUT-OF-BAND at the transport (UdpChannel's query responder) so a
///   stranger's query can never latch/disturb the served session.
/// \detail Strings capped like player names.
/// \todo ISSUE 26-07-09-00 Server-browser stats summary
struct ServerInfoData {
    std::string server_name;
    std::string map_name;
    /// Player places in use, watchers beyond `max_spectators` included.
    std::uint8_t player_count = 0;
    /// Player places; 0 = no limit.
    std::uint8_t max_players = 0;
    /// \brief The answering server's game version; nullopt when its reply carried none (a build
    ///   before the version handshake) or an invalid one. Defaults to this build's.
    std::optional<GameVersion> version = k_game_version;
    /// Spectator places in use (at most max_spectators), joiners that have not decided included.
    std::uint8_t spectator_count = 0;
    /// Spectator places beside the player places.
    std::uint8_t max_spectators = 0;
};

/// \brief Whether a server answering `info` refuses a new joiner: max_players > 0 and
///   player_count + spectator_count >= max_players + max_spectators (max_players 0 = no limit).
///   The rule GameHost's admission applies.
[[nodiscard]] constexpr bool serverFull(ServerInfoData const& info) {
    return info.max_players > 0 &&
           info.player_count + info.spectator_count >= info.max_players + info.max_spectators;
}

/// \brief GameServer's match state (mode, phase clock, per-team scores, round
///   index) -- broadcast as metadata beside k_roster and the stats, never in a
///   snapshot.
/// \detail Convergent: a client that misses one gets the next on cadence.
///   team_scores is indexed by team_id (k_max_teams + 1 slots, one per valid
///   team id [1, k_max_teams] plus index 0, the MERC/FFA bucket matching
///   ModeRules::team_count = 0 in game/game_mode.hpp). `team_count` is the
///   mode's own ModeRules::team_count -- a JOINING client has no ModeRules of
///   its own (only a config guess), so this is the authoritative source its
///   team picker must offer from.
struct MatchStateData {
    ModeKind mode = ModeKind::k_roam;
    MatchPhase phase = MatchPhase::k_live;
    std::int64_t phase_ends_ns = 0;  // 0 = no clock running (e.g. roam, or an unlimited phase)
    std::array<std::int64_t, k_max_teams + 1> team_scores{};
    // The match ladder, front first: the first `team_count` entries hold the
    // duelist slots, everyone behind them spectates (GameServer::queue). It
    // rides this broadcast rather than a message of its own because it is
    // convergent state read only alongside the phase/round it belongs to --
    // a second message would add a second cadence for one vector. Capped at
    // 255 entries on the wire, like every other row list.
    std::vector<std::uint64_t> queue;
    std::uint32_t round_index = 0;
    std::uint8_t team_count = 0;
    // GameServer::zoneOwners() -- one byte per map zone in map order, each in [0, k_max_teams]
    // (game/game_mode.hpp) or 255 (game/game_mode.hpp's k_zone_closed, live-only, never
    // authored). Empty for a map without zones, or before this server has ever called
    // setModeRules. Capped at 255 entries on the wire, like queue above.
    std::vector<std::uint8_t> zone_owners;
    /// How many `/mode` commands this server has executed since it started (a varint on the
    /// wire, after zone_owners). Clients react to it advancing, never to its absolute value.
    std::uint32_t mode_changes = 0;
    /// GameServer::overtime(); one byte after mode_changes; decode throws on a byte >=
    /// k_overtime_kind_count ("net message: invalid overtime kind").
    OvertimeKind overtime = OvertimeKind::k_none;
    /// ModeRules::suit_cap_thirds (index = SuitType value); three bytes after overtime; decode
    /// throws on a byte > 3 ("net message: invalid suit cap").
    std::array<std::uint8_t, 3> suit_cap_thirds{3, 3, 3};
    /// teamPopulation per team id (index 0..k_max_teams), saturated at 255; k_max_teams + 1
    /// bytes after suit_cap_thirds.
    std::array<std::uint8_t, k_max_teams + 1> team_population{};
    /// k_shootout only (GameServer::shootoutShownLines): per team id the line players are
    /// shown, front first; empty for every other team id and mode. Encoded after
    /// team_population as, for t = 1..k_max_teams in order, one count byte (lines longer than 255
    /// are cut to their first 255 ids) and then that many varint agent ids. Index 0 is never
    /// encoded and decodes empty. A datagram that ends inside this field throws like any
    /// truncated match state.
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> shootout_lines{};
};

/// \brief The announced, non-serialized sim state a client must consult to
///   predict correctly (the match phase and SessionRules::friendly_fire): sent
///   every k_roster_rebroadcast_ticks like k_match_state, but ALSO immediately on change -- a
///   late phase flip is a mispredicted tick.
struct SimRulesData {
    MatchPhase phase = MatchPhase::k_live;
    bool friendly_fire = false;
};

/// \brief Spectating is its OWN request kind, not the k_spectator_team number
///   sent as a team -- so a client can never claim the spectator slot as if it
///   were a numbered team, and the server validates the two cases separately.
enum class TeamRequestKind : std::uint8_t {
    k_join_team,
    k_spectate,
    k_auto_team,  ///< let the server choose (team_id ignored, sent as 0)
};

/// \brief A client's team pick, carried reliably (it is a one-shot: a lost
///   datagram would silently leave the player on the wrong team).
/// \detail Intent only -- the server validates `team_id` against the active
///   ModeRules::team_count and the accepted assignment comes back on the
///   snapshot, as AgentSpawn::team_id.
struct TeamRequestData {
    TeamRequestKind kind = TeamRequestKind::k_join_team;
    std::uint8_t team_id = 0;  // meaningful only for k_join_team; 0 = MERC (FFA)
    /// \brief The role chosen with the team (k_flex when none was chosen); the server applies it
    ///   after the team (GameServer::setAgentRole), ignores it for k_spectate.
    PlayerRole role = PlayerRole::k_flex;
};

/// \brief The team the server put a joiner on. `forced` is false for the answer to its own
///   auto-join request (k_auto_team; a manual pick already knows its team) and for every team a
///   joiner that is served delayed is told otherwise (GameHost, "Delay switch"), true when a /team
///   or /spec command moved it (team_id is then k_spectator_team for /spec) and, with
///   k_spectator_team, when it asked for a player place and none was free (GameHost, "Player
///   places"). Reliable one-shot.
/// \detail Wire layout: type byte, u8 team_id, u8 forced (0 or 1; any other value throws on
/// decode).
struct TeamAssignedData {
    std::uint8_t team_id = 0;
    bool forced = false;
};

/// Encoders for the message set above -- each builds one complete, tagged
/// datagram from its payload struct/args, ready for Channel::send/sendTo.
/// \brief The Hello: the type byte, `version` as u8 year, u8 week, u8 letter (ASCII), then
///   `nonce` as u32 little-endian.
/// \detail Eight bytes. Bytes 0..3 (type byte 1, the version at bytes 1..3) are the version
///   handshake's and never change, so a build of any version can read any other's version.
///   `nonce` names the client's Hello episode: every Hello of one reconnect, map wait or first
///   connect carries the same one, and the host's reliable stream for that connection takes it as
///   its epoch. Tests pass another version to play a mismatched client.
/// \pre `isValidGameVersion(version)`; otherwise undefined.
std::vector<std::byte> encodeHello(GameVersion version = k_game_version, std::uint32_t nonce = 0);
/// \brief The game version a Hello names, or nullopt when it names none.
/// \detail nullopt when fewer than 3 bytes follow the type byte (the bare one-byte Hello of a
///   build before the version handshake) or when bytes 1..3 do not form a valid GameVersion
///   (isValidGameVersion). Bytes after byte 3 are ignored.
/// \throws std::runtime_error ("net message: unexpected type") when the datagram is not a Hello.
std::optional<GameVersion> decodeHelloVersion(std::vector<std::byte> const& datagram);
/// \brief The nonce of a Hello (bytes 4..7, little-endian), or nullopt when the datagram has
///   fewer than 8 bytes. Bytes after byte 7 are ignored; the version bytes are not checked.
/// \throws std::runtime_error ("net message: unexpected type") when the datagram is not a Hello.
std::optional<std::uint32_t> decodeHelloNonce(std::vector<std::byte> const& datagram);
/// \brief The Welcome: the type byte, `u64 agent_id`, `u32 map_generation`, `u32 stream_epoch`,
///   `varint action_seq_floor`, short-string `map_name`, then the reduced world.
/// \detail Layout: the type byte, `u64 agent_id`, `u32 map_generation` (GameHost's count of map
///   changes: the generation every k_game_events batch for this world carries), `u32
///   stream_epoch` (the epoch of the recipient's reliable stream on the host: the nonce of the
///   Hello that started it), all little-endian, `varint action_seq_floor` (sync/varint LEB128),
///   `map_name`, then `serializeWorldState(reduced, k_loadouts |
///   k_per_viewer | k_expiry_ticks, nullptr, agent_id)`, where `reduced` is `world` with only the
///   agent whose id is `agent_id` (none when `world` has no such agent, as for
///   k_unspawned_agent_id), no projectiles, explosions, deployables or rubber patches, and
///   `world`'s head fields (tick, next_deployable_id, rules) and flags. So that agent is in owner
///   form with its loadout. `action_seq_floor` is the lowest authored-action seq the host still
///   takes from the recipient (GameHost sends actionSeqFloor of the joiner's action watermark); a
///   client starts its next seq at no less than it. `map_name` is the map of `world`, in the form
///   of SessionInfoData::map_name: a u8 length, then its bytes, cut to the first 64. Empty: the
///   host names no map. The Welcome is one datagram (at most k_max_whole_payload_bytes) for any
///   world with at most 4 flags, for every agent id, map generation, stream epoch, floor and map
///   name. Every other agent's loadout reaches the client as k_agent_loadouts.
std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world,
                                     std::uint32_t map_generation = 0,
                                     std::uint32_t stream_epoch = 0,
                                     std::uint64_t action_seq_floor = 1,
                                     std::string const& map_name = {});

/// \brief What a k_inputs datagram confirms to the host.
struct UplinkAcks {
    /// \brief The ack unit of the client's reliable stream (ReliableStream::takeAck).
    ReliableAck reliable;
    /// \brief The newest snapshot tick, in ns, the client holds as a baseline
    ///   (SnapshotIntake::newestRemembered), of the datagram's map generation; empty: none.
    /// \detail The server may send later snapshots as a record delta (sync/record_delta) against
    ///   the records of that one. The delta names its base tick, so loss or reorder of acks never
    ///   desyncs the two ends; without a usable ack the k_snapshot_part datagrams are encoded
    ///   against empty records and name no base.
    std::optional<std::int64_t> snapshot_tick_ns;
    bool operator==(UplinkAcks const&) const = default;
};

/// \brief The most bytes the acks take in a k_inputs datagram.
inline constexpr std::size_t k_uplink_acks_max_bytes = k_reliable_ack_max_bytes + 6;

/// \brief One decoded k_inputs datagram.
struct InputsMessage {
    std::vector<PlayerControls> controls;
    /// The sender's map generation (the generation of the Welcome it holds).
    std::uint32_t map_generation = 0;
    /// The carried unacked actions, oldest first.
    std::vector<AgentAction> actions;
    /// What the sender confirms.
    UplinkAcks acks;
};

/// \brief A k_inputs datagram: the type byte, appendReliableAck(acks.reliable), `varint s` (0
///   without acks.snapshot_tick_ns, else 1 + its count of k_physics_tick_ns), `varint c`, c bytes
///   of encodeControlsBatch(controls) (the client's recent stamped controls, oldest first), then
///   encodeActionsBatch(carried, map_generation).
/// \pre `controls` meets encodeControlsBatch's precondition; `actions` meets
///   encodeActionsBatch's precondition except its size bound, and every run of equal tick holds
///   at most k_max_actions_per_message actions; acks.snapshot_tick_ns, when set, is a non-negative
///   whole multiple of k_physics_tick_ns.
/// \detail `carried` is the longest prefix of whole tickRuns(actions) (sync/actions_batch) such
///   that the datagram, acks included, stays within k_max_whole_payload_bytes and carries at most
///   k_max_actions_per_inputs actions, but always at least the first run when `actions` is not
///   empty. So a datagram that carries an action carries every earlier action of `actions`.
///   Defaults: no actions, generation 0, a zero ack unit and no snapshot tick. `controls` may be
///   empty: such a datagram only carries acks and actions.
std::vector<std::byte> encodeInputs(std::vector<PlayerControls> const& controls,
                                    std::span<AgentAction const> actions = {},
                                    std::uint32_t map_generation = 0, UplinkAcks const& acks = {});
/// \brief A k_snapshot datagram: the type byte, `u64 actions_received` (little-endian: the
///   highest authored-action seq the host had taken from the receiving joiner when it produced
///   this state, GameHost's action watermark of that joiner; `k_every_action_received` when no
///   author is concerned), then `world` serialized with `sections`.
std::vector<std::byte> encodeSnapshot(WorldState const& world,
                                      SnapshotSections sections = SnapshotSections::k_full,
                                      std::uint64_t actions_received = k_every_action_received);
/// \brief encodeSnapshot around already serialized world bytes (`serializeWorldState` output).
std::vector<std::byte> encodeSerializedSnapshot(std::vector<std::byte> const& world_bytes,
                                                std::uint64_t actions_received);
/// \brief A k_spawn_request datagram: the type byte, `u8` suit, one `u8` weapon per inventory
///   slot, `i64` x_mm, `i64` y_mm, `i32` dir_x_milli, `i32` dir_y_milli, `u8` reserve_only (0/1),
///   `u8` hold_until_release (0/1), all little-endian.
std::vector<std::byte> encodeSpawnRequest(SpawnRequestData const& request);
/// \brief The stamp is opaque to the server (the client uses its own monotonic
///   clock and measures RTT when the echo returns) -- the server just echoes
///   it.
std::vector<std::byte> encodePing(std::int64_t stamp);
std::vector<std::byte> encodePong(std::int64_t stamp);
/// \brief The header of a k_snapshot_part datagram (after its type byte).
struct SnapshotPartHeader {
    /// The snapshot's tick.
    std::int64_t tick_ns = 0;
    /// The baseline tick the part's delta is against; empty: against SnapshotRecords{}.
    std::optional<std::int64_t> base_tick_ns;
    /// As k_snapshot's actions_received.
    std::uint64_t actions_received = k_every_action_received;
    /// This part's index, below `count`.
    std::uint8_t index = 0;
    /// The number of parts of this tick, at least 1.
    std::uint8_t count = 1;
    /// GameHost's map generation when the part was sent (as in the Welcome).
    std::uint32_t map_generation = 0;
    /// The joiner's uplink slack (server/input_timing UplinkSlackWindow: the smallest margin, in
    /// whole ticks, by which its newest controls arrived before their tick over the host's last
    /// second, clamped to +-127); nullopt when the host has no sample in that second. Every part
    /// of one tick carries the same value.
    std::optional<std::int8_t> uplink_slack_ticks;
    bool operator==(SnapshotPartHeader const&) const = default;
};
/// \brief The most bytes a k_snapshot_part header takes: type, flags, three 10-byte varints
///   (tick, base difference, actions_received + 1), index, count, a 5-byte
///   generation varint and a 2-byte uplink slack varint.
inline constexpr std::size_t k_snapshot_part_header_max_bytes =
    1 + 1 + 3 * k_max_varint_bytes + 1 + 1 + 5 + 2;
/// \brief A k_snapshot_part datagram: `u8 type | u8 flags | zigzag varint tick_ns |
///   [zigzag varint (tick_ns - *base_tick_ns), present iff flags bit 0] |
///   varint (actions_received + 1) | u8 index | u8 count | varint map_generation |
///   [zigzag varint uplink_slack_ticks, present iff flags bit 2]`, then `delta`
///   verbatim. Differences and the +1 wrap in 64 bits, so every value can be encoded and
///   k_every_action_received is the one byte 0.
/// \detail Flags bit 0 is has_base. Flags bit k (1 <= k <= 7) marks optional field k; present
///   optional fields follow map_generation in ascending bit order, before the delta. A decoder
///   must know every field to find the delta, so a bit no field is defined for is 0 on encode and
///   rejected on decode. Bit 2 is has_uplink_slack (field 2: one byte
///   within -64..63, two bytes otherwise); bits 1 and 3-7 name no field in this build. A new
///   field takes one bit: it lifts the rejection for that bit only, joins
///   SnapshotPartHeader after map_generation in bit order,
///   raises k_snapshot_part_header_max_bytes by its largest encoded size, keeps
///   snapshotPartHeaderBytes exact and independent of index and count, and, when every part of a
///   tick must agree on it, joins the agreement checks of SnapshotIntake::add and decodeParts.
/// \pre header.count >= 1, header.index < header.count, and a present uplink_slack_ticks lies in
///   [-127, 127].
std::vector<std::byte> encodeSnapshotPart(SnapshotPartHeader const& header,
                                          std::vector<std::byte> const& delta);
/// \brief The bytes encodeSnapshotPart writes before `delta` for `header`, the uplink slack field
///   included.
/// \detail Independent of header.index and header.count; at most
///   k_snapshot_part_header_max_bytes. Pure.
[[nodiscard]] std::size_t snapshotPartHeaderBytes(SnapshotPartHeader const& header);
/// \brief The header of a k_snapshot_part datagram; decode(encode(h, d)) == h for every h meeting
///   encodeSnapshotPart's precondition whose tick_ns and present base_tick_ns lie in
///   [0, k_max_wire_time_ns] (net/wire_time.hpp).
/// \throws std::runtime_error when the datagram is not k_snapshot_part, ends inside the header
///   (the uplink slack field included), has a flags bit set that names no defined field (bits 1
///   and 3-7 in this build), a malformed varint, a map_generation above UINT32_MAX,
///   an uplink slack outside [-127, 127], count 0, index >= count, or a tick_ns or a present
///   base_tick_ns outside [0, k_max_wire_time_ns].
[[nodiscard]] SnapshotPartHeader decodeSnapshotPartHeader(std::vector<std::byte> const& datagram);
/// \brief The delta of a k_snapshot_part datagram: every byte after its header (possibly none).
/// \throws std::runtime_error as decodeSnapshotPartHeader.
[[nodiscard]] std::vector<std::byte> decodeSnapshotPartDelta(
    std::vector<std::byte> const& datagram);
/// \brief A k_player_info datagram: `identity` without its `agent_id` (the server knows the
///   sender) -- r, g, b of `body_color`, r, g, b of `effect_color`, u8 name length, the name
///   truncated to `k_max_player_name_bytes`, u64 `uid` little-endian, u8 `gender`
///   (`toUnderlying`). Alpha is not sent.
std::vector<std::byte> encodePlayerInfo(AgentIdentity const& identity);
/// \brief A k_roster datagram: u8 count (at most 255; later entries are dropped), then per
///   entry u64 `agent_id` little-endian followed by the k_player_info body of that identity
///   (its gender byte last). Recordings and the record feed keep it; peers get k_roster_batch
///   (net/row_batches.hpp).
std::vector<std::byte> encodeRoster(std::vector<AgentIdentity> const& entries);
std::vector<std::byte> encodeServerInfoRequest();
/// \brief k_server_info: the type byte, short-string server_name, short-string map_name,
///   u8 player_count, u8 max_players, then, only when `info.version` is set, u8 year, u8 week,
///   u8 letter (ASCII), u8 spectator_count, u8 max_spectators.
/// \detail decodeServerInfo reads spectator_count and max_spectators as 0 when fewer than two
///   bytes follow the version, and ignores bytes behind them. Without a version neither is
///   written, so both read as 0.
/// \pre `!info.version || isValidGameVersion(*info.version)`.
std::vector<std::byte> encodeServerInfo(ServerInfoData const& info);
/// \brief Encodes a k_stats datagram: each row is its numeric fields (the `counts` in MatchCounts'
///   declaration order after `score`), then `team_id` (u8), `role` (u8), `present` (u8, 0 or 1),
///   then `name` as a u8 length + that many bytes.
/// \detail Every numeric field is a fixed-width little-endian i64, except `agent_id` (a
///   little-endian u64) and `top_speed_mm_s` (its 32 bits zero-extended to a little-endian u64).
/// \pre Every row's `name.size() <= k_max_player_name_bytes`.
std::vector<std::byte> encodeStats(std::vector<ScoreEntryData> const& scores);

/// \brief The server's session-fixed announcements -- set once at serve time
///   and never changed mid-session, so a cadence re-broadcast heals a lost
///   datagram cheaply.
/// \detail `constraint` is the movement clamp (present plane => clamped;
///   absent => free heading); `respawn_delay_s` is GameConfig::respawn_delay_s,
///   the shared countdown every client must use (a match rule, not a
///   per-client preference); `spawn_reservation_distance_m` is
///   GameConfig::spawn_reservation_distance_m, the shared minimum a same-team
///   spawn pick must clear (rules/spawn_select.hpp) -- a joiner refuses with
///   THIS announced value, never its own local config.
struct SessionInfoData {
    MovementConstraint constraint;
    double respawn_delay_s = 1.0;
    double spawn_reservation_distance_m = 5.0;
    std::string map_name;
    /// False when the server forbids the 2D slice view (`server_clamp = "no_slice"`): clients
    /// stay in the mouselook views. Always true for a clamped session.
    bool slice_view_allowed = true;
};

/// \brief Sent at join and re-broadcast on cadence, so late joiners and
///   reconnects converge; the client feeds the constraint to
///   GameClient::setConstraintOverride (a snapshot never carries it) and the
///   respawn delay to its own respawn scheduling (app/main.cpp).
/// \detail Wire order after the type tag: `map_name` (a 1-byte length prefix, then that many
///   bytes), one byte
///   `slice_view_allowed` (1 = true, 0 = false), `respawn_delay_s` and
///   `spawn_reservation_distance_m` (8-byte doubles), then the constraint bytes.
std::vector<std::byte> encodeSessionInfo(SessionInfoData const& info);
/// \brief What the host tells a shooting joiner about its hits of one tick (see hitConfirmFor).
struct HitConfirmData {
    std::uint64_t target_agent = 0;
    bool midair = false;
    bool operator==(HitConfirmData const&) const = default;
};
/// \brief k_hit_confirm (= 16, server -> the shooting joiner, reliable): type byte, u64
///   target_agent, u8 midair (1 = true, 0 = false); little-endian.
/// \detail The host tells a joiner one of ITS shots landed on another agent this tick, so the
///   joiner can flash its hit marker and play its confirmation cue (a pure client has no per-hit
///   damage events of its own).
std::vector<std::byte> encodeHitConfirm(HitConfirmData const& data);

/// \brief What one tick's damage did to one agent, for its hurt sound: the summed `amount`, the
///   agent's shield + armor after the tick (`pool_after`, never negative) and the `source` of the
///   largest hit.
struct DamageTakenData {
    std::int32_t amount = 0;
    std::int32_t pool_after = 0;
    DamageSource source = DamageSource::k_projectile;
    bool operator==(DamageTakenData const&) const = default;
};
/// \brief k_damage_taken (= 41, server -> the damaged joiner, reliable): type byte, i32 amount,
///   i32 pool_after, u8 source; little-endian.
std::vector<std::byte> encodeDamageTaken(DamageTakenData const& data);
/// \brief Inverse of encodeDamageTaken. Throws std::runtime_error on a wrong type tag, truncation,
///   or a source byte past DamageSource::k_collision. Bytes after the source are ignored.
DamageTakenData decodeDamageTaken(std::vector<std::byte> const& datagram);
/// \brief A voice call (unbound/game/voice_line.hpp), client -> server through
///   net/reliable_stream. Payload after the type byte: line, audience, placement, direction,
///   direction2, time_step, one byte each (6 bytes).
std::vector<std::byte> encodeVoiceCall(VoiceCall const& call);
/// \brief A delivered voice line, server -> one recipient through net/reliable_stream. Payload
///   after the type byte: speaker (8 bytes, little-endian), then the 6 call bytes as
///   encodeVoiceCall.
std::vector<std::byte> encodeVoiceLine(VoiceDelivery const& delivery);
/// \brief The VoiceCall encodeVoiceCall wrote.
/// \detail Throws std::runtime_error on a datagram of another type, a payload shorter than 6
///   bytes, a line, audience, placement, direction or direction2 byte >= its enum's k_count, or a
///   time_step byte > k_voice_time_steps. Shape is not checked (a decoded call need not be
///   voiceCallWellFormed; the server refuses it). Bytes after the payload are ignored. Round
///   trip: decodeVoiceCall(encodeVoiceCall(c)) == c for every c whose bytes pass these checks.
VoiceCall decodeVoiceCall(std::vector<std::byte> const& datagram);
/// \brief The VoiceDelivery encodeVoiceLine wrote; the same rules with a payload of at least
///   8 + 6 bytes. Round trip identity for every delivery whose call bytes pass.
VoiceDelivery decodeVoiceLine(std::vector<std::byte> const& datagram);
/// \brief k_poll_state (server -> client, reliable): the recipient's PollState.
/// \detail Payload: one flags byte (bit 0 vote present, bit 1 ready present, bit 2 map switch
///   present; other bits 0), then the vote, ready and map switch sections, each present iff its
///   bit is set, in that order.
///   Vote: question as a short string (one length byte, then the bytes) of at most
///   k_max_chat_text_bytes (a longer question is cut to that many bytes), then yes, no, eligible,
///   needed, own (0..2) as bytes, idle_remaining_ms as u32 LE. Ready: own_ready and own_counts as
///   bytes (0 or 1), a row count byte, then per row team_id, humans, ready. Map switch: map as a
///   short string, then mode as a short string (each at most k_max_chat_text_bytes; a longer one
///   is cut to that many bytes, as the question is), then remaining_ms as u32 LE (any value).
/// \pre a present ready has 1..k_max_teams + 1 rows, each with team_id <= k_max_teams and
///   ready <= humans, and a present vote has idle_remaining_ms <= k_vote_idle_close_ns in ms (else
///   the decoder refuses the datagram).
[[nodiscard]] std::vector<std::byte> encodePollState(PollState const& state);
/// \brief Decodes k_poll_state; decodePollState(encodePollState(s)) == s for every valid s
///   whose strings fit k_max_chat_text_bytes.
/// \detail Throws std::runtime_error("net message: …") on a wrong type, a truncated payload, a
///   flags byte with unknown bits, a question, map or mode longer than k_max_chat_text_bytes,
///   own > 2, a bool byte above 1, a row count of 0 or above k_max_teams + 1, a team id above
///   k_max_teams, ready > humans, or idle_remaining_ms above k_vote_idle_close_ns in ms. Bytes
///   after the payload are ignored.
[[nodiscard]] PollState decodePollState(std::vector<std::byte> const& datagram);
/// \brief k_poll_action (client -> server, reliable): one byte, the PollAction.
[[nodiscard]] std::vector<std::byte> encodePollAction(PollAction action);
/// \brief Decodes k_poll_action; throws std::runtime_error("net message: …") on a wrong type, a
///   missing byte or a byte that is no PollAction. Bytes after it are ignored.
[[nodiscard]] PollAction decodePollAction(std::vector<std::byte> const& datagram);
/// \brief A k_leave datagram (client -> server, sent plainly, not through a reliable stream): the
///   type byte, then `stream_epoch` as u32 little-endian.
/// \detail `stream_epoch` names the connection that ends: the epoch of the sender's reliable
///   stream on the host.
[[nodiscard]] std::vector<std::byte> encodeLeave(std::uint32_t stream_epoch);
/// \brief The epoch a k_leave names. Bytes after it are ignored.
/// \throws std::runtime_error on a type other than k_leave or fewer than 5 bytes.
[[nodiscard]] std::uint32_t decodeLeave(std::vector<std::byte> const& datagram);
/// \brief A k_match_state datagram: `u8 mode | u8 phase | zigzag varint phase_ends_ns |
///   (k_max_teams + 1) x zigzag varint team_scores | varint round_index | u8 team_count |
///   u8 queue count (at most 255) | queue x varint agent id | u8 zone count (at most 255) |
///   zones x u8 owner | varint mode_changes | u8 overtime | 3 x u8 suit_cap_thirds |
///   (k_max_teams + 1) x u8 team_population`, then for team ids 1..k_max_teams in order
///   `u8 count (at most 255) | count x varint agent id`. Longer lists are cut to their first 255.
std::vector<std::byte> encodeMatchState(MatchStateData const& state);
/// \brief The announced sim rules; the client feeds this to
///   GameClient::setMatchOverride (a snapshot never carries friendly_fire). k_sim_rules
///   payload: phase, friendly_fire (0/1), one byte each.
std::vector<std::byte> encodeSimRules(SimRulesData const& rules);
/// \brief A client's team pick; send it through net/reliable_stream (see
///   TeamRequestData).
/// \detail Payload: kind byte, team byte, role byte. Decode rejects an unknown kind byte ("net
///   message: bad team request kind"), a team outside [0, k_max_teams] ("net message: bad team
///   id"), a role byte >= k_player_role_count ("net message: bad team request role"), and a
///   payload under 3 bytes ("net message: truncated team request") -- the mode's own team_count
///   is checked server-side.
std::vector<std::byte> encodeTeamRequest(TeamRequestData const& request);
/// \brief Encodes a k_team_assigned datagram.
/// \detail Send it through net/reliable_stream (see TeamAssignedData) -- the
///   server's answer to a k_auto_team request.
std::vector<std::byte> encodeTeamAssigned(TeamAssignedData const& data);
/// \brief Chat (world/chat.hpp), both directions through net/reliable_stream:
///   what a client asks to say, and the line the server routes to its
///   recipients.
/// \detail The text is capped like a player name -- over-long or truncated
///   payloads are rejected on DECODE, not merely trimmed at the UI.
std::vector<std::byte> encodeChat(ChatMessage const& message);
/// \brief Encodes a k_chat_line datagram: `u64le from_agent | u8 scope | short string text
///   (<= k_max_chat_text_bytes) | u8 has_spot (0 or 1) | u64le spotted_agent (only when
///   has_spot is 1)`. `has_spot` is 1 exactly when `line.spotted_agent` is set.
std::vector<std::byte> encodeChatLine(ChatLine const& line);
/// \brief One match announcement (game/match_event.hpp), server -> clients
///   through net/reliable_stream: a round transition, a promotion or an
///   elimination.
/// \detail One-shot by nature -- nothing later restates it, so it must not be
///   dropped. Decode rejects an unknown kind byte or a truncated payload
///   outright. Decode also rejects a k_kill whose value is neither 0 nor
///   k_kill_value_midair. Layout: `u8 kind | varint round_index | varint subject_agent |
///   varint other_agent | u8 winner_team | u8 detail | zigzag varint value | varint
///   distance_mm | zigzag varint zone_index` (the distance as its 64-bit two's-complement value).
///   `zone_index` is in [-1, 254]; the bake allows no more zones.
std::vector<std::byte> encodeMatchEvent(MatchEventData const& event);
/// \brief A client asking the server to kill its own body ("die and re-pick"):
///   payload-free, since who is asking is the transport's PeerId.
/// \detail Send it through net/reliable_stream -- a one-shot whose loss would
///   leave the player alive and staring at the picker. The server applies it
///   through the ordinary death path (GameServer::killAgent), so a suicide
///   counts exactly like any other death.
std::vector<std::byte> encodeSuicideRequest();
/// \brief A client asking the server to release its own held spawn (SPAWN NOW):
///   payload-free, just the k_spawn_release type byte, since who is asking is the transport's
///   PeerId.
/// \detail Send it through net/reliable_stream. The server applies it through
///   GameServer::releaseSpawnHold on the sender's own agent; a sender without an agent, or whose
///   body is not held until release, changes nothing.
std::vector<std::byte> encodeSpawnRelease();
/// \brief The server's answer to a join it will not serve: the type byte, the reason byte, then
///   `server_version` as u8 year, u8 week, u8 letter (ASCII), for every reason.
/// \detail Five bytes. Unreliable like the Hello it answers: the client keeps Helloing, so a lost
///   refusal is re-sent on the next attempt. The layout (type byte 29, reason at byte 1, the
///   version at bytes 2..4) is part of the version handshake and never changes.
/// \pre `isValidGameVersion(server_version)`; otherwise undefined.
std::vector<std::byte> encodeJoinRefused(JoinRefusalReason reason,
                                         GameVersion server_version = k_game_version);

/// \brief A k_respawn_refused datagram: the type byte, then the reason byte.
/// \detail Send it through net/reliable_stream to the refused player only.
std::vector<std::byte> encodeRespawnRefused(RespawnRefusalReason reason);

/// \brief Out-of-band overview query, answered like k_server_info_request (see
///   net/udp_channel.hpp's setQueryResponder) -- the payload is only the type byte.
std::vector<std::byte> encodeOverviewRequest();
/// \brief Encodes `frame` per this exact little-endian wire layout (every multi-byte field is
///   fixed-width, never varint):
///   `u8 type | i64 tick_ns | i32 map_width_mm | i32 map_depth_mm`
///   ` | u8 agent_count | agent_count x {u64 agent_id, i32 x_mm, i32 y_mm, i16 heading_milli_x,`
///   `   i16 heading_milli_y, u8 team_id, u8 suit, u8 is_viewer}`
///   ` | u8 shot_count | shot_count x {i32 x_mm, i32 y_mm, u8 kind}`
///   ` | u8 blast_count | blast_count x {i32 x_mm, i32 y_mm, i32 radius_mm, i64 age_ns, u8 kind}`
///   ` | u8 flag_count | flag_count x {i32 x_mm, i32 y_mm, i32 stand_x_mm, i32 stand_y_mm,`
///   `   u8 team_id, u8 at_home}` (appended after the blasts).
///   `is_viewer` is 0/1; `kind` is the raw `weapon::ProjectileType` byte on both shots and blasts
///   (a blast's `kind` is `OverviewBlast::kind`, the body of the explosion's
///   `Explosion::source_weapon`, set by `buildOverviewFrame`); `at_home` is 0/1 and decode
///   rejects any other byte (std::runtime_error) like a truncated payload.
/// \detail Each vector is truncated to its `k_overview_*_cap` (first entries kept) so the
///   datagram always fits one send. `OverviewAgent::sparse` is not encoded and decodes as false:
///   the frames this codec carries (browser watch view, replays) are built without knowledge, so
///   it is always false there. `beams` are not encoded. `OverviewShot::owner` and
///   `OverviewShot::owner_team` are not encoded and decode as 0.
std::vector<std::byte> encodeOverview(OverviewFrame const& frame);
/// \brief Out-of-band terrain-shading query, answered like k_server_info_request.
std::vector<std::byte> encodeOverviewTerrainRequest();
/// \brief Encodes `terrain` per this exact little-endian wire layout:
///   `u8 type | i32 map_width_mm | i32 map_depth_mm | u16 cols | u16 rows`
///   ` | cols*rows x u8 shade` (row-major, row = y outer, col = x inner, matching
///   `OverviewTerrain::at`).
/// \pre terrain.shade.size() == terrain.cols * terrain.rows; cols, rows in [1, 128].
std::vector<std::byte> encodeOverviewTerrain(OverviewTerrain const& terrain);

/// \brief The datagram's message type.
/// \throws std::runtime_error ("net message: empty datagram") on an empty one, ("net message:
///   unknown type") when its first byte is 0 or at least k_num_messages.
MessageType messageType(std::vector<std::byte> const& datagram);

/// \brief Decoders for the message set above.
/// \detail Each throws std::runtime_error if the datagram's type doesn't match
///   or its payload is truncated.
std::uint64_t decodeWelcomeAgentId(std::vector<std::byte> const& datagram);
/// \brief The reduced world of a Welcome (see encodeWelcome), decoded by deserializeWorldState.
/// \throws std::runtime_error on another type, a truncated datagram, a malformed floor varint,
///   a map name length above 64, whatever deserializeWorldState rejects, or a world tick outside
///   [0, k_max_wire_time_ns] (net/wire_time.hpp).
WorldState decodeWelcomeWorld(std::vector<std::byte> const& datagram);
/// \brief The map generation a Welcome names (throws on a wrong type or a cut-short header).
std::uint32_t decodeWelcomeMapGeneration(std::vector<std::byte> const& datagram);
/// \brief The stream epoch a Welcome names (throws on a wrong type or a header cut short).
std::uint32_t decodeWelcomeStreamEpoch(std::vector<std::byte> const& datagram);
/// \brief The action seq floor a Welcome names.
/// \throws std::runtime_error on a type other than k_welcome, a header cut short, or a malformed
///   floor varint.
[[nodiscard]] std::uint64_t decodeWelcomeActionSeqFloor(std::vector<std::byte> const& datagram);
/// \brief The map name of a Welcome (see encodeWelcome); empty when the host names none.
/// \throws std::runtime_error on a type other than k_welcome, a datagram that ends before the
///   name does, a malformed floor varint, or a name length above 64.
[[nodiscard]] std::string decodeWelcomeMapName(std::vector<std::byte> const& datagram);
/// \brief Decodes a whole k_inputs datagram.
/// \detail For every input meeting encodeInputs' precondition, `acks` comes back equal.
/// \throws std::runtime_error on a type byte other than k_inputs, whatever readReliableAck rejects,
///   a malformed `s`, an `s` above 1 + INT64_MAX / k_physics_tick_ns, a malformed or overlong `c`,
///   c beyond the bytes left, whatever decodeControlsBatch rejects in the c bytes, or whatever
///   decodeActionsBatch rejects in the rest.
[[nodiscard]] InputsMessage decodeInputsMessage(std::vector<std::byte> const& datagram);
/// \brief The controls of a k_inputs datagram: decodeInputsMessage(datagram).controls (the
///   whole datagram is validated).
/// \throws as decodeInputsMessage.
std::vector<PlayerControls> decodeInputs(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_snapshot datagram's world (deserializeWorldState of the bytes after the
///   type byte and actions_received); `sections_out` and `owner_out` as deserializeWorldState's.
/// \throws std::runtime_error on a wrong type tag or whatever deserializeWorldState rejects.
WorldState decodeSnapshot(std::vector<std::byte> const& datagram,
                          SnapshotSections* sections_out = nullptr,
                          std::optional<std::uint64_t>* owner_out = nullptr);
/// \brief The actions-received marker of a k_snapshot datagram (throws like decodeSnapshot on a
///   wrong type or a cut-short header).
std::uint64_t decodeSnapshotActionsReceived(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_spawn_request datagram (the layout encodeSpawnRequest writes).
/// \detail Throws std::runtime_error on a wrong type, a datagram shorter than that layout, a suit
///   byte >= `toUnderlying(suit::SuitType::k_count)`, a weapon byte >=
///   `toUnderlying(weapon::WeaponType::k_count)`, an x_mm or y_mm whose magnitude exceeds
///   k_max_wire_coordinate_mm ("net message: coordinate out of range"), or a hold_until_release
///   byte other than 0 or 1. A reserve_only byte other than 0 reads as true.
SpawnRequestData decodeSpawnRequest(std::vector<std::byte> const& datagram);
/// \brief The stamp of a k_ping datagram, any value.
/// \throws std::runtime_error on another type or a truncated datagram.
std::int64_t decodePing(std::vector<std::byte> const& datagram);
/// \brief The stamp of a k_pong datagram.
/// \throws std::runtime_error on another type, a truncated datagram, or a stamp outside
///   [0, k_max_wire_time_ns] (net/wire_time.hpp).
std::int64_t decodePong(std::vector<std::byte> const& datagram);
/// \brief The identity a k_player_info datagram carries: `agent_id` 0, both colours with alpha
///   255, the gender as sent. Throws std::runtime_error on a wrong type byte, a truncated body
///   (one that ends before the gender byte included), a name longer than
///   `k_max_player_name_bytes`, or a gender byte `>= k_gender_count`.
AgentIdentity decodePlayerInfo(std::vector<std::byte> const& datagram);
/// \brief The identities a k_roster datagram carries, in order, each with its `agent_id`, both
///   colours with alpha 255 and its gender. Throws std::runtime_error like `decodePlayerInfo`,
///   for any entry.
std::vector<AgentIdentity> decodeRoster(std::vector<std::byte> const& datagram);
/// \brief The inverse of encodeServerInfo.
/// \detail Throws std::runtime_error on a wrong type or a cut before the two count bytes.
///   `version` is nullopt when fewer than 3 bytes follow max_players or when those 3 bytes are not
///   a valid GameVersion. `spectator_count` and `max_spectators` are the two bytes behind those 3,
///   whether or not they are a valid GameVersion, and both 0 when fewer than two follow; bytes
///   behind them are ignored.
ServerInfoData decodeServerInfo(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_stats datagram encoded by `encodeStats`.
/// \detail Every i64 value of a count decodes. Throws std::runtime_error on a wrong type tag,
///   truncation anywhere (including inside a row's `counts` or name, or before its `present` byte),
///   a name length above `k_max_player_name_bytes`, a role byte >= k_player_role_count
///   ("net message: stats: bad role"), or a `present` byte other than 0/1.
std::vector<ScoreEntryData> decodeStats(std::vector<std::byte> const& datagram);

/// \brief A k_match_summary datagram: the type byte, then every MatchSummary field in declaration
///   order (u8 kind, u8 mode, u32 round_index, i64 tick ns, u8 has_winner_agent (1 iff winner_agent
///   has a value), u64 winner_agent (0 when absent), u8 winner_team, k_max_teams + 1 x i64
///   team_scores, u8 row count, rows, u8 award count, awards), all little-endian. A row: u64
///   agent_id, u8 name length + bytes, u8 team_id, u8 present, the PlayerStats fields in
///   declaration order (i64, top_speed i32), the MatchStatsRow counts in declaration order (i64
///   each), its ten highlights (fastest_grab, slowest_grab, quickest_conversion,
///   longest_conversion, longest_pass, longest_midair_hit, longest_midair_kill, best_damage_window,
///   closest_flag_denial, closest_clutch_return;
///   each u8 set, i64 value, i64 tick ns, u64 other_agent), u8 accuracy entry count then per entry
///   (u8 weapon, i64 fired, i64 hit) in weapon order, u8 role, i64 score. An award: u8 kind, u64
///   agent_id, i64 value, one highlight.
/// \pre `summary.rows.size() <= k_max_summary_rows`, every name <= k_max_player_name_bytes,
///   awards.size() <= k_award_kind_count.
std::vector<std::byte> encodeMatchSummary(MatchSummary const& summary);

/// \brief The MatchSummary encodeMatchSummary wrote (decode(encode(s)) == s).
/// \detail Throws std::runtime_error on a datagram of another type, a truncated one ("net
///   message: truncated match summary"), a kind byte >= 2, a mode byte >= k_all_mode_kinds.size(),
///   a has_winner_agent byte other than 0 or 1, a row count > k_max_summary_rows, a weapon byte
///   >= weapon::WeaponType::k_count, a role byte
///   >= k_player_role_count, an award kind >= k_award_kind_count, a name length >
///   k_max_player_name_bytes, or hit > fired ("net message: bad match summary"). A non-zero
///   `present` or highlight `set` byte reads as true. A datagram that ends inside a row's score is
///   truncated; every i64 score decodes.
MatchSummary decodeMatchSummary(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_session_info datagram encoded by `encodeSessionInfo`.
/// \detail Throws std::runtime_error on a wrong type tag, truncation anywhere (including a
///   missing `slice_view_allowed` byte), or a `slice_view_allowed` byte other than 0 or 1.
SessionInfoData decodeSessionInfo(std::vector<std::byte> const& datagram);
/// \brief Inverse of encodeHitConfirm. Throws std::runtime_error on a wrong type tag, on a
///   datagram shorter than 1 + 8 + 1 bytes, or on a midair byte other than 0 or 1. Bytes after the
///   midair byte are ignored.
HitConfirmData decodeHitConfirm(std::vector<std::byte> const& datagram);
/// \brief The MatchStateData encodeMatchState wrote (lists cut to 255).
/// \throws std::runtime_error on a wrong type, a datagram that ends inside any field ("net
///   message: truncated match state"), a malformed varint, round_index or mode_changes above
///   UINT32_MAX, a zone owner byte above k_max_teams other than k_zone_closed, an overtime byte
///   >= k_overtime_kind_count, a suit cap byte above k_suit_cap_unlimited. Bytes after the last
///   shown line are ignored.
MatchStateData decodeMatchState(std::vector<std::byte> const& datagram);
/// \brief The SimRulesData `encodeSimRules` wrote.
/// \detail Throws std::runtime_error on a datagram of another type, a payload of any length
///   other than 2 bytes ("net message: truncated sim rules" when shorter, "net message: oversized
///   sim rules" when longer), or a friendly_fire byte above 1 ("net message: invalid friendly
///   fire").
SimRulesData decodeSimRules(std::vector<std::byte> const& datagram);
TeamRequestData decodeTeamRequest(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_team_assigned datagram.
/// \detail Throws std::runtime_error on a wrong type tag, a truncated payload, a team_id that
/// is neither in [0, k_max_teams] nor k_spectator_team, or a forced byte other than 0 or 1.
TeamAssignedData decodeTeamAssigned(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_chat datagram; the inverse of encodeChat.
/// \detail Throws std::runtime_error on a wrong type tag, a payload that ends before the scope
///   byte ("net message: truncated chat") or inside the text ("net message: truncated string"),
///   a scope byte that names no ChatScope ("net message: bad chat scope"), or a text length above
///   k_max_chat_text_bytes ("net message: string too long"). Bytes after the text are ignored.
///   decodeChat(encodeChat(m)) equals `m` field by field for every `m` with text within the cap.
ChatMessage decodeChat(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_chat_line datagram; the inverse of encodeChatLine.
/// \detail Throws std::runtime_error on a wrong type tag, a scope byte that names no ChatScope
///   ("net message: bad chat scope"), text over k_max_chat_text_bytes, a has_spot byte above 1
///   ("net message: bad chat spot flag"), and a payload that ends before the has_spot byte or
///   before the 8 bytes a has_spot of 1 announces. decodeChatLine(encodeChatLine(l)) equals `l`
///   field by field for every `l` with text within the cap.
ChatLine decodeChatLine(std::vector<std::byte> const& datagram);
/// \brief The MatchEventData encodeMatchEvent wrote. Bytes after the zone index are ignored.
/// \throws std::runtime_error on a wrong type, truncation ("net message: truncated match
///   event"), a malformed varint, a kind byte above k_flag_denial, round_index above UINT32_MAX,
///   a winner_team above k_max_teams (a spectating k_team_joined excepted), a value outside
///   int32, a k_kill value other than 0 or k_kill_value_midair, a k_flag_denial detail above 1
///   ("net message: bad flag denial"), a distance above INT32_MAX ("net message: bad event
///   distance"; a negative distance reads as one), a zone index below k_flag_no_zone (-1) or
///   above 254 ("net message: bad event zone").
MatchEventData decodeMatchEvent(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_join_refused datagram; the inverse of encodeJoinRefused.
/// \detail Throws std::runtime_error on a wrong type tag, a datagram without a reason byte ("net
///   message: truncated join refusal"), or a reason byte that names no JoinRefusalReason, i.e.
///   not 1, 2 or 3 ("net message: unknown join refusal reason"). Bytes after the reason byte are
///   not read.
JoinRefusalReason decodeJoinRefused(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_respawn_refused datagram; the inverse of encodeRespawnRefused.
/// \detail Throws std::runtime_error on a wrong type tag, a datagram without a reason byte ("net
///   message: truncated respawn refusal"), or a reason byte above 3 ("net message: unknown
///   respawn refusal reason"). Bytes after the reason byte are not read.
RespawnRefusalReason decodeRespawnRefused(std::vector<std::byte> const& datagram);
/// \brief The refusing server's game version in a k_join_refused datagram (bytes 2..4).
/// \detail Does not read or check the reason byte. Throws std::runtime_error on a wrong type tag,
///   on fewer than 5 bytes ("net message: truncated join refusal version"), or when bytes 2..4 do
///   not form a valid GameVersion ("net message: invalid join refusal version"). Bytes after
///   byte 4 are ignored.
GameVersion decodeJoinRefusedVersion(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_overview datagram.
/// \detail Throws std::runtime_error on a wrong type tag, a truncated payload, a count above its
///   cap (k_overview_agent_cap/k_overview_shot_cap/k_overview_blast_cap/k_overview_flag_cap),
///   `suit >= toUnderlying(suit::SuitType::k_count)`, `team_id > k_max_teams` (agents and flags), a
///   shot's or a blast's `kind >= toUnderlying(weapon::ProjectileType::k_count)` (the same range
///   check applies to both), or a flag's `at_home` byte other than 0/1. Round-trip identity holds
///   for any frame within the caps whose `beams` is empty and whose shots all have zero `owner`
///   and `owner_team`; decoded frames have no beams and every decoded shot has `owner` and
///   `owner_team` 0.
OverviewFrame decodeOverview(std::vector<std::byte> const& datagram);
/// \brief Decodes a k_overview_terrain datagram.
/// \detail Throws std::runtime_error on a wrong tag, cols or rows outside [1, 128], or a payload
///   whose length is not exactly the header plus cols*rows bytes.
OverviewTerrain decodeOverviewTerrain(std::vector<std::byte> const& datagram);

/// \brief Spawn-marker join-metadata, mirroring encodePlayerInfo/encodeRoster: the known
///   reservation set (capped at 255 rows, one datagram) as recordings and the record feed keep it;
///   peers get it as k_spawn_markers_batch (net/row_batches.hpp) -- filled from each client's own
///   k_spawn_request, never a separate client -> server marker message.
/// \detail Bounds-checked on decode: `decodeSpawnMarkers` throws std::runtime_error on a wrong type
///   tag, a truncated payload, a marker whose x_mm or y_mm magnitude exceeds
///   k_max_wire_coordinate_mm, or a marker whose suit byte is `>= toUnderlying(suit::SuitType::
///   k_count)` (the same range checks the spawn-request decoder applies).
std::vector<std::byte> encodeSpawnMarkers(std::vector<SpawnMarkerEntryData> const& entries);
std::vector<SpawnMarkerEntryData> decodeSpawnMarkers(std::vector<std::byte> const& datagram);

/// \brief Encodes a k_agent_loadouts datagram: the type byte, `u8 count`, then per row
///   `u64 agent_id` (little-endian) and `k_inventory_slot_count x u8` weapon (the loadout's
///   `weapons`, slot order).
/// \pre `entries.size() <= 255`.
std::vector<std::byte> encodeAgentLoadouts(std::vector<AgentLoadoutEntryData> const& entries);
/// \brief Decodes k_agent_loadouts. Throws std::runtime_error on a wrong type tag, a truncated
///   payload (any row cut short, or the count byte missing), or a weapon byte at/past
///   `toUnderlying(weapon::WeaponType::k_count)`. Bytes after the last row are ignored.
std::vector<AgentLoadoutEntryData> decodeAgentLoadouts(std::vector<std::byte> const& datagram);

/// \brief The most actions one k_actions message (one predicted tick) carries.
inline constexpr std::size_t k_max_actions_per_message = 16;

/// \brief A complete k_actions datagram: the type byte, `u8 count`, then per action `u8 kind,
///   i64 tick_ns, u64 seq, u8 slot, u64 first_projectile_id`, the basis (`3 x i64` origin mm,
///   `3 x i64` aim target mm, `3 x i64` shooter velocity mm/s, `u16 yaw`, `i16 pitch`) and `3 x
///   i8` thrust, every multi-byte field little-endian. Values are written verbatim (never clamped).
/// \pre `1 <= actions.size() <= k_max_actions_per_message`.
std::vector<std::byte> encodeActions(std::vector<AgentAction> const& actions);
/// \brief Decodes k_actions. Throws std::runtime_error on a wrong type tag, a truncated payload,
///   a count of 0 or above `k_max_actions_per_message`, a kind byte at/past
///   `k_action_kind_count`, a seq of 0, a slot at/past `k_inventory_slot_count`, a thrust
///   component outside {-1, 0, 1}, a basis pitch outside [-k_pitch_quarter_turn_units,
///   +k_pitch_quarter_turn_units], an origin or aim_target component beyond
///   k_max_wire_coordinate_mm, or a shooter_velocity component beyond k_max_wire_speed_mm_s
///   (sync/serialization.hpp). Bytes after the last action are ignored.
std::vector<AgentAction> decodeActions(std::vector<std::byte> const& datagram);

/// \brief A complete k_action_verdicts datagram: the type byte, `u8 count`, then per verdict
///   `u64 seq, u8 kind, i64 applied_at_ns, u8 reason`, little-endian.
/// \pre `verdicts.size() <= 255`.
std::vector<std::byte> encodeActionVerdicts(std::vector<ActionVerdict> const& verdicts);
/// \brief Decodes k_action_verdicts. Throws std::runtime_error on a wrong type tag, a truncated
///   payload, a kind byte at/past `k_verdict_kind_count` or a reason byte at/past
///   `k_action_reject_reason_count`. Bytes after the last verdict are ignored.
std::vector<ActionVerdict> decodeActionVerdicts(std::vector<std::byte> const& datagram);

}  // namespace unbound
