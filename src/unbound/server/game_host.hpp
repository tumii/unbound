/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/ban_list.hpp"
#include "src/unbound/server/beam_shots.hpp"
#include "src/unbound/server/delay_ring.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/input_timing.hpp"
#include "src/unbound/server/round_launches.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/server/token_bucket.hpp"
#include "src/unbound/server/vote.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/spectator_list.hpp"

namespace unbound {

/// \brief The client liveness timeout: a joiner that has sent nothing but raw Hellos for this many
///   ticks (5 s at the 100 Hz sim) is released: it leaves the ladder's queue and gets its own
///   `k_player_left` match event. A returning client Hellos and spawns fresh with a new id via
///   the picker.
/// \detail Comfortably above the client's own 3 s server-timeout, so a mutual outage resolves as
///   "client reconnects, then respawns via the picker". A stale-uid takeover
///   (`k_stale_takeover_ticks`) releases the same way, far sooner, when a rejoining twin proves
///   the old slot really is dead. The same threshold releases a joiner whose oldest unacked
///   reliable payload is this old (see GameHost, Stuck release).
inline constexpr int k_client_timeout_ticks = 500;

/// \brief Free reliable-outbox slots a joiner's stream needs before GameHost restates the state a
///   full outbox lost (see GameHost, "Reliable outbox").
inline constexpr std::size_t k_reliable_restate_room = 16;

/// \brief A joiner whose reliable outbox has at most this many free slots gets no k_game_events
///   batch that tick (counted in gameEventBatchesShed); other payloads keep the full outbox. It is
///   owed a round listing (see GameHost, "Round listing").
inline constexpr std::size_t k_event_outbox_reserve = 256;

/// \brief Free reliable-outbox slots a joiner's stream needs before GameHost sends it an owed round
///   listing (see GameHost, "Round listing").
/// \detail Engineering choice: half the outbox and twice k_event_outbox_reserve, so a listing is
///   not sent into an outbox that is about to shed again.
inline constexpr std::size_t k_round_listing_min_room = 512;

/// \brief The stale-uid takeover threshold: a joiner is released immediately (as if timed out),
///   rather than making a rejoining twin wait, once it has sent nothing for this many ticks (1 s
///   at the 100 Hz sim) -- see `GameHost::scores()`'s own doc and `GameServer::setAgentUid`.
/// \detail Engineering choice: far above any jitter or packet gap a live
///   client shows, far below `k_client_timeout_ticks` (500), and shorter than any process
///   restart. "As if timed out" includes the match-event feed: the released agent gets exactly
///   one `k_player_left` (`MatchEventKind::k_player_left`), like the ordinary timeout path's own
///   -- queued the moment the takeover happens (mid-`poll()`, inside `handleDatagram`) and
///   emitted on the very next `tick()`, the same batch every other match event of that tick rides.
inline constexpr int k_stale_takeover_ticks = 100;

/// \brief The period of the convergent re-broadcasts (2 s at the 100 Hz sim): `tick()` sends
///   k_spectators, k_spawn_markers, k_session_info, k_match_state and k_sim_rules on every tick
///   whose count since construction (that tick included) is a multiple of this, the stats
///   k_stats_broadcast_offset_ticks and the roster k_roster_broadcast_offset_ticks after such a
///   multiple (the first ones on the ticks with those counts), so every one of the seven goes out
///   at least once in any window of this many consecutive ticks (roster, spectators and spawn
///   markers also on change, sim rules also on a phase flip, match state also on the changes
///   `tick()` lists). A lost datagram heals itself within this bound. The roster goes to the peers
///   as the k_roster_batch datagrams of `encodeRosterBatches(roster(), set)` and to the record feed
///   as one whole k_roster (`encodeRoster(roster())`). The spawn markers go to each peer as the
///   k_spawn_markers_batch datagrams of `encodeSpawnMarkerBatches(spawnMarkersFor(peer), set)`, one
///   set shared by every peer of that pass, and to the record feed as one whole k_spawn_markers of
///   `spawnMarkers()`. Each roster or marker send takes one new set (per-host counters starting at
///   1, one for each kind), its batches in index order; no whole k_roster or k_spawn_markers goes
///   to a peer. Stats go to the peers as the k_stats_batch datagrams of
///   `encodeStatsBatches(scores(), set)` (scores() sampled after that tick's step), in index order,
///   under one new set per send (a per-host counter starting at 1), and to the record feed as one
///   whole k_stats (`encodeStats(scores())`); no k_stats goes to a peer. A tick after a successful
///   stageAgentStats or stageAgentRole sends the stats this way too, whatever its count (once on a
///   tick that repeats the stats anyway). A delayed joiner gets the roster, the session info and a
///   redacted match state of these, and none of the others (see GameHost, "Delayed joiners").
inline constexpr std::uint64_t k_roster_rebroadcast_ticks = 200;

/// \brief Ticks from a multiple of k_roster_rebroadcast_ticks to the tick that repeats the stats.
/// \detail Apart from the other broadcasts and, with a snapshot period of 5, from the snapshots, so
///   that no single tick sends them all.
inline constexpr std::uint64_t k_stats_broadcast_offset_ticks = 52;

/// \brief Ticks from a multiple of k_roster_rebroadcast_ticks to the tick that repeats the roster,
///   apart from the rest like k_stats_broadcast_offset_ticks.
inline constexpr std::uint64_t k_roster_broadcast_offset_ticks = 102;

static_assert(k_stats_broadcast_offset_ticks > 0 &&
              k_stats_broadcast_offset_ticks < k_roster_rebroadcast_ticks);
static_assert(k_roster_broadcast_offset_ticks > 0 &&
              k_roster_broadcast_offset_ticks < k_roster_rebroadcast_ticks);
static_assert(k_stats_broadcast_offset_ticks != k_roster_broadcast_offset_ticks);

/// \brief The private line a refused forfeit (outside warmup) answers with.
inline constexpr std::string_view k_forfeit_refused_line = "forfeit is possible during warmup";

/// \brief The private line a delayed spectator's refused command answers with.
inline constexpr std::string_view k_delayed_spectator_command_line =
    "delayed spectators cannot use commands or vote";

/// \brief The private line a joiner gets after a restate: some reliable messages to it were
///   refused by its full outbox and are gone.
inline constexpr std::string_view k_network_hiccup_line = "network hiccup: some messages were lost";

/// \brief The private line a joiner's spawn request answers with while the joiner has picked no
///   team yet.
inline constexpr std::string_view k_pick_team_first_line = "pick a team first";

/// \brief The private line a joiner gets when it asks for a player place and none is free.
inline constexpr std::string_view k_players_full_line =
    "all player places are taken, you can watch";

/// \brief How much longer than the delay the ring keeps the match, in ticks: what a slow
///   connection may fall behind before it skips to the oldest key held.
inline constexpr std::int64_t k_delay_ring_slack_ticks = 1000;

/// \brief The most k_delay_batch messages one tick queues for one delayed joiner.
inline constexpr int k_delay_batches_per_tick = 2;

/// \brief A delayed joiner gets no batch while its reliable outbox has at most this many free
///   slots.
inline constexpr std::size_t k_delay_outbox_reserve = 512;

/// \brief Host ticks between two switches of one joiner from delayed to live.
inline constexpr std::uint64_t k_delay_live_switch_min_ticks = 100;

/// \brief How long a joiner on a team may be without a body and still get the live match, in
///   ticks, while a spectator delay runs (60 s).
inline constexpr std::int64_t k_team_bodiless_live_ticks = 60'000'000'000 / k_physics_tick_ns;

/// \brief `state` without what tells how the match stands: phase k_live, phase_ends_ns 0,
///   team_scores all 0, round_index 0, no zone owners, overtime k_none, empty shootout lines.
///   mode, queue, team_count, mode_changes, suit_cap_thirds and team_population are kept. Pure.
[[nodiscard]] MatchStateData redactedMatchState(MatchStateData state);

/// \brief The suits a ladder entrant with no spawn pick on record may be promoted in, in order of
///   preference: spawnPromoted takes the first one spawnRefusalFor does not refuse (the first one
///   when every one is refused), with its defaultLoadout.
inline constexpr std::array<suit::SuitType, 3> k_unpicked_entrant_suits = {
    suit::SuitType::k_medium, suit::SuitType::k_light, suit::SuitType::k_heavy};

/// \brief A joiner's ballots (k_poll_action votes and toggles, and its /y, /yes, /n, /no lines)
///   closer together than this are dropped.
inline constexpr std::int64_t k_poll_action_min_interval_ns = 1'000'000'000;

/// \brief Host ticks (ticks since start, never the world tick) a joiner's repeated Hello must
///   follow its last answered one to be answered again; an earlier one is ignored whole.
/// \detail An honest client repeats its Hello at most every 500 ms (handshake and map-wait) or
///   1 s (reconnect), so only duplicates and spam fall under it. A fresh peer's Hello is always
///   answered.
inline constexpr std::uint64_t k_hello_repeat_min_ticks = 25;

/// \brief A joiner's reserve-only spawn request closer than this (host time) to its last admitted
///   reserve-only one is held back, as k_spawn_request_min_interval_ns describes; a request of
///   either kind admitted at once discards a held one.
/// \detail A reservation is a map pick or a loadout change, a human action far rarer than this;
///   the limit caps how often one client can make the host re-send every spawn marker.
inline constexpr std::int64_t k_reserve_request_min_interval_ns = 100'000'000;

/// \brief A joiner's non-reserve-only spawn request closer than this (host time) to its last
///   admitted non-reserve one is held back; the newest held spawn request of either kind replaces
///   any earlier one and is applied at the first tick() once the interval has passed.
/// \detail Caps how often one client can make the host send its full-world Welcome. An honest
///   pick is a human action far rarer than this; a client's retry after a lost Welcome is
///   answered no sooner than this after the request it repeats.
inline constexpr std::int64_t k_spawn_request_min_interval_ns = 250'000'000;

/// \brief Team changes a joiner may request at once before further requests wait (see
///   GameHost, "Team request limit").
inline constexpr int k_team_request_burst = 3;

/// \brief Host time that earns a joiner one more team request, up to k_team_request_burst.
inline constexpr std::int64_t k_team_request_refill_ns = 1'000'000'000;

/// \brief Pings a joiner may have answered at once before the rate below applies.
inline constexpr int k_ping_burst = 8;
/// \brief Host time that earns a joiner one more answered ping, up to k_ping_burst.
/// \detail A client sends one ping per 500 ms, half this rate.
inline constexpr std::int64_t k_ping_refill_ns = 250'000'000;

/// \brief Failures in a row of a joiner's send path after which it is released (see GameHost,
///   "Send failures").
inline constexpr int k_send_failure_release_count = 3;

/// \brief After a vote fails, its caller (keyed by uid when its joiner has a non-zero one, else
///   by agent id) may not call another for this long (host time); the host's own ego is exempt.
inline constexpr std::int64_t k_vote_call_cooldown_ns = 30'000'000'000;

/// \brief `/admin <password>` attempts a joiner may make within k_admin_login_window_ns; a
///   further one is refused unread.
/// \detail Counted per uid when the joiner has a non-zero one (kept across a reconnect), else per
///   joiner slot; the host's own ego is never limited.
inline constexpr std::size_t k_admin_login_attempts = 3;

/// \brief The sliding window k_admin_login_attempts counts over (host time).
inline constexpr std::int64_t k_admin_login_window_ns = 60'000'000'000;

/// \brief Whole seconds GameHost holds a map change after announcing it (developer decision).
inline constexpr int k_map_switch_hold_s = 3;

/// \brief The shortest time between two beam lines of the host, in host ticks.
inline constexpr std::int64_t k_beam_print_interval_ticks = 1000;

/// \brief A map change the host has announced and not yet released.
struct PendingMapSwitch {
    std::string map_stem;  ///< the catalogue stem the change loads
    ModeKind mode{};       ///< the mode after the change: the command's, else the running one
    std::int64_t remaining_ns{};  ///< time until the command is released, > 0
};

/// \brief One joiner's round-trip estimate in host ticks, as its reliable stream holds it.
struct JoinerRtt {
    /// \brief The joiner's transport peer.
    PeerId peer = PeerId::k_none;
    /// \brief Its agent id; nullopt while it has not spawned.
    std::optional<std::uint64_t> agent_id;
    /// \brief srtt and rttvar in host ticks.
    RttEstimate estimate;
};

// ISSUE 26-12-12-03 takeJoinerInputTimings and lateCoastedTicks Doxygen reflowed badly
/// \brief One joiner's input timing over the window that takeJoinerInputTimings closed.
struct JoinerInputTiming {
    /// \brief The joiner's transport peer.
    PeerId peer = PeerId::k_none;
    /// \brief Its agent id at the take.
    std::uint64_t agent_id = 0;
    /// \brief Its counts and slack samples since the previous take (or since its slot opened).
    InputTimingWindow window;
};

/// \brief Version-mismatch refusals since the last take.
struct VersionRefusals {
    std::uint32_t count = 0;
    /// The game version of the last refused Hello; nullopt when it carried none (a build from
    /// before the handshake) or when count is 0.
    std::optional<GameVersion> last_version;
};

/// \brief A listen-server host that serves N remote joiners over a Channel while the host also
///   plays locally (its own ego is k_ego_agent_id).
/// \detail It owns the authoritative GameServer and drives the wire protocol (net/messages):
///   - poll(): drain the link. Every arrival is tagged with the transport's PeerId, which is what
///     keeps two joiners apart end to end. Hello opens (or re-opens) that peer's slot and
///     (re)sends a Welcome (the world + the client's id, or the unspawned sentinel) -- it does
///     NOT spawn a body, and it is refused with k_join_refused once the session is at
///     max_players plus the spectator places. A Hello whose game version is missing or is not
///     k_game_version is refused first, with k_join_refused(k_version_mismatch), whatever else
///     holds; an admitted peer sending one is released. Which Hellos restart the joiner's reliable
///     stream is the "Hello" bullet below. A SpawnRequest is what actually spawns/respawns that
///     joiner, server-side, via the spawn factory (which resolves ground height) and marks that
///     agent authored
///     (`GameServer::setAuthored`, again for every joiner after a map change).
///   - k_inputs: decodeInputsMessage of the whole datagram (a throw drops it), for every joiner.
///     First its acks: `acks.reliable` goes to the joiner's stream (ReliableStream::onAck);
///     `acks.snapshot_tick_ns` is judged by the "Delta rule" when the message's map_generation is
///     the host's, before any action of the datagram. Without an agent id nothing else of it is
///     used. Then, with an agent id, every control goes to queueControls; when the message's
///     map_generation equals the host's, the datagram adds one uplink slack sample (the sample
///     takeJoinerInputTimings reports) when it holds a control, and every tickRuns run of its
///     actions that takeIfFresh(run, the joiner's action watermark) accepts goes to queueActions
///     with the joiner's blind window for the run's tick. A run takeIfFresh refuses is dropped
///     without a verdict. The watermark starts at 0 when the host admits a peer it does not hold
///     and lives as long as that joiner: every later Hello of the peer (whatever its nonce),
///     respawn, removal of its agent and map change keeps it. The blind window of a run tagged T is
///     `blindWindowTicks(T, ack)`: `ack` is the newest snapshot tick the joiner had acked at
///     arrival when T is after the world tick, else the one it had acked right before the host
///     produced T (none when the host no longer remembers T, or nothing was acked then).
///   - Every Welcome to a joiner names actionSeqFloor(its action watermark).
///   - Every Welcome to a joiner, a delayed one included, names the map of the k_session_info the
///     host announces: configureServerInfo's `map_name`, after changeMap the new map's. Without
///     configureServerInfo and changeMap both names are empty.
///   - Every snapshot part of a joiner with an agent id carries that joiner's action watermark
///     as actions_received (k_every_action_received without an agent id), read after tick().
///   - Every snapshot part of a joiner carries `uplink_slack_ticks`: the joiner's
///     UplinkSlackWindow minimum at the current host tick (ticks since start), fed with the one
///     inputArrivalSlackTicks sample of every k_inputs from it with an agent id, at least one
///     control and the host's map generation (the sample its input-timing window also takes),
///     reset in both branches of an answered Hello and at every map change.
///   - tick(): after the authoritative tick, every action verdict goes to the joiner that owns
///     the agent through its reliable stream (k_action_verdicts); a verdict for the host's own
///     ego (never authored) or for an agent with no connected joiner is dropped.
///   - Loadouts on the reliable stream: every agent's loadout of the server state as
///     k_agent_loadouts (at most 255 rows each). At a Hello that restarts the joiner's stream it
///     is queued on the joiner's reliable stream and leaves with the next tick's reliable drain,
///     after the unreliable Welcome; at a map change it is queued after the reliable Welcome. Every
///     tick the loadouts that changed go to every joiner on its reliable stream; they are withheld
///     from a joiner while its loadouts are owed (see "Reliable outbox"), and a refusal there makes
///     them owed.
///   - tick(): advance one authoritative tick and send each joiner ITS snapshot on cadence,
///     per viewer (the joiner's own agent in owner form, every other agent public) --
///     a record delta against the newest snapshot that joiner itself acked (see "Delta rule"),
///     the base taken from one ring of the host's recent cadence
///     snapshots shared by every joiner. Every connected joiner that is not delayed gets its
///     snapshots, with or without a body (before its first spawn, dead, spectating, or after
///     changeMap).
///   - Snapshots: every joiner that is not delayed gets one snapshot per cadence tick, as the
///     k_snapshot_part datagrams of its delta parts in index order. Decoded, the snapshot of tick T
///     is `viewedBy(w, id)`. id is the joiner's agent id at send time; without one every agent is
///     public, and k_unspawned_agent_id stands for it in the next rule. w is state() at T without
///     explosions and without the rounds for which isRemoteAgentRound(round, id) holds; those no
///     agent minted come first, then the joiner's own, each group in world order. Its sections
///     are k_joined_snapshot_sections, from the first snapshot after a Hello on.
///   - Delta rule: an ack (`UplinkAcks::snapshot_tick_ns`) counts only when its datagram names the
///     host's map generation, its tick is one of the last 64 cadence snapshots sent to that joiner
///     since its Hello or the last changeMap, and is newer than its current acked tick.
///     The base is the newest counted ack's snapshot as that joiner was sent it, while its tick is
///     among the host's last 64 cadence ticks; otherwise the parts name no base.
///   - Order: on a cadence tick every bundle that carries this tick's events leaves before the
///     first snapshot part of any joiner. Reliable messages queued later in the tick (by a held
///     request, a switch to live, a restate, a round listing, for a delayed joiner) leave at its
///     end. ReliableStreamConfig::max_resends_per_drain holds for each of the two sends.
///   - Snapshot size: a snapshot that needs over 255 parts is not sent and not recorded
///     (snapshotsSkippedForSize()); the first one prints one line to stdout. tick() does not throw.
///   - Chat from a joiner (k_chat): a joiner without an agent id has only its `/admin` lines
///     read (see "Delayed spectators"). For one with an id, a line with empty text is ignored. A
///     line `chatLineRated` (world/chat_line_rated.hpp) calls not rated (a command) is routed at
///     once (routeChatOrCommand) and reads and changes no cooldown. A rated line is judged with
///     tryChatLine at host time (ticks since start x k_physics_tick_ns) and
///     k_chat_server_tolerance_ns against the sender's cooldown: one per uid for a joiner whose
///     identity has a non-zero uid, kept by the host across the joiner's release, a reconnect and
///     map changes, and shared by every connection announcing that uid; else the joiner's own,
///     which lives as long as its peer slot. A refused line is neither stored, routed nor run; the
///     joiner alone gets one private line (deliverPrivateChat) "chat blocked, wait <n> s", n =
///     chatCooldownRemainingNs at that host time rounded up to whole seconds, at least 1. An
///     accepted line takes routeChatOrCommand. The host's own ego (postLocalChat) is not
///     rate-limited.
///   - Admin login limit: a joiner's `/admin` line with at least one argument counts as one
///     attempt; one that would be its (k_admin_login_attempts + 1)-th within the last
///     k_admin_login_window_ns is not run: the joiner alone gets the private line "too many admin
///     attempts, wait <n> s", n = whole seconds (rounded up, at least 1) until the oldest counted
///     attempt leaves the window. A refused attempt does not count.
///   - Command rights: a command line is run with CommandRights::k_host for k_ego_agent_id, k_admin
///     for a joiner held as admin, else k_player, and `admin_password` as set by setAdminPassword.
///     A joiner held as admin before its first spawn keeps it with the id it gets, but cannot
///     command until then, `/admin` aside.
///     A returned GrantAdminCommand{agent} is applied at once (never queued): the joiner owning
///     `agent` is held as admin until its next Hello that restarts its stream or its release, and
///     every client gets the server line "<name> is admin" (deliverChat, k_server_chat_agent_id,
///     ChatScope::k_all, clamped to k_max_chat_text_bytes; <name> as commandPlayers() lists it); a
///     joiner that was delayed until then gets that line once, privately; an
///     agent no joiner owns changes nothing and gets no line. commandPlayers() sets is_admin from
///     the same state.
///   - Mute (setMuted, isMuted): a line from a muted sender that is not a command (`isChatCommand`
///     on the sanitized text) is neither stored nor routed; the sender alone gets the private
///     line "you are muted". Commands from a muted sender run as usual. commandPlayers() sets
///     is_muted from isMuted.
///   - Delayed spectators (spectatorDelayed): a chat line from such a joiner that isChatCommand
///     accepts on the sanitized text, and whose parsed verb is not `admin`, is neither stored,
///     routed nor run; the joiner alone gets the private line k_delayed_spectator_command_line.
///     The mute check comes first. `/admin` is handled as for anyone. A k_poll_action from such a
///     joiner is dropped silently and does not count against k_poll_action_min_interval_ns.
///     Plain chat lines are routed as usual. The host's own ego is never delayed.
///     A joiner without an agent id may send `/admin <password>`: the same attempt limit and
///     replies as for anyone (adminLogin), sent to it alone; success holds it as admin, answered by
///     the private line "you are admin" and no broadcast. Every other chat line from it is dropped.
///   - Delayed joiners (joinerDelayed): such a joiner receives nothing about the match younger than
///     spectatorDelay() seconds, neither by content nor by the moment a message arrives. Where
///     another entry sends something to every joiner, this one decides whether a delayed joiner
///     gets it. It gets no snapshot part, k_game_events, k_round_listing, k_match_event,
///     k_match_summary, k_poll_state, k_hit_confirm, k_damage_taken, k_agent_loadouts,
///     k_voice_line, k_stats_batch, k_spawn_markers_batch, k_sim_rules or k_spectators, and none of
///     these is owed to it or counted as refused or shed. Its k_match_state is
///     redactedMatchState(matchState()) with, as team_population, the players on each team whether
///     alive or dead: the playing ego and the joiners with an agent id by their team, and the map's
///     bots until they are kicked (a dead bot leaves the live population, not this one). It goes
///     out with its Hello's answer, at a map change, on the tick() that turns it delayed, on every
///     tick() whose count since construction is a multiple of k_roster_rebroadcast_ticks, and on a
///     tick() after which its bytes differ from the last one sent to that joiner; never because the
///     live one went out (a phase flip, a score, a countdown, an overtime, a shootout line, a
///     zone's owner or stageLiveMatch moves nothing). Every Welcome to it (to a Hello or a spawn
///     request) holds the live tick and rules and nothing else of the world; a map change sends it
///     the session info and the match state, no Welcome. It gets k_chat_line only for private
///     server lines and for lines typed by an agent on k_spectator_team that chatVisibleTo it;
///     without an agent id it gets no such typed line, live or in a batch. Roster, session info,
///     k_team_assigned, k_pong, k_respawn_refused and the verdicts on its own actions stay live;
///     the set number of the roster batches also grows with every Hello the host answers. The
///     answers to its own team pick and spawn request come from the live match: a refusal says that
///     the team has no lives left or the suit is full, the latter without the count
///     (spawnRefusalLine without show_cap), and a request for a lost spot gets the line and the
///     refusal of "Lost spot", from which the joiner can learn the live owner of that zone. A team
///     pick ends the delay while the joiner has not used up its time without a body
///     (joinerDelayed); a body always does. In a teamless mode a spawn request without a team pick
///     gives an id-less joiner its id and body and, by the next tick(), the live match. In place of
///     the rest it gets, reliably and in order, the k_delay_batch datagrams of the DelayRing that
///     are due at the delay, starting with a key batch (DelayRing::startFor), at most
///     k_delay_batches_per_tick per tick and only while its outbox has more than
///     k_delay_outbox_reserve free slots; one that fell behind the ring continues at its oldest
///     key. A batch longer than k_max_message_bytes is left out with every batch up to the next
///     key, and the first one of a map prints one line to stdout. Lines typed
///     by agents on k_spectator_team are not in the batches.
///   - Delay switch: k_delay_state goes out reliably after every answered Hello while
///     spectatorDelay() > 0, and in the tick() after joinerDelayed changed for a joiner. Its
///     starts_in_s is the whole seconds, rounded up, until the first batch is due. With
///     spectatorDelay() 0 no k_delay_state is ever sent.
///     To a delayed joiner on a team, k_team_assigned{its team, forced false} follows every
///     k_delay_state{true}. Every team request the host takes from a delayed joiner, a spectate one
///     included, is answered with k_team_assigned{the team it now has, forced false}
///     (k_spectator_team for a spectator), since no stats row tells it; a pick refused for a joiner
///     with an agent id is answered with its unchanged team. One that is ignored (see "Team
///     request role") is not answered; one that finds no free player place gets the forced answer
///     of "Player places" instead.
///     To delayed: at the start of that tick(), or right after its server step.
///     To live: at the end of that tick(), after everything else the tick sends plainly, so the
///     joiner is served as a delayed one until then. The order of sends is: (1) on its reliable
///     stream k_delay_state{false}, k_session_info, k_welcome with the live world, k_match_state,
///     k_sim_rules and every loadout, then the team chat backlog of an agent id it got while
///     delayed, then the round listing (see "Round listing"); (2) that stream is drained; (3) its
///     spawn markers as plain datagrams; (4) from the next tick() on it is served as a live joiner,
///     and its first snapshot names no base. That Welcome's world is later than the one of every
///     Welcome the joiner was sent on this map: when one went out in this very tick() the switch
///     waits for the next. A joiner that turned live by a switch less than
///     k_delay_live_switch_min_ticks ago and was delayed since stays delayed until that time has
///     passed or its agent has a body. Other chat of the time it was delayed is not sent. A plain
///     datagram may still reach the client before the sequence (reordering, or a bundle lost and
///     sent again), and a client that counts itself delayed drops it. Nothing of that is lost for
///     good: spawn markers, stats and the spectator list come again within
///     k_roster_rebroadcast_ticks (until then the client's spectator list is empty), a
///     snapshot at every cadence tick.
///     A Hello that restarts the stream is answered by joinerDelayed as it is then and is no
///     switch; a repeated one may turn a joiner delayed, but a turn to live waits for the tick().
///   - Ban (kickBan, isBanned): a joiner whose k_player_info names a banned uid is refused and
///     released after that datagram's handling, as isBanned describes.
///   - Votes: a /vote, /y, /yes, /n or /no line (from a joiner or postLocalChat) runs the vote
///     held here (handleVoteCommand, settleVote); its call, ballot and result lines are broadcast
///     server chat lines, and a passed vote's proposal is queued for takePendingCommands as the
///     command its /force twin yields, from the caller. The verdict is taken right after every call
///     and ballot (in poll() for a joiner's line or k_poll_action, in postLocalChat or
///     localPollAction for the host's), and once per tick() for the idle close and leavers; a
///     vote that passes there is queued at that moment, so a passed map vote's hold starts then
///     (at the current ticks since start), not at the next tick(). One vote at a time;
///     voteRunning() tells. A /y, /yes, /n or /no line is a ballot like the matching k_poll_action
///     (applyPollAction): one equal to the sender's standing ballot is dropped silently, and a
///     joiner's is subject to the same k_poll_action_min_interval_ns gate, sharing one budget with
///     its k_poll_action. After a vote fails, its caller's next call within
///     k_vote_call_cooldown_ns gets the private line "vote call blocked, wait <n> s" (n rounded up,
///     at least 1) and opens nothing; a passed or cancelled vote leaves no cooldown.
///     Every vote line is clamped to k_max_chat_text_bytes. Broadcast (deliverChat,
///     k_server_chat_agent_id, ChatScope::k_all): the call "<caller> called a vote: <question>;
///     /y or /n (<yes>/<needed> yes)"; a ballot "<name> votes yes: <yes>/<needed> yes, <no> no"
///     (or "votes no: …"); "vote passed: <question>"; "vote failed: <question>"; "vote
///     cancelled: <question>" (changeMap). Private (deliverPrivateChat): "a vote is running:
///     <question>" (the running one's) to a caller while a vote runs, "no vote is running" to a
///     voter without one. Names are the ones commandPlayers() lists; the counts are countVote's
///     over the eligible voters (commandPlayers() ids without is_bot) after the call or ballot.
///   - Map switch: every ChangeMapCommand (a map, mode-with-map or dev_test_map command, or a
///     passed map vote) is held k_map_switch_hold_s seconds of ticks before takePendingCommands
///     returns it (pendingMapSwitch). Broadcast (deliverChat, k_server_chat_agent_id,
///     ChatScope::k_all, clamped to k_max_chat_text_bytes): "switching map to <stem> (<mode name>)
///     in <k_map_switch_hold_s> s" when one is queued (also when it replaces a held one, whose hold
///     then starts again), then "switching map in <n> s" for each whole second n from
///     k_map_switch_hold_s - 1 down to 1 (tick()).
///   - Poll: once per tick(), after the vote verdict, every joiner with an agent id gets
///     pollStateFor(its id) as one k_poll_state on its reliable stream when it differs from the
///     last one sent to it, compared with samePollStanding (the two countdowns left out). A joiner
///     that never got one since its Hello counts as last sent the empty state, so an empty state is
///     never the first message; a Hello that restarts its stream (join or reconnect) and changeMap
///     reset that memory, so the first tick() after either sends the joiner its current state
///     unless that is empty. A joiner's k_poll_action runs k_vote_yes / k_vote_no as
///     handleVoteCommand(CastVoteCommand{its id, yes}) and k_toggle_ready as toggleReady(its id).
///     Two guards drop an action silently (no line): a vote action equal to the joiner's standing
///     ballot on the running vote, and an action less than k_poll_action_min_interval_ns (host
///     time) after that joiner's last accepted one (an action exactly at the interval is accepted).
///     The chat cooldown does not apply. A joiner without an agent id is ignored.
///   - Chat backlog: a Hello that restarts the joiner's stream gets the recent all-scope lines,
///     plus the team lines a joiner that already has an id may see (chatVisibleTo). When a
///     joiner's agent id is first assigned (after its pending team is applied), it gets the recent
///     k_team lines chatVisibleTo it, oldest first; all-scope lines are not sent again.
///   - Game events: every joiner (spectators included, delayed ones not) gets each tick's
///     `toNetEvents(events())` (never the k_bounce events, which reach the record feed only)
///     through `RoundLaunches::withLaunchOffsets`: a k_despawn may carry its position relative to
///     its round's k_fire (`endPosition`, net/launch_offset.hpp), whether or not the joiner got
///     that k_fire. They go out in that tick, with no relevance filter, in the order of
///     toNetEvents, through its reliable stream, as the
///     k_game_events batches of `encodeGameEventBatches(the tick's events, map generation,
///     k_live_game_events_max_bytes)` (each as many events as fit one unchunked reliable bundle
///     entry), encoded once per tick, unless its outbox room is at or below
///     k_event_outbox_reserve (then that tick's batches are shed for it and counted in
///     gameEventBatchesShed()); a joiner gets the events of the ticks after its Hello; on a
///     cadence tick the tick's events leave before the snapshots (see "Order"), and a joiner whose
///     event send threw gets no snapshot that cadence.
///   - Round listing: a joiner that is not delayed is sent one k_round_listing on its reliable
///     stream, with every round of state() for which isReconstructedRound(round, its agent id, or
///     k_unspawned_agent_id) holds, in world order, and state()'s tick (a) in the tick() after a
///     Hello that restarted its stream, (b) in the tick() that turns it live, (c) after a tick
///     whose k_game_events were not all queued for it, in the first tick() at least
///     k_action_late_window_ticks ticks after the last such tick. Each waits until its outbox has
///     k_round_listing_min_room free seqs, and several owed ones are one. It follows that tick's
///     event batches on the stream. An empty one is sent too. A map change drops an owed one: the
///     new world has no rounds. So does a switch to delayed. One longer than k_max_message_bytes is
///     not sent and no longer owed; the first one prints one line to stdout. It owes no
///     k_network_hiccup_line and never reaches the record feed.
///   - Ladder entry: the constructor registers the host's own ego (when the initial world has a
///     body for k_ego_agent_id) as the ladder's first entrant (GameServer::joinQueue); bots never
///     enter it. A joiner enters it on its first non-reserve_only SpawnRequest (the one that
///     gives it an id, after its pending funnel team is applied), never on Hello; so after the
///     ego the ladder holds joiners in the order of their first spawn. In a ladder mode (duel,
///     slice wars) joinQueue lands every new entrant in spectators until a warmup promotes it.
///   - Spectate as forfeit: a joiner with an id whose k_team_request{k_spectate} arrives while
///     GameServer::isDuelist (ladder modes only, never shootout) holds for it goes to
///     requestForfeit instead of assignSpectator; in shootout every spectate request goes to
///     assignSpectator.
///     Accepted (warmup, someone waiting behind the duelists): it moves to the ladder's back and
///     the next tick's promotion spectates it. Refused: that joiner alone gets
///     k_forfeit_refused_line privately; its slot, team and body are kept.
///   - Team request role: a k_team_request's `role` is applied after its team part: for a joiner
///     with an id, after a k_auto_team request, GameServer::setAgentRole(id, role) (a refusal is
///     silent); after a k_join_team request only when its assignTeam succeeded or the joiner
///     already was on the requested team (a refused switch leaves the role on the current team
///     untouched); a k_spectate request ignores it. A joiner without an id keeps the
///     role beside its pending team (k_spectate resets it to k_flex), and when addAgent mints its
///     id, setAgentRole(id, pending role) runs right after the pending team's assignTeam.
///     resetTeamsForNewMode resets every joiner's pending role to k_flex with its pending team.
///     A k_join_team from a joiner without an id naming a team that is not teamPlayable under
///     modeRules().team_count is ignored: its pending team and role stay as they were and nothing
///     is sent, but a remembered spectate request is cleared.
///   - Player places: a player place is held by the listen host's ego (always, also while it
///     watches), by a joiner on a team or with a pending team pick (team 0 of a teamless mode
///     included once it has an id), and by a joiner on the ladder of a ladder mode, which keeps
///     it while it spectates. Every other joiner is a spectator, one that has picked nothing yet
///     included. A k_spectate request is never refused because of a count. A joiner that holds no
///     place and asks for one (a k_join_team whose team is teamPlayable, a k_auto_team, or in a
///     mode without teams a non-reserve_only spawn request before it has an id or a team pick)
///     while max_players > 0 places or more are held stays connected and becomes a spectator: it
///     gets the private line k_players_full_line and k_team_assigned{k_spectator_team,
///     forced = true}, both reliable, and no team, no body and no new id (one that has an id keeps
///     it), and it loses a spawn marker set earlier. A refused spawn request is not recorded as
///     its last one, sets no spawn marker, and is also answered with a Welcome. A reserve_only
///     request in the same case is ignored: nothing is sent, no marker is set and the joiner stays
///     as it was. The request may be repeated and is granted once a place is free. A holder's own
///     team or role change is never refused. forceTeam on a joiner without a place returns false
///     then and sends nothing. A mode change moves nobody because of a count.
///   - Shootout fighters: in k_shootout every fighter, at a round start and as a mid-round
///     replacement (a k_up_next), stands in a fresh body that replaces any body it has: full
///     armor, shield and energy and a full pouch, at selectSpawn of its last requested spot, with
///     the request's loadout, in the spawn factory's timed hold. A fighter that cannot get one (no
///     request on record, an unknown id, a spawnRefusalFor refusal) is skipped through
///     GameServer::skipFighter, which removes any body it holds. The survivor of a bout gets no
///     k_up_next and stays untouched. The go-live respawn does not run.
///     A joiner's first spawn request while a shootout is live or in intermission adds its id
///     (and team and ladder place) but GameServer::withdrawWaitingBody takes the new body out at
///     once; the Welcome carries the id and no body for it.
///   - No body before a team: in a mode with teams, nobody gets a body before a team is picked.
///     A SpawnRequest from a joiner without an id and without a pending funnel team (no
///     k_team_request yet, or a k_spectate one last; an ignored k_join_team, see "Team request
///     role", counts as none) while modeRules().team_count > 0 (in a
///     teamless mode such a joiner lands on team 0, the only team, when a player place is free,
///     see "Player places"): its
///     last_spawn_request is recorded as for any request; then nothing else happens for a
///     reserve_only request; any other gets k_pick_team_first_line as one private server line on
///     its reliable stream and a Welcome with k_unspawned_agent_id. No spawn marker, no id, no
///     ladder entry, no team assigned on its behalf. A later k_team_request does not replay that
///     request: such a joiner gets its body from the first SpawnRequest the host receives after
///     its team pick. The listen host's ego starts bodiless too:
///     the session calls spectateLocal right after construction, and respawnLocal (resetAgent's
///     spectator gate) builds no body until requestLocalTeam succeeds. A world pre-composed with
///     an ego body keeps it (test scaffolding; neither binary does that without spectateLocal).
///   - Spawn refusal: every non-reserve_only SpawnRequest that passes the team-pick check above
///     (a joiner with an id, a pending funnel team, or a teamless mode) and is not refused a
///     player place is checked before any body is built
///     with GameServer::spawnRefusalFor(id, teamOf(id), loadout suit) for a joiner with an id,
///     (nullopt, its pending funnel team, loadout suit) for a joiner without one (team 0 in a
///     teamless mode when it picked none). A refusal (a k_lives team at 0 lives in live with no
///     body, a first spawn included; or the suit over the team's cap) gives no
///     body and mints no id: that joiner alone gets spawnRefusalLine as one server chat line on
///     its reliable stream (an id-less joiner included); addAgent/resetAgent are not called; the
///     spawn marker is still recorded and broadcast (except for a spectator with an agent id
///     outside a ladder, see spawnMarkers()) and the Welcome is still sent (with
///     k_unspawned_agent_id when it has no id), as for any request that passed the team-pick
///     check and the player-place check; the joiner is also sent one k_respawn_refused with the
///     matching RespawnRefusalReason (k_no_lives or k_suit_full) over its reliable stream, queued
///     after the line. The Welcome goes out raw at once, while the line and the refusal leave with
///     the next reliable drain of a tick(), so the client sees the Welcome first. A non-reserve
///     request of a joiner with an id whose resetAgent returns false while teamOf(id) is not
///     k_spectator_team queues k_respawn_round_line as a server line and then one
///     k_respawn_refused(k_round) on its reliable stream; the Welcome is still sent, raw and
///     so ahead of both. A
///     reserve-only request, and a spectator's request (a ladder entrant's pick, replayed on
///     promotion), never send k_respawn_refused. A ladder promotion's
///     replayed request (spawnPromoted) and respawnLocal run the same check with the promoted
///     id or k_ego_agent_id. The request a promotion replays is the entrant's latest
///     SpawnRequest as received, reserve_only or not (the joiner's last_spawn_request, the
///     ego's last respawnLocal), recorded whether that request was refused or not, a lost spot
///     aside (see "Lost spot"). A ladder entrant that went through the join funnel once (any
///     joiner with an id; the ego once respawnLocal ran) promoted with no request on record (none
///     since the last changeMap or resetTeamsForNewMode, or forgotten with its lost spot) gets the
///     server's default pick instead: the defaultLoadout of the first k_unpicked_entrant_suits
///     entry spawnRefusalFor does not refuse (else the first entry, refused as any request is), at
///     defaultSpawnRequest of its team, placed by selectSpawn like any request and not recorded as
///     its last request. A promotion that gives a joiner's agent a body sends that joiner one plain
///     k_welcome, as a k_spawn_request does.
///   - Lost spot: a k_spawn_request whose point is spawnSpotLost for the joiner's team (its pending
///     funnel team without an id, team 0 without either) is not placed. The joiner's recorded
///     request is cleared, its marker and body stay as they are, and it gets k_spawn_spot_lost_line
///     as one private server line. A non-reserve_only one is also answered by one
///     k_respawn_refused(k_no_spot) on the reliable stream after the line, and by the Welcome, as
///     for a spawnRefusalFor refusal; it builds no body and mints no id. This check comes before
///     every other rule for spawn requests but the limit that holds one back (see "Spawn request
///     limit"): a held one is judged when it is applied. respawnLocal does the same for the ego:
///     recorded request cleared, line, and, not reserve_only, localRespawnRefusals() grows by one.
///     tick() drops what is lost later (see its "Lost spawns"). A recorded request is judged by its
///     own point: one that selectSpawn moved into a flag zone from a point that is not lost stays
///     on record when that zone is lost, while the marker and a body in its spawn hold there go.
///   - Hello: a Hello naming this build's version but no nonce (decodeHelloNonce nullopt) is
///     ignored when the peer has a joiner. A Hello without a nonce from a peer that is no joiner is
///     not answered and its peer is disconnected. A new peer's joiner gets a reliable stream of
///     epoch = the nonce. A known peer's Hello within k_hello_repeat_min_ticks host ticks of the
///     last answered one is ignored whole. One whose nonce equals the joiner's stream epoch
///     re-sends session info, Welcome, match state, sim rules, roster, spectators and spawn markers
///     and resets the snapshot baselines and the uplink slack window, and keeps the stream with
///     everything queued and owed on it (no chat replay, no loadout set). One with another nonce
///     resets the snapshot baselines, the uplink slack window, the owed team and summaries, the
///     poll memory and the admin hold, restarts the stream with epoch = the nonce, queues all
///     loadouts on it, replays the recent chat (see "Chat backlog") and owes the joiner a round
///     listing (see "Round listing"). A delayed joiner is
///     answered with the session info, a Welcome without agents and flags, the redacted match state
///     and the roster only, then k_delay_state (see "Delayed joiners"). Every Welcome to a joiner
///     carries its stream epoch. Every answered Hello sends that peer the k_roster_batch datagrams
///     of `encodeRosterBatches(roster(), set)` and the k_spawn_markers_batch datagrams of
///     `encodeSpawnMarkerBatches(spawnMarkersFor(peer), set)` as plain datagrams, each kind under a
///     new set of its own, with the k_spectators datagram of spectators() between them; a delayed
///     joiner gets only the roster's of these.
///   - Leave: a k_leave from an admitted joiner naming its stream epoch releases it as if timed out
///     (it leaves the ladder's queue, its k_player_left comes on the next tick()) and prints
///     "[host] peer <peer> left" to stdout
///     (printf); one naming another epoch, or from an unadmitted peer, is ignored.
///   - Spawn request limit: per joiner, a reserve-only request is admitted at most once per
///     k_reserve_request_min_interval_ns and any other at most once per
///     k_spawn_request_min_interval_ns (host time, each from its own kind's last admitted one).
///     One not admitted is held; a newer one of either kind replaces it; a request of either kind
///     admitted at once discards it. tick() applies the held one at the first tick its kind's
///     interval has passed, exactly as if it had just arrived.
///   - Repeated and live-body spawn requests (none of this for a lost spot, see "Lost spot"): a
///     non-reserve_only request equal to the joiner's last recorded request (loadout, x_mm, y_mm,
///     dir_x_milli, dir_y_milli, hold_until_release; reserve_only ignored) while the joiner's agent
///     has a body with armor above 0 is answered by one k_welcome for its id and nothing else: the
///     body, its hold, the spawn marker and the recorded request stay as they are. Any other
///     non-reserve_only request while that body's spawn_hold_remaining_ns is 0 is applied as a
///     reserve_only one (marker and recorded request updated, the body untouched, no Welcome). A
///     request for a body in its hold that differs from the recorded one re-places it and restarts
///     the hold, as do requests from a joiner whose agent has no body or that has no id.
///   - Team request limit: a joiner spends one token of its own TokenBucket
///     (k_team_request_burst, k_team_request_refill_ns, host time) per k_team_request applied,
///     before and after its first spawn alike (the spawn does not refill the bucket).
///     Without a token, or while one is already held, the request is held, a newer one replacing
///     it, and tick() applies it when a token is earned.
///     While a team request is held, every spawn request of that joiner is held behind it and
///     applied (subject to the spawn request limit) in the same tick() that applies the team
///     request, after it. A map or mode change drops held spawn requests and the held team
///     request of a joiner with an id. That of a joiner without an id stays, except that a mode
///     change drops a k_join_team whose team it does not keep (teamKeptAcrossModeChange) and sets
///     the role of any other to k_flex.
///   - Ping limit: a k_ping is answered with one k_pong while the joiner's own bucket has a token
///     (k_ping_burst, one more per k_ping_refill_ns of host time); one without is not answered but
///     still counts as traffic for the timeout. One joiner's pings never cost another's.
///   - Hello-only liveness: a datagram whose first byte is k_hello's type does not count as
///     traffic for the liveness timeout (k_client_timeout_ticks), so a joiner that only Hellos
///     is released like a silent one.
///   - Send failures: each joiner's game-event queueing in every tick and its snapshot send on
///     the cadence (in that order and apart: a failing snapshot send loses none of that tick's
///     game events; a failing event queueing, or an encode of the tick's events that throws,
///     skips that joiner's snapshot of the tick), its held spawn request applied by tick() (with
///     its Welcome), its delay switch, its spawn-marker, stats, match-state and sim-rules sends and
///     its reliable drains in tick(), and its ack flush at the end of poll(), run under a
///     catch of std::exception; neither poll() nor tick() lets such an exception out. Every caught
///     exception counts in sendPathExceptions(); a joiner's first one prints "[host] peer <peer>
///     send failed: <what>" to stdout (printf). Each one raises the joiner's failure count by one;
///     a cadence send that completes resets it to 0, and for a delayed joiner, which has none, a
///     reliable drain that sent something. At the end of a tick() every joiner whose count reached
///     k_send_failure_release_count is released as if timed out (its k_player_left on the next
///     tick()) with "[host] peer <peer> released: sending to it failed <n> times in a row". The
///     other joiners are served as usual in the same tick.
///   - Kick delivery: kickAgent, kickBan and a banned k_player_info send the joiner
///     k_join_refused(k_kicked) three times as a plain datagram and also queue it on the joiner's
///     reliable stream, whose outgoing bundles (carrying the refusal's first send, resends of up
///     to the 16 oldest unacked seqs and the owed ack) go out three times each, before the
///     release.
///   - Reliable outbox: a message a joiner's full reliable outbox refuses is counted
///     (reliableSendsRefused()). Refused state is restated: all agents' loadouts, one
///     k_team_assigned with the joiner's team at restate time (forced when any refused one was;
///     sent once) and the refused k_match_summary messages, in that order, once the joiner's outbox
///     has k_reliable_restate_room free slots plus the seqs (ReliableStream::chunkCount) of every
///     owed summary, followed by the private line k_network_hiccup_line, which any refusal owes.
///     While a team or summary message is owed, new ones of that kind join it rather than being
///     sent. A full loadout set queued at a Hello that restarts the stream or a map change
///     satisfies owed loadouts (and clears them when accepted); only the per-tick loadout changes
///     are withheld while loadouts are owed and wait for the restate. Each joiner's reliable stream
///     uses the default ReliableStreamConfig outbox (max_outbox), bundle size (max_bundle_bytes)
///     and payload cap (max_payload_bytes), so an owed summary of s bytes takes
///     ReliableStream{}.chunkCount(s) seqs, and times its resends from the joiner's measured round
///     trip (from snapshot acks, or from the stream itself when it sends none). Each restate (also
///     one that owes only the line) counts in reliableRestates() and prints to stdout (printf)
///     "[host] peer <peer>: reliable outbox overflowed, owed messages queued again". Other refused
///     messages are lost. A Hello that restarts the stream clears what is owed. A k_poll_state the
///     outbox refused does not count as sent, so the next tick() tries it again.
///   - Stuck release: a joiner whose oldest unacked reliable payload went out more than
///     k_client_timeout_ticks host ticks ago is released exactly as a timed-out one (its
///     k_player_left included) and "[host] peer <peer> released: reliable messages unacked for
///     5 s" is printed.
///   - Beam count: a joiner's beam shot (isBeamProjectile of its weapon's body) is counted in
///     beamTally() by the first tick() at least k_beam_settle_ticks after the tick() that fired it.
///     The server's verdict is isBeamHit in state(). The client's is "hit" when a k_beam_hit with
///     the shot's projectile id came from that joiner before, else "miss". A k_beam_hit whose shot
///     is not fired within k_beam_settle_ticks adds one to `refused`. The ping is the joiner's
///     joinerRtts() srtt at the firing tick(), in ms; a shot fired while joinerRtts() has no entry
///     for the joiner is not counted. A joiner's release, a Hello that restarts its stream and a
///     map change drop open shots and reports uncounted. While the counts change, tick() prints
///     them to stdout (printf) as "[host] " + beamTallyLine, at most once per
///     k_beam_print_interval_ticks. A k_beam_hit from a joiner without an agent id is ignored. A
///     truncated one is dropped like any malformed datagram and adds to no count. Nothing here
///     changes the match.
///   Everything per-joiner (id, inputs, ack baseline, reliable streams, identity, spawn marker,
///   liveness) lives in one Joiner record, so nothing is special about the first client to
///   connect. Deliberately headless (no SDL) so the whole join/spawn/step/snapshot flow is
///   unit-testable over a real UdpChannel.
///   After every GameServer::tick each spotLines() entry goes through deliverChat (the local ego
///   when chatVisibleTo admits it, every admitted joiner, the record feed).
class GameHost {
   public:
    /// \brief Builds a spawn PlayerState for a validated loadout at (x, y) mm on the plane -- the
    ///   host owns spawn placement (ground height, etc.).
    /// \pre The loadout handed here has already passed validateLoadout (or is sanitizeLoadout's
    ///   repair of one that didn't) -- see the k_spawn_request handling in
    ///   poll()/spawnPromoted/respawnLocal.
    using SpawnFactory = std::function<PlayerState(Loadout const&, double x_mm, double y_mm)>;

    GameHost(GameMap map, WorldState initial, Channel* client_link, SpawnFactory spawn_factory,
             std::size_t history_capacity, int snapshot_period_ticks);

    /// The host's own ego input for the next tick (routed to k_ego_agent_id).
    void setLocalInput(PlayerInputState input);

    /// \brief The input `agent_id` applies from the next tick() on, until replaced:
    ///   `GameServer::setInput(agent_id, input)`.
    /// \detail Latest-wins. An agent with no buffered input steps with a default (no-keys) input.
    ///   `setBotInput(k_ego_agent_id, x)` is `setLocalInput(x)`. An agent a joiner drives (marked
    ///   authored) ignores it. An id with no body is never stepped, so its input has no effect.
    void setBotInput(std::uint64_t agent_id, PlayerInputState input);

    /// \brief Gives the bot `agent_id` a roster identity: `roster()` lists it and the scoreboard
    ///   name becomes `identity.name` (`GameServer::setAgentName`).
    /// \detail `identity.agent_id` is ignored; the roster entry carries `agent_id`. A second call
    ///   for the same id replaces the first. `roster()` lists bot identities after the joiners,
    ///   in ascending id, while this host keeps them: until the next `changeMap`, which drops
    ///   them all. The roster goes out at the next tick() (the roster-dirty rule
    ///   `setLocalIdentity` uses).
    /// \pre `agent_id != k_ego_agent_id` (the ego's identity is `setLocalIdentity`'s).
    void setBotIdentity(std::uint64_t agent_id, AgentIdentity identity);

    /// \brief Stores `state` as `agent_id`'s body: `GameServer::resetAgent(agent_id, state)`.
    /// \detail Returns false, changing nothing, when one of resetAgent's gates refuses: a
    ///   spectator, an eliminated ladder entrant, a shootout body that is not allowed, or a
    ///   `spawnRefusalFor` refusal. Returns true otherwise, and the next tick() steps the stored
    ///   body.
    /// \pre Between ticks.
    [[nodiscard]] bool placeAgent(std::uint64_t agent_id, PlayerState state);

    /// \brief GameServer::stageLiveMatch; when it returns true, one k_match_state with the staged
    ///   values goes to every joiner that is not delayed and to the record feed at once
    ///   (not at the next cadence). Returns what the server returned.
    /// \pre Between ticks.
    bool stageLiveMatch(std::array<std::int64_t, k_max_teams + 1> const& team_scores,
                        std::int64_t clock_left_s);

    /// \brief GameServer::stageFlagCarry, forwarded. The change reaches clients and recordings
    ///   with the next snapshot.
    /// \pre Between ticks.
    bool stageFlagCarry(std::uint8_t flag_team, std::uint64_t agent_id);

    /// \brief GameServer::stageAgentStats, forwarded. When it returns true, the next tick() sends
    ///   the stats rows (scores()) to every joiner that is not delayed and feeds one encodeStats
    ///   record to the record feed, whatever that tick's count; a tick that repeats the stats
    ///   anyway sends them once. Returns what the server returned.
    /// \pre Between ticks.
    bool stageAgentStats(std::uint64_t agent_id, PlayerStats const& stats,
                         std::optional<std::int64_t> banked);

    /// \brief GameServer::setAgentRole(agent_id, role) for any agent, a bot included; returns its
    ///   result (false: a mode without roles, or the agent not on a numbered team). When it
    ///   returns true, the next tick() sends the stats rows as after stageAgentStats, so they carry
    ///   the role.
    /// \pre Between ticks.
    [[nodiscard]] bool stageAgentRole(std::uint64_t agent_id, PlayerRole role);

    /// \brief Server-authoritative (re)spawn or reservation of the host's own ego: places
    ///   `spawn`'s column through selectSpawn against every OTHER player's reservation, records the
    ///   result as the ego's reservation (with `direction`), and -- unless `reserve_only` -- resets
    ///   the ego's body to the (possibly relocated) spawn state.
    /// \detail `spawn` must come from the host's own spawn factory (the hold is already set); a
    ///   relocated point is rebuilt through that factory, keeping `spawn.hold_until_release`; the
    ///   recorded last spawn request never asks for the hold, so a promotion replay (spawnPromoted)
    ///   spawns unheld. The last spawn request is remembered even while the ego is a spectator (a
    ///   later promotion replays it); the reservation of a spectating ego is recorded only on a
    ///   ladder (GameServer::isQueueEntrant), else none is set. Keeps the rest of the world (bots,
    ///   joiners) intact -- so the host dying doesn't disturb anyone. Not reserve_only with
    ///   GameServer::spawnRefusalFor(k_ego_agent_id, its team, spawn's suit) set: the reservation
    ///   is still recorded (under the rule above), the ego gets spawnRefusalLine privately and no
    ///   body, and localRespawnRefusals() grows by one. Not reserve_only with resetAgent returning
    ///   false while the ego is not on k_spectator_team: the ego gets k_respawn_round_line
    ///   privately and localRespawnRefusals() grows by one; a spectator's refused reset counts
    ///   nothing.
    ///   Before all of this, a column that is spawnSpotLost for the ego's team is not placed: the
    ///   recorded last spawn request is cleared, the reservation and the body stay as they are, the
    ///   ego gets k_spawn_spot_lost_line privately and, not reserve_only, localRespawnRefusals()
    ///   grows by one.
    void respawnLocal(PlayerState spawn, Vec3d const& direction, bool reserve_only);

    /// \brief How many times the ego got no body since construction: a non-reserve respawnLocal
    ///   refused for a lost spot (spawnSpotLost), by spawnRefusalFor, or by resetAgent while the
    ///   ego is not a spectator, every refused death or round-end respawn of the ego and every held
    ///   body of it withdrawn from a lost spot (see tick()). Never decreases.
    [[nodiscard]] std::uint32_t localRespawnRefusals() const;

    /// The host's own suicide -- the local counterpart of a joiner's k_suicide_request, through
    ///   the same authoritative death path (false = no living body to kill).
    [[nodiscard]] bool killLocal() { return m_server.killAgent(k_ego_agent_id); }

    /// \brief The host's own SPAWN NOW -- the local counterpart of a joiner's
    ///   k_spawn_release: `GameServer::releaseSpawnHold(k_ego_agent_id)`.
    /// \detail Returns false (nothing changes) when the ego has no body held until release.
    /// \pre Between ticks.
    [[nodiscard]] bool releaseLocalSpawnHold() { return m_server.releaseSpawnHold(k_ego_agent_id); }

    /// \brief Re-clamp/unclamp the served session live (the host owns its clamp).
    /// \detail The next k_session_info broadcast announces the new mode to every joiner, whose
    ///   view gates react. While the constraint is clamped, that session info carries
    ///   `slice_view_allowed = true` whatever setSliceViewAllowed said; unclamping again
    ///   restores the set value.
    /// \pre Call between ticks.
    void setConstraint(MovementConstraint const& constraint) { m_server.setConstraint(constraint); }

    /// \brief Configures the served match rules, forwarded to the underlying GameServer.
    /// \detail Keeps the remembered spawn requests (each joiner's and the ego's), which
    ///   resetTeamsForNewMode clears.
    /// \pre Call between ticks, like setConstraint.
    void setModeRules(ModeRules const& rules) { m_server.setModeRules(rules); }

    /// \brief The spectator delay in whole seconds (GameConfig::spectator_delay_s), captured once
    ///   at host start like setRespawnDelay; 0 (the default) turns the delay off.
    /// \detail Above 0 the host records the match in a DelayRing from this call on: the ring is
    ///   ticked at the end of every tick() with the world after it, and gets every datagram the
    ///   record feed would get while on (see setRecordFeed), whether or not the feed is on, except
    ///   the chat lines typed by an agent on k_spectator_team. The convergent group goes to a new
    ///   ring at the start of the first tick() after this call, so it holds what the host was
    ///   configured with in between.
    /// \pre `0 <= seconds <= 65535`. Called at most once, before the first joiner.
    void setSpectatorDelay(int seconds);

    /// \brief The value setSpectatorDelay stored; 0 before any call.
    [[nodiscard]] int spectatorDelay() const { return m_spectator_delay_s; }

    /// \brief Whether this match is shown late to those who may not see it live: spectatorDelay()
    ///   > 0 and the mode is not a ladder mode (duel, slice wars), where every joiner is an
    ///   entrant.
    /// \detail Read at every call, so a mode change changes the answer at once. It says nothing
    ///   about one viewer: joinerDelayed does.
    [[nodiscard]] bool matchDelayed() const;

    /// \brief Whether the joiner on `peer` watches the match delayed.
    /// \detail False when matchDelayed() is false for a joiner without an agent id, when
    ///   spectatorDelay() is 0, the joiner is held as admin, or no joiner is on `peer`. Otherwise:
    ///   - with an agent id on k_spectator_team: true, unless the id is a queue entrant
    ///     (GameServer::isQueueEntrant);
    ///   - without an agent id and without a pending team pick: true;
    ///   - on a team (its agent's, or its pending pick): never while matchDelayed() is false, else
    ///     true once it has been without a body for k_team_bodiless_live_ticks in total while
    ///     matchDelayed() and owed a body, counted by tick(). A body in the world sets that time
    ///     back to 0 while matchDelayed(); a team request, spectating, a Hello or a map or mode
    ///     change does not. It is not owed one while its last spawn request (none since the last
    ///     changeMap or resetTeamsForNewMode: always owed) could give it none: eliminated, waiting
    ///     while a shootout round runs or in the intermission after it, or its team out of lives. A
    ///     full suit does not count.
    ///   Read at every call; what the joiner is sent follows on the next tick() (see "Delay
    ///   switch").
    [[nodiscard]] bool joinerDelayed(PeerId peer) const;

    /// \brief Whether `agent_id` watches the match delayed: joinerDelayed of the joiner that owns
    ///   it; false for the host's ego, a bot or an unknown id.
    [[nodiscard]] bool spectatorDelayed(std::uint64_t agent_id) const;

    /// The announced respawn countdown (GameConfig::respawn_delay_s), captured once like
    ///   setModeRules -- a match rule, not something a live edit re-broadcasts mid-session.
    void setRespawnDelay(double respawn_delay_s) { m_respawn_delay_s = respawn_delay_s; }

    /// \brief The session's reservation distance (GameConfig::spawn_reservation_distance_m,
    ///   metres), captured once at host start like setRespawnDelay and announced in
    ///   k_session_info.
    void setSpawnReservationDistance(double metres) { m_reservation_mm = metres * 1000.0; }

    /// \brief Whether the session info this host sends (at join and on its re-broadcast
    ///   cadence) allows the 2D slice view; true until set. Takes effect from the next session
    ///   info sent.
    /// \detail A clamped session always announces `true` (SessionInfoData's invariant), so
    ///   `false` only reaches joiners while the host's constraint is free heading.
    /// \todo ISSUE 26-07-19-00 Gate runtime 2D/3D backend switching to solo or 2D-clamped servers
    void setSliceViewAllowed(bool allowed) { m_slice_view_allowed = allowed; }

    /// The host's own team pick -- the local counterpart of a joiner's k_team_request, validated
    ///   by the same GameServer rule (false = rejected).
    [[nodiscard]] bool requestLocalTeam(std::uint8_t team_id) {
        return m_server.assignTeam(k_ego_agent_id, team_id);
    }
    /// \brief The host's own spectate request: requestForfeit(k_ego_agent_id) while the ego is a
    ///   current duelist (GameServer::isDuelist), else GameServer::assignSpectator, after which an
    ///   ego on no ladder loses its spawn reservation (see spawnMarkers()). Returns
    ///   whether it was a plain spectate (false: it was handled as a forfeit, accepted or not).
    bool requestLocalSpectate();

    /// \brief Moves the host's ego to spectators unconditionally (GameServer::assignSpectator,
    ///   never a forfeit): the bodiless start of a listen host.
    /// \pre respawnLocal has not run yet.
    void spectateLocal() { m_server.assignSpectator(k_ego_agent_id); }

    /// \brief A forfeit request from `agent_id` (the ego included): GameServer::forfeit; refused
    ///   -> deliverPrivateChat(agent_id, {k_forfeit_refused_line}). Returns whether accepted.
    bool requestForfeit(std::uint64_t agent_id);

    /// \brief Toggles `agent`'s ready: GameServer::setReady(agent, !isReady(agent)).
    /// \detail Accepted: one broadcast server line (deliverChat, ChatScope::k_all, sender
    ///   k_server_chat_agent_id) "<name> is ready (<tally>)" or "<name> is not ready (<tally>)",
    ///   <name> being the name commandPlayers() lists for `agent` and <tally> the readyTally rows
    ///   after the change, "<TEAM> <ready>/<humans>" joined by ", " in row order, <TEAM> =
    ///   teamDisplayName(team_id); "no players on teams" with no row. Refused: the private line
    ///   "ready is only in warmup" when the phase is not warmup, else "only players on a team ready
    ///   up". Every line is clamped to k_max_chat_text_bytes.
    /// \pre Between ticks.
    void toggleReady(std::uint64_t agent);

    /// \brief GameServer::forceReady(): accepted broadcasts "<name> forced ready" (<name> as above,
    ///   for `agent`); refused answers `agent` privately with "ready is only in warmup".
    /// \pre Between ticks.
    void forceReady(std::uint64_t agent);

    /// \brief The poll state `agent` sees now (0 = the host's own ego).
    /// \detail `vote` is set iff voteRunning(): the question, countVote over the eligible voters
    ///   (commandPlayers() ids without is_bot) saturated at 255 each, `own` the agent's ballot
    ///   (k_none without one or for an id that is not eligible), `idle_remaining_ms` =
    ///   k_vote_idle_close_ns minus (host time - the vote's last_ballot_ns), floored at 0, in whole
    ///   ms, host time being the ticks since start x k_physics_tick_ns. `ready` is set iff the
    ///   match is in warmup and readyTally() is not empty: its rows (counts saturated at 255),
    ///   isReady(agent), readyCounts(agent). An unknown agent gets the same counts with own =
    ///   k_none, own_ready = own_counts = false. Otherwise both are absent. `map_switch` is set
    ///   exactly while pendingMapSwitch() is: its map_stem, modeName(its mode) and its
    ///   remaining_ns in whole ms (rounded down). The same for every agent.
    [[nodiscard]] PollState pollStateFor(std::uint64_t agent) const;

    /// \brief The host's own ego acts on the poll.
    /// \detail k_vote_yes / k_vote_no: as its `/y` or `/n` line (ballot, broadcast line, verdict),
    ///   except that an action equal to its standing ballot does nothing; "no vote is running" is
    ///   still answered privately when none runs. k_toggle_ready: toggleReady(k_ego_agent_id).
    ///   Never rate limited.
    /// \pre Between ticks.
    void localPollAction(PollAction action);

    /// \brief The host's own role pick: GameServer::setAgentRole(k_ego_agent_id, role); returns its
    ///   result.
    /// \pre Between ticks.
    [[nodiscard]] bool requestLocalRole(PlayerRole role) {
        return m_server.setAgentRole(k_ego_agent_id, role);
    }

    /// \brief The host's own auto-join, through the same GameServer rule a
    ///   joiner's k_auto_team request uses; returns the team it lands on.
    [[nodiscard]] std::uint8_t requestLocalAutoTeam() {
        return m_server.assignAutoTeam(k_ego_agent_id);
    }

    /// The host's own team as the server has it -- k_spectator_team while spectating, which is
    ///   how the local app learns it has no body by choice.
    [[nodiscard]] std::uint8_t localTeam() const { return m_server.teamOf(k_ego_agent_id); }

    /// The host's own chat line -- the local counterpart of a joiner's k_chat. A line
    /// `isChatCommand` accepts is a
    ///   server command (see server/chat_commands.hpp), answered privately to the host itself
    ///   instead of routed; otherwise routed by the same authoritative rule, so a team line never
    ///   reaches a joiner unless the server has it on the host's team.
    void postLocalChat(ChatScope scope, std::string_view text);

    /// Lines delivered to the LOCAL player since the last call (its overlay's only source),
    ///   drained so each is shown exactly once.
    [[nodiscard]] std::vector<ChatLine> takeLocalChat();

    /// \brief Routes `call` from `speaker`: the one entry for the host's own menu, a joiner's
    ///   k_voice_call and any program (scripted scenes). Returns what happened to it.
    /// \detail A muted speaker's (isMuted) call is dropped before admitVoiceCall (it uses no rate
    ///   budget); the speaker alone gets deliverPrivateChat(speaker, {"you are muted"}).
    ///   Otherwise GameServer::admitVoiceCall(speaker, call) decides. k_refused: nothing happens.
    ///   k_rate_limited: only deliverPrivateChat(speaker, {GameServer::voiceBlockedLine(wait_ns)})
    ///   ("voice lines blocked, wait <n> s", n = ceil(wait_ns / 1e9)). k_said:
    ///   VoiceDelivery{speaker, call} goes, exactly once each, to every recipient
    ///   GameServer::voiceReaches admits: k_ego_agent_id's local queue (takeLocalVoiceLines) on a
    ///   listen host only (configureServerInfo's local_player_is_playing), and every joiner with
    ///   an agent id that is not delayed as one k_voice_line on its reliable stream. k_said also
    ///   feeds one encodeVoiceLine(VoiceDelivery{speaker, call}) to the record feed (see
    ///   setRecordFeed),
    ///   once, whatever the call's audience and whether or not any recipient exists. Never kept
    ///   for a later joiner's Hello. handleDatagram routes a joiner's k_voice_call
    ///   with its agent id (a joiner without one is ignored) and ignores an inbound k_voice_line.
    ///   Returns k_refused for a muted speaker's call and for admitVoiceCall's k_refused,
    ///   k_rate_limited for its k_rate_limited, k_said for k_said.
    /// \pre Called on the thread that ticks and polls this host.
    GameServer::VoiceAdmissionKind routeVoiceCall(std::uint64_t speaker, VoiceCall call);
    /// \brief The host's own voice call: routeVoiceCall(k_ego_agent_id, call).
    void postLocalVoiceCall(VoiceCall call);
    /// \brief Voice lines delivered to the local player since the last call, in delivery order;
    ///   drained, so each is returned once.
    [[nodiscard]] std::vector<VoiceDelivery> takeLocalVoiceLines();

    /// \brief The maps commands may list and switch to (world/map_catalog.hpp's
    /// discoverMapCatalog),
    ///   captured once like setRespawnDelay: `/map`, `/mode`, `/list maps` and their `/force` and
    ///   `/vote` forms see `catalog.listed`, `/dev_test_map` sees `catalog.all`.
    void setMapCatalog(MapCatalog catalog) { m_map_catalog = std::move(catalog); }

    /// \brief Switches the served session to `map`: resets the server world (see
    ///   GameServer::resetWorld), announces it as "maps/<map_name>.map.ubd" (serverInfo()'s own
    ///   wire form, never the bare stem `map_name` itself is), then clears every joiner's spawn
    ///   reservation, last-requested spawn, sent ticks, acked tick (so its next snapshot
    ///   names no base; an ack for an earlier tick is ignored), uplink slack window (its reliable
    ///   stream is kept) and the last k_poll_state it was sent (so the next tick() sends its
    ///   current poll state unless that is empty; see the class's Poll rule), plus the host's own
    ///   local reservation memory, clears the host's snapshot ring, drops every setBotIdentity
    ///   identity, and raises the map generation. A delayed joiner then receives the
    ///   k_session_info and the redacted match state only, every other one a fresh k_session_info
    ///   and a k_welcome carrying its KEPT agent id (or the unspawned sentinel) and the new map
    ///   generation over the new, bodiless world -- so every screen lands back on the spawn picker
    ///   with its roster/team assignment intact. Then one k_match_state (`matchState()` of the
    ///   new world, with its mode) goes to every joiner as a plain datagram. No joiner's ready
    ///   flag survives: the world reset
    ///   re-seeds the match phase (back to warmup), which clears every ready flag and any forced
    ///   ready.
    /// \detail Both go out twice: once as plain datagrams (the fast path) and once through the
    ///   joiner's reliable stream, so every joiner receives the map-change Welcome, even under
    ///   loss. The reliable copy arrives after every old-map k_game_events batch still in flight.
    ///   A new-map batch may reach a joined client before that Welcome; the client then holds it
    ///   until the Welcome (session/held_game_events.hpp). The two copies are identical (same world
    ///   tick, same generation), so a client adopts whichever arrives first and ignores the other
    ///   as stale. While the record feed is on, the convergent group for the new map is queued last
    ///   (see setRecordFeed).
    ///   A running vote ends first, with "vote cancelled: <question>" broadcast (deliverChat,
    ///   k_server_chat_agent_id, ChatScope::k_all).
    /// \pre Between ticks; `map_name` is the catalogue stem (no path, no extension).
    void changeMap(std::string map_name, GameMap map, WorldState initial);

    /// \brief Delivers `lines` to `agent` only, stamped `k_server_chat_agent_id`, never entering
    ///   the recent chat ring.
    /// \detail `agent == k_ego_agent_id` queues onto the local overlay's own chat buffer
    ///   (takeLocalChat); any other agent reaches its owning joiner's reliable stream when one is
    ///   currently connected under that id. An id naming nobody (a stale or unknown agent) is
    ///   silently dropped.
    void deliverPrivateChat(std::uint64_t agent, std::span<std::string const> lines);

    /// \brief Answers the requester of a command: deliverPrivateChat(agent, lines) when `agent`
    ///   can read it (k_ego_agent_id on a listen server, i.e. configureServerInfo's
    ///   local_player_is_playing, or an id a connected joiner holds); otherwise each line goes
    ///   to everyone through broadcastServerLine, so a reply whose requester has left or has no
    ///   chat (the dedicated server's ego) is still seen.
    void replyToRequester(std::uint64_t agent, std::span<std::string const> lines);

    /// \brief Removes `agent_id` from the session.
    /// \detail A joiner: sends it k_join_refused(k_kicked) three times, then releases it as a
    ///   timeout does (k_player_left on the next tick, roster re-broadcast); true. A bot (in the
    ///   world, owned by no joiner, not k_ego_agent_id): GameServer::removeAgent; true.
    ///   k_ego_agent_id or an unknown id: false, nothing changes.
    /// \pre Between ticks.
    [[nodiscard]] bool kickAgent(std::uint64_t agent_id);

    /// \brief What kickBan did.
    enum class KickBanResult : std::uint8_t {
        k_banned,  ///< the joiner's uid is banned and the joiner kicked
        k_kicked,  ///< the joiner had no uid (no identity yet, or uid 0): kicked, nothing banned
        k_gone,    ///< no joiner owns `agent_id` (left, a bot, the ego): nothing changed
    };

    /// \brief Kicks the joiner owning `agent_id` as kickAgent does and bans its uid until host time
    ///   now + k_kickban_duration_s (a second ban of the same uid restarts the period).
    /// \detail Host time is ticks since start x k_physics_tick_ns.
    /// \pre Between ticks.
    [[nodiscard]] KickBanResult kickBan(std::uint64_t agent_id);

    /// \brief uidBanned(the host's ban list, uid, current host time). uid 0 is never banned.
    /// \detail A joiner whose k_player_info names a banned uid is refused (k_join_refused(k_kicked)
    ///   three times) and released after the datagram's handling; its uid is not attached to any
    ///   agent and its name is not applied.
    [[nodiscard]] bool isBanned(std::uint64_t uid) const;

    /// \brief Mutes or unmutes the joiner owning `agent_id`; returns whether its state changed.
    /// \detail Keyed by the joiner's uid when it has one (uid != 0), else by `agent_id`; unmuting
    ///   clears both keys. No joiner owns `agent_id` (the ego, a bot, unknown): false, nothing
    ///   changes. On a change every client gets the server line "<name> is muted" or "<name> is
    ///   unmuted" (deliverChat, k_server_chat_agent_id, ChatScope::k_all; name as
    ///   commandPlayers() lists it, clamped). A uid key outlives the joiner (a reconnect with the
    ///   same uid is muted again) and map changes; an agent-id key lasts as long as that id.
    bool setMuted(std::uint64_t agent_id, bool muted);

    /// \brief Whether `agent_id`'s chat and voice are held back: its joiner's uid is muted, or the
    ///   id itself is. False for the ego, bots and unknown ids.
    [[nodiscard]] bool isMuted(std::uint64_t agent_id) const;

    /// \brief Moves a human to `team` through GameServer::assignTeam (the body is removed on a
    ///   change) and tells them: a joiner gets k_team_assigned{team, forced = true} on its
    ///   reliable stream and the private line "you were moved to <name>" (`k_team_names[team]` for
    ///   a numbered team, else "team <team>"); k_ego_agent_id gets the line.
    /// \detail false, and nothing is sent, for a bot, an unknown id, a joiner that holds no player
    ///   place while none is free (see the class doc, "Player places"), or a team assignTeam
    ///   refuses.
    ///   k_ego_agent_id counts as a human only on a listen host (`configureServerInfo`'s
    ///   `local_player_is_playing`). It returns true also when the joiner's full reliable outbox
    ///   refuses the k_team_assigned; that message then arrives later as a restate carrying the
    ///   joiner's team at restate time (see the class doc, "Reliable outbox").
    /// \pre Between ticks.
    [[nodiscard]] bool forceTeam(std::uint64_t agent_id, std::uint8_t team);

    /// \brief forceTeam's twin for GameServer::assignSpectator: k_team_assigned{k_spectator_team,
    ///   forced = true} and "you were moved to spectators". false for a bot or an unknown id.
    /// \detail A player moved to spectators that waits on no ladder (GameServer::isQueueEntrant
    ///   false) loses its spawn reservation (see spawnMarkers()); a ladder entrant keeps it.
    /// \pre Between ticks.
    [[nodiscard]] bool forceSpectate(std::uint64_t agent_id);

    /// \brief Adds a bot body through GameServer::addAgent and returns its new id.
    /// \detail A non-zero `bot.team_id` becomes the bot's team (GameServer::assignTeam, a first
    ///   assignment, so the body stays); a team the mode lacks leaves it on team 0.
    /// \pre Between ticks; `bot` placed by the caller (spawnBots).
    std::uint64_t addBot(PlayerState bot);

    /// \brief After a mode change: counts it (MatchStateData::mode_changes). Then every joiner with
    ///   an id and the playing host ego keep their team when `teamKeptAcrossModeChange(kind, life,
    ///   team_count, their team)` holds for the server's current ModeRules, and otherwise go to
    ///   k_spectator_team (bodiless). A joiner's pending team is kept under the same rule and reset
    ///   otherwise; every pending role becomes k_flex; every spawn marker and last spawn request
    ///   (joiners' and the ego's) is cleared. Held requests: see "Team request limit". No forced
    ///   notice is sent (the clients react to the mode change itself).
    /// \detail The session calls it after setModeRules and changeMap; called alone it applies the
    ///   same rules to the current ModeRules and map.
    /// \pre Between ticks.
    void resetTeamsForNewMode();

    /// \brief Every command a chat line produced since the last call, in arrival order, cleared on
    ///   read. Replaces takePendingMapChange.
    /// \detail Each entry carries the agent whose chat line produced it. Queued by
    ///   postLocalChat/handleDatagram's k_chat case after the sender's private reply went out, or
    ///   by a passed vote (from its caller, see handleVoteCommand); GameHost never executes one
    ///   itself (map I/O and the bot roster belong on the session thread).
    ///   A ChangeMapCommand is not returned before its hold has run out: it is appended, after
    ///   every command already waiting, by the tick() k_map_switch_hold_s seconds of ticks
    ///   (k_map_switch_hold_s * 1'000'000'000 / k_physics_tick_ns ticks) after it was queued, with
    ///   its original sender. A second ChangeMapCommand queued during the hold replaces the held
    ///   one, which is never returned. Every other command is returned by the first call after it
    ///   was queued, also while a map change is held.
    [[nodiscard]] std::vector<PendingCommand> takePendingCommands();

    /// \brief The announced map change, or nullopt when none is held.
    /// \detail Set from the moment a ChangeMapCommand is queued (a `/map`, `/mode <mode> <map>`
    ///   or `/dev_test_map` chat command, or a passed map vote) until the tick() that releases it
    ///   to takePendingCommands(). `remaining_ns` is (due tick - ticks since start) *
    ///   k_physics_tick_ns: k_map_switch_hold_s seconds when queued, falling by one
    ///   k_physics_tick_ns per tick(). `mode` is fixed when the command is queued: the command's
    ///   mode, else the running ModeRules' kind. changeMap() leaves a held switch held, with its
    ///   remaining time unchanged.
    [[nodiscard]] std::optional<PendingMapSwitch> pendingMapSwitch() const;

    /// \brief Whether a vote is running (called through /vote, not yet passed, failed or
    ///   cancelled).
    [[nodiscard]] bool voteRunning() const { return m_vote.has_value(); }

    /// \brief The targetable players: the host ego (listen host only, is_host), every joiner
    ///   with an agent id (its identity name, else nameOf), and every other agent in the world
    ///   (is_bot, nameOf), each with teamOf. Joiners without an id are absent. is_admin is
    ///   isAdmin(agent_id), is_muted isMuted(agent_id).
    /// \detail "Listen host" is `configureServerInfo`'s `local_player_is_playing == true`; the
    ///   ego's name is nameOf(k_ego_agent_id). Order: the ego, then joiners in join order, then
    ///   bots in world order.
    [[nodiscard]] std::vector<CommandPlayer> commandPlayers() const;

    /// \brief Sets what runChatCommand sees as context besides players and map names: the bot
    ///   roster size and whether the active map hosts slice wars. Called by the session thread
    ///   after every roster or map change. Both default to 0 / false. The bot count a chat line
    ///   is parsed against is `bot_count` plus the count of every SpawnBotsCommand still
    ///   waiting in takePendingCommands.
    void setCommandSessionFacts(std::size_t bot_count, bool map_hosts_slice_wars);

    /// \brief Sets what runChatCommand sees as the stored rule settings and the running preset
    ///   (empty: a plain mode). Called by the session thread after every executed command; both
    ///   empty until then.
    void setCommandRuleState(RuleOverlay overlay, std::string running_preset);

    /// \brief Sets the configured rules and CTF overtime (GameConfig) runChatCommand starts a
    ///   commanded mode change from in its parse-time flag-mode check
    ///   (CommandContext::configured_rules, ctf_overtime_min). Called once by the session; unset
    ///   until then, which skips that check for a mode change. The active map's flag modes
    ///   (map().flag_modes, the stem of configureServerInfo's map name) and the catalogue's
    ///   (setMapCatalog) are passed on every command as well.
    void setCommandConfiguredRules(ModeRules configured_rules, std::int32_t ctf_overtime_min);

    /// \brief Every client gets `line` as a server chat line (deliverChat, k_server_chat_agent_id,
    /// \todo ISSUE 26-12-12-07 Host all-scope chat skips joiners that have only sent Hello
    ///   ChatScope::k_all, clamped to k_max_chat_text_bytes): the local ego, every admitted joiner,
    ///   and the record feed, as for a vote line.
    void broadcastServerLine(std::string_view line);

    /// \brief The password `/admin <password>` is checked against; empty (the default) turns the
    ///   login off. Byte-exact, case-sensitive.
    void setAdminPassword(std::string password);

    /// \brief Whether `agent_id` is a joiner currently held as admin. False for the host's ego (it
    ///   has host rights, not admin), bots, unknown ids and a joiner after its next Hello that
    ///   restarts its stream. A joiner without an agent id has no id to ask by; its login shows
    ///   here once it spawns.
    [[nodiscard]] bool isAdmin(std::uint64_t agent_id) const;

    /// \brief Handle everything queued on the client link (join / spawn / inputs).
    /// \detail A k_spawn_request re-spawning a joiner that already has an agent id
    ///   stamps the new body's `spawn.hold_until_release` from the request; a first spawn (a new
    ///   id) never does. A k_spawn_release calls `GameServer::releaseSpawnHold` on the sender's own
    ///   agent only; a sender without an agent id is ignored.
    ///   A k_inputs that confirms a snapshot tick may feed the joiner's reliable stream one
    ///   round-trip sample (see joinerRtts()).
    ///   After every datagram is handled, each joiner that is owed a reliable ack gets it at once,
    ///   as one bundle with no entries (ReliableStream::drainAck at m_ticks_since_start + 1); no
    ///   reliable payload goes out from poll(). The next tick() then owes no ack for what this
    ///   poll() received.
    void poll();

    /// \brief Advance one authoritative tick, then send snapshots every snapshot_period_ticks.
    /// \detail After the server tick and after m_ticks_since_start advances (so with the advanced
    ///   tick's time: the idle close happens at the first tick where now - last_ballot_ns >=
    ///   k_vote_idle_close_ns), and before the snapshots, the verdict of a running vote is
    ///   taken once: it passes ("vote passed: <question>" broadcast, its proposal queued for
    ///   takePendingCommands from the caller) or fails ("vote failed: <question>": 30 s,
    ///   k_vote_idle_close_ns, after its last first ballot (withBallot), or when a leaver's
    ///   departure leaves it unable to pass) as voteVerdict says. Runs whether or not any joiner is
    ///   connected (broadcasts to no peer are no-ops on the link, but still reach the record feed,
    ///   see setRecordFeed). `debug_out` is forwarded to `GameServer::tick`. Per joiner with an
    ///   agent id, after its k_match_event messages: one k_hit_confirm carrying
    ///   hitConfirmFor(events(), its id) when that is set; then, when `damageTakenBy(events(), its
    ///   id, pool_after)` is set, that DamageTakenData as one k_damage_taken, both over its
    ///   reliable stream, with pool_after = its agent's post-tick shield + armor (0 when its agent
    ///   is not in state() or died this tick, a death-respawned body included, i.e. severity 1);
    ///   no other joiner gets them and neither ever reaches
    ///   the record feed. Then, after the vote verdict, its k_poll_state when its pollStateFor
    ///   changed (the class's Poll rule); never fed to the record feed.
    /// \detail Map switch: after the vote verdict and before the per-joiner sends. A switch is
    ///   held from the moment it is queued: a map vote passing in this tick's verdict is held
    ///   from this tick and gets its first countdown step at the next tick(); a switch queued
    ///   between ticks (a map command line or a vote passing on a call or ballot in poll(),
    ///   postLocalChat or localPollAction) is held from the current ticks since start, so the next
    ///   tick() already counts one tick off its hold. While a switch is held, with `left` = due
    ///   tick - ticks since start (after this tick's advance) and `n` = ceil(left / ticks per
    ///   second): `left <= 0` releases the command (appended to the pending commands with its
    ///   original sender) and ends the hold; otherwise the first tick at which `n` is below the
    ///   last announced number broadcasts "switching map in <n> s" and announces `n`. For a switch
    ///   queued at tick T at 100 Hz: "in 2 s" at T + 100, "in 1 s" at T + 200, release at T + 300.
    /// \detail Fighter spawn: in k_shootout, every k_up_next of the tick's match events calls
    ///   spawnPromoted(subject, true); when it returns false, GameServer::skipFighter(subject). In
    ///   every other mode k_up_next calls spawnPromoted(subject, false).
    /// \detail Go-live respawn: in every mode but k_shootout, on the tick whose server step moves
    ///   the match from MatchPhase::k_warmup to k_live (never in roam, which has no warmup), after
    ///   the k_up_next promotions and before the tick's game events and snapshots, every agent with
    ///   a body is given a fresh one, in world order: the spawn factory's body for the agent's last
    ///   spawn request's loadout (the ego's last respawnLocal, a joiner's last k_spawn_request,
    ///   reserve-only ones included) when it has one and spawnRefusalFor does not refuse that
    ///   loadout's suit, else for its current body's suit and weapons (Loadout{suit_type,
    ///   loadout.weapons}); bots have no request, at selectSpawn(map, its
    ///   team, zone owners, hint, reservationsExcept(it), reservation distance, constraint plane),
    ///   hint = the ego's last respawnLocal request, a joiner's last k_spawn_request, else its
    ///   body's current x/y (bots). The agent keeps its id and team; the body has the factory's
    ///   spawn hold and hold_until_release false. Its spawn marker becomes that point (bots have
    ///   none). A joiner's agent is sent one plain k_welcome (its id, the state after its reset,
    ///   the current map generation). An agent whose spawn spawnRefusalFor refuses even in its
    ///   current suit (the suit is over its team's cap) keeps its body and is sent nothing here;
    ///   when that body is still in its spawn hold in a flag zone that turned neutral with the go,
    ///   the lost-spawn step below withdraws it and refuses its player with k_no_spot like any
    ///   other. Agents without a body stay without one.
    /// \detail Lost spawns: in every mode but k_shootout, after the go-live respawn and before the
    ///   death respawn, for the ego (once respawnLocal ran) and every joiner, each judged with its
    ///   team (a joiner without an id: its pending funnel team, else 0) and the zone owners after
    ///   the step:
    ///   - a recorded request whose point is spawnSpotLost is cleared;
    ///   - a spawn marker whose point is spawnSpotLost is cleared, and the markers are broadcast;
    ///   - a body in its spawn hold whose position is spawnSpotLost is withdrawn
    ///     (GameServer::withdrawHeldBody) and the player refused with k_no_spot: a joiner gets one
    ///     k_respawn_refused on its reliable stream, the ego adds one to localRespawnRefusals().
    ///   A player whose request was cleared or body withdrawn gets k_spawn_spot_lost_line once,
    ///   before the refusal; a delayed joiner gets no line for a cleared request. A cleared marker
    ///   alone sends no line. A victim of this tick whose request was cleared is then refused by
    ///   the death respawn with k_no_spot. A body past its hold stays. Bots are never touched. The
    ///   lines and refusals are never fed to the record feed.
    /// \detail Death respawn: in every mode but k_shootout, after the lost spawns and before
    ///   the tick's game events and snapshots, every DeathEvent of the tick whose victim is the
    ///   ego (once it has picked a spawn: respawnLocal ran) or a joiner's agent, and that has no
    ///   body after the step, is answered in this tick: with the victim's last spawn request
    ///   (the ego's last respawnLocal, a joiner's last k_spawn_request, reserve-only ones
    ///   included; its reserve_only and hold_until_release ignored) the victim gets the spawn
    ///   factory's body for that request's loadout at selectSpawn(map, its team, zone owners,
    ///   the request's x/y, reservationsExcept(it), reservation distance, constraint plane), with
    ///   spawn.hold_until_release set, through GameServer::resetAgent; its spawn marker becomes
    ///   that point and a joiner is sent one plain k_welcome, as the go-live respawn does. It is
    ///   refused, and nothing changes in the world, when there is no request (k_no_spot),
    ///   spawnRefusalFor refuses the request's suit (k_no_lives or k_suit_full; the refusal line
    ///   goes to the victim as for a refused request) or resetAgent returns false (k_round; the
    ///   victim gets k_respawn_round_line). A refused joiner is sent one k_respawn_refused with
    ///   the reason over its reliable stream; a refused ego adds one to localRespawnRefusals().
    ///   Bots are never answered. Never fed to the record feed.
    /// \detail Round-end respawn: in every mode but k_shootout, after the death respawn, each id
    ///   of roundEndRespawnIds(server) that is the ego (once it has picked a spawn: respawnLocal
    ///   ran) or a joiner's agent, and that has a last spawn request, is answered exactly as the
    ///   death respawn answers a death: it gets the spawn factory's body at selectSpawn with
    ///   spawn.hold_until_release set, its spawn marker is updated and a joiner is sent one plain
    ///   k_welcome, with the same refusals (k_no_lives, k_suit_full, k_round) and their
    ///   k_respawn_refused or localRespawnRefusals(). An id without a request is skipped, with no
    ///   refusal. An agent the death respawn already re-bodied has a body and is not named. Bots
    ///   are never answered. Never fed to the record feed.
    /// \detail Match state on change: on a tick whose match phase, ready countdown (running or
    ///   not, MatchState::countdown_left > 0), GameServer::overtime(),
    ///   GameServer::shootoutShownLines(), MatchState::team_scores or GameServer::zoneOwners()
    ///   differs from what the last k_match_state broadcast carried, a k_match_state goes out at
    ///   once (to every joiner that is not delayed and the record feed), without waiting for the
    ///   cadence; a phase flip sends k_sim_rules at once too. Outside shootout the lines are always
    ///   empty, so they never send anything extra. The owners are compared with those at the end
    ///   of the previous tick(), before the first one with an empty list: the first tick() on a map
    ///   with zones sends one.
    void tick(WorldStepTiming* timing_out = nullptr,
              std::vector<AgentDebugSample>* debug_out = nullptr);

    WorldState const& state() const { return m_server.state(); }
    /// \brief The match the host's server runs (GameServer::match()).
    [[nodiscard]] MatchState const& match() const { return m_server.match(); }

    /// \brief The presentation of `state()` (`GameServer::presentation`).
    [[nodiscard]] WorldPresentation const& presentation() const { return m_server.presentation(); }

    /// The authoritative events from the most recent tick() (fires/explosions for the host's
    ///   local-origin sounds), forwarded from the underlying server.
    WorldStepEvents const& events() const { return m_server.events(); }

    /// \brief The match announcements from the most recent tick() (round transitions, promotions,
    ///   eliminations, kills, flag grabs/returns/captures/drops (k_flag_dropped for a death, a
    ///   forced drop, or a throw), k_overtime (continuous modes only, see
    ///   GameServer::overtime()), team picks, PLUS this host's own k_player_joined/k_player_left)
    ///   -- the local ego's source, mirroring events(). Every live joiner that holds an agent id
    ///   gets the same set over its own reliable stream as k_match_event, in the same tick; a
    ///   joiner without one (Hello only, or still without a team or body) gets none of that tick's
    ///   events, unlike matchSummaries().
    /// \detail A joiner's k_player_joined comes on the first tick() at which it has BOTH an agent
    ///   id (its first non-reserve_only k_spawn_request) and an identity (its own k_player_info),
    ///   whichever arrived last, and never twice for one connection. Its k_player_left comes on the
    ///   tick() that times it out, or on the first tick() after a stale-uid takeover or kick
    ///   released it -- only for a joiner that had an agent id.
    [[nodiscard]] std::vector<MatchEventData> const& matchEvents() const { return m_match_events; }

    /// \brief GameServer::matchSummaries() of the most recent tick(). Each is also encoded once,
    ///   fed to the record feed and sent on the reliable stream of every joiner that is not
    ///   delayed, with or without an agent id (a bodiless live spectator gets it too), in the same
    ///   tick.
    [[nodiscard]] std::vector<MatchSummary> const& matchSummaries() const {
        return m_server.matchSummaries();
    }

    /// Connected joiners, spawned or still choosing a spawn.
    [[nodiscard]] std::size_t joinerCount() const { return m_joiners.size(); }
    /// The agent ids of the joiners that have spawned, in join order.
    [[nodiscard]] std::vector<std::uint64_t> clientIds() const;

    /// \brief Cadence snapshots not sent because they needed over 255 parts, since construction
    ///   (the class's "Snapshot size").
    [[nodiscard]] std::uint64_t snapshotsSkippedForSize() const {
        return m_snapshots_skipped_for_size;
    }
    /// \brief Send attempts the joiners' full reliable outboxes refused since construction,
    ///   released joiners included (ReliableStream::refusedSends summed); a message retried while
    ///   the outbox stays full (k_poll_state) counts once per refused attempt.
    [[nodiscard]] std::uint64_t reliableSendsRefused() const;
    /// \brief k_game_events batches not queued for a joiner because its outbox room was at or
    ///   below k_event_outbox_reserve, since construction (released joiners included). Shedding is
    ///   not a refusal: reliableSendsRefused does not count it, and it owes no restate and no
    ///   hiccup line, but a round listing (the class's "Round listing").
    [[nodiscard]] std::uint64_t gameEventBatchesShed() const;
    /// \brief Exceptions caught on the per-joiner send path since construction (see
    ///   "Send failures"); released joiners' included.
    [[nodiscard]] std::uint64_t sendPathExceptions() const { return m_send_path_exceptions; }
    /// \brief Every joiner whose reliable stream holds a round-trip estimate, in join order.
    /// \detail Samples come from three sources, each measured to the coming tick (the poll that
    /// takes
    ///   the reply counts as m_ticks_since_start + 1):
    ///   - the first k_inputs of the host's map generation that names a tick this joiner was sent,
    ///     when the joiner's previous k_inputs was taken at most 2 host ticks before it: the host
    ///     ticks from that snapshot's send to the poll that took it. After a longer gap, or with no
    ///     previous k_inputs, the tick feeds nothing, then or later: datagrams that named it
    ///     earlier may have been lost. A further k_inputs naming the same tick, or one naming a
    ///     tick never sent to it, feeds nothing;
    ///   - an ack of reliable payloads that each went out once (ReliableStream's Karn rule);
    ///   - the 16th such ack in a row that gave no sample, of a resent payload; may be too long
    ///     after a loss (ReliableStreamConfig::resent_sample_after_acks).
    ///   A joiner with no sample yet (just joined, or just reset by a Hello that restarts its
    ///   stream) is absent.
    ///   Read-only.
    [[nodiscard]] std::vector<JoinerRtt> joinerRtts() const;
    /// \brief The joiners' beam shots since construction, judged by the host and by the shooter's
    ///   prediction (BeamShotLedger). Counts no shot of the host's own ego or of a bot.
    [[nodiscard]] BeamTally const& beamTally() const;
    /// \brief Closes every joiner's input-timing window and returns those of the joiners that hold
    ///   an agent id, in join order; every joiner starts a new, empty window.
    /// \detail What a window holds, per joiner:
    ///   - `slack`: one inputArrivalSlackTicks sample per k_inputs datagram that decoded to at
    ///   least
    ///     one control while the joiner held an agent id and whose map generation equals the
    ///     host's, from the largest `controls.tick` in it and the world tick at its poll;
    ///   - `late_actions` / `refused_late`: the `k_applied_late` and the `k_rejected`/`k_too_late`
    ///     verdicts routed to it;
    ///   - `coasted_ticks`: the increase of GameServer::lateCoastedTicks(agent_id) since the
    ///   previous
    ///     take for the same agent id; the whole count when the agent id differs from the previous
    ///     take's or the count fell (a removeAgent or resetWorld cleared it).
    ///   A joiner released before the take loses its open window. The host's own ego and bots are
    ///   never listed.
    [[nodiscard]] std::vector<JoinerInputTiming> takeJoinerInputTimings();
    /// \brief The version-mismatch refusals counted since the last call, then resets them.
    /// \detail Every Hello refused with encodeJoinRefused(k_version_mismatch) counts once and
    ///   becomes the last one; a Hello with the matching version is never counted.
    [[nodiscard]] VersionRefusals takeVersionRefusals();
    /// \brief Restates since construction: ticks on which a joiner's owed messages (see the class
    ///   doc, "Reliable outbox": state, the hiccup line, or only the line) were queued again,
    ///   released joiners included.
    [[nodiscard]] std::uint64_t reliableRestates() const { return m_reliable_restates; }

    /// \brief Join metadata (names/colors -- NOT sim state, never in a snapshot): the host's own
    ///   identity comes from its config; each joiner announces its own via k_player_info.
    /// \detail The known set goes to the peers as the k_roster_batch datagrams of one new set
    ///   (encodeRosterBatches) and to the record feed as a whole k_roster when its whole
    ///   k_roster encoding differs from the last one sent, and on every tick that repeats the
    ///   roster (k_roster_broadcast_offset_ticks; loss heals itself); a change that falls on a tick
    ///   that repeats the roster is sent once. Bots carry no entry --
    ///   every screen derives "bot_<suit>" locally. Also calls
    ///   `GameServer::setAgentName(k_ego_agent_id, identity.name)`, so the scoreboard's own name
    ///   for the host follows every live identity edit, not just the first. `identity.agent_id`
    ///   is ignored: the host's roster entry is always `k_ego_agent_id`.
    ///   The name is stored as cleanPlayerName(identity.name, k_max_player_name_bytes), and that
    ///   is what every later use sees; an empty name stays empty.
    void setLocalIdentity(AgentIdentity identity);
    /// \brief The currently known identities, each with its `agent_id`: the host ego first (when
    ///   its identity has a non-empty name), then every joiner that has both an agent id and an
    ///   identity, then every setBotIdentity bot in ascending id.
    /// \detail Every entry's `uid` is 0: a player's uid keys its takeover, mute, ban and cooldowns,
    ///   so it never leaves the host.
    std::vector<AgentIdentity> roster() const;

    /// \brief Everyone connected who has no row in a team block of the scoreboard.
    /// \detail In this order: the host's ego (listen host only) while it is on k_spectator_team,
    ///   then, in join order, every joiner whose agent is on k_spectator_team (a waiting ladder
    ///   entrant included) and every joiner without an agent id, also one that has picked a team
    ///   and not spawned yet. Bots are never listed. `total` counts them all and stops at 255, the
    ///   most its u8 holds (more can watch only without a player limit); `names` holds the first
    ///   k_max_listed_spectators. A name is the first that applies of: the stored identity's name
    ///   when it is not empty; GameServer::nameOf for one with an agent id when that is not empty;
    ///   k_connecting_name when no identity has arrived; else k_invalid_player_name. The host's own
    ///   ego always counts as having an identity, also before setLocalIdentity, so without any name
    ///   it reads k_invalid_player_name. Announced
    ///   names are stored cleaned (cleanPlayerName with k_max_player_name_bytes) when they are
    ///   taken in, so every name here fits and is safe to show.
    ///   tick() sends it as k_spectators to every joiner that is not delayed, and to the record
    ///   feed, when its encoding differs from the last one sent and on every
    ///   k_roster_rebroadcast_ticks tick. A Hello from a joiner that is not delayed is answered
    ///   with it, after the roster. A k_spectators that a peer sends is ignored.
    [[nodiscard]] SpectatorList spectators() const;

    /// \brief Every known reservation (host ego + joiners that ever sent a spawn request past the
    ///   lost-spot, team-pick and player-place checks; a request refused by one of them records
    ///   none and leaves an earlier marker as it was, but a non-reserve_only one refused a player
    ///   place removes it; tick() clears one whose spot is lost), the k_spawn_markers payload of
    ///   the record feed.
    /// \detail A player that becomes a spectator outside the ladder of a ladder mode (its own
    ///   request, forceSpectate, requestLocalSpectate, or a request refused a player place) loses
    ///   its reservation at once, and a spawn request that a player with an agent id sends while
    ///   spectating outside a ladder records none. The reserve_only request of a joiner without an
    ///   agent id whose last team request was to spectate, or that was refused a player place,
    ///   records none either. A non-reserve_only request of a joiner without an agent id that
    ///   passes the lost-spot, team-pick and player-place checks asks for a body and records its
    ///   reservation like any other, also when its suit is then refused. A ladder entrant keeps its
    ///   reservation while it waits, unless its spot is lost.
    ///   tick() sends the markers when this list's whole k_spawn_markers encoding differs from the
    ///   last one sent, and on the slow cadence: this list whole to the record feed, and to each
    ///   peer the k_spawn_markers_batch datagrams of spawnMarkersFor(peer) under one new set for
    ///   the pass. Each entry carries the holder's `agent_id` (k_ego_agent_id for the host itself,
    ///   k_unspawned_agent_id for a joiner without an agent id) and current team alongside its
    ///   marker -- never the marker alone.
    std::vector<SpawnMarkerEntryData> spawnMarkers() const;

    /// \brief The spawn-marker rows sent to the joiner at `peer` (as k_spawn_markers_batch
    ///   datagrams, encodeSpawnMarkerBatches): the rows of spawnMarkers(), in that order, that
    ///   spawnMarkerVisibleTo(row.team_id, viewer) accepts, where viewer is the joiner's team as
    ///   spawnMarkers() computes it (teamOf(agent id) with an agent id, else its pending team, else
    ///   0); the joiner's own entry is also left out when it has no agent id (it cannot recognise
    ///   an entry under k_unspawned_agent_id as its own). spawnMarkers() unchanged when no joiner
    ///   is at `peer`.
    [[nodiscard]] std::vector<SpawnMarkerEntryData> spawnMarkersFor(PeerId peer) const;

    /// \brief Scoreboard rows (per-agent stats) from the underlying GameServer, one per id
    ///   `GameServer::stats()` has an entry for -- what the k_stats_batch broadcast carries.
    /// \detail Each row's `name`/`present` are `GameServer::nameOf`/`isPresent` for that row's own
    ///   agent id (the name truncated to `k_max_player_name_bytes`, byte-wise). Each row's `role`
    ///   is GameServer::agentRole(id).value_or(PlayerRole::k_flex).
    ///   A connected joiner owns at most one row, under its current agent id, with
    ///   `present == true`. The row appears with the first tick() that steps a world holding the
    ///   joiner's body, or with an earlier event that names the joiner, and stays from then on.
    ///   The spawn itself creates no row: a first body placed between two ticks, or at the end of
    ///   a tick() by a held request (see "Team request limit"), has none until the next tick() has
    ///   run, unless a released row of the same uid is folded into one before. changeMap() empties
    ///   the table; a row then comes back the same way on the new map.
    ///   Two live connections announcing the same non-zero uid each own
    ///   their own present row. Once every earlier connection with that uid has been released
    ///   (timeout or stale-uid takeover), the uid has exactly one row: the live connection's,
    ///   present, carrying the released rows' folded stats -- in whichever order the new
    ///   connection's identity and first spawn arrive.
    ///   A row stays present through a team switch, spectating and a ladder promotion; it departs
    ///   only when its joiner is released with no present twin to fold into. The host's own ego
    ///   (listen host) follows the same rule: `requestLocalSpectate` and a team change never make
    ///   its row depart.
    ///   When a joiner's uid becomes known (a k_spawn_request first spawn or a k_player_info) and
    ///   another joiner with the same non-zero uid has sent nothing for `k_stale_takeover_ticks`,
    ///   that other joiner is released at once, as if timed out -- see `k_stale_takeover_ticks`'s
    ///   own doc.
    ///   One row per id `GameServer::stats()` already has an entry for -- an agent already
    ///   in the pre-composed world (the host's own ego, a seeded bot) has NO row here until the
    ///   first `tick()` runs (`GameServer`'s own constructor never touches `stats()`; only a
    ///   `tick()`'s per-agent top-speed sampling or an event does), even though `nameOf`/
    ///   `isPresent` are both already meaningful for it from construction.
    std::vector<ScoreEntryData> scores() const;

    /// Match state (mode/phase/scores/round) from the underlying GameServer -- what the
    ///   k_match_state broadcast carries.
    MatchStateData matchState() const;
    /// The announced sim rules (match().phase + the world's friendly_fire) -- what k_sim_rules
    ///   carries; the client feeds friendly_fire to GameClient::setMatchOverride.
    SimRulesData simRules() const;

    /// \brief Turns the record feed on or off (off at construction); a call that does not change
    ///   the state does nothing.
    /// \detail Turning it on queues, at once, the convergent group: one copy of each convergent
    ///   datagram as the host would broadcast it now, in this order: k_roster, k_spawn_markers,
    ///   k_stats, k_session_info, k_match_state, k_sim_rules, k_spectators. While on, the feed
    ///   also gets:
    ///   - every datagram `tick()` broadcasts to all peers, whether or not any peer is connected
    ///     (so each convergent type at least once every k_roster_rebroadcast_ticks ticks), with
    ///     the roster fed as one whole k_roster in place of the k_roster_batch datagrams the
    ///     peers get, k_spawn_markers fed as `spawnMarkers()` whenever `tick()` sends the peers
    ///     the k_spawn_markers_batch datagrams of their `spawnMarkersFor(peer)`, and the stats fed
    ///     as one whole k_stats in place of the k_stats_batch datagrams the peers get;
    ///   - per `tick()`, each k_agent_loadouts message it builds, one k_match_event per
    ///     `matchEvents()` entry, one k_match_summary per `matchSummaries()` entry, and the tick's
    ///     `toNetEvents(events())` followed by `bounceNetEvents(events().bounces)` as k_game_events
    ///     batches (positions absolute, no from_launch; at most k_max_game_events_per_message
    ///     each, stamped with `mapGeneration()`; none for a tick with neither); the k_bounce events
    ///     reach the record feed only: no joiner's game-event stream ever carries one;
    ///   - one k_chat_line per line `deliverChat` routes, whatever its scope or recipients (never
    ///     private command replies or other `deliverPrivateChat` lines, nor the recent chat a Hello
    ///     that restarts a joiner's stream replays to it);
    ///   - one k_voice_line per call routeVoiceCall says (k_said), in call order, whatever its
    ///     audience or recipients; never a muted, refused or rate-limited call;
    ///   - at the end of every `changeMap`, the convergent group again, describing the new map
    ///     (its k_session_info names it), so a recording rolled to the new map starts with that
    ///     map's state rather than the previous map's.
    ///   Within one `tick()` the order is: loadouts, match events, game events, then the broadcasts
    ///   in the order they are sent. Turning it off discards what is queued.
    void setRecordFeed(bool enabled);
    /// \brief The queued feed datagrams, oldest first; the queue is empty afterwards.
    [[nodiscard]] std::vector<std::vector<std::byte>> takeRecordFeed();
    /// \brief The WorldInput the most recent `tick()` applied
    ///   (`GameServer::history().newest().input`); nullptr before the first tick; after
    ///   `changeMap` and before the next `tick()`, an empty WorldInput (the reset history's own
    ///   entry). Valid until the next `tick()` or `changeMap`.
    [[nodiscard]] WorldInput const* lastAppliedInput() const;
    /// \brief What `/record` replies are built from: the fidelity of the recording running now
    ///   (unset when idle) and the configured fidelity. Handed to runChatCommand through
    ///   CommandContext. Idle and k_low until set.
    void setRecordingStatus(std::optional<replay::Fidelity> recording, replay::Fidelity configured);
    /// \brief The map generation every k_game_events batch and k_welcome carries: 0 at
    ///   construction, raised by one on every `changeMap`.
    [[nodiscard]] std::uint32_t mapGeneration() const { return m_map_generation; }

    /// \brief Server-browser info and the session's places, set once (`local_player_is_playing`
    ///   distinguishes a listen-server, whose host counts as a player, from the dedicated
    ///   `--serve` runnable, which has no ego).
    /// \detail `max_players` is clamped to 0..k_max_players_limit (0 = no limit). The spectator
    ///   places are spectatorPlaces(max_players, max_spectators) (unbound/game/player_limit.hpp).
    ///   poll() admits a new peer while the connections (the listen host's ego plus every joiner)
    ///   are below their sum; with 0 spectator places the connections alone are held to
    ///   max_players.
    void configureServerInfo(std::string server_name, std::string map_name, int max_players,
                             bool local_player_is_playing, int max_spectators = 0);
    /// \brief The configured name, map and places with the live counts; the transport's
    ///   out-of-band query responder calls this.
    /// \detail connections = the listen host's ego plus every joiner. spectator_count = the smaller
    ///   of max_spectators and the connections that hold no player place (when more than
    ///   max_players places are held, the ones above count as holding none); player_count = the
    ///   rest. So player_count + spectator_count == connections, and player_count <= max_players
    ///   when max_players > 0. Counts stop at 255.
    ServerInfoData serverInfo() const;

   private:
    VersionRefusals m_version_refusals;  ///< see takeVersionRefusals
    // One cadence snapshot as sent to one joiner: its tick, the agent id it was sent to (empty: no
    // agent, every agent public), the host tick it was sent at (m_ticks_since_start after tick()
    // advanced it) and whether an ack of it was already judged for a round-trip sample, fed or not.
    struct SentSnapshot {
        std::int64_t tick_ns = 0;
        std::optional<std::uint64_t> viewer;
        std::int64_t sent_host_tick = 0;
        bool rtt_sampled = false;
    };
    // Everything the host holds for ONE served client. Its acked tick, sent ticks,
    // reliable streams and liveness counter are its own, so one client's
    // stall, ack rate or disconnect cannot disturb another's stream.
    struct Joiner {
        PeerId peer = PeerId::k_none;
        // Unset until the first SpawnRequest: a connected client renders the
        // world in its picker before it has a body.
        std::optional<std::uint64_t> agent_id;
        std::optional<AgentIdentity> identity;
        // Set the tick this joiner's roster entry first has both an id and an identity, the
        // tick tick() announces its k_player_joined -- never announced twice, whichever of the
        // two arrives last.
        bool joined_announced = false;
        // The open input-timing window, closed by takeJoinerInputTimings().
        InputTimingWindow input_timing;
        // The smallest uplink slack of the last second (UplinkSlackWindow), stamped into every
        // snapshot part as uplink_slack_ticks; reset by every answered Hello and by changeMap.
        UplinkSlackWindow uplink_slack;
        // The highest authored-action seq the host passed to queueActions for this joiner, from
        // k_inputs: the takeIfFresh watermark, the actions_received of
        // its snapshots and, plus one, the floor of its Welcomes. 0 at creation and never reset
        // while the joiner lives (no Hello, respawn or map change touches it).
        std::uint64_t action_seq_taken = 0;
        // The agent id and its GameServer::lateCoastedTicks at the previous take.
        std::optional<std::pair<std::uint64_t, std::int64_t>> coasted_baseline;
        // This joiner's spawn reservation -- filled from its own k_spawn_request (which IS the
        // reservation announcement) rather than a separate marker message.
        // Persists across death; dropped when its spot is lost (dropLostSpawns), at a map or mode
        // change, when the joiner disconnects and when it becomes a spectator outside a ladder (see
        // spawnMarkers()).
        std::optional<SpawnMarkerData> spawn_marker;
        // The team this joiner picked BEFORE it had an id: the join funnel
        // picks a team first, so the pick lands here and is applied (and used
        // to place the spawn) the moment addAgent mints the id.
        std::optional<std::uint8_t> pending_team;
        // Its last team request was to spectate, or it was refused a player place: what joinerTeam
        // tells a joiner without an id.
        bool spectate_requested = false;
        // The role picked with pending_team, applied right after it (see setAgentRole).
        PlayerRole pending_role = PlayerRole::k_flex;
        // This joiner's most recently requested spawn (suit + raw, pre-clamp
        // x/y) -- what a ladder promotion (see tick()'s k_up_next handling)
        // replays on its behalf, since a promotion out of k_spectator_team
        // builds no body of its own. Cleared when its spot is lost.
        std::optional<SpawnRequestData> last_spawn_request;
        // Snapshot delta compression, per client (the class's "Delta rule"): the newest
        // counted ack, and the tick and viewer of each of the last
        // k_max_cached_snapshots cadence snapshots sent to it. No ack ever arriving means every
        // snapshot's parts are encoded against empty records (no base tick), so the mechanism is
        // loss-safe by construction.
        std::optional<std::int64_t> last_acked_ns;
        // The `last_acked_ns` this joiner had right before the host produced each of the last
        // k_server_history_capacity ticks (produced tick ns, ack), oldest first: the ack a late
        // action is judged as of (see blindWindowTicks).
        std::deque<std::pair<std::int64_t, std::optional<std::int64_t>>> acked_at_produced;
        std::deque<SentSnapshot> sent;
        // The host tick (m_ticks_since_start + 1 at the poll) that took its newest k_inputs; a
        // snapshot ack after a longer gap measures no round trip (see joinerRtts()).
        std::optional<std::int64_t> last_inputs_tick;
        // Liveness watchdog: ticks since a datagram arrived from THIS peer.
        int ticks_without_traffic = 0;
        // Reliable one-shot sub-stream (k_reliable): messages a single lost
        // datagram must not lose (hit confirms, chat, match events, action verdicts, game
        // events). Resends after a timeout from its measured round trip (set by onHello).
        ReliableStream reliable;
        // This joiner's chat rate state (world/chat_rate.hpp), judged at host time; used while the
        // joiner has no uid.
        ChatCooldown chat_cooldown;
        // The last k_poll_state sent since its Hello (empty before the first one).
        PollState last_poll;
        // Host time of its last accepted k_poll_action; lives as long as its peer slot.
        std::optional<std::int64_t> last_poll_action_ns;
        // Held as admin (a GrantAdminCommand, or a granted /admin from a joiner without an agent
        // id); cleared by its next Hello that restarts the stream.
        bool is_admin = false;
        // Host tick (m_ticks_since_start) of the last Hello answered for it
        // (k_hello_repeat_min_ticks).
        std::optional<std::uint64_t> last_hello_tick;
        // Host time of its last admitted reserve-only spawn request
        // (k_reserve_request_min_interval_ns) and of its last admitted other one
        // (k_spawn_request_min_interval_ns), and the newest spawn request of either kind held back
        // by those limits or behind deferred_team.
        std::optional<std::int64_t> last_reserve_ns;
        std::optional<std::int64_t> last_spawn_ns;
        std::optional<SpawnRequestData> deferred_spawn;
        // Its team request limit (k_team_request_burst, k_team_request_refill_ns), and the newest
        // team request held back by it.
        TokenBucket team_bucket{k_team_request_burst, k_team_request_refill_ns};
        std::optional<TeamRequestData> deferred_team;
        // Its ping limit (k_ping_burst, k_ping_refill_ns).
        TokenBucket ping_bucket{k_ping_burst, k_ping_refill_ns};
        // Guarded send-path failures in a row (k_send_failure_release_count), and whether the
        // first one was printed.
        int send_failures = 0;
        bool send_failure_logged = false;
        // Host times of its counted /admin attempts while it has no uid (k_admin_login_attempts).
        std::deque<std::int64_t> admin_attempts_ns;
        // All agents' loadouts must be queued again: a k_agent_loadouts message to this joiner
        // was refused and no full set has been queued since.
        bool loadouts_owed = false;
        // A k_team_assigned to this joiner was refused (or deferred behind a refused one): the
        // next restate sends the joiner's team as the host has it then.
        bool team_owed = false;
        // The restated k_team_assigned is forced: one of the refused or deferred ones was.
        bool team_owed_forced = false;
        // A round listing is owed (the class's "Round listing"; false while delayed), and the host
        // tick (m_ticks_since_start) of the last tick() whose events were not all queued for it.
        bool rounds_owed = false;
        std::optional<std::uint64_t> events_lost_at;
        // k_match_summary datagrams refused (or deferred), in order.
        std::vector<std::vector<std::byte>> owed_summaries;
        // reliable.refusedSends() when the last hiccup line was queued (or at the last Hello): a
        // higher count owes the line.
        std::uint64_t refusals_at_restate = 0;
        // Whether it is served as a delayed joiner: joinerDelayed as of its last answered Hello or
        // switch. Everything sent to it asks this, never the rule itself.
        bool delayed = false;
        // The ticks it was on a team, owed a body and without one since its last body, at most
        // k_team_bodiless_live_ticks (countBodilessTicks).
        std::int64_t bodiless_ticks = 0;
        // The world tick of the last Welcome sent to it on this map.
        std::optional<TickPoint> last_welcome_tick;
        // Host tick of its last switch to live (k_delay_live_switch_min_ticks); a Hello is none.
        std::optional<std::uint64_t> last_live_switch_tick;
        // While delayed: the ring's number of the batch it gets next; nullopt until its first one
        // is due, and again after every answered Hello and every switch to delayed.
        std::optional<std::uint64_t> next_batch;
        // While delayed: the last k_match_state sent to it, so the next one goes out when its
        // content differs; empty from a switch to delayed until the first one.
        std::vector<std::byte> last_redacted_state;
        // The team backlog of its first agent id (sendTeamBacklog) waits for its switch to live.
        bool team_backlog_owed = false;
    };
    /// \brief The team a spawn request of `joiner` is judged and placed for: its agent's team when
    ///   it has an id, else its pending funnel team, 0 without either.
    [[nodiscard]] std::uint8_t spawnTeam(Joiner const& joiner) const;
    /// \brief The part of a SpawnRequest every placed request shares: records it as `joiner`'s last
    ///   request, then, past the team-pick check (the class's "No body before a team"), places it
    ///   with selectSpawn, records the result as its spawn marker and marks the markers dirty. No
    ///   marker is recorded and nothing is marked for a joiner with an id that
    ///   spectatesOutsideLadder, or for a reserve_only request of a joiner without an id whose
    ///   last team request was to spectate (or that was refused a player place).
    ///   Returns the placed point and the team it was placed for; nullopt when the team-pick check
    ///   stopped it.
    struct PlacedRequest {
        SpawnPoint point;
        std::uint8_t team = 0;
    };
    std::optional<PlacedRequest> placeSpawnRequest(Joiner& joiner, SpawnRequestData const& request);
    /// \brief Whether `joiner` may make one more /admin attempt now; counts it when it may. A
    ///   refusal sends the joiner the private "too many admin attempts" line.
    bool admitAdminAttempt(Joiner& joiner);
    /// \brief A k_chat line of a joiner without an agent id: only `/admin` is run.
    /// \detail The sanitized `text` is dropped unless isChatCommand accepts it and the parsed
    ///   verb is "admin". With an argument it needs admitAdminAttempt. The answer is adminLogin's
    ///   refusal, or, granted, `joiner.is_admin` set and "you are admin"; either goes to the joiner
    ///   alone.
    /// \pre `joiner` has no agent id.
    void handleIdlessChat(Joiner& joiner, std::string_view text);
    /// \brief A /y, /yes, /n or /no line from `agent` as a ballot: the joiner gate of
    ///   k_poll_action_min_interval_ns (joiners only), then applyPollAction.
    void castChatBallot(std::uint64_t agent, bool yes);
    /// \brief The key the vote-call cooldown of `agent` is stored under: {true, uid} for a joiner
    ///   with a non-zero uid, else {false, agent}.
    [[nodiscard]] std::pair<bool, std::uint64_t> voteCallKey(std::uint64_t agent);
    /// \brief Runs `agent`'s poll action: a vote action equal to its standing ballot on the running
    ///   vote is dropped (returns false); else the ballot (handleVoteCommand) or toggleReady runs
    ///   and it returns true.
    bool applyPollAction(std::uint64_t agent, PollAction action);

    /// \brief The private line a refused joiner chat line draws: "chat blocked, wait <n> s", n =
    ///   `wait_ns` rounded up to whole seconds, at least 1.
    [[nodiscard]] static std::string chatBlockedLine(std::int64_t wait_ns);
    /// \brief The cooldown that judges `joiner`'s rated lines: its uid's entry in
    ///   m_chat_cooldowns_by_uid (created fresh on first use) when its identity has a non-zero uid,
    ///   else `joiner.chat_cooldown`.
    [[nodiscard]] ChatCooldown& chatCooldownOf(Joiner& joiner);
    /// \brief Sends `joiner` every recent non-all-scope line chatVisibleTo its agent, oldest first;
    ///   nothing without an agent id. Called once: when its agent id is first assigned, or at its
    ///   next switch to live when it was delayed then.
    void sendTeamBacklog(Joiner& joiner);

    /// \brief Queues `datagram` on the record feed while it is on, and gives it to the delay ring
    ///   while there is one.
    void feedRecord(std::vector<std::byte> const& datagram);
    /// \brief The convergent group as it stands now, in setRecordFeed's order.
    [[nodiscard]] std::vector<std::vector<std::byte>> convergentGroup() const;
    /// \brief Whether feedRecord has a taker: the record feed is on or there is a delay ring.
    [[nodiscard]] bool feedsAnything() const { return m_record_feed_enabled || m_delay_ring; }
    /// \brief The session info as it is announced now.
    [[nodiscard]] SessionInfoData sessionInfo() const;
    /// \brief `m_link->broadcast(datagram)`, fed to the record feed as well.
    void broadcastAndFeed(std::vector<std::byte> datagram);
    // Routes one accepted line to whoever the server says may see it: the local
    // ego's overlay queue and/or each joiner (reliably -- a lost chat line is a
    // line nobody can ask to have repeated).
    void deliverChat(ChatLine const& line);
    // The one chat entry every path (postLocalChat, handleDatagram's k_chat) funnels through:
    // dispatches `text` via server/chat_commands.hpp's handleChatOrCommand, then either
    // deliverChat's routing (an ordinary line) or deliverPrivateChat + queueing the command
    // (queueCommand; a command's reply). A refused (whitespace-only) line is a no-op.
    // A CallVoteCommand or CastVoteCommand is handled here (handleVoteCommand) and never queued.
    void routeChatOrCommand(std::uint64_t from_agent, ChatScope scope, std::string_view text);
    /// \brief Runs a vote command; every vote line is broadcast with deliverChat
    ///   (k_server_chat_agent_id, ChatScope::k_all, clamped to k_max_chat_text_bytes).
    /// \detail The eligible voters are the ids of commandPlayers() without is_bot; time is
    ///   m_ticks_since_start * k_physics_tick_ns.
    ///   - CallVoteCommand: while a vote runs, "a vote is running: <question>" (the running one's)
    ///     goes privately to the caller and nothing else changes. Else the vote opens (openVote),
    ///     "<caller> called a vote: <question>; /y or /n (<yes>/<needed> yes)" is broadcast and
    ///     the verdict taken (settleVote).
    ///   - CastVoteCommand: without a vote, "no vote is running" goes privately to the voter. Else
    ///     withBallot, "<name> votes yes: <yes>/<needed> yes, <no> no" (or "votes no") is
    ///     broadcast and the verdict taken. Names are the ones commandPlayers() lists.
    void handleVoteCommand(ServerCommand const& command);
    /// \brief Applies a GrantAdminCommand: holds the joiner owning `agent_id` as admin and
    ///   broadcasts "<name> is admin"; an agent no joiner owns changes nothing and gets no line.
    void grantAdmin(std::uint64_t agent_id);
    /// \brief Takes the running vote's verdict (voteVerdict over the eligible voters, now).
    /// \detail k_passed: "vote passed: <question>" is broadcast, the vote ends, and the proposal is
    ///   queued as PendingCommand{caller, proposal} (queueCommand). k_failed: "vote
    ///   failed: <question>" is broadcast and the vote ends. k_open or no vote: nothing.
    void settleVote();
    /// \brief Queues one command for takePendingCommands.
    /// \detail A ChangeMapCommand becomes the held switch (replacing a held one, restarting the
    ///   hold) and "switching map to <stem> (<mode name>) in <k_map_switch_hold_s> s" is
    ///   broadcast; any other command is appended to m_pending_commands.
    void queueCommand(PendingCommand pending);
    /// \brief The tick() step of a held map switch: countdown lines and release.
    void advanceMapSwitch();
    /// \brief Whether `agent_id` is in the world, owned by no joiner and not k_ego_agent_id.
    [[nodiscard]] bool isBot(std::uint64_t agent_id) const;
    /// \brief The delay rule of joinerDelayed(PeerId), for a joiner this host holds; both public
    ///   queries answer with it.
    [[nodiscard]] bool joinerDelayed(Joiner const& joiner) const;
    /// \brief The team `joiner` plays on: its agent's team when it has an id, else its pending
    ///   pick; nullopt on k_spectator_team and without either.
    [[nodiscard]] std::optional<std::uint8_t> playingTeam(Joiner const& joiner) const;
    /// \brief Whether `joiner`, on `team` and without a body, could get one by asking for it.
    /// \detail True without a last_spawn_request. With one, false when its agent is eliminated or
    ///   may have no body in the running shootout round or the intermission after it, or when
    ///   `team` is out of lives; a full suit leaves it true, since another one can be picked.
    [[nodiscard]] bool owedBody(Joiner const& joiner, std::uint8_t team) const;
    /// \brief One tick() of every joiner's bodiless_ticks, as joinerDelayed(PeerId) describes the
    ///   count; nothing while matchDelayed() is false.
    void countBodilessTicks();
    /// \brief Turns every joiner that joinerDelayed holds for and that is still served live to
    ///   `delayed`, at once: k_delay_state is queued, owed loadouts, summaries and round listings
    ///   are dropped.
    void turnDelayedWhereDue();
    /// \brief Whether a `delayed` joiner may turn live now: joinerDelayed no longer holds, the
    ///   world is at a later tick than the last Welcome the joiner was sent on this map (a client
    ///   drops one that is not newer), and its last switch to live is k_delay_live_switch_min_ticks
    ///   ago or its agent has a body in the world.
    [[nodiscard]] bool mayTurnLive(Joiner const& joiner) const;
    /// \brief Turns `joiner` live and queues the live sequence of the class's "Delay switch" on its
    ///   reliable stream. The caller drains that stream before it sends the joiner anything plain,
    ///   and then its spawn markers.
    /// \pre mayTurnLive(joiner).
    void turnLive(Joiner& joiner);
    /// \brief Queues the batches of the delay ring that `joiner` is owed and that are due now, as
    ///   the class's "Delayed joiners" says, and moves its next_batch past them.
    /// \detail A batch longer than k_max_message_bytes cannot be sent and the ones after it do not
    ///   decode without it: next_batch moves to the ring's next key, or stays until one is held.
    ///   The first such batch of a map prints one line to stdout.
    /// \todo ISSUE 26-12-22-10 A delayed-stream key can be too big to send on a large server
    /// \pre `joiner.delayed` and there is a delay ring.
    void sendDelayBatches(Joiner& joiner);
    /// \brief Queues k_delay_state with `joiner.delayed` on its reliable stream; nothing while
    ///   spectatorDelay() is 0.
    /// \detail starts_in_s is DelayRing::ticksUntilStart(the delay) in seconds, rounded up, for a
    ///   delayed joiner, else 0. A delayed joiner on a team also gets sendTeamAssigned with that
    ///   team, not forced: its client leaves its team when it turns delayed.
    void sendDelayState(Joiner& joiner);
    /// \brief The k_welcome for `joiner`: its agent id (k_unspawned_agent_id without one) and the
    ///   live world, or, while `joiner.delayed`, a world of the live tick and rules only; either
    ///   way with the served map's name.
    [[nodiscard]] std::vector<std::byte> welcomeFor(Joiner const& joiner) const;
    /// \brief Sends `joiner` its welcomeFor as a plain datagram and notes the world tick in it.
    void sendWelcome(Joiner& joiner);
    /// \brief The k_match_state every delayed joiner gets: redactedMatchState(matchState()) with
    ///   memberPopulation() as team_population.
    [[nodiscard]] std::vector<std::byte> redactedState() const;
    /// \brief Per team id, the players on it whether or not they have a body, saturated at 255: the
    ///   playing ego and every joiner with an agent id by their team, and every bot this map has
    ///   seen in the world that was not kicked. Unlike GameServer::teamPopulation it does not fall
    ///   when a bot dies.
    /// \pre There is a delay ring (m_known_bots is kept only then).
    [[nodiscard]] std::array<std::uint8_t, k_max_teams + 1> memberPopulation() const;
    /// \brief Sends `joiner` `state`, a redactedState(), as a plain datagram and remembers it as
    ///   its last_redacted_state.
    /// \pre `joiner.delayed`.
    void sendRedactedState(Joiner& joiner, std::vector<std::byte> state);
    /// \brief sendToLiveJoiners of the k_match_state of matchState(). Feeds nothing.
    void sendMatchStates();
    /// \brief Sends `datagrams`, in order, as plain datagrams to every joiner that is not
    ///   `delayed`, each joiner under the per-joiner send guard (countSendFailure).
    void sendToLiveJoiners(std::vector<std::vector<std::byte>> const& datagrams);
    /// \brief Sends `joiner` spawnMarkersFor(its peer) as plain k_spawn_markers_batch datagrams of
    ///   `set`.
    void sendSpawnMarkers(Joiner const& joiner, std::uint32_t set);
    // The joiner served on `peer`, or nullptr when that peer holds no slot.
    Joiner* joinerFor(PeerId peer);
    // The joiner spawned as `agent_id`, or nullptr when no joiner holds that id
    // (it's the host's own ego, or a stale id from a departed joiner).
    Joiner* joinerForAgent(std::uint64_t agent_id);
    /// \brief Sends `peer` k_join_refused(k_kicked) three times as a plain datagram (kickAgent's
    ///   and the ban's refusal); when `peer` holds a slot, also queues it on that joiner's reliable
    ///   stream and sends every datagram that stream then has due three times.
    /// \pre The caller releases this peer's joiner before the next poll() or tick(); its reliable
    ///   stream's clock is advanced past every timeout.
    void sendKickRefusal(PeerId peer);
    /// \brief A k_spawn_request past its admission (the spawn request limit and a held team
    ///   request): the class's "Lost spot" first, then its "Repeated and live-body spawn requests"
    ///   for a non-reserve_only one with a live body, else the player-place check of a teamless
    ///   mode's first spawn, placeSpawnRequest, the team-pick line, the spawnRefusalFor check,
    ///   addAgent or resetAgent and the Welcome. Returns a stale uid twin found by a first spawn,
    ///   for the caller to release once it no longer holds `joiner`; nullopt otherwise.
    std::optional<PeerId> applySpawnRequest(Joiner& joiner, SpawnRequestData request);
    /// \brief A k_team_request past the team request limit: an auto or explicit team, a
    ///   spectate (a forfeit for a duelist) and the role, held as pending for a joiner without id.
    /// \detail An auto request, or a k_join_team for a teamPlayable team, that playerPlaceRefused
    ///   holds for ends in refusePlayerPlace and does nothing else.
    ///   A k_join_team of a joiner without id for a team that is not teamPlayable sends
    ///   nothing and changes nothing but that a remembered spectate request is cleared. Every other
    ///   request of a `delayed` joiner is answered with k_team_assigned{joinerTeam, forced false},
    ///   also when the team did not change; of a live one only an auto request is.
    ///   A spectate request removes the joiner's spawn marker: always for a joiner without id,
    ///   else when the request was not a forfeit and it spectatesOutsideLadder afterwards.
    void applyTeamRequest(Joiner& joiner, TeamRequestData const& request);
    /// \brief The per-tick() flush of held requests, per joiner: a held team request when its
    ///   bucket yields a token, then, with no team request held, a held spawn request whose kind's
    ///   interval has passed, the spawn under the per-joiner send guard (countSendFailure).
    ///   Releases stale uid twins found by those spawns after the loop.
    void flushDeferredRequests();
    /// \brief Sends the bundles `joiner`'s stream has due at this tick() (drainOutgoing at
    ///   m_ticks_since_start); returns whether there was one.
    /// \detail On a cadence tick it runs twice for a joiner that is not delayed (the class's
    ///   "Order"); the second call repeats no copy.
    bool drainReliable(Joiner& joiner);
    /// \brief One caught exception of `joiner`'s send path (see "Send failures"): counts it in
    ///   m_send_path_exceptions and in the joiner's failures in a row, and prints its first one.
    void countSendFailure(Joiner& joiner, std::exception const& error);
    // Dispatch one decoded message from `peer` (its Joiner is looked up fresh:
    // admitting a client can move the records).
    void handleDatagram(PeerId peer, std::vector<std::byte> const& datagram);
    /// \brief Applies `joiner`'s ack of the snapshot of `tick_ns` by the class's "Delta rule", its
    ///   map generation aside; a tick not among the joiner's sent ones does nothing.
    /// \detail The first ack of a sent tick settles its round-trip sample for good: with
    ///   `feeds_rtt` the host ticks from the send to the coming tick feed the joiner's stream,
    ///   without it nothing does.
    void noteSnapshotAck(Joiner& joiner, std::int64_t tick_ns, bool feeds_rtt);
    /// \brief Admits `peer` (opening a slot whose stream has epoch `nonce`, or reusing the one it
    ///   already holds) and answers its Hello -- or refuses it when the session is full.
    /// \detail A known peer's Hello within k_hello_repeat_min_ticks of its last answered one is
    ///   ignored; one whose `nonce` equals its stream's epoch keeps the stream and what is queued
    ///   and owed on it; any other restarts the stream with epoch `nonce` (the class's "Hello"
    ///   bullet).
    void onHello(PeerId peer, std::uint32_t nonce);
    /// \brief Sends one joiner its own snapshot for the current tick, as a record delta against ITS
    ///   acked tick's ring entry or against empty records (the class's "Snapshots" and "Delta rule"
    ///   bullets), each datagram stamped with the joiner's action watermark
    ///   (k_every_action_received without an agent id); records the tick and viewer in the joiner's
    ///   `sent`. Over 255 parts nothing is sent or recorded. `groups` is shared by every joiner of
    ///   one snapshot pass, so what joiners on one base share is encoded once; the datagrams do not
    ///   depend on the joiners before.
    /// \pre m_snapshot_ring.back() holds the current tick's records and is the target of `groups`.
    void sendSnapshotTo(Joiner& joiner, SnapshotGroups& groups);
    /// \brief The part of pollStateFor that is the same for every agent: the vote without `own`,
    ///   the ready rows without `own_ready`/`own_counts`, and the map switch; `eligible` gets the
    ///   vote's eligible ids (empty without a vote).
    [[nodiscard]] PollState sharedPollState(std::vector<std::uint64_t>& eligible) const;
    /// \brief Fills `agent`'s own fields into `state` from sharedPollState(`eligible`), so the
    ///   result equals pollStateFor(agent).
    void fillOwnPoll(PollState& state, std::uint64_t agent,
                     std::vector<std::uint64_t> const& eligible) const;
    /// \brief Feeds the finished server tick's beam fires and hits to m_beam_shots, judges
    ///   the shots that are due and prints the counts when they changed (the class's "Beam count").
    /// \pre Called once per tick(), after the server tick and the raise of m_ticks_since_start and
    ///   before anything that may change the map.
    void countBeamShots();
    // Frees a joiner's slot: removes its body, unregisters it from the ladder,
    // drops its open beam shots, and releases the transport peer. The Joiner record itself is
    // erased by the caller.
    void releaseJoiner(Joiner const& joiner);
    /// \brief A read-only scan for a stale twin: another joiner (not `exclude_peer`) whose own
    ///   identity carries the same non-zero `uid` and whose `ticks_without_traffic` has reached
    ///   `k_stale_takeover_ticks`. `uid == 0` always returns `std::nullopt`.
    /// \detail Deliberately does not erase -- erasing an `m_joiners` element can shift or
    ///   invalidate a `Joiner&` a caller (`handleDatagram`) still holds; the caller defers the
    ///   actual release (`releaseJoinerByPeer`) until it is done reading its own `Joiner`.
    [[nodiscard]] std::optional<PeerId> staleUidTwin(PeerId exclude_peer, std::uint64_t uid) const;
    /// \brief `releaseJoiner` + erase for the joiner served on `peer`, if any -- the timeout
    ///   path's own two calls, by peer instead of by index. A no-op when `peer` holds no slot.
    /// \detail When the released joiner has an `agent_id`, that id is queued in
    ///   `m_released_left_agent_ids` (drained into a `k_player_left` on the very next
    ///   `tick()`, since a match event can only be built there) and `m_roster_dirty` is set --
    ///   the same two effects the ordinary timeout release has, so a stale-uid takeover reads
    ///   "as if timed out" end to end, not just in the id/stats bookkeeping.
    void releaseJoinerByPeer(PeerId peer);
    // Sends each of `lines` as a server chat line (k_server_chat_agent_id, never in the recent
    // chat ring) on `joiner`'s reliable stream, whether or not it has an agent id yet.
    void sendServerLines(Joiner& joiner, std::span<std::string const> lines);
    // Sends every agent's loadout of the server state on `joiner`'s reliable stream as
    // k_agent_loadouts (at most 255 rows each, state order); nothing for an empty world. Sets
    // joiner.loadouts_owed to whether any of those messages was refused.
    void queueAllLoadouts(Joiner& joiner);
    // Sends `data` as k_team_assigned on `joiner`'s stream unless a team message is owed, in which
    // case it only folds data.forced into the owed one; a refusal makes the team owed.
    void sendTeamAssigned(Joiner& joiner, TeamAssignedData data);
    // `joiner`'s team as the host has it: its agent's team, else its pending pick, else
    // k_spectator_team when its last team request was to spectate or was refused a player place,
    // else 0.
    [[nodiscard]] std::uint8_t joinerTeam(Joiner const& joiner) const;
    // Once `joiner` owes anything (loadouts, team, summaries, or the hiccup line after a refusal)
    // and its outbox has k_reliable_restate_room free slots plus the chunks of every owed summary:
    // queues the owed loadouts, team and
    // summaries in that order, then k_network_hiccup_line, counts the restate and prints one
    // line. A part refused again stays owed.
    void restateLostState(Joiner& joiner);
    /// \brief Notes that events of this tick() were not queued for `joiner`: it is owed a round
    ///   listing, not before k_action_late_window_ticks ticks from now.
    void noteEventsLost(Joiner& joiner);
    /// \brief Queues the round listing `joiner` is owed, as the class's "Round listing" says; does
    ///   nothing while none is owed, `joiner` is delayed, the late window of its last lost events
    ///   is open or its outbox has under k_round_listing_min_room free seqs.
    /// \detail One longer than k_max_message_bytes is dropped before it reaches the stream, so it
    ///   counts as no refused send; the first one prints one line. One the stream refuses stays
    ///   owed.
    void sendOwedRounds(Joiner& joiner);
    // Passes one run of `joiner`'s authored actions (one tick's) to
    // queueActions with the joiner's blind window for the run's first tick when the joiner holds
    // an agent id and takeIfFresh(run, joiner.action_seq_taken) accepts it; otherwise drops it
    // without a verdict. The only path to queueActions.
    void takeActionRun(Joiner& joiner, std::span<AgentAction const> run);
    // Adds one uplink slack sample to `joiner`'s input-timing window and to its uplink_slack
    // window (at the current ticks since start) for a k_inputs datagram whose newest control is
    // tagged `newest_tag`. The only place the host computes a slack sample: every window fed from
    // slack is fed here, from the one sample.
    void noteInputSlack(Joiner& joiner, TickPoint newest_tag);
    // Gives `agent_id` (the ego or a joiner) a body from its last spawn request: selectSpawn of the
    // request's spot, the spawn factory's body for the request's loadout (its timed hold, never
    // hold_until_release), the spawn marker updated, a joiner sent one plain k_welcome. With
    // `replace_body` false an agent that already has a body is left alone; with true its body is
    // replaced. With `replace_body` false a joiner, or the ego once respawnLocal ran, with no
    // request on record uses the default pick (see the class comment: k_unpicked_entrant_suits at
    // defaultSpawnRequest of its team), unrecorded. No request on record with `replace_body` true,
    // an id that is neither the ego nor a joiner, or a spawnRefusalFor refusal (the marker still
    // recorded, spawnRefusalLine sent privately) builds nothing. Returns whether this call built a
    // body (resetAgent called and it stored one; a silent resetAgent gate leaves any old body and
    // gives false); false for the replace_body=false early return and every case above.
    bool spawnPromoted(std::uint64_t agent_id, bool replace_body);
    // Go-live respawn (see tick(); not in k_shootout): every agent with a body gets a fresh
    // spawn-factory body at a re-selected spawn point; a joiner's agent is sent a k_welcome.
    void respawnForLive();
    // Lost spawns (see tick(); not in k_shootout): the recorded requests, markers and held bodies
    // of the ego (once it picked) and the joiners in flag zones their teams may not use are
    // dropped, with the line and a refusal for a withdrawn body.
    void dropLostSpawns();
    // Death respawn (see tick(); not in k_shootout): every dead ego (once it picked) or joiner
    // agent of this tick's deaths without a body gets a held spawn-factory body at its last
    // request, or a k_respawn_refused / localRespawnRefusals count.
    void respawnDead();
    // Round-end respawn (see tick(); not in k_shootout): every ego (once it picked) or joiner
    // agent roundEndRespawnIds names that has a last request is answered as respawnDead answers.
    void respawnRoundEnd();
    // The held-body answer of the death and round-end respawns for `id`: nothing for a bot, an
    // unpicked ego or an agent with a body; without a request a k_no_spot refusal when
    // `refuse_without_request`, else nothing; otherwise respawnDead's answer (see tick()).
    void respawnHeld(std::uint64_t id, bool refuse_without_request);
    /// \brief The connections: the local ego (listen-server only) plus every joiner.
    [[nodiscard]] int occupiedSlots() const;
    /// \brief Whether `joiner` holds a player place: it has a playingTeam, or its agent is on the
    ///   ladder of a ladder mode (GameServer::isQueueEntrant).
    [[nodiscard]] bool holdsPlayerPlace(Joiner const& joiner) const;
    /// \brief The player places held now: the local ego's (listen-server only) plus one per joiner
    ///   that holdsPlayerPlace. Can exceed max_players after a change into a ladder mode.
    [[nodiscard]] int heldPlayerPlaces() const;
    /// \brief Whether `joiner` would be refused a player place now: it holds none, max_players > 0
    ///   and max_players or more are held.
    [[nodiscard]] bool playerPlaceRefused(Joiner const& joiner) const;
    /// \brief Makes `joiner` a spectator that is told no player place is free: its pending team and
    ///   role are dropped, its spawn marker is removed, and k_players_full_line and a forced
    ///   k_team_assigned{k_spectator_team} go out on its reliable stream.
    /// \pre playerPlaceRefused(joiner).
    void refusePlayerPlace(Joiner& joiner);
    /// \brief Whether `agent_id` is a spectator that waits on no ladder: its team is
    ///   k_spectator_team and GameServer::isQueueEntrant is false. Such a player holds no spawn
    ///   marker.
    [[nodiscard]] bool spectatesOutsideLadder(std::uint64_t agent_id) const;
    /// \brief Clears `marker` and marks the marker list dirty; does nothing when it is unset.
    void dropMarker(std::optional<SpawnMarkerData>& marker);
    /// \brief selectSpawn's reservation table: every OTHER known reservation (the host ego's own
    ///   marker plus each joiner's), keyed by that holder's CURRENT team.
    /// \detail A holder's team is `teamOf` once it has spawned, else its pending team while still
    ///   picking one (0 if it picked none yet). `exclude_agent_id` names the entrant whose own
    ///   reservation must not count against itself (a re-pick is never blocked by the spot it
    ///   already holds); `nullopt` excludes nobody.
    [[nodiscard]] std::vector<SpawnPoint> reservationsExcept(
        std::optional<std::uint64_t> exclude_agent_id) const;

    GameServer m_server;
    Channel* m_link;
    SpawnFactory m_spawn_factory;
    int m_snapshot_period_ticks;
    std::uint64_t m_ticks_since_start = 0;
    // The set number of the last stats batches broadcast (row_batches.hpp); raised by one per
    // send, never wraps within a process lifetime.
    std::uint32_t m_stats_set = 0;
    // The set number of the last roster batches sent (on the broadcast or to an answered Hello);
    // raised by one per send.
    std::uint32_t m_roster_set = 0;
    // The set number of the last spawn-marker batches sent (one per broadcast pass, one per
    // answered Hello); raised by one per send.
    std::uint32_t m_spawn_markers_set = 0;
    // Incremented by every changeMap; every k_game_events batch carries it, so a joiner drops a
    // batch produced before the latest map change it has seen.
    std::uint32_t m_map_generation = 0;
    // The fires of the rounds in flight, for the live batches' launch-relative despawns; cleared
    // by changeMap.
    RoundLaunches m_round_launches;
    // The joiners' beam shots, open and judged (the class's "Beam count").
    BeamShotLedger m_beam_shots;
    // The counts of the last printed beam line, and the host tick it was printed at; no tick
    // before the first line.
    BeamTally m_beam_tally_printed;
    std::optional<std::int64_t> m_beam_printed_at;
    // See snapshotsSkippedForSize.
    std::uint64_t m_snapshots_skipped_for_size = 0;
    std::vector<Joiner> m_joiners;
    // The last k_max_cached_snapshots cadence snapshots, oldest first, shared by every joiner as
    // delta bases: the shared records, and the owner record and own rounds of every joiner agent
    // that tick. Empty while no joiner is connected (nothing could reference an
    // entry). Not changed while a SnapshotGroups of the pass is alive.
    std::deque<SharedSnapshot> m_snapshot_ring;
    // Agent ids released by a stale-uid takeover or a kick (releaseJoinerByPeer) since the last
    // tick() --
    // drained into that tick's own k_player_left announcements, exactly like the ordinary
    // timeout path's own (see releaseJoinerByPeer's own doc): the takeover happens during
    // poll(), before tick() builds that tick's match-event batch.
    std::vector<std::uint64_t> m_released_left_agent_ids;
    // Join metadata (see setLocalIdentity).
    AgentIdentity m_local_identity;
    bool m_roster_dirty = false;
    // Bot roster identities (see setBotIdentity), ascending id; cleared by changeMap.
    std::map<std::uint64_t, AgentIdentity> m_bot_identities;
    // The host's own reservation (see respawnLocal). Never sim state.
    std::optional<SpawnMarkerData> m_local_spawn_marker;
    bool m_spawn_markers_dirty = false;
    // Staged stats rows wait for the next tick's send (stageAgentStats, stageAgentRole).
    bool m_stats_dirty = false;
    // The ego's own counterpart of Joiner::last_spawn_request -- what
    // spawnPromoted replays for k_ego_agent_id. Cleared when its spot is lost.
    std::optional<SpawnRequestData> m_local_last_spawn_request;
    // Server-browser info (see configureServerInfo).
    ServerInfoData m_server_info_base;
    bool m_local_player_is_playing = false;
    // Client controls are tick-tagged (GameClient::predict stamps them with the
    // tick they produce) and go straight into GameServer::queueControls, which
    // applies each at exactly its tagged tick -- redundant batch re-sends
    // collapse on the tag. Client actions go into GameServer::queueActions.
    // Sends every verdict GameServer::takeActionVerdicts drained through the
    // reliable stream of the joiner whose agent it names (at most 255 per
    // k_action_verdicts message); a verdict naming no connected joiner is dropped.
    void routeActionVerdicts();
    // True when the match phase, whether a ready countdown runs, the overtime, the shootout
    // lines, the team scores or the zone owners differ from what the last k_match_state broadcast
    // carried.
    [[nodiscard]] bool matchStateChangedSinceBroadcast() const;
    // Chat lines the local ego may see, awaiting takeLocalChat.
    std::vector<ChatLine> m_local_chat;
    // Voice lines the local ego hears, awaiting takeLocalVoiceLines.
    std::vector<VoiceDelivery> m_local_voice;
    // The last phase actually broadcast via k_sim_rules and k_match_state -- lets tick() send
    // both at once on a phase flip, on top of the cadence broadcast (a late flip is a
    // mispredicted tick and a stale clock).
    MatchPhase m_last_broadcast_phase = MatchPhase::k_live;
    // Whether a ready countdown ran at the last k_match_state broadcast -- lets tick() send an
    // immediate k_match_state when one starts or stops (its phase_ends_ns moves).
    bool m_last_broadcast_countdown = false;
    // The overtime the last k_match_state broadcast carried -- lets tick() send an immediate
    // k_match_state when GameServer::overtime() changes.
    OvertimeKind m_last_broadcast_overtime = OvertimeKind::k_none;
    // The shootout lines the last k_match_state broadcast carried -- lets tick() send an
    // immediate k_match_state when GameServer::shootoutShownLines() changes.
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> m_last_broadcast_lines{};
    // The team scores the last k_match_state broadcast carried -- lets tick() send an immediate
    // k_match_state when a kill, a lost life or a capture changes MatchState::team_scores, so a
    // joiner's score row trails the host's by the link delay only.
    std::array<std::int64_t, k_max_teams + 1> m_last_broadcast_scores{};
    // The zone owners the last k_match_state broadcast carried -- lets tick() send an immediate
    // k_match_state when GameServer::zoneOwners() changes, so a joiner's spawn pick knows at once
    // which zones serve its team.
    std::vector<std::uint8_t> m_last_broadcast_zone_owners;
    // This tick's full match-event set: the underlying server's own, plus this host's own
    // k_player_joined/k_player_left -- see matchEvents(). Rebuilt every tick().
    std::vector<MatchEventData> m_match_events;
    // See setRespawnDelay.
    double m_respawn_delay_s = 1.0;
    // See setSpectatorDelay: the delay, the match recorded for the delayed joiners (set exactly
    // while the delay is above 0), and whether that ring still waits for its first convergent
    // group.
    int m_spectator_delay_s = 0;
    std::optional<DelayRing> m_delay_ring;
    bool m_delay_ring_is_new = false;
    // Whether this map's first delay batch too long to send was printed (see sendDelayBatches).
    bool m_long_delay_batch_logged = false;
    // While there is a delay ring: the bots seen in this map's world, dead ones included (see
    // memberPopulation).
    std::set<std::uint64_t> m_known_bots;
    // See setSpawnReservationDistance; stored in mm to match SpawnPoint/selectSpawn's own unit.
    double m_reservation_mm = 5000.0;
    // See setSliceViewAllowed.
    bool m_slice_view_allowed = true;
    // See setMapCatalog.
    MapCatalog m_map_catalog;
    std::vector<PendingCommand> m_pending_commands;
    // The held map switch, if any (see queueCommand, advanceMapSwitch).
    struct HeldMapSwitch {
        PendingCommand pending;
        ModeKind mode{};
        std::uint64_t due_tick = 0;
        std::int64_t last_announced_s = 0;
    };
    std::optional<HeldMapSwitch> m_map_switch;
    // The running vote, if any (see handleVoteCommand).
    struct RunningVote {
        std::uint64_t caller = 0;
        // voteCallKey(caller) when the vote was called, so a failed vote's cooldown lands on the
        // caller's uid even after the caller left.
        std::pair<bool, std::uint64_t> caller_key;
        VoteProposal proposal;
        std::string question;
        VoteBallots ballots;
    };
    std::optional<RunningVote> m_vote;
    std::size_t m_command_bot_count = 0;
    bool m_map_hosts_slice_wars = false;
    RuleOverlay m_command_rule_overlay;
    std::string m_command_running_preset;
    // Whether respawnLocal ever ran: the ego went through the join funnel once, so a promotion
    // with no pick on record may use the default pick (see spawnPromoted).
    bool m_local_picked_once = false;
    // See localRespawnRefusals().
    std::uint32_t m_local_respawn_refusals = 0;
    std::optional<ModeRules> m_command_configured_rules;
    std::int32_t m_command_ctf_overtime_min = 0;
    std::string m_admin_password;
    BanList m_bans;
    std::set<std::uint64_t> m_muted_uids;
    // Chat cooldowns of joiners with a non-zero uid (see chatCooldownOf); never pruned, since a
    // lapsed entry judges like a fresh one.
    std::map<std::uint64_t, ChatCooldown> m_chat_cooldowns_by_uid;
    // Counted /admin attempts of joiners with a non-zero uid (see admitAdminAttempt).
    std::map<std::uint64_t, std::deque<std::int64_t>> m_admin_attempts_by_uid;
    // Host time until which each caller key (voteCallKey) may not call a vote.
    std::map<std::pair<bool, std::uint64_t>, std::int64_t> m_vote_call_blocked_until;
    // The last whole k_roster and full k_spawn_markers encodings sent, so an unchanged set is not
    // re-sent (the peers get batches of them).
    std::vector<std::byte> m_last_roster_bytes;
    std::vector<std::byte> m_last_spawn_markers_bytes;
    // The last k_spectators datagram sent, so an unchanged list is not re-sent.
    std::vector<std::byte> m_last_spectators_bytes;
    // Refusals of reliable outboxes of joiners already released (see reliableSendsRefused).
    std::uint64_t m_released_reliable_refusals = 0;
    // k_game_events batches shed for a low outbox (see gameEventBatchesShed).
    std::uint64_t m_event_batches_shed = 0;
    // Whether a round listing too long to send was printed.
    bool m_long_round_listing_logged = false;
    // Exceptions caught on the per-joiner send path (see sendPathExceptions).
    std::uint64_t m_send_path_exceptions = 0;
    // Restates of owed reliable messages since construction (see reliableRestates).
    std::uint64_t m_reliable_restates = 0;
    std::set<std::uint64_t> m_muted_agents;
    std::uint32_t m_mode_changes = 0;
    bool m_record_feed_enabled = false;
    std::vector<std::vector<std::byte>> m_record_feed;
    std::optional<replay::Fidelity> m_recording;
    replay::Fidelity m_configured_replay_fidelity = replay::Fidelity::k_low;
};

}  // namespace unbound
