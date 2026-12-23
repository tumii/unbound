# PLAN-net-encode-groups: encode shared snapshot entries once per base, not once per joiner

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; piece NR-1 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, finding C1 of `docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout)
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On a snapshot tick the host spends most of its encoding time finding out, joiner by joiner, that it already encoded an entry for somebody else.
After this plan it encodes each shared entry once per delta base, and per joiner only the joiner's own agent.
Not one byte on the wire changes.
This is the first step towards a 32-player snapshot tick that fits a Raspberry Pi 5.

## Scope

- In:
  - shared entries are encoded once per group and reused by every joiner of the group;
  - a joiner's own agent entry replaces the shared one, and the parts are cut from the sizes that joiner really gets;
  - the host assembles viewer records without swapping or copying record sets;
  - the memo and the old part encoder leave production; the old part encoder stays as test-only code, the test oracle.
- Out:
  - any wire change, version change or change of which snapshot is full or lean;
  - a faster encoding of one entry (C2, piece NR-6);
  - fewer rounds per viewer (NR-5), spreading joiners over ticks (NR-9);
  - splitting the frame entries of part 0 (ISSUE 26-12-11-85): part 0 keeps its rule;
  - the delay ring, which keeps `encodeRecordDelta`.

## Current state

Read at `28b78dca0`.
`src/unbound/sync/record_delta.cpp` is identical to the report's `d9eb06fec`.
`feature/physics-exact` changes none of the files this plan edits except by adding a test target to `src/unbound/server/BUILD.bazel`; it raises `k_snapshot_format_version`, which no code or test here may name as a number.

**The tick.** `GameHost::tick` (`src/unbound/server/game_host.cpp:2923-2963`), on a cadence tick with a joiner:
- pushes one `CachedSnapshot{tick_ns, full, lean, owners}` into `m_snapshot_ring` (at most 64): `full` is `snapshotRecords(state, k_full | k_network_sections)`, `lean` is `narrowedRecords` of it, `owners` holds one `ownerAgentRecord` per joiner whose agent is in the world;
- creates one `RecordDeltaMemo` and calls `sendSnapshotTo(joiner, memo)` for every joiner that is not delayed and whose event send did not throw. A throw clears the memo and goes to `countSendFailure`.

**One joiner.** `GameHost::sendSnapshotTo` (`:2483-2622`):
- the base is the ring entry of `joiner.last_acked_ns`, with the kind (full or lean) and the viewer recorded in `joiner.sent` for that tick; without one, empty records;
- a full snapshot on a base sent lean takes its projectile and explosion base from the newest acked full still in the ring (the rounds base);
- `OwnerRecordSwap` swaps the viewer's owner record into the shared set for the encode, on the target and on the base; `RoundSectionsSwap` swaps the rounds sections in; `viewerRecords` copies a whole set when base and target are the same ring entry;
- `encodeRecordDeltaParts(base, target, k_fields, memo, k_max_whole_payload_bytes - snapshotPartHeaderBytes(header))` gives the parts. The header size differs per joiner (`actions_received`, uplink slack), so the limit does too;
- over 255 parts it throws `std::length_error`; a full one is then sent lean, a lean one is skipped.

**The encoder.** `src/unbound/sync/record_delta.{hpp,cpp}`:
- `RecordDeltaMemo::encodeEntries` builds, for every joiner, one hash map per section, hashes every key, compares the whole base and target record and copies the encoded bytes;
- an agent entry depends on the two heads only through their ticks and `agentLayoutSections` of their sections (`k_loadouts`, `k_per_viewer`); no other section depends on a head;
- `encodeRecordDeltaParts` puts deployables, flags and rubber patches into part 0, then fills parts greedily with agents, projectiles and explosions in that order.

**Users.** In production only `GameHost` uses the memo and `encodeRecordDeltaParts`.
`server/delay_ring.cpp` and `tests/stress/traffic_tally.cpp` use `encodeRecordDelta` without a memo.
`encodeRecordDeltaParts` is also used by three tests: `sync/record_delta_parts_test.cc`, `net/snapshot_intake_test.cc`, `net/snapshot_baselines_test.cc`.
The described behaviour is the "Snapshots" bullet of `docs/status/network.md`.

**Measured** (report runs `me_32.txt`, `me_64.txt` in `/ai/unbound/probes/netcode-review-1/`, base `d9eb06fec`, 230 snapshot ticks each):

| | 32 clients | 64 clients |
|---|---|---|
| Entry lookups per snapshot tick | 1139 | 4580 |
| Entries really encoded per snapshot tick | 98 | 280 |
| Different base ticks per snapshot tick | 1.57 | 2.83 |
| Share of the entry encoding cycles that is not encoding | 54 % | 69 % |

**Where the report is not followed.** It suggests one group per (base tick, base kind, rounds base, target kind).
Grouping whole snapshots like that would encode every agent entry again for each kind, up to four times per base tick, because full and lean joiners share a base tick.
The memo already shares those entries across kinds today.
So this plan groups per section block, not per snapshot.

## Design

### Modules

Both new libraries are in `src/unbound/sync`; no new package edge.

| Target | Files | Content | Deps |
|---|---|---|---|
| `:delta_parts` (new) | `delta_parts.{hpp,cpp}` | encoded entries as data, and the part cutter | `:snapshot_records`, `:varint` |
| `:snapshot_groups` (new) | `snapshot_groups.{hpp,cpp}` | `SharedSnapshot`, the groups, one joiner's parts | `:delta_parts`, `:record_delta`, `:serialization`, `:snapshot_records`, `//unbound/state:world` |
| `:record_delta` (changed) | `record_delta.{hpp,cpp}` | gains the one-entry functions, loses memo and parts | unchanged |
| `:record_delta_oracle` (new, `testonly = True`) | `record_delta_oracle.{hpp,cpp}` | the old part encoder and the viewer records it takes | `:delta_parts` (only for `k_max_delta_parts`), `:record_delta`, `:snapshot_groups`, `:snapshot_records`, `:varint` |

All three new targets have public visibility like the rest of `sync`; tests of `sync`, `net` and `server` use the oracle.
`:record_delta_oracle` lives in `sync`, not in `src/unbound/testing`, because `testing -> sync` is not an allowed edge.
`//src/unbound/server:game_host` gains `//src/unbound/sync:snapshot_groups`; drop the sync deps `scripts/unused_deps.py --check` then reports.
`game_host.hpp` includes `snapshot_groups.hpp` in place of `record_delta.hpp`.

### The group key

Three blocks, each with its own key. "Base entry" is the ring entry of the joiner's base tick, or none.

| Block | Encoded against | Key | In |
|---|---|---|---|
| Agents in public form, deployables, flags, rubber patches | the base entry's records | the base entry, or none | every snapshot |
| Projectiles, explosions | the rounds source's records | the rounds source: the rounds base if there is one, else the base entry if it was sent full, else none | full snapshots only |
| Head body, tail body | the base head of the base's kind | not cached, encoded per joiner (one small record) | every snapshot |

Why nothing else belongs in the key:
- **Base kind.** `lean` is `full` without projectiles and explosions and with another sections byte in the head. That byte's layout bits are equal in both (neither has `k_loadouts`, both have `k_per_viewer`). So base kind changes only the head body and which rounds source applies.
- **Target kind.** It changes only the head body and whether the rounds block is present, for the same reason.
- **Target tick.** One `SnapshotGroups` serves one target, for one pass.
- **Map generation.** It stands in the part header, not in the delta, and `changeMap` clears the ring.
- **Header size.** It changes where parts are cut, so it is an argument of the cut, never a key.
- **Viewer.** It changes at most two entries, which are replaced (below).

Key by the ring entry's address. The ring is not changed during a pass.
A linear search over the few groups is enough; do not hash.

### The viewer's own entry

The records a viewer is sent are the public ones, with the agent record of key `viewer` replaced by its owner record.
If there is no owner record for it (no agent, or not in the world that tick), all agents are public.
Target and base each have their own viewer, because a joiner's agent can appear, or change, between the two.

So for one joiner, collect the keys whose entry can differ from the shared one:
- the target viewer, if the target holds its owner record;
- the base viewer, if the base entry holds its owner record and its key is not collected already. (It can be the viewer itself, when only the base holds the owner record.)

For each key that is in the target's agent section, encode one entry with `appendRecordEntry`:
- target record: the owner record if the key is the target viewer, else the public one;
- base record: the owner record if the key is the base viewer and the base entry holds one, else the base entry's first public record with that key, else none.

`heads` is read from the two `full.head`s, for shared and replaced entries alike. Lean and full heads differ only in bits that no agent entry reads, so this gives today's bytes for every kind.

That entry replaces the shared entry at the same index. Hand two replacements to the cutter in ascending index order, not in the order collected. So a joiner costs one entry normally and two when its viewer changed.
Do not cache these: another joiner cannot use them.

### Special cases

- **Agent gone:** in the base, not in the target. It writes nothing, in the shared block and as a replacement. The section count and keys come from the target, so the client drops it.
- **Agent new:** not in the base. It is written as a byte body against nothing. The same holds for every entry when there is no base entry.
- **Base entry equals target entry** (same `SharedSnapshot`): works without a special case, since nothing is swapped. The heads have equal ticks, so no position is extrapolated.
- **No rounds source:** projectiles and explosions are written against nothing.

### Cutting the parts

The rule is today's, applied to the sizes this joiner gets:
- part 0 holds every deployable, flag and rubber patch entry;
- then agent, projectile and explosion entries in target order; each goes into the open part if that part's full size with it is at most the limit, else it opens a new part;
- the size of a part is head body + one varint count per section + its entries + tail body.

A replaced entry of another size can therefore move every later cut for that joiner. That is correct and is what happens today.
Never cache cuts per group.

The cutter works on ranges. Because entries are placed in order, a part holds one contiguous index range per section.
Compute the ranges first from the sizes, then write each part, copying runs of shared entries in one go and the replacements between them. Reserve each part's exact size.

Over 255 parts the result is `nullopt` instead of an exception. Drop the `try`/`catch` for `std::length_error` in `sendSnapshotTo`.

### GameHost

- `CachedSnapshot` goes; `m_snapshot_ring` becomes `std::deque<SharedSnapshot>`. The ring no longer stores the lean set, only its head.
- `tick()` pushes `makeSharedSnapshot(state, viewers)`, `viewers` being the agent id of every joiner that has one (delayed joiners included, as today). It then creates one `SnapshotGroups groups{m_snapshot_ring.back()}` for the pass in place of the memo.
- `sendSnapshotTo(Joiner&, SnapshotGroups&)` finds the base entry and the rounds base exactly as today, builds a `SnapshotDeltaBase`, and calls `groups.parts(...)`. The fallback calls it again with `full = false`.
- Each call's limit is `k_max_whole_payload_bytes - snapshotPartHeaderBytes(header)` for the header that call's parts are sent with. So the lean fallback is cut for a header that names no rounds base, as today.
- `SnapshotDeltaBase` has a reference member, so a `std::optional` of it cannot be assigned. Fill it with `emplace`.
- `viewerRecords`, `OwnerRecordSwap`, `RoundSectionsSwap`, the `base_copy` path and `k_network_sections` leave `game_host.cpp`.
- After a joiner's exception nothing needs clearing: `SnapshotGroups` adds a block only once it is complete (see its `\detail`). Drop `memo.clear()`.
- Update the Doxygen that names `encodeRecordDeltaParts` and the memo: "Delta rule" at `k_full_snapshot_period`, `sendSnapshotTo`, the ring comment.

Only the sim thread touches any of this; no thread or ownership changes.

### How later pieces build on this

They must not need to undo it, so keep these three properties:
- **NR-5 (rounds per viewer):** `SectionEntries` takes any `EncodedSection`. A viewer's own projectile section is one that belongs to that joiner; the cutter does not change. If the full/lean split goes, `lean_head` and the rounds block go with it.
- **NR-6 (range coder):** everything outside `appendRecordEntry` treats an entry as opaque whole bytes. An entry must therefore depend only on its own base and target record and the two heads, never on its neighbours.
- **NR-9 (a fifth of the joiners per tick):** `SnapshotGroups` lives for one pass, encodes a block only when a joiner asks for it, and keeps nothing between ticks. A pass over few joiners costs only what they use.

### Numbers

No new constant. 255 (the header's one-byte part count) becomes `k_max_delta_parts` in `delta_parts.hpp`.

### Public API sketch

`src/unbound/sync/record_delta.hpp`: remove `RecordDeltaMemo`, the memo overload of `encodeRecordDelta` and `encodeRecordDeltaParts`. Keep the rest. Add:

```cpp
/// \brief The heads of a base and a target, read through readSnapshotHead.
struct RecordHeads {
    SnapshotHead base;
    SnapshotHead target;
};

/// \brief Both heads, or nullopt when either does not read (readSnapshotHead). Pure.
[[nodiscard]] std::optional<RecordHeads> readRecordHeads(std::span<std::byte const> base_head,
                                                         std::span<std::byte const> target_head);

/// \brief Appends `body(target)` against `base` as encodeRecordDelta writes a head or a tail:
///   one byte 0 when they are equal, else varint(L + 1) and the tokens.
/// \pre `target` is at most k_max_record_bytes long.
void appendRecordBody(std::vector<std::byte>& out, std::span<std::byte const> base,
                      std::span<std::byte const> target);

/// \brief Appends one section entry: varint(target.key), then the body encodeRecordDelta writes
///   for `target` in `section` when `base` is the base record with that key.
/// \detail `base` null: the base has no record with that key. `heads` matters only for
///   RecordSection::k_agents under k_fields; empty then means that a head did not read, so the
///   entry is marker 0 or a byte body. The bytes depend on the arguments alone, and an entry is
///   a whole number of bytes, so entries may be stored, shared and joined freely:
///   encodeRecordDelta(b, t, c) is body(head), then per section its count and these entries in
///   order, then body(tail). `base->key` is not read.
/// \pre `target.bytes` is at most k_max_record_bytes long.
void appendRecordEntry(std::vector<std::byte>& out, RecordSection section,
                       SnapshotRecord const* base, SnapshotRecord const& target,
                       AgentEntryCoding agent_coding, std::optional<RecordHeads> const& heads);
```

`src/unbound/sync/delta_parts.hpp`:

```cpp
/// \brief The most parts one snapshot may have: the part header counts them in one byte.
inline constexpr std::size_t k_max_delta_parts = 255;

/// \brief The encoded entries of one section, back to back in target order.
struct EncodedSection {
    std::vector<std::byte> bytes;
    /// The offset in `bytes` after each entry: ascending, the last equal to bytes.size().
    std::vector<std::size_t> ends;
};

/// \brief The bytes of entry `index`.
/// \pre index < section.ends.size().
[[nodiscard]] std::span<std::byte const> entryBytes(EncodedSection const& section,
                                                    std::size_t index);

/// \brief The bytes one viewer gets in place of the shared entry `index`.
struct EntryReplacement {
    std::size_t index = 0;
    std::vector<std::byte> bytes;
};

/// \brief One section as one viewer gets it: the shared entries, some of them replaced.
struct SectionEntries {
    /// Null: the section has no entries.
    EncodedSection const* shared = nullptr;
    /// Ascending, distinct indices below shared->ends.size().
    std::vector<EntryReplacement> replacements;
};

/// \brief Cuts one viewer's encoded sections into parts of at most `max_part_bytes` bytes where
///   possible; nullopt when that takes more than k_max_delta_parts parts.
/// \detail A part is `head_body`, then for each section in RecordSection order varint(count) and
///   its entries, then `tail_body`. Part 0 holds every deployable, flag and rubber patch entry.
///   Then agent, projectile and explosion entries, in that order and in index order, go into the
///   open part when its size with the entry is at most `max_part_bytes`, else into a new part,
///   which becomes the open one. Sizes are those of the replaced bytes where an entry is
///   replaced. So the entries of all parts, in part order, are the viewer's entries in order; every
///   part but part 0 holds at least one entry; a part exceeds the limit only when it holds a
///   single entry, or when it is part 0 and head, frame entries, counts and tail alone exceed the
///   limit (it then holds no agent, projectile or explosion entry). There is always a part 0,
///   possibly without entries. Pure.
/// \pre every `shared` pointer that is set stays valid during the call; `replacements` as
///   documented there, and empty where `shared` is null.
[[nodiscard]] std::optional<std::vector<std::vector<std::byte>>> packDeltaParts(
    std::span<std::byte const> head_body,
    std::array<SectionEntries, k_record_section_count> const& sections,
    std::span<std::byte const> tail_body, std::size_t max_part_bytes);
```

`src/unbound/sync/snapshot_groups.hpp`:

```cpp
/// \brief The sections bits every network snapshot carries on top of its full or lean kind.
inline constexpr SnapshotSections k_network_sections =
    SnapshotSections::k_per_viewer | SnapshotSections::k_expiry_ticks;

/// \brief One cadence snapshot's records, shared by every viewer.
/// \detail The full records of viewer V are `full` with the agent record of key V replaced by the
///   record of key V in `owners`; unchanged when V is empty or `owners` has no such record. V's
///   lean records are the same without projectiles and explosions and with `lean_head` as head.
struct SharedSnapshot {
    std::int64_t tick_ns = 0;
    /// Every agent in public form; the tail is empty.
    SnapshotRecords full;
    std::vector<std::byte> lean_head;
    /// Owner-form agent records; every key is the key of an agent record in `full`.
    std::vector<SnapshotRecord> owners;
};

/// \brief The shared records of `state`, with the owner record of every id in `viewers` that is
///   an agent of `state`.
/// \detail `full` is snapshotRecords(state, k_full | k_network_sections); `lean_head` is the head
///   of snapshotRecords(state, k_deployables | k_network_sections); an owner record is
///   ownerAgentRecord(state, k_full | k_network_sections, id). Ids that are not in the world are
///   left out. Pure.
/// \pre agent ids in `state.agents` are unique, and so are the ids in `viewers`.
[[nodiscard]] SharedSnapshot makeSharedSnapshot(WorldState const& state,
                                                std::span<std::uint64_t const> viewers);

/// \brief The snapshot a viewer acked, as it was sent.
struct SnapshotDeltaBase {
    SharedSnapshot const& snapshot;
    /// Whether it was sent full.
    bool full = false;
    /// The viewer it was sent to then.
    std::optional<std::uint64_t> viewer;
    /// When set, a full target's projectiles and explosions are encoded against those of
    /// `rounds->full` instead of the base's own. A lean target ignores it.
    SharedSnapshot const* rounds = nullptr;
};

/// \brief Encodes one snapshot for many viewers; what viewers share is encoded once. Not
///   thread-safe.
class SnapshotGroups {
   public:
    /// \brief Encodes nothing yet.
    /// \pre `target` and every snapshot passed to parts() outlive this object unchanged and
    ///   unmoved.
    explicit SnapshotGroups(SharedSnapshot const& target);

    /// \brief The delta parts of the target for `viewer`, each decodable alone against the base;
    ///   nullopt when they would be more than k_max_delta_parts.
    /// \detail Let T be the viewer's full or lean records of the target (SharedSnapshot) and B the
    ///   base viewer's records of the base in the kind it was sent, with the projectile and
    ///   explosion sections of `base->rounds->full` when rounds is set and `full` is true;
    ///   SnapshotRecords{} without a base. Then the parts, decoded with
    ///   `decodeRecordDelta(B, part, AgentEntryCoding::k_fields)` and joined by joinRecordParts,
    ///   are T; and part i is `encodeRecordDelta(B, S[i], k_fields)`, S[i] holding T's head and the
    ///   entries packDeltaParts puts into part i. The bytes do not depend on earlier calls.
    ///   Strong guarantee: after an exception, later calls give the same bytes as without it.
    [[nodiscard]] std::optional<std::vector<std::vector<std::byte>>> parts(
        bool full, std::optional<std::uint64_t> viewer,
        std::optional<SnapshotDeltaBase> const& base, std::size_t max_part_bytes);

    /// \brief How many section entries were encoded since construction.
    /// \detail Per call of parts(), the sum of:
    ///   - the target's agents, deployables, flags and rubber patches, on the first call with this
    ///     base snapshot (no base counts as one more base snapshot);
    ///   - for a full target, its projectiles and explosions, on the first call with this rounds
    ///     source (`rounds` when set, else the base snapshot when it was sent full, else none);
    ///   - 1 for `viewer` when the target has its owner record;
    ///   - 1 for the base viewer when the base has its owner record, it is an agent of the target
    ///     and the line above did not count it already.
    ///   A base's kind, a target's kind and the part limit never cause an entry to be encoded
    ///   again.
    [[nodiscard]] std::size_t entriesEncoded() const;
};
```

`src/unbound/sync/record_delta_oracle.hpp` (test-only):

```cpp
/// \brief The records `viewer` is sent of `snapshot` (SharedSnapshot's \detail), as a plain copy.
[[nodiscard]] SnapshotRecords viewerRecords(SharedSnapshot const& snapshot, bool full,
                                            std::optional<std::uint64_t> viewer);

/// \brief `target` as delta parts against `base`, encoded for one viewer alone: the reference for
///   SnapshotGroups::parts. Slow and simple.
/// \detail Every part P[i] is `encodeRecordDelta(base, S[i], agent_coding)`; S[i] has the target's
///   head, the target's tail for i == 0 and an empty one otherwise, and the entries the rule of
///   packDeltaParts puts into part i. Returns at least one part.
/// \throws std::length_error when there would be more than k_max_delta_parts parts.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeRecordDeltaParts(
    SnapshotRecords const& base, SnapshotRecords const& target, AgentEntryCoding agent_coding,
    std::size_t max_part_bytes);
```

The oracle's body is today's `encodeRecordDeltaParts`, moved, not rewritten: its `Part` struct, `size_with`, `add` and the write-out loop stay as they are, and `varintSize` moves with it.
Only the entry list changes: it comes from one `appendRecordEntry` per target record instead of the memo.
It must not call `packDeltaParts` or `SnapshotGroups::parts`; it is worth nothing as an oracle if it shares the cutter.

### Blast radius

`bazel query` was not allowed while this plan was written, so transitive counts are missing. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for both rows before the first build and puts the numbers into the first commit message. They do not change the plan.

| Header | Target | Direct dependents (from the BUILD files) |
|---|---|---|
| `sync/record_delta.hpp` | `//src/unbound/sync:record_delta` | 17: server 3, sync 3, net 6, session 2, app 1, tests/stress 2; through `net:snapshot_baselines` also the client session, the app and the stress harness |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 69 references in the BUILD files of server, app, net, session, tools/scene_replay and tests/stress |

`record_delta.hpp` is edited in two steps only: step 1 adds, step 5 removes. `game_host.hpp` is edited in one step (4). The other steps rebuild `sync` only.

Size: 10 production files (6 sources in `sync`, `game_host.{hpp,cpp}`, and one BUILD file each in `sync` and `server`), 2 oracle files, 4 test files and `net/BUILD.bazel` for a mechanical signature change. Two production modules, about 90 coder turns. That is a few files over the usual dozen; the extra ones are the mechanical test edits, and splitting would leave the old and the new encoder side by side in production.

### Derived data

None. The snapshot version, the game version, the kernel hash, replays, tables and maps do not change, because no byte that is sent, stored or simulated changes.
The CPU perf gate (`tools/bench`) does not run `GameHost`, so no baseline moves.

## Decisions taken for this plan

The developer delegated these; each is binding for the coder.

1. **Groups are per section block, not per snapshot kind.** Reason: see "Where the report is not followed".
2. **The oracle is the old cutter as test-only code; the memo is deleted.** The memo never changed a byte, so it adds nothing as an oracle.
3. **The oracle shares `appendRecordEntry` with production.** The entry format is pinned separately by `record_delta_test`: written-out bytes for `k_bytes`; for `k_fields` exact entry sizes, from a residual the test computes itself, and the round trip through the decoder. This plan changes grouping, replacing and cutting, and those the oracle does not share.
4. **The ring stops storing the lean set.** It was a copy of the full set's records; only its head differs.
5. **A single-joiner group encodes one entry more than today:** the shared public entry of that joiner's own agent, which nobody uses. Encoding entries one by one on demand would avoid it, but costs more code than one entry is worth.
6. **`nullopt` instead of `std::length_error` for over 255 parts.** It is an expected outcome with a defined fallback, not an error.

## Acceptance criteria

1. For every joiner and every snapshot tick, the `k_snapshot_part` datagrams are byte for byte those the old encoder gives, in the same order and number. Held by the host-level oracle test (Test contract, 4).
2. `snapshotsSentLeanForSize()` and `snapshotsSkippedForSize()` behave as before: the existing `SnapshotSizeFallbackTest` cases pass without edits.
3. `entriesEncoded()` follows its documented sum. So 64 joiners who are all agents, on 3 base snapshots, lean, encode 3 x 64 + 64 = 256 agent entries.
4. No production target contains `RecordDeltaMemo`, `encodeRecordDeltaParts`, `OwnerRecordSwap`, `RoundSectionsSwap` or a copy of a whole `SnapshotRecords` per joiner. `grep -rn "RecordDeltaMemo\|OwnerRecordSwap\|RoundSectionsSwap" src tests` finds nothing.
5. `:record_delta_oracle` is `testonly = True`, and `record_delta_oracle.cpp` calls neither `packDeltaParts` nor `SnapshotGroups::parts`.
6. `packDeltaParts` and `SnapshotGroups` treat an entry as opaque bytes: neither names `AgentEntryCoding::k_fields` markers, tokens or layouts. (`SnapshotGroups` passes the coding on to `appendRecordEntry`.)
7. `k_snapshot_format_version`, `messages.hpp` and the replay format are not in the diff.
8. The commit message of step 4 holds the numbers of the measurement in step 3.
9. Every existing test of `sync`, `net` and `server` passes. Test edits by the coder are limited to those named in step 5.

## Test contract

Do not test: private members, group container behaviour, timings, exact encoded sizes, `k_snapshot_format_version`, tuning values.

**1. `appendRecordEntry`, `appendRecordBody`, `readRecordHeads`** (`record_delta_test`)
- The relation in the Doxygen: head body, counts, entries and tail body put together by hand equal `encodeRecordDelta(b, t, c)`, for both codings. Classes: record equal to its base, changed, absent from the base, empty record, a key taking 1, 2 and 10 varint bytes; heads that read and heads that do not.
- `appendRecordBody` with equal input (both empty included) appends exactly one byte 0.
- `readRecordHeads` is empty when either head is 13 bytes long, and set when both have 14 or more valid bytes.

**2. `packDeltaParts`** (new `delta_parts_test`), with hand-made entries
- No entries at all: one part.
- Entries that fill a part exactly to the limit stay in it; with the limit one byte lower the last one opens a new part.
- The 128th entry of a section makes its count two bytes: at the limit where the part fits only with a one-byte count, that entry opens a new part.
- A replacement longer, shorter and empty compared with the shared entry; at the first, a middle and the last index; in two sections at once. Each result equals the result for an `EncodedSection` that holds the replaced bytes directly.
- A replacement whose size alone moves the cut of later entries.
- Frame entries over the limit: part 0 holds them and nothing else that can move.
- An entry that alone exceeds the limit stands alone in its part.
- Limit 1 and an empty frame give one part more than there are movable entries: 254 entries give 255 parts, 255 entries give `nullopt`.
- Undefined, not to be tested: indices out of order or out of range, replacements on a null section.

**3. `makeSharedSnapshot`, `SnapshotGroups`** (new `snapshot_groups_test`), against the oracle
- `makeSharedSnapshot`: `viewerRecords(shared, full, V)` equals `snapshotRecords(state, sections, nullptr, V)`, `sections` being `k_full` or `k_deployables` with `k_network_sections`. Classes for V: none, an agent that was in `viewers`, an id that is not in the world. A listed viewer that is not in the world adds no owner record.
- `parts(...)` equals `encodeRecordDeltaParts(B, T, k_fields, limit)`, B and T built with `viewerRecords`. Use worlds stepped by the sim, with rounds, explosions, a deployable, a flag and a rubber patch. Cover the combinations of:
  - target full, lean;
  - viewer none, an agent;
  - base none, sent lean, sent full;
  - base viewer the same, none, another agent still in the target, another agent gone from the target;
  - base viewer the same, its owner record only in the base (the agent is in the target, but was not in the `viewers` the target was made with), and only in the target;
  - base viewer another agent, once standing before the viewer's agent in the target and once after it;
  - rounds set and not set; with a lean target `rounds` changes nothing;
  - an agent, a round and a deployable that are new, and ones that are gone;
  - the base being the target snapshot itself;
  - limits 1, one in the low hundreds, and `k_max_whole_payload_bytes` minus a part header.
- A sweep of the limit in steps of one byte across a cut, for a viewer whose own entry is longer than its public one: equal to the oracle at every step.
- One `SnapshotGroups` asked in one order and another asked in the reverse order give the same bytes per viewer. (It holds hidden state, so this test is allowed.)
- `nullopt` exactly where the oracle throws `std::length_error`; a lean call after that `nullopt` still equals the oracle.
- `entriesEncoded()`: 0 at first, then each line of its documented sum. In particular: changing only the base's kind, only the target's kind from full to lean, or only the limit adds nothing but the viewer entries.

**4. The host** (new `snapshot_encode_oracle_test` in `src/unbound/server`), the end-to-end scenario
- One `GameHost` over a `LoopbackLink` with latency, jitter and 1 % loss, bots moving, the host's agent firing projectile weapons, at least 600 ticks, a joiner per class:
  - acks every snapshot;
  - never acks;
  - acks only lean snapshots;
  - stays without a body for a while, then spawns (its viewer changes while a base is in use);
  - acks only now and then, so it is on an older base than the others.
- Receive through one `SnapshotIntake` per joiner. Compare every tick that joiner received whole and could decode; skip the others, because an incomplete tick may not show its viewer.
- Build T from the `ReceivedSnapshot` of that tick, and B from the one the same joiner decoded at the header's base tick: `snapshotRecords(world, sections, nullptr, owner)`, which equals the records the host built (`SnapshotBaselines::remember`). When a rounds base is named, B is `withRoundSections` of that and the records decoded at the rounds base's tick. Without a base tick, B is `SnapshotRecords{}`.
- Do not build them from `host.state()`: `tick()` can apply a held-back team or spawn request after it sent the snapshots, so the state after `tick()` can differ from the one that was sent.
- Cut T against B with the oracle under `k_fields` at `k_max_whole_payload_bytes - snapshotPartHeaderBytes(header)`. `decodeSnapshotPartDelta(datagram)` equals the oracle's part of that index, and `header.count` equals the number of oracle parts.
- This test does not show that the decoded world is the host's; `snapshot_delta_test` does.
- Assert that the run saw: deltas with and without a base, a named rounds base, a snapshot of more than one part, and a viewer change on a base. Use a crowd large enough for more than one part.
- Unchanged and still passing: `snapshot_delta_test`, `snapshot_parts_test`, `snapshot_rounds_base_test`, `game_host_test`.

**5. The oracle itself** (`record_delta_parts_test`, kept)
- It already states the parts contract. Add: every part equals `encodeRecordDelta(base, its decoded records, coding)`, which ties the oracle to the documented format through public functions alone.

## Playtest steps

None. Nothing a player sees or hears changes, and the byte comparison is a test.
No existing step is superseded.

## Sequencing

Builds run under the worktree's `.bazelrc.local`. Each step builds and passes on its own.

1. **One-entry functions.** Add `RecordHeads`, `readRecordHeads`, `appendRecordBody` and `appendRecordEntry` to `record_delta.{hpp,cpp}`, from the existing `readHeads`, `putBody` and `putAgentEntry`. `encodeRecordDelta` and `RecordDeltaMemo::encodeEntries` call them. An agent entry's layouts are still computed only when its record differs from the base; the encoder no longer needs `BaseLayouts`, the decoder keeps it. The existing `sync` tests pass unedited.
2. **New libraries.** Add `:delta_parts` and `:snapshot_groups`. `makeSharedSnapshot` gets the lean head as `narrowedRecords(full, ...).head`.
3. **Measure, before the host uses it.** A throwaway probe, not committed: a temporary `cc_test` in `src/unbound/sync`.
   - Input: 64 agents stepped as in `record_delta_parts_test`'s `stepped`, shared snapshots at ticks 15, 20 and 25 and the target at 30; 64 viewers, viewer j on base j mod 3, everything lean, limit 1164.
   - Time 200 passes of each encoder with the thread CPU clock. Old: one fresh `RecordDeltaMemo` per pass, viewer records prepared before the clock starts. New: one fresh `SnapshotGroups` per pass.
   - Run with `--test_output=all --cache_test_results=no`. The run itself takes a few seconds.
   - Sanity, both must hold or the numbers are void: old and new parts are equal for all 64 viewers; `memo.size()` is 256 after a pass, which is 94 % hits of 4096 lookups, the hit rate the report measured at 64 clients (988,898 of 1,053,296).
   - Expected: new time about 35 to 50 % of the old, since 69 % of the entry cycles were not encoding.
   - New at most 60 % of old: go on. Between 60 and 90 %: go on, and say in the hand-over that the runway's gain is smaller than hoped. Above 90 %: stop and hand the numbers back to the orchestrator; do not start step 4.
   - The old and new microseconds per pass and both sanity values go into the commit message of step 4.
4. **Switch `GameHost`** as in "GameHost" above, with the BUILD deps. The existing server, net and session tests pass unedited.
5. **Move the oracle, delete the memo.** Add `:record_delta_oracle` with the moved `encodeRecordDeltaParts` and `viewerRecords`. Remove the memo, its overload and `encodeRecordDeltaParts` from `record_delta.{hpp,cpp}`. Then the mechanical edits that keep the tree building, and no others:
   - `record_delta_parts_test.cc`, `snapshot_intake_test.cc`, `snapshot_baselines_test.cc`: include the oracle, drop the memo argument, drop the "memo filled by other calls" block of `expectPartsContract`; BUILD deps to match. They keep `record_delta.hpp` and its dep for `AgentEntryCoding` and the decoder;
   - `record_delta_test.cc`: delete the "Memo overload" part (the `RecordDeltaMemoTest` cases and helpers only they use). Their subject no longer exists.

Runs alongside NR-2 only if NR-2 leaves `game_host.{hpp,cpp}` alone; otherwise one after the other. Not in parallel with NR-3 (`game_host.cpp`), NR-5 or NR-6 (both build on this).

For the orchestrator at the merge:
- `docs/status/network.md`, "Snapshots": the ring holds one public full set per tick, the lean head and the owner records; shared entries are encoded once per base (`sync/snapshot_groups`), the joiner's own entry replaces the shared one, the parts are cut per joiner (`sync/delta_parts`). Remove the swap and memo sentences.
- `docs/MAP.md`, sync: add `delta_parts.hpp`, `snapshot_groups.hpp` and the test-only `record_delta_oracle.hpp`; remove `RecordDeltaMemo` and `encodeRecordDeltaParts` from the `record_delta.hpp` entry.
- ISSUE 26-12-11-85 names `record_delta.cpp` as the place of the part split; it is `delta_parts.cpp` then.
- Runway, NR-1: the group key is per section block, and the stress run at the branch end shows the real gain.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here. The speed premise is measured in step 3, with a sanity line and a rule for each outcome. Derived data is listed.
- [x] Playtest steps hold only what a human must see: there are none.
- [x] Playtest and issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [ ] Blast radius: direct dependents are counted, transitive counts are not (no Bazel during planning; the coder adds them). Shared-header edits are in steps of their own.
- [x] Simulation invariants in GUIDELINES.md hold: nothing here touches the simulation.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
