# PLAN-net-13-snapshot-parts-codec: snapshot parts that each fit one datagram and decode alone

Status: ready
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md; the netcode review in `PLAN-runway.md`. Decisions by the developer:
- "nothing in the design may block 64 (no fragmentation of a snapshot)";
- session 11-04d: "delta, then parts";
- session 11-04f: a lost part leaves its agents as the client predicts them;
- session 11-04f: a snapshot without a usable base is a delta against empty records, cut into parts like every other.

Concept sources: guidance/unbound - netcode.csv rows "doctrine / filter-based approach (server): server receives incremental updates (often) + state-snapshots (not so often) …" and "movement: no instantanious movement (warping) possible …". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

At 64 clients every snapshot spans several datagrams. After net-12 a lean is 2,095 B (2.04 datagrams) and a full 4,597 B (4.34 datagrams). A joiner's first snapshot is a raw full of about 23 KB in 20 fragments. One lost fragment loses the whole tick, so a 20-fragment join full arrives whole only about 36 % of the time at 5 % loss (issue 26-10-26-03).

This plan builds the pieces for snapshot parts:
- the record delta cut into parts of at most one datagram, each decodable alone against the base (or against empty records);
- a `k_snapshot_part` message;
- a client-side intake that holds parts, decodes the newest usable tick from whatever parts arrived, and remembers and acks only complete ticks.

Nothing is sent as parts yet. Net-14 teaches `GameClient` to apply a partial tick; net-15 switches the host and the clients.

## Scope

- In:
  - `encodeRecordDeltaParts` and `joinRecordParts` (`sync/record_delta`);
  - `k_snapshot_part` (= 45) with `SnapshotPartHeader`, `encodeSnapshotPart`, `decodeSnapshotPartHeader`, `decodeSnapshotPartDelta` (`net/messages`);
  - `ReceivedSnapshot::complete` and `SnapshotBaselines::decodeParts` (`net/snapshot_baselines`);
  - `SnapshotIntake` (new `net/snapshot_intake`).
- Out:
  - the host sending parts, the session or stress client receiving them (net-15);
  - `GameClient` partial apply (net-14);
  - retiring `k_delta_snapshot` and the raw cadence snapshot (follow-up after net-15);
  - rounds out of snapshots;
  - splitting deployables, flags or rubber patches across parts.

## Current state

- `encodeRecordDelta` has three overloads (`src/unbound/sync/record_delta.hpp`):
  - `(base, target, coding = k_bytes)`;
  - `decodeRecordDelta(base, delta, coding)`;
  - `(base, target, coding, RecordDeltaMemo&)`, which reuses remembered entries.

  The grammar is `body(head) section*6 body(tail)`, sections in `RecordSection` order (agents, projectiles, explosions, deployables, flags, rubber patches), each a count varint and its entries. A delta of a target that holds only some records is already valid: `decodeRecordDelta(base, encodeRecordDelta(base, subset))` returns the subset, because entries match base records by key.
- `joinSnapshotRecords` (`src/unbound/sync/snapshot_records.hpp:38-41`) writes each section's count from its vector size. So the records of a partial target still join into world bytes that `deserializeWorldState` accepts, with fewer agents.
- `k_delta_snapshot` (`src/unbound/net/messages.hpp:332-336`) is the type byte, `i64 base_tick_ns`, `u64 actions_received`, then the delta. The `MessageType` values end at `k_match_summary = 44` (`messages.hpp:93`).
- Datagram sizes (`src/unbound/net/fragment.hpp:14-30`): `k_max_datagram_bytes = 1200`, `k_max_whole_payload_bytes = 1192`. A larger payload is fragmented into chunks of `k_fragment_chunk_bytes = 1185`, at most `k_max_fragments = 64`.
- `SnapshotBaselines` (`src/unbound/net/snapshot_baselines.hpp`):
  - `decode(datagram)` returns a `ReceivedSnapshot{world, sections, actions_received, owner}` for `k_snapshot` and `k_delta_snapshot`, or nullopt when a delta's base is not held;
  - `remember(snapshot)` keeps up to `k_capacity = 64` ticks of records;
  - the session (`app/session.cpp:2764-2793, 2952-2960`) and the stress client (`tests/stress/stress_client.cpp:387-410`) each own one, apply what decodes, then remember and ack it.
- Host side, unchanged here: `GameHost::sendSnapshotTo` (`game_host.cpp:1093-1145`) sends a joiner's first snapshot raw and later ones as `k_delta_snapshot`, through one `RecordDeltaMemo` per pass. An ack counts only for a sent tick and only forward (`:898-907`).
- Numbers:
  - net-12 probe, commit `64a1839`, `drop`, 15 s: at 64 clients lean 2,095 B, full 4,597 B; at 32 clients lean 1,056 B (6.9 % multi-datagram), full 2,347 B (97 %).
  - net-9 at 64 clients: raw full 23,390 B in 20 datagrams.
  - net-9 at 32 clients under `--loss 5`: 20 raw fulls of about 10.8 KB each, worst snapshot gap 201 ms against 55 ms lossless.
- Issues: 26-10-26-03 (large fulls under loss) closes with net-15, not here; 26-11-04-06 (stress harness under ping) is unaffected.

## Design

### Parts (`sync/record_delta`)

A snapshot tick's target records are cut into parts. Each part is the record delta (same grammar, same coding, through the memo) of a sub-target that holds:
- the target's head (every part);
- the tail (part 0 only);
- a run of entries.

Packing, in this order:
1. Part 0 takes every deployable, flag and rubber-patch entry (the "frame": what a lost part cannot fall back on).
2. Agent entries follow in target order: part 0 takes as many as fit, then each next part as many as fit.
3. Projectile entries, then explosion entries, continue the same way, filling the part the agents left off in before opening a new one.

An entry is added to the open part when the part's encoded size with it stays within `max_part_bytes`; otherwise a new part opens. A part's size is computed exactly: head body + six count varints + its entries + tail body for part 0. Every part after part 0 holds at least one entry. A part may exceed `max_part_bytes` only:
- as part 0, when the head, the frame entries and the tail alone exceed it (part 0 then holds no agent, projectile or explosion entry);
- or as a part holding a single entry that alone exceeds it.

Joining the decoded parts' sections in part order gives the target's sections exactly, because each section's entries are spread over consecutive parts in order.

Why the frame goes in part 0: a tick is used only when part 0 arrived (intake below), so the frame is never partial. That is what lets net-14 treat missing records simply: missing agents keep their prediction, and missing rounds count as a lean.

On a deployable-heavy map, part 0 of a delta against empty records (a join) may exceed one datagram and be fragmented. With a real base, static deployables cost their key plus 1 byte each. This exception is accepted and listed under follow-ups.

`joinRecordParts(parts)` is the inverse for decoded parts: the head and tail of the first part and the sections concatenated in part order. It is also used for a subset of the parts, which yields the records of only those parts.

### Part message (`net/messages`)

`k_snapshot_part = 45`. Layout, a fixed 28-byte header (little-endian):

| Field | Type |
|---|---|
| type byte | u8 |
| `tick_ns` | i64 |
| `has_base` | u8, 0 or 1 |
| `base_tick_ns` | i64, 0 when `has_base` is 0 |
| `actions_received` | u64 |
| `index` | u8 |
| `count` | u8 |

The part's delta follows the header. The tick is in the header so the client can group parts before it can decode them, for example while their base is not held. The host will pack deltas into `k_max_whole_payload_bytes − k_snapshot_part_header_bytes` = 1192 − 28 = 1164 bytes (net-15).

### Decode and intake (`net/snapshot_baselines`, new `net/snapshot_intake`)

`SnapshotBaselines::decodeParts(parts)` decodes any subset of one tick's parts that holds part 0:
- each delta against the named baseline (or `SnapshotRecords{}` without a base) with `k_fields`;
- `joinRecordParts` in index order;
- `deserializeWorldState` of the joined records;
- `complete` = all `count` parts present.

`remember` takes only complete snapshots, since a partial world must never become a delta base.

`SnapshotIntake` owns a `SnapshotBaselines` and holds parts of up to 8 ticks. Its use per receive batch (net-15 wires it):
1. `add` every `k_snapshot_part` datagram.
2. `takeNewest(last_applied_tick)` gives the newest tick with part 0 whose parts decode, partial or complete, to apply.
3. `rememberComplete()` remembers every tick whose parts are all in as a baseline, forgets its parts, and returns those ticks for the client to ack.

A tick applied partially and completed by a late part is still remembered and acked; it is not applied again. Holding 8 ticks covers 400 ms at the 20 Hz cadence, more than any late part is worth.

### Expected sizes

Estimates from net-12's byte figures; net-15 measures them.
- Per-part overhead: header 28 + head body about 8 + six count varints = about 42 B.
- 64 clients: a lean (2,095 B) becomes about 2 parts, a full (4,597 B) about 4 to 5, a join (about 23 KB against empty) about 21.
- 32 clients: a lean (1,056 B) becomes mostly 1 part.

Each part is at most 1192 B on the wire, so no snapshot datagram is fragmented, except the documented part 0 exception.

### Public API sketch

`src/unbound/sync/record_delta.hpp` (additions):

```cpp
/// \brief `target` as record-delta parts against `base`, each decodable alone, packed to at most
///   `max_part_bytes` bytes where possible; encoded through `memo` as the memo overload of
///   encodeRecordDelta does.
/// \detail Every part P[i] is `encodeRecordDelta(base, S[i], agent_coding, memo)` of a sub-target
///   S[i] whose head is `target.head`, whose tail is `target.tail` for i == 0 and empty otherwise,
///   and whose sections hold a run of target entries: S[0] holds every deployable, flag and rubber
///   patch entry of `target`; then agent entries in target order, then projectile entries, then
///   explosion entries are placed greedily: each goes into the open part when that part's encoded
///   size with it is at most `max_part_bytes`, else into a new part, which becomes the open one.
///   So `joinRecordParts` of the decoded parts in index order equals `target`, and for every i,
///   `decodeRecordDelta(base, P[i], agent_coding)` is S[i]. Every part with i >= 1 holds at least
///   one entry. `|P[i]| <= max_part_bytes` for every part, except P[0] when the head, the frame
///   entries (deployables, flags, rubber patches) and the tail alone exceed it (P[0] then holds no
///   agent, projectile or explosion entry), and a part holding exactly one entry that alone
///   exceeds it. Returns at least one part (P[0], possibly with no entries). Deterministic for a
///   given memo content (the bytes do not depend on it, as for the memo overload).
/// \pre as encodeRecordDelta(base, target, agent_coding); the result has at most 255 parts
///   (std::length_error otherwise).
[[nodiscard]] std::vector<std::vector<std::byte>> encodeRecordDeltaParts(
    SnapshotRecords const& base, SnapshotRecords const& target, AgentEntryCoding agent_coding,
    RecordDeltaMemo& memo, std::size_t max_part_bytes);

/// \brief The records of several decoded parts of one snapshot: head and tail of `parts[0]`, each
///   section the concatenation of that section of every part in the given order. Empty `parts`
///   gives SnapshotRecords{}. Pure.
[[nodiscard]] SnapshotRecords joinRecordParts(std::span<SnapshotRecords const> parts);
```

`src/unbound/net/messages.hpp` (additions):

```cpp
// in MessageType:
    k_snapshot_part = 45,  ///< server -> client: one part of a snapshot tick (record delta)

/// \brief The fixed header of a k_snapshot_part datagram (after its type byte).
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
    bool operator==(SnapshotPartHeader const&) const = default;
};

/// \brief Bytes of a k_snapshot_part datagram before its delta.
inline constexpr std::size_t k_snapshot_part_header_bytes = 28;

/// \brief A k_snapshot_part datagram: the type byte, `i64 tick_ns`, `u8 has_base` (0 or 1),
///   `i64 base_tick_ns` (0 when has_base is 0), `u64 actions_received`, `u8 index`, `u8 count`
///   (little-endian, k_snapshot_part_header_bytes in all), then `delta` verbatim.
/// \pre header.count >= 1 and header.index < header.count.
std::vector<std::byte> encodeSnapshotPart(SnapshotPartHeader const& header,
                                          std::vector<std::byte> const& delta);

/// \brief The header of a k_snapshot_part datagram.
/// \throws std::runtime_error when the datagram is not k_snapshot_part, is shorter than
///   k_snapshot_part_header_bytes, has has_base other than 0 or 1, count 0, or index >= count.
[[nodiscard]] SnapshotPartHeader decodeSnapshotPartHeader(std::vector<std::byte> const& datagram);

/// \brief The delta of a k_snapshot_part datagram: every byte after the header (possibly none).
/// \throws std::runtime_error as decodeSnapshotPartHeader.
[[nodiscard]] std::vector<std::byte> decodeSnapshotPartDelta(
    std::vector<std::byte> const& datagram);
```

`src/unbound/net/snapshot_baselines.hpp` (additions):

```cpp
// in ReceivedSnapshot:
    /// False when the snapshot was decoded from some but not all of its parts (decodeParts);
    /// such a world lacks the agents, projectiles and explosions of the missing parts.
    bool complete = true;

/// \brief Decodes some or all parts of one snapshot tick (k_snapshot_part datagrams, any order),
///   which must include part 0.
/// \detail All parts must agree on tick_ns, base_tick_ns, actions_received and count, and have
///   distinct indices. The base records are the baseline held for base_tick_ns, or
///   SnapshotRecords{} when the header has none. Each part's delta is decoded as
///   `decodeRecordDelta(base records, delta, AgentEntryCoding::k_fields)`; the results are joined
///   by `joinRecordParts` in index order; `world`, `sections` and `owner` are as `decode` gives
///   them for `deserializeWorldState(joinSnapshotRecords(joined))`; `actions_received` is the
///   headers'; `complete` is whether all `count` parts are given. Returns nullopt when
///   base_tick_ns names a tick with no baseline held. Remembers nothing.
/// \throws std::runtime_error when `parts` is empty, a datagram's header does not decode
///   (decodeSnapshotPartHeader), the headers disagree, an index repeats, part 0 is missing, a
///   delta does not decode, a decoded head's tick (readSnapshotHead) differs from tick_ns, or
///   the world bytes do not decode.
[[nodiscard]] std::optional<ReceivedSnapshot> decodeParts(
    std::span<std::vector<std::byte> const> parts) const;

// remember gains:
/// \pre snapshot.complete.
```

`src/unbound/net/snapshot_intake.hpp` (new; target `//src/unbound/net:snapshot_intake`, deps `:messages`, `:snapshot_baselines`):

```cpp
/// \brief The client's snapshot-part intake: holds the parts of recent ticks, gives the newest
///   usable tick to apply (whole or partial), and remembers complete ticks as delta baselines.
/// \detail Not thread-safe; one per client session.
class SnapshotIntake {
   public:
    /// \brief The most ticks whose parts are held at once.
    static constexpr std::size_t k_max_ticks = 8;

    /// \brief Holds one k_snapshot_part datagram.
    /// \detail A part whose (tick, index) is already held is ignored. A part of a tick not held
    ///   when k_max_ticks ticks are held drops the held tick with the lowest tick_ns, unless the
    ///   new part's tick is lower than all of them, in which case the new part is dropped.
    /// \throws std::runtime_error as decodeSnapshotPartHeader, or when the part's count,
    ///   base_tick_ns or actions_received differ from a held part of the same tick (the part is
    ///   not held).
    void add(std::vector<std::byte> datagram);

    /// \brief The newest held tick above `after_ns` that holds part 0 and whose held parts decode
    ///   (SnapshotBaselines::decodeParts with a value), decoded; nullopt when there is none.
    /// \detail Tries held ticks above `after_ns` from the newest down: a tick without part 0 or
    ///   whose base is not held is skipped and kept; a tick whose parts throw is forgotten and
    ///   skipped. The returned tick's parts stay held (rememberComplete still sees them).
    [[nodiscard]] std::optional<ReceivedSnapshot> takeNewest(std::int64_t after_ns);

    /// \brief Remembers every held tick whose `count` parts are all held as a baseline and forgets
    ///   its parts; returns the remembered ticks in ascending order (the ones to ack).
    /// \detail A complete tick whose parts do not decode, or whose base is not held, is forgotten
    ///   without being remembered or returned.
    std::vector<std::int64_t> rememberComplete();

    /// \brief The baselines remembered so far.
    [[nodiscard]] SnapshotBaselines const& baselines() const;

    /// \brief The ticks whose parts are held, ascending.
    [[nodiscard]] std::vector<std::int64_t> heldTicks() const;

    /// \brief Forgets every held part and every baseline.
    void clear();
};
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/sync/record_delta.hpp` | `//src/unbound/sync:record_delta` | 53 |
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 108 |
| `src/unbound/net/snapshot_baselines.hpp` | `//src/unbound/net:snapshot_baselines` | 38 |
| `src/unbound/net/snapshot_intake.hpp` | `//src/unbound/net:snapshot_intake` (new) | 0 |

Each shared header gets its own sequencing step.

Size:
- files: 9 (`record_delta.hpp/.cpp`, `messages.hpp/.cpp`, `snapshot_baselines.hpp/.cpp`, `snapshot_intake.hpp/.cpp`, `src/unbound/net/BUILD.bazel`);
- modules: 2 (sync, net), both edges existing (`net -> sync`);
- about 100 to 130 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Snapshot version, kernel hash, replay format | Unchanged: world bytes are unchanged, and parts are not recorded. |
| Wire | A new message type, not yet sent. |
| STATUS and MAP | The orchestrator notes the new type and `net/snapshot_intake`. |
| PLAYTEST | Nothing. |

## Acceptance criteria

1. `record_delta.hpp` declares `encodeRecordDeltaParts` and `joinRecordParts` with the sketch's Doxygen; the existing overloads and their bytes are unchanged.
2. `messages.hpp` adds `k_snapshot_part = 45`, `SnapshotPartHeader`, `k_snapshot_part_header_bytes = 28`, `encodeSnapshotPart`, `decodeSnapshotPartHeader` and `decodeSnapshotPartDelta` as sketched.
3. `snapshot_baselines.hpp` adds `ReceivedSnapshot::complete` (default true; `decode` sets it true), `decodeParts`, and `remember`'s `\pre`.
4. `src/unbound/net/snapshot_intake.hpp/.cpp` and its BUILD target exist as sketched.
5. No production caller outside `src/unbound/sync` and `src/unbound/net` changes. The host still sends `k_snapshot` and `k_delta_snapshot`.
6. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

**`encodeRecordDeltaParts` / `joinRecordParts`**
- Inputs:
  - per-viewer, expiry-tick records of a stepped world (`makeFlatMap`, `makeAgent`, `egoInput`/`botInput`, as the net-10 smoke), with 4, 16 and 64 agents;
  - lean and full kinds;
  - base: an earlier tick (5 ticks before), the same tick, and `SnapshotRecords{}`;
  - both codings, `max_part_bytes` = 1164 and a small value (300).
- Relations:
  - decoding every part with `decodeRecordDelta(base, P[i], coding)` and joining in index order gives the target;
  - each decoded part's head is the target head;
  - only part 0 has the tail;
  - part 0 holds every deployable, flag and rubber entry;
  - every part with i ≥ 1 holds at least one entry;
  - every part is at most `max_part_bytes`, except the two documented cases;
  - entries of each section appear in target order across ascending parts;
  - the parts are the same bytes with a fresh memo and with a memo filled by other calls;
  - joining a subset of decoded parts gives exactly those parts' entries.
- Boundaries:
  - a target with no agents, projectiles or explosions gives exactly one part;
  - a `max_part_bytes` below the head and frame size gives a part 0 with no agent entry and one part per agent entry that alone exceeds it;
  - with the 300-byte limit, a target whose entries fill a part exactly opens no empty part.
- Must not be tested: exact part counts for sim worlds, exact sizes beyond the stated bounds.

**Part message**
- Encode then decode the header round-trips for has_base true and false, index 0 and count − 1, count 1 and 255, and `actions_received` `k_every_action_received`.
- The delta round-trips, including an empty delta. The encoded size is `k_snapshot_part_header_bytes` + delta size.
- Rejects:
  - another type byte;
  - 27 bytes;
  - has_base 2;
  - count 0;
  - index equal to count.

**`SnapshotBaselines::decodeParts`**
- All parts of a target against a remembered baseline decode to the encoder's world, sections and owner, with complete true. The same holds against empty records with no base.
- Leaving out any part i ≥ 1 gives complete false and a world holding exactly the agents of the remaining parts and part 0's frame.
- The parts in shuffled order decode the same.
- Results:
  - nullopt when the base tick is not held;
  - throws for an empty span;
  - throws for a missing part 0;
  - throws for two parts with different counts, ticks or `actions_received`;
  - throws for a repeated index;
  - throws when a part's header tick differs from its decoded head's tick.
- `remember` of a complete result makes a later delta against that tick decode.

**`SnapshotIntake`**
- Parts of tick T added in any order:
  - `takeNewest(T − 1)` returns T, partial before the last part and complete after it;
  - `takeNewest(T)` returns nullopt;
  - `rememberComplete()` returns `{T}` once all parts are in (and `{}` before), after which `heldTicks()` lacks T and `baselines().size()` grew by 1.
- Without part 0, `takeNewest` returns nullopt and keeps the tick.
- A tick whose base is not held is skipped by `takeNewest` (an older usable tick is returned instead), and `rememberComplete` forgets it once complete.
- A duplicate part changes nothing.
- A part disagreeing on count throws and is not held.
- Eviction: after holding `k_max_ticks` ticks, a part of a newer tick evicts the lowest, and a part of a tick lower than all held is dropped.
- `clear()` empties `heldTicks()` and the baselines.

**Smoke.** On stepped records at ticks 10, 15 and 20 (four agents, per viewer):
1. The tick-10 snapshot travels as parts against empty records with `max_part_bytes` 300, through `encodeSnapshotPart`, `SnapshotIntake::add` and `takeNewest`. Expect a complete world equal to `viewedBy(world at 10, owner)`.
2. `rememberComplete()` returns `{10}`.
3. Tick 15 travels as parts against base 10 with the last part withheld. `takeNewest(10)` returns a partial world, and `rememberComplete()` returns `{}`.
4. The withheld part is then added. `rememberComplete()` returns `{15}`.
5. Tick 20 against base 15 decodes complete.

**Must not be tested:** `k_max_ticks`'s value as a literal (use the constant), internal storage.

## Playtest steps

None: nothing is sent as parts until net-15.

## Sequencing

1. **`record_delta`:** `encodeRecordDeltaParts` and `joinRecordParts`. Build, `bazel test //src/unbound/sync/...`, commit.
2. **`messages`:** `k_snapshot_part`, `SnapshotPartHeader`, the constant, encode and decode. Every `switch` over `MessageType` that lists every value (for example `game_host.cpp:1001-1012`, the stress harness's type-name table `tests/stress/stress_harness.cpp:84-90`) gets the new value in its "ignored" group; the stress harness names it "snapshot_part". Run `tools/run_tests.sh`, commit.
3. **`snapshot_baselines`:** `complete`, `decodeParts`, `remember`'s `\pre`. Commit.
4. **`snapshot_intake`:** the new target and files. Run the merge gates, commit.

Step 2 may touch `game_host.cpp` and `stress_harness.cpp` only to list the new enum value where a switch must be exhaustive. That is the only edit outside `sync`/`net`.

Runs in parallel with net-14 (disjoint files: net-14 is `client/game_client` only). Net-15 needs both.

## Open questions

None.

## Out of scope / follow-ups

- net-14: `GameClient::applySnapshot` for partial ticks (agents of missing parts keep their prediction; missing rounds as a lean).
- net-15: the host sends parts (a first snapshot and an unheld base against empty records, no raw cadence snapshot), and the session and stress client use `SnapshotIntake`. Probe at 32 and 64, lossless and at `--loss 5`. Closes 26-10-26-03.
- After net-15, a low-pair cleanup: retire `k_delta_snapshot` (9) and `SnapshotBaselines::decode`'s cadence use. `k_snapshot` stays for the local in-process path (`session.cpp:1800, 1868`).
- Deployables spilling over part 0 on deployable-heavy maps, if a probe ever shows a fragmented part 0.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; real preconditions are `\pre`.
- [x] Every number has a source (net-12 probe `64a1839`, net-9 probe files, `fragment.hpp`); header bytes and part counts recomputed.
- [x] "Current state" cited from code read for this plan.
- [ ] Part counts are estimates from measured snapshot sizes; net-15 measures them. Correctness does not depend on them.
- [x] No playtest IDs; issues named exist; no "with tests" in coder steps.
- [x] No new dependency edge kind (`net -> sync` exists; the new net target depends on two net targets).
- [x] Blast radius filled in; each shared header in its own step; 9 files, 2 modules.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
