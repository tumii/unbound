# PLAN-wire-transport-d: roster and spawn markers in row batches, varint match state and match events

Status: ready
Pair: normal (two row codecs on part c's machinery, two fixed layouts turned into varints, one host broadcast block and two client cases; no state machine, no threads)
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md findings #36 rest (`k_roster` 1.2-1.8 KB in 2 fragments at 32 players; `k_spawn_markers` one 255-row datagram) and #35 rest ("fixed u64 fields in `k_stats`, match state, match events ... varint fields, in one wire bump"), carried by the wire series so they share its one version cut. docs/reports/2026-12-11-netcode-feels-local.md §2 row `wire-bump`.
Concept sources: none in guidance/ (transport). No deviation or under-playtest file applies.
Depends on: `PLAN-wire-transport-c.md` merged (`net/row_batches`: `packRowBatches`, `readRowBatchHeader`, `RowBatch`, `RowBatchAssembler`, the stats assembler and its restart in `client_session.cpp`). Next: `PLAN-wire-snapshot-b.md`, then `PLAN-actions-in-inputs-a.md`, `-b.md`, `-c.md`, `PLAN-wire-renumber.md` (moves this part's two type values into holes), `PLAN-lead-shedding.md`. One plan builds at a time.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Why a part of its own: part c already changes about 13 files over 70-90 coder turns; these four messages would take it to about 17 files and about 150 turns, and add a second `messages.hpp` commit to it. Here they sit on part c's finished row batches and touch `messages.*` once more, in one step.

## Goal

At 32 players the roster (names and colours) is one message in two fragments, so one lost packet hides a just-joined player's name and team colour until the next change or the 2 s re-broadcast; the spawn-marker list is one datagram that grows with every reservation. Both go out as row batches that each fit one datagram, merged by entry on the client exactly as the scoreboard is after part c. Match state and match events still spend 8 bytes on each round index, agent id, score and distance; they become varints. Recordings keep the whole-table `k_roster` and `k_spawn_markers`.

## Scope

- In:
  - `net/row_batches.{hpp,cpp}` (part c's leaf): roster rows (`encodeRosterBatches`, `decodeRosterBatch`, `sameRosterRow`, `k_roster_row_max_bytes`) and spawn-marker rows (`encodeSpawnMarkerBatches`, `decodeSpawnMarkerBatch`, `sameSpawnMarkerRow`, `k_spawn_marker_row_max_bytes`). `MessageType::k_roster_batch = 50`, `MessageType::k_spawn_markers_batch = 51`.
  - `net/messages.{hpp,cpp}`: `k_match_state` and `k_match_event` with varint fields; the two enum values; the `k_roster` and `k_spawn_markers` comments.
  - `GameHost`: the roster and the spawn markers go to peers as batches, one new set per send (on the broadcast and at every answered Hello); change detection and the record feed keep the whole encodings.
  - `client_session.cpp`: two assemblers; the whole table recorded when a set completes; both restarted at every adopted Welcome next to part c's stats restart; the live whole-message cases removed.
  - Stress harness: the two new type names.
- Out (non-goals and follow-ups):
  - Changed-rows-only roster or markers: every send still carries every row.
  - `k_session_info`, `k_sim_rules`, `k_agent_loadouts`, `k_match_summary` layouts: unchanged.
  - Part 0 of a snapshot unbounded (audit #33), `ByteWriter`/`ByteReader` (audit #47): out of this series; the orchestrator files them as issues.
  - The dense `MessageType` renumber: `PLAN-wire-renumber.md` (moves this part's two values into holes).

## Current state

- Roster: `encodeRoster` (`src/unbound/net/messages.cpp:382-396`): `u8 count` (255 cap), per entry `u64 agent_id` + the `k_player_info` body (`putPlayerInfo`, `:328-343`: body r, g, b, effect r, g, b, `u8` name length + name truncated to `k_max_player_name_bytes` (32), `u64 uid`); `decodeRoster` (`:398-417`) gives alpha 255. `GameHost::roster()` entries always carry `uid` 0 (`src/unbound/server/game_host.hpp:1016-1017`: "a player's uid ... never leaves the host"); bots carry no entry. `AgentIdentity` (`unbound/state/agent_identity.hpp:25-31`) has no `operator==`.
- Spawn markers: `encodeSpawnMarkers` (`messages.cpp:1447-1458`): `u8 count`, per entry `u64 agent_id`, `u8 team_id`, `putSpawnMarker` (`:1408-1420`: `u64 x_mm`, `u64 y_mm`, `i32 dir_x_milli`, `i32 dir_y_milli`, `u8 suit`); decode checks `|x|, |y| <= k_max_wire_coordinate_mm` (2^31, `src/unbound/sync/serialization.hpp:55`) and the suit byte. `GameHost::spawnMarkers()` (`game_host.hpp:1020-1026`) gives a joiner without an agent id the key `k_unspawned_agent_id` (`messages.hpp:39`), so several rows can share that key; `spawnMarkersFor(peer)` (`:1028-1032`) drops the peer's own sentinel row.
- Host sends: the broadcast block `game_host.cpp:2342-2370` (roster when `m_roster_dirty` or on the 2 s cadence, sent when its whole encoding differs from `m_last_roster_bytes` or on the cadence, through `broadcastAndFeed`; markers on the same policy, `feedRecord(spawnMarkers())` and per joiner `sendTo(encodeSpawnMarkers(spawnMarkersFor(peer)))`); every answered Hello `:1406-1407` sends the whole roster and `spawnMarkersFor(peer)` raw; `feedConvergent` `:2063-2064` feeds both whole. Server-authored types the host ignores: `:1769-1798`.
- Match state: `encodeMatchState` (`messages.cpp:1125-1157`): `u8 mode, u8 phase, u64 phase_ends_ns, (k_max_teams + 1) x u64 team_scores, u64 round_index` (a u32 field), `u8 team_count, u8 queue count, queue x u64`, `u8 zone count, zones x u8`, `u32 mode_changes, u8 overtime, 3 x u8 suit caps, (k_max_teams + 1) x u8 population`, then per team 1..`k_max_teams` (4, `unbound/game/game_mode.hpp:104`) `u8 count, count x u64`. Decode (`:1159-1208`) truncates the round index to u32 silently and rejects bad zone owner, overtime and suit cap bytes.
- Match event: `encodeMatchEvent` (`messages.cpp:1328-1339`): `u8 kind, u64 round_index, u64 subject, u64 other, u8 winner_team, u8 detail, u64 value (u32 of the i32), u64 distance_mm` = 44 bytes with the type; decode (`:1341-1375`) requires at least that size, ignores trailing bytes, and rejects the kind, team, kill value, flag denial detail and a distance above INT32_MAX. `MatchEventData` (`unbound/game/match_event.hpp:122-136`).
- Users of the codecs outside `net`: `game_host.cpp`, `client_session.cpp` (`:803-818` roster and markers, `:839-` match state, `:861-` match event), `session/session_feed.cpp:259-296` (replay and live-watch playback of the whole messages), `session/sound_feed.cpp`, `replay/highlights.cpp`, `replay/kill_list.cpp`, `session/replay_thread.cpp` (roster names). All go through the codecs; none reads bytes.
- Recordings: `k_roster`, `k_spawn_markers`, `k_match_state` are convergent and `k_match_event` is recorded (`src/unbound/replay/stream_memory.cpp:9-38`); a `k_message` record is one datagram verbatim (`replay_format.hpp`, `RecordKind`), and a file of another game version is refused (`replay_codec.hpp:36-44`).

## Design

Modules: `net` (`messages.{hpp,cpp}`, `row_batches.{hpp,cpp}`), `server` (`game_host.{hpp,cpp}`), `session` (`client_session.cpp`), `tests/stress` (`stress_harness.cpp`). No new BUILD edge (part c gave `game_host` and `client_session` the `:row_batches` dep).

### Roster and spawn-marker rows (part c's row-batch layout)

- Roster row: `varint agent_id | u8 body r | u8 body g | u8 body b | u8 effect r | u8 effect g | u8 effect b | u8 name_len | name`. The name is truncated to `k_max_player_name_bytes` on encode (as `encodeRoster`); `uid` is not carried (the host's roster entries always have 0) and decodes to 0; alpha decodes to 255. `k_roster_row_max_bytes = k_max_varint_bytes + 7 + k_max_player_name_bytes` = 49. `sameRosterRow`: equal `agent_id`.
- Spawn-marker row: `varint agent_id | u8 team_id | zigzag x_mm | zigzag y_mm | zigzag dir_x_milli | zigzag dir_y_milli | u8 suit`. Decode applies today's checks (coordinates within `k_max_wire_coordinate_mm`, suit below `SuitType::k_count`) and rejects a direction outside int32. `k_spawn_marker_row_max_bytes = 3 * k_max_varint_bytes + 2 * 5 + 2` = 42 (5 = the most varint bytes of a 32-bit value). `sameSpawnMarkerRow`: equal `agent_id`, and when that id is `k_unspawned_agent_id` also equal `team_id`, `x_mm`, `y_mm`, `dir_x_milli`, `dir_y_milli` and `suit`. So the rows of several joiners without an agent id stay apart; an unspawned joiner that moves its marker shows both markers until the next complete set prunes the old one; two unspawned joiners with identical rows show as one marker (they draw identically).
- Both encoders take the first `k_max_rows_per_set` rows, encode each row and call `packRowBatches`; preconditions `max_datagram_bytes >= k_row_batch_header_max_bytes + k_<kind>_row_max_bytes`. At the default datagram size a batch holds at least 24 worst roster rows (about 50 typical, 20-25 bytes) and 28 worst marker rows (about 90 typical, about 13 bytes with coordinates within a few hundred metres).

### Host

- `std::uint32_t m_roster_set`, `m_spawn_markers_set` (start 0), raised by one before every roster or marker send.
- Broadcast block: the change test and `m_last_roster_bytes` / `m_last_spawn_markers_bytes` stay on the whole encodings. When the roster goes out: `feedRecord(roster_bytes)` and every batch of `encodeRosterBatches(roster(), ++m_roster_set)` broadcast in index order. When the markers go out: `feedRecord(markers_bytes)` and, with one new set for the whole pass, per joiner every batch of `encodeSpawnMarkerBatches(spawnMarkersFor(joiner.peer), set)` sent in index order (a send failure counted per joiner as today).
- Every answered Hello: the roster batches of `roster()` and the marker batches of `spawnMarkersFor(peer)`, each under a new set, raw to the peer, where the whole messages went (`game_host.cpp:1406-1407`).
- `feedConvergent` and the record feed keep the whole `k_roster` and `k_spawn_markers`. The host's switch lists `k_roster_batch` and `k_spawn_markers_batch` among the server-authored types it never receives.

### Client

- `RowBatchAssembler<AgentIdentity> roster_assembler{&sameRosterRow}` and `RowBatchAssembler<SpawnMarkerEntryData> markers_assembler{&sameSpawnMarkerRow}`, beside part c's stats assembler.
- `k_roster_batch`: unless `k_ignored`, `session_view.setRoster(table())`; on `k_completed` also `replay.clientMessage(encodeRoster(table()))`. `k_spawn_markers_batch`: unless ignored, `setSpawnMarkers` of the table's `toSpawnMarkerTag`s (as the `k_spawn_markers` case does today); on completion `replay.clientMessage(encodeSpawnMarkers(table()))`.
- Both `restart()` after every successful `adoptWelcome`, with the stats assembler (part c's rule: a restarted host numbers its sets from 1 again).
- The live `k_roster` and `k_spawn_markers` cases are removed (they fall to `default:`); `session_feed.cpp` keeps decoding the whole messages from recordings and the live-watch feed.

### `k_match_state` and `k_match_event`

```
k_match_state: u8 type | u8 mode | u8 phase | zigzag phase_ends_ns | (k_max_teams + 1) x zigzag team_scores
             | varint round_index | u8 team_count | u8 queue_count | queue_count x varint agent_id
             | u8 zone_count | zone_count x u8 owner | varint mode_changes | u8 overtime
             | 3 x u8 suit_cap_thirds | (k_max_teams + 1) x u8 team_population
             | for t = 1..k_max_teams: u8 count | count x varint agent_id

k_match_event: u8 type | u8 kind | varint round_index | varint subject_agent | varint other_agent
             | u8 winner_team | u8 detail | zigzag value | varint distance_mm
```
- Order and caps of every field as today; only the 64-bit and 32-bit numbers become varints. Decode adds: a malformed varint, `round_index` or `mode_changes` above UINT32_MAX, a `value` outside int32. A distance is encoded as the varint of its 64-bit two's-complement value, so a negative one (never produced) reads as above INT32_MAX and is rejected as today. Trailing bytes after a match event are ignored as today; a match state that ends inside a field throws ("net message: truncated match state").
- Size, from the layout (informative): a match event 9-12 bytes against 44; a match state 27-43 bytes plus one or two per queued or shown agent and one per zone, against 79 plus eight per agent and one per zone.

### Numbers

| Value | Source |
|---|---|
| `k_roster_batch = 50`, `k_spawn_markers_batch = 51` | after part c's `k_stats_batch = 49` (`PLAN-wire-renumber.md` later moves them into holes) |
| `k_roster_row_max_bytes` 49, `k_spawn_marker_row_max_bytes` 42 | row layouts above |
| 24 / 28 worst rows per default batch | (1192 - 9) / 49, (1192 - 9) / 42, rounded down |

### Public API sketch

`src/unbound/net/messages.hpp`:

```cpp
k_roster = 11,         ///< the whole roster: recordings and the record feed only
k_spawn_markers = 18,  ///< the whole spawn-marker list: recordings and the record feed only
k_roster_batch = 50,         ///< server -> client: one batch of roster rows (net/row_batches.hpp)
k_spawn_markers_batch = 51,  ///< server -> client: one batch of spawn-marker rows

/// \brief A k_match_state datagram: `u8 mode | u8 phase | zigzag varint phase_ends_ns |
///   (k_max_teams + 1) x zigzag varint team_scores | varint round_index | u8 team_count |
///   u8 queue count (at most 255) | queue x varint agent id | u8 zone count (at most 255) |
///   zones x u8 owner | varint mode_changes | u8 overtime | 3 x u8 suit_cap_thirds |
///   (k_max_teams + 1) x u8 team_population`, then for team ids 1..k_max_teams in order
///   `u8 count (at most 255) | count x varint agent id`. Longer lists are cut to their first 255.
std::vector<std::byte> encodeMatchState(MatchStateData const& state);
/// \brief The MatchStateData encodeMatchState wrote (lists cut to 255).
/// \throws std::runtime_error on a wrong type, a datagram that ends inside any field ("net
///   message: truncated match state"), a malformed varint, round_index or mode_changes above
///   UINT32_MAX, a zone owner byte above k_max_teams other than k_zone_closed, an overtime byte
///   >= k_overtime_kind_count, a suit cap byte above k_suit_cap_unlimited.
MatchStateData decodeMatchState(std::vector<std::byte> const& datagram);

/// \brief A k_match_event datagram: `u8 kind | varint round_index | varint subject_agent |
///   varint other_agent | u8 winner_team | u8 detail | zigzag varint value |
///   varint distance_mm` (the distance as its 64-bit two's-complement value).
std::vector<std::byte> encodeMatchEvent(MatchEventData const& event);
/// \brief The MatchEventData encodeMatchEvent wrote. Bytes after the distance are ignored.
/// \throws std::runtime_error on a wrong type, truncation ("net message: truncated match
///   event"), a malformed varint, a kind byte above k_flag_denial, round_index above UINT32_MAX,
///   a winner_team above k_max_teams (a spectating k_team_joined excepted), a value outside
///   int32, a k_kill value other than 0 or k_kill_value_midair, a k_flag_denial detail above 1,
///   a distance above INT32_MAX.
MatchEventData decodeMatchEvent(std::vector<std::byte> const& datagram);
```

`src/unbound/net/row_batches.hpp` (added to part c's leaf):

```cpp
/// \brief The most bytes one roster row takes: a 10-byte agent id varint, six colour bytes,
///   the name length and k_max_player_name_bytes.
inline constexpr std::size_t k_roster_row_max_bytes =
    k_max_varint_bytes + 7 + k_max_player_name_bytes;

/// \brief The first k_max_rows_per_set of `rows`, in order, as k_roster_batch datagrams
///   (packRowBatches). A row: `varint agent_id`, body r, g, b, effect r, g, b (u8 each),
///   `u8 name length` and the name truncated to k_max_player_name_bytes. uid and alpha are not
///   carried. Pure.
/// \pre max_datagram_bytes >= k_row_batch_header_max_bytes + k_roster_row_max_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeRosterBatches(
    std::span<AgentIdentity const> rows, std::uint32_t set,
    std::size_t max_datagram_bytes = k_max_whole_payload_bytes);
/// \brief The batch encodeRosterBatches wrote: agent ids, colours and names as encoded (names
///   truncated), alpha 255, uid 0.
/// \throws std::runtime_error as readRowBatchHeader, and on truncation inside a row, a
///   malformed varint, or a name length above k_max_player_name_bytes. Bytes after the last
///   row are ignored.
[[nodiscard]] RowBatch<AgentIdentity> decodeRosterBatch(std::vector<std::byte> const& datagram);
/// \brief Roster rows name the same entry when their agent_id is equal. Pure.
[[nodiscard]] bool sameRosterRow(AgentIdentity const& a, AgentIdentity const& b);

/// \brief The most bytes one spawn-marker row takes: three 10-byte varints (agent id, x, y),
///   two 5-byte varints (the directions), team and suit.
inline constexpr std::size_t k_spawn_marker_row_max_bytes = 3 * k_max_varint_bytes + 2 * 5 + 2;

/// \brief The first k_max_rows_per_set of `rows`, in order, as k_spawn_markers_batch datagrams
///   (packRowBatches). A row: `varint agent_id | u8 team_id | zigzag x_mm | zigzag y_mm |
///   zigzag dir_x_milli | zigzag dir_y_milli | u8 suit`. Pure.
/// \pre max_datagram_bytes >= k_row_batch_header_max_bytes + k_spawn_marker_row_max_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeSpawnMarkerBatches(
    std::span<SpawnMarkerEntryData const> rows, std::uint32_t set,
    std::size_t max_datagram_bytes = k_max_whole_payload_bytes);
/// \brief The batch encodeSpawnMarkerBatches wrote: every field of every row as encoded.
/// \throws std::runtime_error as readRowBatchHeader, and on truncation inside a row, a
///   malformed varint, an x_mm or y_mm magnitude above k_max_wire_coordinate_mm, a direction
///   outside int32, or a suit byte >= SuitType::k_count. Bytes after the last row are ignored.
[[nodiscard]] RowBatch<SpawnMarkerEntryData> decodeSpawnMarkerBatch(
    std::vector<std::byte> const& datagram);
/// \brief Spawn-marker rows name the same entry when their agent_id is equal and, when that id
///   is k_unspawned_agent_id (several joiners without an id share it), also their team_id,
///   x_mm, y_mm, dir_x_milli, dir_y_milli and suit are. Pure.
[[nodiscard]] bool sameSpawnMarkerRow(SpawnMarkerEntryData const& a,
                                      SpawnMarkerEntryData const& b);
```

`src/unbound/server/game_host.hpp`: the `k_roster_rebroadcast_ticks` Doxygen, the "Hello repeat" bullet (`:359-362`), the `setLocalIdentity`/`spawnMarkers` Doxygen and the `setRecordFeed` Doxygen say that peers get the roster as `k_roster_batch` (`encodeRosterBatches(roster(), set)`) and the markers as `k_spawn_markers_batch` (`encodeSpawnMarkerBatches(spawnMarkersFor(peer), set)`), one new set per send, while the record feed keeps the whole `k_roster` and `k_spawn_markers`.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `3f0aabf`: `//src/unbound/net:messages` 212 (142 tests), `//src/unbound/server:game_host` 64, `//src/unbound/session:client_session` 9. `//src/unbound/net:row_batches` does not exist before part c; its dependents are then those of `:game_host` and `:client_session` (at most about 70). `messages.hpp` is edited once, in step 1 (two enum values, two comments, two codecs' Doxygen; no signature changes).
Size: 8 changed files, modules `net`, `server`, `session`, plus `tests/stress`; the match state and match event tests in `messages_test.cc` that build or cut datagrams by byte offset are ported. Rough coder turns: 70-90.

### Derived data

- Kernel identity hash, `k_snapshot_format_version`: unchanged.
- Replay files: the record layout is unchanged, but `k_match_state` and `k_match_event` records now hold the varint layouts. A file recorded by a build before this part (same game version name) still opens and then misreads its match clock, scores and kill feed (or drops those records as malformed). After the orchestrator's version cut every such file is refused by the version check anyway (`replay_codec.hpp:36-44`). Note for the orchestrator: the advent capture scripts read recordings under the main checkout's `replays/` (`tools/capture/advent/02/README.md:37`); captures from existing recordings must be run from a checkout before this part merges.
- Net message layout: changed (`k_match_state`, `k_match_event`, two batch types). This breaks cross-build play: two builds either side of this part both name 2650B, admit each other, and then misread every match state and match event (clock, scores, feed) and never show names or spawn markers. No `k_game_versions` row is cut by this part: no playtest build is handed out until the wire series has merged, and the orchestrator cuts one row after `PLAN-wire-renumber.md` (`docs/ORCHESTRATION.md` "Game version cut").
- `docs/status/network.md` roster/markers bullet (orchestrator).

## Acceptance criteria

1. `src/unbound/net/row_batches.hpp` declares the roster and spawn-marker part of the sketch; both row maxima are derivations (no literal 49 or 42).
2. In `src/unbound/server/game_host.cpp` the bytes of `encodeRoster(` and `encodeSpawnMarkers(` reach only the change test (`m_last_roster_bytes`, `m_last_spawn_markers_bytes`), `feedRecord` and `feedConvergent`, never `m_link`; the record feed still gets both whole.
3. `client_session.cpp` handles `k_roster_batch` and `k_spawn_markers_batch` through one assembler each, records the whole message only on `k_completed`, restarts both after every successful `adoptWelcome`, and has no live `k_roster` or `k_spawn_markers` case.
4. `encodeMatchState` and `encodeMatchEvent` write the layouts of the sketch; their Doxygen matches it.
5. The stress harness names `roster_batch` and `spawn_markers_batch`.

## Test contract

- `encodeRosterBatches` / `decodeRosterBatch`: round trip of agent ids 1 and UINT64_MAX, colours 0 and 255, names of 0 and `k_max_player_name_bytes` bytes; a longer name comes back truncated; decoded uid 0 and alpha 255 whatever was passed; 255 and 256 rows (the 256th dropped); the precondition's minimum datagram size; rejections one case each per the Doxygen.
- `encodeSpawnMarkerBatches` / `decodeSpawnMarkerBatch`: round trip at x, y = ±`k_max_wire_coordinate_mm`, directions INT32_MIN and INT32_MAX, every suit, the sentinel agent id; rejections: a coordinate one beyond the bound, a direction varint one beyond int32, suit byte = `SuitType::k_count`, truncation inside a row, header errors.
- `sameRosterRow`: equal ids with different names -> true; different ids -> false. `sameSpawnMarkerRow`: equal real ids with different positions -> true; sentinel ids with different positions, teams or suits -> false; sentinel ids with identical rows -> true.
- `RowBatchAssembler` with spawn-marker rows: two joiners without an agent id keep two rows through merges and completion; an unspawned joiner whose marker moved keeps only the new position after the next complete set; a spawned joiner's moved marker is replaced in place at once.
- `encodeMatchState` / `decodeMatchState`: round trip with `phase_ends_ns` INT64_MIN and INT64_MAX, team scores at both extremes, `round_index` and `mode_changes` UINT32_MAX, queue and every shown line of 255 ids at UINT64_MAX, 255 zones incl. `k_zone_closed`; longer lists cut to 255; rejections: `round_index` or `mode_changes` varint of UINT32_MAX + 1, an 11-byte varint, a datagram cut at every byte, and today's zone owner, overtime and suit cap cases.
- `encodeMatchEvent` / `decodeMatchEvent`: round trip of every kind with values its rules allow; `round_index` UINT32_MAX; subjects 0 and UINT64_MAX; value INT32_MIN and INT32_MAX (on a kind without a value rule); distance 0 and INT32_MAX; trailing bytes ignored; rejections: distance INT32_MAX + 1, a negative distance, value varint outside int32, `round_index` above UINT32_MAX, a cut at every byte, and today's kind, team, kill value and flag denial cases.
- `GameHost` (LoopbackLink): after a roster change every peer receives `k_roster_batch` datagrams of one set, above every earlier roster set, whose rows equal `roster()` (uid 0); the record feed gets one `k_roster` equal to `encodeRoster(roster())`; an answered Hello sends that peer roster batches and marker batches, each of a new set, with rows equal to `roster()` and `spawnMarkersFor(peer)`; on a marker change each peer's batches carry `spawnMarkersFor(peer)`; no whole `k_roster` or `k_spawn_markers` reaches a peer.
- Smoke (codec and assembler, 64 roster rows and 64 marker rows of which 3 carry the sentinel id, a datagram size that cuts each set into at least 3 batches, 10 consecutive sets in which one agent leaves, one renames and one sentinel row moves, 5 % of batches dropped by a seeded draw and one set delivered reversed): whenever a set completes, each table equals that set's rows (by the kind's `same...Row`); otherwise every row is at most one set old.
- Must not be tested: typical byte sizes, the literal 49 or 42, how many rows fit a batch.

## Playtest steps

None. Names, colours and markers over a lossy link are covered by the test contract; P-NET-07 and P-NET-08 (names and rows across quits) and P-NET-29 (a lossy join) keep exercising these paths as written; no step is superseded.

## Sequencing

1. Shared header, one commit: `messages.{hpp,cpp}`: the two enum values, the `k_roster` and `k_spawn_markers` comments, the varint `k_match_state` and `k_match_event` codecs with their Doxygen; `case`s for the two new types among the host's never-received types; the two stress harness names; the ported match state and match event tests. Every caller compiles unchanged.
2. `net/row_batches.{hpp,cpp}`: roster and spawn-marker rows. Nothing uses them yet.
3. `GameHost`: the two set counters, roster and marker sends on batches in the broadcast block and at every answered Hello, the Doxygen of the host section.
4. `client_session.cpp`: the two assemblers, their restart next to the stats one, the recording on completion, the two live cases removed.

Cannot run in parallel with parts a-c, `wire-snapshot-b`, `actions-in-inputs-a` to `-c` or `wire-renumber` (shared `messages.*`, `game_host.cpp`, `client_session.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source and was recomputed.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data listed (replay records and the advent captures included).
- [x] Playtest steps: none, none superseded.
- [x] No playtest or issue IDs introduced; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius counts measured with `bazel query` at `3f0aabf` (the new leaf's estimated).
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
