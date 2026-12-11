# PLAN-wire-transport-c: a varint snapshot part header with one extension rule, and scoreboard stats in row batches of one datagram

Status: ready
Pair: normal (two codecs, one small class template, one host cadence and one client case; no state machine across threads)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §2 row `wire-bump` (transport half: "a varint part header, batched stats and summary"); docs/reports/2026-12-10-netcode-16v16-audit.md findings #35 (fixed 32-byte part header, 2-6 % of snapshot bytes) and #36 (`k_stats` is 2.4-3.5 KB in 3 fragments every 2 s, lost with about 3p probability). The summary half of #36 is done by part a (reliable chunks); the roster and spawn-marker half of #36 and the rest of #35 are part d.
Concept sources: none in guidance/ (transport). No deviation or under-playtest file applies.
Depends on: `PLAN-wire-transport-a.md` and `PLAN-wire-transport-b.md` merged (only for file order: this part touches the same `messages.*`, `game_host.cpp` and `client_session.cpp`; it needs none of their API). Next: `PLAN-wire-transport-d.md` (reuses this part's row batches), then `PLAN-wire-snapshot-b.md` (header bit 1), then `PLAN-actions-in-inputs-a.md`, `-b.md`, `-c.md` (part c takes header bit 2), `PLAN-wire-renumber.md`, `PLAN-lead-shedding.md`. One plan builds at a time.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every snapshot part spends 32 bytes on a header whose fields are mostly small numbers; at 32 clients that is 25-38 KB/s of the server's upload. The scoreboard goes out every 2 s as one `k_stats` of 80-90 bytes per row, three fragments at 32 players, and one lost fragment loses the whole update. The part header becomes a flags byte and varints (about 16-20 bytes) with one rule for every field a later plan adds; the stats go out as row batches that each fit one datagram, and the client merges them by agent, so a lost batch delays only its own rows by one cadence. The row-batch machinery is generic, so part d puts the roster and the spawn markers on it. Recordings keep the whole-table `k_stats`, so replay files do not change.

## Scope

- In:
  - `k_snapshot_part` header as a flags byte and varints; the extension rule for later header fields (stated once, here); `k_snapshot_part_header_max_bytes`; `snapshotPartHeaderBytes`; the host's part budget from the actual header size; `SnapshotIntake`'s tick cap from the max.
  - New leaf `src/unbound/net/row_batches.{hpp,cpp}` (target `//src/unbound/net:row_batches`): the row-batch layout, `packRowBatches`, `readRowBatchHeader`, `RowBatch<Row>`, `RowBatchAssembler<Row>`, and the stats rows on it (`encodeStatsBatches`, `decodeStatsBatch`, `sameStatsRow`). `MessageType::k_stats_batch = 49`.
  - `GameHost`: the stats cadence broadcasts stats batches under a per-host set counter; the record feed keeps one whole `encodeStats`.
  - `client_session.cpp`: batches through one `RowBatchAssembler<ScoreEntryData>` into the scoreboard; the whole table recorded as `k_stats` when a set completes; the assembler restarted at every adopted Welcome; the live whole-`k_stats` case removed (no server sends one).
  - Stress harness: the new type's name.
  - Issue 26-10-26-05 closed.
- Out (non-goals and follow-ups):
  - `k_roster` and `k_spawn_markers` in batches, varint fields in `k_match_state` and `k_match_event`: `PLAN-wire-transport-d.md`, on this part's row batches.
  - Changed-rows-only stats: every cadence still sends every row (about 1 KB per 2 s per client at 32 players with the varint rows).
  - The summary: already chunked by part a; `k_match_summary` keeps its layout.
  - Header fields of later plans. They are added under this part's extension rule: `PLAN-wire-snapshot-b.md` takes flags bit 1 (`rounds_base_tick_ns`), `PLAN-actions-in-inputs-c.md` takes bit 2 (`uplink_slack_ticks`). Neither keeps today's fixed 32-byte layout; both build on this varint layout, and neither has a fixed-layout fallback.
  - The dense `MessageType` renumber: `PLAN-wire-renumber.md`, after the whole series.

## Current state

- `src/unbound/net/messages.hpp:375-405`: `SnapshotPartHeader {tick_ns, base_tick_ns, actions_received, index, count, map_generation}` ("the fixed header"), `k_snapshot_part_header_bytes = 32`; layout `type | i64 tick_ns | u8 has_base | i64 base_tick_ns | u64 actions_received | u8 index | u8 count | u32 map_generation`. `messages.cpp:270-319` encode and decode. `actions_received` defaults to `k_every_action_received = ~0` (`unbound/state/controls.hpp:265`).
- Users of the constant: `src/unbound/server/game_host.cpp:1976` (part budget `k_max_whole_payload_bytes - k_snapshot_part_header_bytes`), `game_host.hpp:498` (doc), `src/unbound/net/snapshot_intake.hpp:30-35` (`k_max_snapshot_tick_bytes` = rebuilt cap + 255 x header), tests (`messages_test.cc`, `snapshot_intake_test.cc`). Decoders: `snapshot_intake.cpp:11`, `snapshot_baselines.cpp:31`, `:57`, `tests/stress/stress_client.cpp:328`, `:480`, `:495`. The header is built at `game_host.cpp:2005-2015`, after `encode_parts` (`:1961-1981`), which knows the tick, the base, `actions_received` and the generation before cutting.
- `net` may not depend on `kinematics` (`scripts/dependency_rules.txt` lists `net`'s edges: game, overview, physics, platform, state, sync, world), so the header cannot divide by the tick length; it encodes nanoseconds.
- `messages.hpp:63-65` `k_stats` with `/// \todo ISSUE 26-10-26-05`; `:150-171` `ScoreEntryData` (no `operator==`); `encodeStats` (count u8 capped at 255, per row eight fixed 64-bit fields, team, role, present, short-string name), `messages.cpp:488-550`.
- `GameHost::scores()` `game_host.cpp:430`; the cadence `:2373-2374` broadcasts and feeds `encodeStats(scores())` every `k_roster_rebroadcast_ticks` (200, `game_host.hpp:87`); `feedConvergent` (`:2061-2071`) feeds it too. `m_ticks_since_start` only ever increments (`:2136`).
- Client: `client_session.cpp:819-828` decodes `k_stats`, sets `session_team` from its own row, `session_view.setStats`; the dispatch switch has a `default:` (`:1030`). `:356` (handshake) and `:672` (main loop) pass every datagram to `replay.clientMessage` (recorded only for `isRecordedMessage` types, `src/unbound/replay/stream_memory.cpp:23-38`; `k_stats` is convergent, `:9-21`). The Welcome case adopts at `:676-688` (`adoptWelcome`, `if (!adoption) break;`). Replay playback: `src/unbound/session/session_feed.cpp:271-278` decodes a whole `k_stats`.
- `src/unbound/sync/varint.hpp`: `appendVarint`, `readVarint`, zigzag helpers, `k_max_varint_bytes = 10`; `:messages` does not list `//src/unbound/sync:varint` yet (`src/unbound/net/BUILD.bazel:118-145`).
- Issue `docs/issues/low-26-10-26-05-stats-split-per-row.md`: "Done when stats travel per row (or in batches that fit one datagram)".

## Design

Modules: `net` (`messages.{hpp,cpp}`, `snapshot_intake.hpp`, new `row_batches`, `BUILD.bazel`), `server` (`game_host.{hpp,cpp}`, `BUILD.bazel`), `session` (`client_session.cpp`, `BUILD.bazel`), `tests/stress` (`stress_harness.cpp`). New BUILD edges, all allowed (`net -> sync`, `server -> net`, `session -> net`): `:messages` -> `//src/unbound/sync:varint`; `:row_batches` -> `:messages`, `:fragment`, `//src/unbound/sync:varint`; `//src/unbound/server:game_host` and `//src/unbound/session:client_session` -> `//src/unbound/net:row_batches`.

### Part header

```
u8 type | u8 flags | zigzag varint tick_ns | [zigzag varint (tick_ns - base_tick_ns), iff bit 0]
       | varint (actions_received + 1) | u8 index | u8 count | varint map_generation
       | [optional field 1, iff bit 1] ... [optional field 7, iff bit 7] | delta
```
- `flags` bit 0: `has_base`; the base field is present exactly when set.
- The base difference and `actions_received + 1` are computed in wrapping 64-bit arithmetic, so every value round-trips; `k_every_action_received` encodes as the one byte 0.
- `k_snapshot_part_header_max_bytes = 1 + 1 + 3 * k_max_varint_bytes + 1 + 1 + 5` = 39 in this part (the generation is a u32: at most 5 varint bytes). `snapshotPartHeaderBytes(header)` is the exact size and does not depend on `index` or `count` (fixed bytes), so the host computes it once per joiner snapshot before cutting parts and cuts with `k_max_whole_payload_bytes - snapshotPartHeaderBytes(header)`; every part datagram is then at most `k_max_whole_payload_bytes`.
- `SnapshotIntake::k_max_snapshot_tick_bytes` uses `k_snapshot_part_header_max_bytes`.

**Extension rule (the one rule for every later header field).** Flags bit k (1 <= k <= 7) marks optional field k. Present optional fields follow `map_generation` in ascending bit order, and the delta follows the last of them. A decoder must know every field to find where the delta starts, so every bit no merged plan has taken is rejected on decode. A plan that takes bit k: lifts the rejection for bit k only; adds the field to `SnapshotPartHeader` (after `map_generation`, in bit order); raises `k_snapshot_part_header_max_bytes` by the field's maximum encoded size; keeps `snapshotPartHeaderBytes` exact and independent of `index` and `count`; states in its plan whether every part of a tick must agree on the field and, if so, adds it to the agreement checks of `SnapshotIntake::add` and `decodeParts`. Taken: bit 1 by `PLAN-wire-snapshot-b.md` (`rounds_base_tick_ns`, zigzag varint of the wrapped `tick_ns - rounds_base_tick_ns`), bit 2 by `PLAN-actions-in-inputs-c.md` (`uplink_slack_ticks`, zigzag varint). In this part bits 1-7 are all rejected. The rule goes into the `encodeSnapshotPart` Doxygen (sketch).

Typical size, from the layout (informative, never tested): type and flags 2; tick 6-7 bytes (zigzag of up to 36 min of ticks fits 42 bits, an hour 43 bits); base difference 4-5 bytes (50-200 ms back); `actions_received + 1` 1 byte for `k_every_action_received` or a seq below 2^7, 2-3 bytes below 2^21; index and count 2; generation 1. That is 16-20 bytes against 32. `actions_received + 1` stays 1-3 bytes because clients start their seqs at the Welcome's `action_seq_floor` (`PLAN-actions-in-inputs-a.md`/`-b.md`), so seqs stay small.

### Row batches

Every row-batch message has one layout:

```
u8 type | varint set | u8 index | u8 count | u8 row_count | row_count x row
```
- `set` (u32): one host-side counter per message kind, raised by one for every set of batches the host encodes (a broadcast, or a send to one peer). Within one host process it only grows; a host never wraps it (one set per tick at most per kind is 2^32 ticks, 497 days).
- `index` < `count`, `count` >= 1; the rows of all batches of a set, in index order, are the set's rows (at most `k_max_rows_per_set` = 255, the cap `encodeStats` has today).
- `k_row_batch_header_max_bytes = 1 + 5 + 3` = 9 (type, a u32 varint, index, count, row count).
- `packRowBatches(type, set, encoded_rows, max_datagram_bytes)`: greedy, in order: a row joins the open batch while the batch stays within `max_datagram_bytes`, else it opens the next; no rows gives exactly one batch with no rows (the client learns the table is empty).
- Stats row: `varint agent_id | zigzag kills | zigzag deaths | zigzag damage_dealt | zigzag damage_taken | zigzag top_speed_mm_s | zigzag captures | zigzag returns | zigzag score | u8 team_id | u8 role | u8 present | u8 name_len | name`. Worst row `k_stats_row_max_bytes = 9 * k_max_varint_bytes + 4 + k_max_player_name_bytes` = 126, so `max_datagram_bytes >= k_row_batch_header_max_bytes + k_stats_row_max_bytes` (135) is the encoder's precondition; the default `k_max_whole_payload_bytes` (1192) holds at least 9 worst-case rows and about 35 typical ones (30-35 bytes each).

### `RowBatchAssembler<Row>` (client)

Constructed with a predicate `same_row(a, b)` that says when two rows describe the same table entry (stats: equal `agent_id`). It holds the table, the newest set seen and, for that set, the indices and the rows that arrived. `add(batch)`:
1. No set yet (fresh, or after `restart()`), or `batch.set` above the newest: start collecting `batch.set` with `batch.count` (no index arrived yet).
2. `batch.set` below the newest: ignored (a reordered batch of an older set never overwrites newer rows).
3. `batch.set` equal to the newest, and `batch.count` differs from the collected count or `batch.index` already arrived: ignored.
4. Otherwise each row replaces, in place, the first table row for which `same_row` holds, or is appended after the table's rows in batch order. When every index below the count has arrived, every table row for which no row of this set's batches satisfies `same_row` is removed (the others keep their order) and the set is complete.

Outcome: `k_ignored` (table unchanged), `k_merged`, or `k_completed`. `restart()` forgets the newest set and its arrivals and keeps the table: the next batch of any set starts collecting. A lost batch leaves its rows one set old; no row is lost. A newer set that starts while an older one is incomplete leaves the older set's merged rows in the table until a set completes.

Why `restart()`: a restarted host process numbers its sets from 1 again. The client then always adopts a new Welcome first (its link declares an outage after 3 s of silence, re-Hellos, adopts the Welcome answering it), so restarting the assembler at every adopted Welcome is enough. A batch of the new host that overtakes that Welcome is ignored and the next cadence (at most 2 s) heals it.

### Host and client

- Host: `std::uint32_t m_stats_set` (starts 0); on the stats cadence `++m_stats_set`, `encodeStatsBatches(scores(), m_stats_set)` broadcast in index order, and `feedRecord(encodeStats(scores()))` once. `feedConvergent` keeps feeding the whole `encodeStats`. The host's datagram switch lists `k_stats_batch` among the server-authored types it never receives.
- Client session: one `RowBatchAssembler<ScoreEntryData> stats_assembler{&sameStatsRow}`. On `k_stats_batch`: `outcome = stats_assembler.add(decodeStatsBatch(datagram))`; unless ignored, `session_team` from the own row of `table()` and `session_view.setStats` of the table (as the `k_stats` case does today); when completed, also `replay.clientMessage(encodeStats(table()))`, so recordings, the replay seek memory and playback keep the whole-table `k_stats` they read today (one record per completed set, not per batch). `stats_assembler.restart()` right after every successful `adoptWelcome` in the receive loop. The live `k_stats` case is removed (it falls to `default:`); replay playback (`session_feed.cpp`) keeps decoding whole `k_stats`. `isRecordedMessage(k_stats_batch)` stays false.
- `k_stats` comment: "the whole scoreboard table, in recordings and the record feed; the wire carries k_stats_batch". The issue 26-10-26-05 `\todo` and the issue file go.

### Numbers

| Value | Source |
|---|---|
| `k_snapshot_part_header_max_bytes` 39 | layout above (later plans raise it under the extension rule) |
| `k_stats_batch = 49` | after part b's `k_leave = 48` (`PLAN-wire-renumber.md` later moves it into a hole) |
| `k_row_batch_header_max_bytes` 9, `k_stats_row_max_bytes` 126 | layouts above |
| 255 rows per set | `encodeStats`' cap (`messages.cpp:491`) |

### Public API sketch

`src/unbound/net/messages.hpp`:

```cpp
k_stats = 14,         ///< the whole scoreboard table: recordings and the record feed only
k_stats_batch = 49,   ///< server -> client: one batch of scoreboard rows (net/row_batches.hpp)

/// \brief The header of a k_snapshot_part datagram.
struct SnapshotPartHeader { /* fields unchanged; later plans append optional fields here */ };

/// \brief The most bytes a k_snapshot_part header takes: type, flags, three 10-byte varints,
///   index, count and a 5-byte generation varint (plus the maximum of every optional field a
///   later plan adds).
inline constexpr std::size_t k_snapshot_part_header_max_bytes = 1 + 1 + 3 * k_max_varint_bytes + 1 + 1 + 5;

/// \brief A k_snapshot_part datagram: `u8 type | u8 flags | zigzag varint tick_ns |
///   [zigzag varint (tick_ns - *base_tick_ns), present iff flags bit 0] |
///   varint (actions_received + 1) | u8 index | u8 count | varint map_generation`, then `delta`
///   verbatim. Differences and the +1 wrap in 64 bits.
/// \detail Flags bit 0 is has_base. Flags bit k (1 <= k <= 7) marks optional field k; present
///   optional fields follow map_generation in ascending bit order, before the delta. A bit no
///   field is defined for is 0 (this build defines none).
/// \pre header.count >= 1 and header.index < header.count.
std::vector<std::byte> encodeSnapshotPart(SnapshotPartHeader const& header,
                                          std::vector<std::byte> const& delta);

/// \brief The bytes encodeSnapshotPart writes before `delta` for `header`.
/// \detail Independent of header.index and header.count; at most
///   k_snapshot_part_header_max_bytes. Pure.
[[nodiscard]] std::size_t snapshotPartHeaderBytes(SnapshotPartHeader const& header);

/// \brief The header of a k_snapshot_part datagram; decode(encode(h, d)) == h for every h meeting
///   encodeSnapshotPart's precondition.
/// \throws std::runtime_error when the datagram is not k_snapshot_part, ends inside the header,
///   has a flags bit set that names no defined field (bits 1-7 in this build), a malformed
///   varint, a map_generation above UINT32_MAX, count 0, or index >= count.
[[nodiscard]] SnapshotPartHeader decodeSnapshotPartHeader(std::vector<std::byte> const& datagram);

/// \brief The delta of a k_snapshot_part datagram: every byte after its header (possibly none).
/// \throws std::runtime_error as decodeSnapshotPartHeader.
[[nodiscard]] std::vector<std::byte> decodeSnapshotPartDelta(std::vector<std::byte> const& datagram);
```

`k_snapshot_part_header_bytes` is removed.

`src/unbound/net/row_batches.hpp` (new):

```cpp
/// \brief Bytes a row batch spends before its rows, at most: type, a u32 set varint (5 bytes),
///   index, count and row count.
inline constexpr std::size_t k_row_batch_header_max_bytes = 1 + 5 + 3;
/// \brief The most rows one set carries (the u8 row cap of the whole-table messages).
inline constexpr std::size_t k_max_rows_per_set = 255;

/// \brief One decoded row batch: batch `index` of `count` of set `set`, with its rows.
template <class Row>
struct RowBatch {
    std::uint32_t set = 0;
    std::uint8_t index = 0;
    std::uint8_t count = 1;
    std::vector<Row> rows;
};

/// \brief The header fields of a row-batch datagram and where its rows start.
struct RowBatchHeader {
    std::uint32_t set = 0;
    std::uint8_t index = 0;
    std::uint8_t count = 1;
    std::uint8_t row_count = 0;
    /// Offset of the first row byte in the datagram.
    std::size_t rows_offset = 0;
};

/// \brief Cuts `encoded_rows` (each one row's bytes) into datagrams of `type`:
///   `u8 type | varint set | u8 index | u8 count | u8 row_count`, then that many rows verbatim.
/// \detail Greedy, in order: a row joins the open batch while the datagram stays within
///   `max_datagram_bytes`, else it opens the next. Every batch carries `set`, its index and the
///   total count; the rows of all batches in index order are `encoded_rows`. No rows gives
///   exactly one batch with no rows. Pure.
/// \pre encoded_rows.size() <= k_max_rows_per_set; every row is at most
///   max_datagram_bytes - k_row_batch_header_max_bytes bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> packRowBatches(
    MessageType type, std::uint32_t set, std::span<std::vector<std::byte> const> encoded_rows,
    std::size_t max_datagram_bytes);

/// \brief Reads the header packRowBatches wrote.
/// \throws std::runtime_error on a type other than `type`, a datagram that ends inside the
///   header, a malformed varint, a set above UINT32_MAX, count 0, or index >= count.
[[nodiscard]] RowBatchHeader readRowBatchHeader(std::vector<std::byte> const& datagram,
                                                MessageType type);

/// \brief What RowBatchAssembler::add did with a batch.
enum class RowBatchOutcome : std::uint8_t { k_ignored, k_merged, k_completed };

/// \brief Merges the row batches of one message kind into the table a client shows.
/// \detail Not thread-safe. Starts with an empty table and no set.
template <class Row>
class RowBatchAssembler {
   public:
    /// \brief Whether two rows describe the same table entry.
    using SameRow = bool (*)(Row const&, Row const&);
    /// \pre same_row is not null.
    explicit RowBatchAssembler(SameRow same_row);
    /// \brief Takes one batch.
    /// \detail With no set yet, or batch.set above the newest set seen: starts collecting
    ///   batch.set with batch.count. batch.set below the newest: k_ignored. batch.set equal to
    ///   it with another count, or with an index that already arrived: k_ignored. Otherwise each
    ///   row replaces in place the first table row for which same_row holds, or is appended after
    ///   the table's rows in batch order (k_merged); when then every index below the count has
    ///   arrived, every table row for which no row of this set satisfies same_row is removed, the
    ///   others keeping their order (k_completed).
    [[nodiscard]] RowBatchOutcome add(RowBatch<Row> const& batch);
    /// \brief The current table.
    [[nodiscard]] std::vector<Row> const& table() const;
    /// \brief Forgets the newest set and its arrived indices; the table stays. The next batch of
    ///   any set starts collecting.
    void restart();
};

/// \brief The most bytes one stats row takes: a 10-byte agent id varint, eight 10-byte zigzag
///   varints, team, role, present, name length and k_max_player_name_bytes.
inline constexpr std::size_t k_stats_row_max_bytes =
    9 * k_max_varint_bytes + 4 + k_max_player_name_bytes;

/// \brief The first k_max_rows_per_set of `rows`, in order, as k_stats_batch datagrams
///   (packRowBatches). A row: `varint agent_id`, zigzag varints of kills, deaths, damage_dealt,
///   damage_taken, top_speed_mm_s, captures, returns, score, then `u8 team_id`, `u8 role`,
///   `u8 present (0/1)`, `u8 name length` and the name bytes. Pure.
/// \pre max_datagram_bytes >= k_row_batch_header_max_bytes + k_stats_row_max_bytes; every
///   row's name is at most k_max_player_name_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeStatsBatches(
    std::span<ScoreEntryData const> rows, std::uint32_t set,
    std::size_t max_datagram_bytes = k_max_whole_payload_bytes);

/// \brief The batch encodeStatsBatches wrote: every field of every row equals the encoded one.
/// \throws std::runtime_error as readRowBatchHeader, and on truncation inside a row, a
///   malformed varint, a role byte >= k_player_role_count, a present byte above 1, a name
///   longer than k_max_player_name_bytes, or a top_speed_mm_s outside int32. Bytes after the
///   last row are ignored.
[[nodiscard]] RowBatch<ScoreEntryData> decodeStatsBatch(std::vector<std::byte> const& datagram);

/// \brief Stats rows name the same entry when their agent_id is equal. Pure.
[[nodiscard]] bool sameStatsRow(ScoreEntryData const& a, ScoreEntryData const& b);
```

`src/unbound/server/game_host.hpp`: the `k_roster_rebroadcast_ticks` Doxygen and the class bullet that list the cadence broadcasts say that stats go to peers as `k_stats_batch` (`encodeStatsBatches(scores(), set)`, one new set per cadence) and to the record feed as one whole `k_stats`; the `setRecordFeed` Doxygen keeps whole `k_stats` in the convergent group; the delta rule's part budget reads `k_max_whole_payload_bytes - snapshotPartHeaderBytes(header)`.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `3f0aabf`: `//src/unbound/net:messages` 212 (142 tests), `//src/unbound/server:game_host` 64, `//src/unbound/net:snapshot_intake` 24, `//src/unbound/session:client_session` 9. `messages.hpp` is edited once, in step 1 (part header, constant, enum value, `k_stats` comment, issue link), with its direct users (`snapshot_intake.hpp`, `game_host.cpp:1976`; the stress client only decodes). The row batches are a new leaf with two users.
Size: about 13 changed files (2 new), modules `net`, `server`, `session`, plus `tests/stress`. Rough coder turns: 70-90.

### Derived data

- Kernel identity hash, `k_snapshot_format_version`: unchanged (the part header is not the world serialization).
- Replay layout: unchanged (recordings keep the whole `k_stats`; `k_stats_batch` is not recorded).
- Net message layout: changed (part header, `k_stats_batch`). This breaks cross-build play: a build from before this part and one after it both name 2650B, so they admit each other, and then the old side misreads every part header (no world ever appears) and never shows the scoreboard. No `k_game_versions` row is cut by this part: no playtest build is handed out until the wire series has merged, and the orchestrator cuts one row after `PLAN-wire-renumber.md` (`docs/ORCHESTRATION.md` "Game version cut").
- Issue 26-10-26-05 closed: the coder deletes `docs/issues/low-26-10-26-05-stats-split-per-row.md` and the `\todo` at `messages.hpp:64`.
- `docs/status/network.md` line 7 (snapshot parts) and the roster/stats bullet (orchestrator).

## Acceptance criteria

1. `grep -rn k_snapshot_part_header_bytes src tests tools` finds nothing; `game_host.cpp` cuts parts with `k_max_whole_payload_bytes - snapshotPartHeaderBytes(...)`.
2. `SnapshotIntake::k_max_snapshot_tick_bytes` is built from `k_snapshot_part_header_max_bytes`.
3. The `encodeSnapshotPart` Doxygen states the extension rule (flags bit k marks optional field k; fields follow `map_generation` in bit order).
4. `src/unbound/net/row_batches.hpp` declares the sketch; `k_row_batch_header_max_bytes` and `k_stats_row_max_bytes` are derivations (no literal 9, 126 or 135).
5. On the stats cadence `GameHost` broadcasts only `k_stats_batch` datagrams, all of one new set, and feeds exactly one whole `k_stats` to the record feed.
6. `client_session.cpp` handles `k_stats_batch` through one `RowBatchAssembler<ScoreEntryData>`, records `encodeStats` of its table only on `k_completed`, calls `restart()` after every successful `adoptWelcome`, and has no live `k_stats` case.
7. `docs/issues/low-26-10-26-05-stats-split-per-row.md` and every `ISSUE 26-10-26-05` link are gone.

## Test contract

- `encodeSnapshotPart`/`decodeSnapshotPartHeader`: round trip for tick 0, negative, INT64_MAX and INT64_MIN; base absent, equal to the tick, after the tick, at the opposite extreme; `actions_received` 0, `k_every_action_received`, UINT64_MAX - 1; generation 0 and UINT32_MAX; index 254 with count 255. `snapshotPartHeaderBytes` equals the datagram size minus the delta size for all of them, is the same for any index and count, and is at most `k_snapshot_part_header_max_bytes` (attained by an extreme header). Rejections: each of flags bits 1-7 set (one case each; later plans retarget the case of their own bit), a header cut at every byte, count 0, index equal to count, a generation varint above UINT32_MAX, an 11-byte varint. `decodeSnapshotPartDelta`: the delta bytes, possibly none.
- `SnapshotIntake` and `SnapshotBaselines`: their existing contracts hold with the new header (port the tests that built 32-byte headers by size).
- `packRowBatches`: 0 rows -> one batch with no rows; 1 row; rows that fill a batch exactly at `max_datagram_bytes` and one byte more (split); 255 rows; every datagram within `max_datagram_bytes`; the rows of all batches in index order equal the input; index and count consistent; set round-trips through `readRowBatchHeader` at 0 and UINT32_MAX. `readRowBatchHeader` rejections one case each per the Doxygen.
- `encodeStatsBatches` / `decodeStatsBatch`: 255 and 256 rows (the 256th dropped); the precondition's minimum size; negative and extreme values of every numeric field round-trip (top_speed at INT32_MIN and INT32_MAX); rejections one case each per the Doxygen.
- `RowBatchAssembler::add` (stats rows, `sameStatsRow`): a complete set in order and reversed gives the set's rows (as a set by agent id, in order of first appearance), the last add `k_completed`, the others `k_merged`; one batch lost keeps the previous set's rows of that batch and prunes nothing; the next complete set prunes an agent that left; a duplicate index and a mismatched count give `k_ignored` with the table unchanged; a batch of an older set after a newer one started gives `k_ignored`; a newer set starting while an older one is incomplete starts collecting it and keeps the older rows until it completes; after `restart()` a batch of a lower set number is collected; an empty single batch completes and empties the table. With a `same_row` that calls two rows different although their agent ids match, both stay.
- `GameHost`: on a cadence tick every joiner receives `k_stats_batch` datagrams of one set, higher than the previous cadence's, whose decoded rows equal `scores()`; the record feed holds one `k_stats` equal to `encodeStats(scores())`; no `k_stats` goes over the link.
- Smoke (codec and assembler, 64 synthetic stats rows at the default datagram size, 10 consecutive sets, 5 % of batches dropped by a seeded draw, one set's batches delivered reversed): whenever a set completes the table equals that set's rows; otherwise every row is at most one set old.
- Must not be tested: typical header byte counts, the literal 39, 9, 126 or 135, how many typical rows fit a batch.

## Playtest steps

None. The test contract covers both codecs and the assembler; P-NET-29 (snapshot parts over a lossy link) and P-NET-07/08 (scoreboard rows across quits) keep exercising the paths as written; no step is superseded.

## Sequencing

1. Shared header, one commit: `messages.{hpp,cpp}` (part header layout and Doxygen with the extension rule, `k_snapshot_part_header_max_bytes`, `snapshotPartHeaderBytes`, `k_stats_batch` enum value and the `k_stats` comment, the issue link removed; dep `//src/unbound/sync:varint`), `snapshot_intake.hpp`, `game_host.cpp:1976` budget and the `game_host.hpp` delta-rule text, `case MessageType::k_stats_batch:` among the host's never-received types, the stress harness name, and the ported header tests.
2. New leaf `net/row_batches.{hpp,cpp}` and its BUILD target. Nothing uses it yet.
3. `GameHost` stats cadence on batches (`m_stats_set`, BUILD dep), the doc bullets.
4. `client_session.cpp` assembler, restart and recording, the live `k_stats` case removed (BUILD dep); delete the issue file.

Cannot run in parallel with parts a, b, d, `wire-snapshot-b` (same header, `game_host.cpp`'s snapshot send), `actions-in-inputs-a` to `-c` (header bit 2 in part c) or `wire-renumber`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source and was recomputed.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data listed.
- [x] Playtest steps: none, none superseded.
- [x] Issue 26-10-26-05 exists; no "with tests" in coder steps.
- [x] New edges allowed (`net -> sync`, `server -> net`, `session -> net`); no include cycle.
- [x] Blast radius counts measured with `bazel query` at `3f0aabf`.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
