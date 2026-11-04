# PLAN-net-1-record-delta-codec: a keyed record delta for snapshots

Status: ready
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md (netcode review, planning session 11-04; decisions in `docs/plans/PLAN-runway.md`, "Netcode review")
Concept sources: guidance/unbound - netcode.csv row "filter-based approach (server)": "server receives incremental updates (often) + state-snapshots (not so often)". No `guidance/deviation-*.md` touches it yet (a draft for the developer is in the runway).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First plan of the netcode series. This one adds a codec in `sync` and changes nothing on the wire; `PLAN-net-2-delta-every-snapshot.md` puts it on the wire.

## Goal

A snapshot can be sent as "what changed in each agent, round and deployable since the baseline the client holds", matched by id, instead of an aligned byte diff that turns to literals after the first join or death. This is the codec that makes a 32-player snapshot fit about one datagram (TARGET: server-authoritative multiplayer with snapshot correction; developer: 32 players now, nothing that blocks 64).

## Scope

- In:
  - `SnapshotRecords`: a serialized `WorldState` cut into a head, six keyed sections and a tail; `joinSnapshotRecords` puts them back into the exact `serializeWorldState` bytes.
  - `snapshotRecords(state, sections, presentation)` in `sync/serialization`; `serializeWorldState` becomes `joinSnapshotRecords(snapshotRecords(...))`, so the two can never drift.
  - `encodeRecordDelta` / `decodeRecordDelta`: per record, matched by key, an XOR run-length body against the base record, with a fixed, documented format and hostile-input checks.
- Out:
  - Any wire, host, client or session change (plan net-2).
  - Any change to the serialized layout: no field added, removed or narrowed; `k_snapshot_format_version` stays 75.
  - `sync/byte_delta` stays as it is (the replay recorder and codec use it).
  - Per-viewer records, quantisation, deadlines, event folds (later plans of the series, see "Out of scope / follow-ups").

## Current state

- `serializeWorldState` (`src/unbound/sync/serialization.cpp:1158-1200`) writes: `u32 magic, u8 version, u8 sections, tick, next_deployable_id, flag_return_ns, slice`, then `u32` agent count and each `putPlayer`, then `u32` count and records for projectiles, explosions, deployables (count 0 when the section bit is off), then flags and rubber patches (always), then the presentation when `k_presentation` is set. The `put*` helpers live in the anonymous namespace of `serialization.cpp` (lines 39-1156).
- An agent record is about 400-440 bytes: every length, speed and time is an i64 (`putBody`, `putVitals`, `putSlots`, `putArm`, `putGrapple`, `putMelee`, `putLook`, lines 615-797).
- `sync/byte_delta` (`byte_delta.hpp`) is an aligned run diff: `u16 equal_run, u16 literal_run` ops over the whole buffer. Its own comment says an insertion mid-stream "degrades the tail to literals". Users: `server/game_host.cpp:1098`, `app/session.cpp:2971`, `replay/recorder.cpp:59`, `replay/replay_codec.cpp:176`.
- Element keys available today: `PlayerState::spawn.agent_id`, `ProjectileState::spawn.id`, `DeployableState::spawn.id`. `Explosion` (`unbound/state/explosion.hpp`), `FlagState` and `RubberPatch` carry no id.
- Probe (planning session, `bazel-bin/tests/stress/stress_harness --clients 32 --duration 15 --port 27911 --map maps/drop.fpsmap`): server out 164,564 KB over 15 s for 32 clients, about 355 KB/s per client; 9,280 snapshots, about 20 per client per second.
- No varint helper exists in the tree (`grep -rn varint src unbound`: only a "never varint" remark in `net/messages.hpp:478`).

## Design

### Modules and files

- New target `//src/unbound/sync:snapshot_records` (`snapshot_records.hpp`, `snapshot_records.cpp`): the data (`SnapshotRecord`, `RecordSection`, `SnapshotRecords`) and `joinSnapshotRecords`. No deps; visibility public.
- `//src/unbound/sync:serialization` gains `snapshotRecords` (declared in `serialization.hpp`, defined in `serialization.cpp` where the `put*` helpers are) and a dep on `:snapshot_records`. `serializeWorldState` is rewritten as `joinSnapshotRecords(snapshotRecords(state, sections, presentation))`.
- New target `//src/unbound/sync:record_delta` (`record_delta.hpp`, `record_delta.cpp`): the codec. Deps `:snapshot_records` only; visibility public. The LEB128 varint read and write helpers are private to `record_delta.cpp`.
- Dependency direction: sync-internal only; no new package edge.

### Record cut

- `head`: every byte before the agent count (magic through slice).
- Sections in this order: agents, projectiles, explosions, deployables, flags, rubber patches. Each section's records are in the state's vector order; a record's bytes are exactly what `serializeWorldState` writes for that element.
- Keys: agents `spawn.agent_id`; projectiles `spawn.id`; deployables `spawn.id`; explosions, flags and rubber patches their index in their vector.
- A section the `sections` mask leaves out (projectiles, explosions, deployables) has no records, whatever the state holds.
- `tail`: the presentation bytes when `sections` has `k_presentation`, else empty.

### Delta format

Written into `record_delta.hpp`'s Doxygen verbatim (see the API sketch); it is a wire format, so the tester may pin it.

- `varint`: unsigned LEB128, 7 bits per byte, least significant group first, high bit set on every byte but the last; at most 10 bytes; a value above `UINT64_MAX` is malformed.
- `delta := body(head) section × 6 body(tail)`.
- `section := varint count, then count × (varint key, body)`.
- `body := varint marker`:
  - `marker == 0`: the record is byte for byte its base record.
  - `marker >= 1`: the record has `L = marker - 1` bytes, given by tokens.
  - The base record of a section entry is the first record with the same key in the same section of the base; the base of `head` and `tail` is the base's `head` and `tail`. A missing base record counts as empty.
- `pad(base)`: the base record's bytes followed by zero bytes as far as needed.
- `token := u8 t`, then a varint when `t >> 4 == 15`, then a varint when `t & 15 == 15`, then the literal bytes:
  - zero run `z = (t >> 4)`, or `15 + ext` when the nibble is 15;
  - literal run `l = (t & 15)`, or `15 + ext`;
  - output position `i` advances: `z` bytes copy `pad(base)[i]`, then `l` literal bytes write `pad(base)[i] XOR literal`.
  - Tokens follow each other until exactly `L` bytes are written.
- Canonical encoding (what `encodeRecordDelta` writes, so sizes follow from the input):
  - `marker 0` exactly when the record equals its base record (same length, same bytes); a missing base record never gives `marker 0`.
  - Otherwise the tokens alternate maximal runs: each token's zero run is the maximal run of bytes equal to `pad(base)` at that position, its literal run the maximal run that follows of bytes that differ. The last token may have `l = 0`; no token has `z = l = 0`.
- Decode checks (each throws `std::runtime_error`): a read past the end; a varint over 10 bytes or above `UINT64_MAX`; `marker 0` on a section entry whose key has no record in that section of the base (for `head` and `tail`, `marker 0` means "equal to the base's", which may be empty, and is always legal); `L > k_max_record_bytes`; a token with `z = l = 0`; a token that runs past `L`; a section count above (remaining bytes) / 2; the sum of rebuilt record, head and tail lengths above `k_max_rebuilt_snapshot_bytes`; bytes left over after the tail.

### Numbers

- `k_max_record_bytes = 65536` (`record_delta.hpp`). Engineering choice: the largest record today is an agent with a full rope (`putGrapple`: 59 bytes plus 29 per pivot) at under 1 KB, and the presentation tail at 64 agents is about 3 KB; 64 KiB leaves room and bounds a forged length.
- `k_max_rebuilt_snapshot_bytes = 1 << 20` (`record_delta.hpp`). Engineering choice: far above any snapshot the wire can carry (`k_max_message_bytes`, 64 fragments, about 75 KB) and small enough that a forged zero run cannot allocate without bound.
- Expected size (estimate; measured in plan net-2): an agent equal to its base costs its key varint plus 1 byte; a moving, firing agent about 60-80 bytes against a 50-200 ms old base (about 20 changed fields at 3-4 bytes each). 32 agents: about 2-2.5 KB against today's 14 KB lean.

### Public API sketch

`src/unbound/sync/snapshot_records.hpp`:

```cpp
/// \brief One serialized element of a snapshot section and the key that identifies it across
///   snapshots (see snapshotRecords for which key each section uses).
struct SnapshotRecord {
    std::uint64_t key = 0;
    std::vector<std::byte> bytes;
    bool operator==(SnapshotRecord const&) const = default;
};

/// \brief The keyed sections of a serialized WorldState, in wire order.
enum class RecordSection : std::uint8_t {
    k_agents,
    k_projectiles,
    k_explosions,
    k_deployables,
    k_flags,
    k_rubber_patches,
};
/// \brief Number of RecordSection values.
inline constexpr std::size_t k_record_section_count = 6;

/// \brief A serialized WorldState cut into records: `head` (the bytes before the agent count),
///   each section's records in state order (indexed by RecordSection), and `tail` (the bytes after
///   the last rubber patch).
struct SnapshotRecords {
    std::vector<std::byte> head;
    std::array<std::vector<SnapshotRecord>, k_record_section_count> sections;
    std::vector<std::byte> tail;
    bool operator==(SnapshotRecords const&) const = default;
};

/// \brief The bytes the records stand for: `head`, then for each section in RecordSection order
///   its record count as `u32` little-endian followed by its records' bytes in order, then `tail`.
///   Keys are not written. Default-constructed records give 24 zero bytes.
[[nodiscard]] std::vector<std::byte> joinSnapshotRecords(SnapshotRecords const& records);
```

`src/unbound/sync/serialization.hpp` (added beside `serializeWorldState`; `serializeWorldState`'s own Doxygen gains one sentence: "Equals `joinSnapshotRecords(snapshotRecords(state, sections, presentation))`."):

```cpp
/// \brief serializeWorldState's bytes cut into keyed records.
/// \detail For every input, `joinSnapshotRecords(snapshotRecords(state, sections, presentation))`
///   equals `serializeWorldState(state, sections, presentation)`. `head` is every byte before the
///   agent count (magic, version, sections, tick, next_deployable_id, flag_return_ns, slice).
///   Records per section, in the state's vector order, each holding exactly the bytes
///   serializeWorldState writes for that element: agents keyed by `spawn.agent_id`, projectiles by
///   `spawn.id`, deployables by `spawn.id`; explosions, flags and rubber patches by their index in
///   their vector (0, 1, ...). Projectiles, explosions and deployables have no records when
///   `sections` lacks their bit, whatever `state` holds; agents, flags and rubber patches always
///   have theirs. `tail` is the presentation's bytes when `sections` has `k_presentation`, else
///   empty.
/// \pre `presentation != nullptr` when `sections` has `k_presentation`.
[[nodiscard]] SnapshotRecords snapshotRecords(WorldState const& state,
                                              SnapshotSections sections = SnapshotSections::k_full,
                                              WorldPresentation const* presentation = nullptr);
```

`src/unbound/sync/record_delta.hpp`:

```cpp
/// \brief The longest record, head or tail a record delta carries.
inline constexpr std::size_t k_max_record_bytes = 65536;
/// \brief The most bytes one decoded record delta may rebuild (head, every record and tail).
inline constexpr std::size_t k_max_rebuilt_snapshot_bytes = std::size_t{1} << 20;

/// \brief Encodes `target` as edits against `base`, record by record, each record matched to the
///   base record with the same key in the same section.
/// \detail Format (all multi-byte integers are unsigned LEB128 varints: 7 bits per byte, least
///   significant group first, high bit set on every byte but the last, at most 10 bytes):
///   `delta := body(head) section*6 body(tail)`, sections in RecordSection order;
///   `section := varint count, then per target record in order: varint key, body`;
///   `body := varint marker`; marker 0: the record is byte for byte its base record; marker m >= 1:
///   the record has L = m - 1 bytes, written by tokens.
///   The base record of a section entry is the FIRST base record with that key in that section;
///   the base of head and tail is the base's head and tail; a missing base record is empty.
///   pad(base) is the base record followed by as many zero bytes as needed.
///   `token := u8 t [varint if t>>4 == 15] [varint if (t&15) == 15] literal bytes`: zero run
///   z = t>>4 (15 + the first varint when the nibble is 15), literal run l = t&15 (15 + the next
///   varint when the nibble is 15); the token writes z bytes of pad(base) then l bytes of
///   pad(base) XOR literal at the current position. Tokens follow until exactly L bytes exist.
///   Canonical form written here: marker 0 exactly when the record equals an existing base
///   record (head and tail always have one, possibly empty; a section entry has one only when
///   its key is in the base section); otherwise tokens alternate maximal runs, each zero run the maximal run of bytes equal
///   to pad(base), each literal run the maximal run of differing bytes after it; only the last
///   token may have l = 0, and no token has z = l = 0. So a record equal to its base costs its key
///   varint plus one byte, and `encodeRecordDelta(r, r)` is `1 + sum over sections of
///   (varint(count) + sum over records of (varint(key) + 1)) + 1` bytes. Deterministic.
/// \pre head, tail and every record of `target` are at most k_max_record_bytes long, and their
///   total is at most k_max_rebuilt_snapshot_bytes (a longer one writes a delta decodeRecordDelta
///   rejects).
[[nodiscard]] std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base,
                                                       SnapshotRecords const& target);

/// \brief Rebuilds the target of encodeRecordDelta(base, target) from `base` and the delta:
///   `decodeRecordDelta(b, encodeRecordDelta(b, t)) == t` for every b and t within the encoder's
///   precondition.
/// \detail Hostile input is expected: every length and count is checked before anything is
///   allocated or copied. Decoding against a different base than the encoder's is memory-safe and
///   either throws or returns records that are not the original target.
/// \throws std::runtime_error on a read past the end of `delta`; a varint longer than 10 bytes or
///   above UINT64_MAX; marker 0 for a section entry whose key has no record in that section of
///   `base`; a record length L above k_max_record_bytes; a token with z = l = 0; a token that runs
///   past L; a section count above the remaining byte count / 2; rebuilt head, records and tail
///   totalling more than k_max_rebuilt_snapshot_bytes; bytes left after the tail.
[[nodiscard]] SnapshotRecords decodeRecordDelta(SnapshotRecords const& base,
                                                std::vector<std::byte> const& delta);
```

### Blast radius

| Header | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `sync/serialization.hpp` (one declaration, one Doxygen sentence) | `//src/unbound/sync:serialization` | 113 of 1121 |
| `sync/snapshot_records.hpp` (new) | `//src/unbound/sync:snapshot_records` | new; reaches the 113 through `:serialization` |
| `sync/record_delta.hpp` (new) | `//src/unbound/sync:record_delta` | new; no dependents in this plan |

- Size: about 7 changed or new files (3 new sources, 2 new headers counted above, `serialization.cpp/.hpp`, `sync/BUILD.bazel`), one module (sync), about 50-70 coder turns.
- The serialization edit is additive and gets a step of its own (step 2); after it, the rest of the plan touches only new files.

### Derived data

- Snapshot layout: unchanged (records are cut from the same bytes); `k_snapshot_format_version` stays 75; kernel hash unchanged; replays unaffected.
- Wire: unchanged in this plan.
- MAP's sync entry gains the two targets (orchestrator).

## Acceptance criteria

- `joinSnapshotRecords(snapshotRecords(s, m, p))` equals `serializeWorldState(s, m, p)` for every section mask the code uses (`k_full`, `k_agents_only | k_deployables`, `k_full | k_loadouts`, `k_full | k_presentation`), and `serializeWorldState` is implemented through `joinSnapshotRecords` (read in `serialization.cpp`).
- Every existing test in `//src/unbound/sync/...`, `//src/unbound/replay/...`, `//src/unbound/physics:kernel_identity_test` passes unchanged.
- `decodeRecordDelta(b, encodeRecordDelta(b, t)) == t` for every case in the test contract, including bases and targets that differ in agent order, membership and record length.
- `encodeRecordDelta(r, r)` has exactly the size the header states.
- For a 32-agent world stepped 5 ticks with every agent moving, `encodeRecordDelta(records before, records after)` is at most a quarter of `serializeWorldState(after, k_agents_only | k_deployables)` (test in `record_delta_test.cc`).
- Every malformed class in the test contract throws `std::runtime_error` and none crashes or allocates beyond `k_max_rebuilt_snapshot_bytes` (run under the default test toolchain; ASan not required).
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`joinSnapshotRecords`:
- Default records: 24 zero bytes.
- Head, records and tail are concatenated in the documented order; keys do not appear in the output (two records objects differing only in keys join to equal bytes).

`snapshotRecords`:
- Classes: empty world; agents only; agents with a grappling rope (record length differs between agents); projectiles including a shockwave part; explosions; deployables; flags; rubber patches; `k_presentation` with a presentation.
- For each class and each mask in the acceptance list: `joinSnapshotRecords(...) == serializeWorldState(...)`.
- Keys: agents' `agent_id`, projectiles' and deployables' `spawn.id` in state order; explosions, flags and rubber patches 0..n-1.
- A mask without `k_projectiles` (and the same for explosions, deployables) gives an empty section although the state holds elements.
- `tail` empty without `k_presentation`, non-empty with it.
- Undefined, do not test: `k_presentation` with a null presentation.

`encodeRecordDelta` / `decodeRecordDelta`:
- Round trip, base and target each from `snapshotRecords` of real worlds and hand-made records:
  - identical; default base against a non-empty target; non-empty base against a default target;
  - an agent added at the front, middle, end; one removed; agents reordered;
  - the same key with a longer and with a shorter record (a rope gaining and losing pivots);
  - a changed head (tick) and unchanged sections;
  - tail present in target only, in base only, in both and different;
  - a base with two records under one key (the first is the base record: round trip still exact).
- Size: `encodeRecordDelta(r, r)` equals the header's formula; a record equal to its base costs `varint(key) + 1` bytes.
- Boundaries of the format (hand-made records, sizes computed from the canonical form):
  - literal runs of 14, 15 and 16 bytes and zero runs of 14, 15 and 16 bytes (nibble 15 and the extension varint);
  - keys 127 and 128 (one and two varint bytes) and `UINT64_MAX` (10 bytes);
  - a record of length 0 against a non-empty base (marker 1, no tokens);
  - a record exactly `k_max_record_bytes` long round-trips.
- Malformed (each throws `std::runtime_error`): the delta cut short at every byte offset of a small valid delta; an 11-byte varint; a varint over `UINT64_MAX`; marker 0 for a key absent from the base section; `L = k_max_record_bytes + 1`; a token `0x00`; a token whose runs pass `L`; a section count above remaining / 2; zero runs that would rebuild more than `k_max_rebuilt_snapshot_bytes`; one extra byte after the tail.
- Smoke: a 32-agent world (`makeAgent` and `makeFlatMap` from `//src/unbound/testing:net_test_util`) stepped 5 ticks with movement inputs: the round trip is exact and the delta is at most a quarter of the lean serialization; decoding it against the records of a different tick does not crash (throws or returns other records).
- Do not test: the exact byte size of real worlds' deltas (beyond the identical-state formula and the quarter bound), the internal varint helpers, performance.

## Playtest steps

None: nothing reaches the wire in this plan (plan net-2 carries P-NET-24).

## Sequencing

1. `sync/snapshot_records.hpp/.cpp` and the `:snapshot_records` target. Builds alone.
2. `snapshotRecords` in `serialization.hpp/.cpp`; `serializeWorldState` rewritten as `joinSnapshotRecords(snapshotRecords(...))`; `:serialization` depends on `:snapshot_records`. Rebuilds the 113 dependents once; `bazel test //src/unbound/sync/... //src/unbound/replay/... //src/unbound/physics:kernel_identity_test` green before going on.
3. `sync/record_delta.hpp/.cpp` and the `:record_delta` target.

Runs alone or beside any plan that does not edit `src/unbound/sync/`. Plan net-2 starts after this one merges.

## Out of scope / follow-ups

The netcode series after this plan (order decided in the planning session; the developer chose "wire first, deadlines later"):
1. `PLAN-net-2-delta-every-snapshot.md` (ready): every snapshot, lean and full, as a record delta against the acked baseline; one shared baseline ring on the host (closes 26-08-04-08); the stress client decodes deltas.
2. Per-viewer snapshot: the owner gets its full record, everyone else a public record (owner-only fields out; roster slot index instead of the u64 id). To plan.
3. Facts as events: applied actions and sim-decided facts broadcast compactly; a client-side fold rebuilds remote timers for spectating and the kill-cam; then the public record drops the timers. To plan.
4. Transport: independent datagrams instead of fragments (26-10-26-03), projectiles out of snapshots, compact game events (106 bytes each today). To plan.
5. Remote extrapolation with carried controls (`carry-remote-presentation.md`). To plan.
6. Later: countdowns to deadlines (17 timer fields, about 70 production and 150 test files, `state:agent` has 497 dependents): its own series, after the wire work.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry; the bandwidth premise carries the stress-harness probe; the size estimate is checked by a relation test, not assumed.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
