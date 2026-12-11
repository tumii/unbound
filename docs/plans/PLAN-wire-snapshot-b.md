# PLAN-wire-snapshot-b: full snapshots take their rounds' base from the newest acked full

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §2 row `wire-bump` ("full snapshots based on the newest acked full"), developer go in §2/§3 (wire-bump is lossless, auto-go; one version bump for the wire series); docs/reports/2026-12-10-netcode-16v16-audit.md finding #2 (N0/N77/N14: "full snapshots encode every projectile and explosion against empty, because the acked base is almost always a lean snapshot"; suggested fix (a) "mark acked sent snapshots and base a full on the newest acked full").
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation or under-playtest file touches it.
Depends on: PLAN-wire-transport-c merged first. It rewrites the `k_snapshot_part` header into a flags byte and varints, with `snapshotPartHeaderBytes`, `k_snapshot_part_header_max_bytes` and the extension rule this part follows: flags bit k >= 1 marks optional field k, and the fields follow `map_generation` in bit order. PLAN-wire-snapshot-a lands first so explosions gain too; the code does not depend on it. Series order: PLAN-timing-visibility-a, -b, PLAN-wire-snapshot-a (any time before this part), PLAN-wire-transport-a, -b, -c, -d, this part, PLAN-actions-in-inputs-a, -b, -c, PLAN-wire-renumber, PLAN-lead-shedding. So this part lands after PLAN-wire-transport-d (file order: `messages.*`, `game_host.cpp`) and before PLAN-actions-in-inputs-a. actions-in-inputs-c later takes header bit 2.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A full snapshot (every fourth, 5 Hz per joiner) carries every live round and explosion. Its delta base is the newest snapshot the joiner acked, almost always a lean one, which has no rounds. So every round is written from scratch, about 90 B each: about 30 KB/s per client and 0.9 MB/s at the server with 60 rounds live at 32 clients (audit #2). That is the largest share of a listen host's uplink in a 16v16 fight. This part bases the full's projectile and explosion sections on the newest full that joiner acked, and keeps every other section on the newest acked snapshot. A round alive in both then costs only what changed, an explosion alive in both costs 3 bytes (with part a), and agents keep today's fresher base. It is lossless: the decoded world is byte-identical to today's.

## Scope

- In:
  - `SnapshotPartHeader::rounds_base_tick_ns` (`src/unbound/net/messages.hpp:376-390`) and its coding as optional header field 1 (flags bit 1) in `encodeSnapshotPart`, `snapshotPartHeaderBytes` and `decodeSnapshotPartHeader` (wire-transport-c's layout). `k_snapshot_part_header_max_bytes` grows by one varint.
  - `withRoundSections` (new free function, `src/unbound/net/snapshot_baselines.hpp`), and `SnapshotBaselines::decode`/`decodeParts` composing the base with it.
  - `SnapshotIntake` (`src/unbound/net/snapshot_intake.hpp/.cpp`): header agreement, "base held" and the remembered-decode reuse include the rounds base.
  - `GameHost` (`src/unbound/server/game_host.hpp/.cpp`): `SentSnapshot::acked`, every counted ack marks its tick, and `sendSnapshotTo` names and uses the rounds base by the rule below. The `k_full_snapshot_period` Doxygen states the rule.
  - Stress tally (`tests/stress/stress_client.hpp/.cpp`): `tallyDelta` re-encodes against the same composed base, so `--tally` reports what the wire carries.
- Out (non-goals and follow-ups):
  - The header's byte layout beyond the new field (PLAN-wire-transport-c), and flags bits 2-7 (bit 2 is actions-in-inputs-c's; bits 3-7 stay rejected).
  - Dropping predictable remote rounds from full snapshots: the joined client predicts them from fire events (`RemoteRoundSource::k_feed`, `docs/status/network.md` line 7). It is a separate decision, audit plan B "N77 b". See follow-ups.
  - A global (unstaggered) full cadence (audit #34), interest management (#26), spilling frame entries across parts (#33).
  - Any change to which snapshots are full, to `k_fields`, to the lean base, or to what the client does with a decoded world.
  - The game-version row: the orchestrator cuts it after PLAN-wire-renumber (see Derived data).

## Current state

- Cadence and base (`src/unbound/server/game_host.hpp:480-514`; `game_host.cpp:1924-2026` `sendSnapshotTo`): a joiner's first snapshot and every `k_full_snapshot_period` (4)-th one after its phase are full, the rest lean. The base is the joiner's newest counted ack `last_acked_ns` when that tick is in its `sent` deque and in the shared ring (`:1943-1953`), with the kind and viewer it was sent then (`base_set` = the ring entry's `full` or `lean`, `base_owners`, `base_viewer`). Otherwise there is no base. `encode_parts` (`:1961-1982`) swaps the owner records in (`OwnerRecordSwap`, `:105-131`) and calls `encodeRecordDeltaParts(..., k_fields, memo, k_max_whole_payload_bytes - k_snapshot_part_header_bytes)` (after wire-transport-c: `- snapshotPartHeaderBytes(header)`). Only in the unreachable-in-practice case of a base in the current ring entry does it copy (`viewerRecords`, `:87`, `:1966`). A full over 255 parts is re-encoded lean and recorded lean (`:1983-1994`).
- Ring: `m_snapshot_ring` (`game_host.hpp:1436-1443`), one `CachedSnapshot{tick_ns, full, lean, owners}` per cadence tick, `k_max_cached_snapshots` = 64 (`game_host.cpp:49`). The lean set is `narrowedRecords` of the full set (`:2286-2290`), so its projectile and explosion sections are empty.
- Acks (`game_host.cpp:1680-1695`): a `k_snapshot_ack` for a tick in `joiner.sent` samples the RTT once and raises `last_acked_ns` only when newer. An older ack (reordered) is otherwise dropped. `SentSnapshot` (`game_host.hpp:1121-1127`) holds `tick_ns, full, viewer, sent_host_tick, rtt_sampled`. `sent` holds the last 64 sent and is cleared by `onHello` (`game_host.cpp:1379-1381`) and `changeMap` (`:1010-1012`).
- Client: `SnapshotIntake::rememberComplete` (`src/unbound/net/snapshot_intake.cpp:67-99`) remembers every complete tick, lean and full, as decoded (`m_baselines.remember(tick, records)`), and the session acks each one (`src/unbound/session/client_session.cpp:1055-1057`; stress client `tests/stress/stress_client.cpp:319-321`). `SnapshotBaselines` keeps 64 ticks and drops the lowest (`snapshot_baselines.hpp:49`, `.cpp:84-89`). `decode` (`snapshot_baselines.cpp:25-72`) checks that parts agree on `tick_ns, base_tick_ns, actions_received, count` and decodes each part against the baseline of `base_tick_ns`. It returns nullopt when that baseline is not held. `SnapshotIntake::add` (`snapshot_intake.cpp:17-23`) throws on a part that disagrees on `count, base_tick_ns, actions_received`. `CompleteDecode` (`snapshot_intake.hpp:97-101`) carries `base_tick_ns` for the reuse check (`.cpp:74-77`).
- Every other receiver goes through `SnapshotIntake`: the test receiver `src/unbound/testing/snapshot_receiver.hpp:19-44` and the stress client. The stress tally re-encodes against `m_tally_records[base_tick_ns]` (`stress_client.cpp:243-273`, called at `:328` with the first part's header).
- Header at `3f0aabf`: `encodeSnapshotPart` writes `type, i64 tick, u8 has_base, i64 base, u64 actions_received, u8 index, u8 count, u32 map_generation` (`messages.hpp:391-405`, `k_snapshot_part_header_bytes` = 32). After PLAN-wire-transport-c, which this part builds on, the header is `u8 type | u8 flags | zigzag varint tick_ns | [zigzag varint (tick_ns - base_tick_ns), iff flags bit 0] | varint (actions_received + 1) | u8 index | u8 count | varint map_generation`. Bits 1-7 are reserved and rejected on decode, and differences wrap in 64 bits. `k_snapshot_part_header_max_bytes` = `1 + 1 + 3 * k_max_varint_bytes + 1 + 1 + 5` (`k_max_varint_bytes` = 10, `src/unbound/sync/varint.hpp:13`). The host cuts parts with `k_max_whole_payload_bytes - snapshotPartHeaderBytes(header)` (`game_host.cpp:1976` today with the 32-byte constant). `SnapshotIntake::k_max_snapshot_tick_bytes` is built from the max.
- Client reset: on a reconnect the client clears the whole intake, baselines included, when it adopts the Welcome (`src/unbound/session/client_session.cpp:745`, `snapshot_intake.cpp:118-123`). On a new map it clears through `setMapGeneration` (`:110-114`). Both onHello branches of PLAN-wire-transport-b (same nonce, other nonce) reset `sent`, `last_acked_ns` and `snapshots_sent` on the host, as today's onHello does (`game_host.cpp:1379-1381`).
- The host's `RecordDeltaMemo` remembers entries by record content, whatever base or target they came from (`record_delta.hpp:164-181`). So a composed base needs no memo change.
- Record sizes: a projectile is about 90 B from scratch (audit #2, measured about 1 KB per full at 32 bots). An explosion record is 33 B (`serialization.cpp:1204-1208`). Projectile and explosion records have no viewer form (only agent records do, `serialization.hpp` `snapshotRecords` "With k_per_viewer an agent record includes its form byte"). Projectile, explosion and every non-agent section use the XOR byte coding (`record_delta.hpp:28-38`).
- Replays never store snapshot parts (`src/unbound/replay/stream_memory.cpp:23-38`). Kernel identity hashes `serializeWorldState` bytes (`src/unbound/physics/kernel_identity_test.cc:500-502`).
- STATUS: `docs/status/network.md` line 7. No issue file covers this.

## Design

Modules: `net` (messages, snapshot_baselines, snapshot_intake), `server` (game_host), `tests/stress` (stress_client). No new BUILD edge: `snapshot_intake` and `stress_client` already depend on `//src/unbound/net:snapshot_baselines`, and `game_host` needs no new include (the rule names `withRoundSections` in Doxygen only; the host builds the same records by swapping).

### The rounds base

For a joiner and one cadence snapshot:
- A = the base today's rule picks (newest counted ack, in `sent` and in the ring), unchanged.
- F = the newest entry of `joiner.sent` with `full == true` and `acked == true` whose tick is still in `m_snapshot_ring`. Recorded kinds count: a full sent lean for size is lean.
- The snapshot names `rounds_base_tick_ns = F` exactly when it goes out full, A exists, A was sent lean, and F exists. Then its parts encode against `withRoundSections(A's records as that joiner was sent them, F's full records)`. In every other case (lean, no A, A sent full, no F) it names none and encodes against A alone (or empty) as today.
- F <= A always (both acked, A the newest). F != A because A was sent lean and F full.
- When the full falls back to lean for size, the lean re-encode names no rounds base.

Why only the round sections: agents are field-coded with velocity extrapolation against A, the newest ack (`record_delta.hpp:71-97`). An older base would cost agent bytes on every full. Projectile and explosion sections are empty in a lean A, so any acked full beats it. The composed base keeps every section on its best available base. It never takes from agents what it gives to rounds. Today's full-base case (A sent full) is already the best base for rounds too.

Why the client always holds F: `acked` is set only by an ack the client sent after remembering F. The client remembers at most one tick per snapshot the host sent. F is in `joiner.sent`, the last 64 sent, so at most 63 newer ticks were remembered after it. `SnapshotBaselines` keeps 64, so F is still held. Hello and map change clear both sides (`sent` with its flags on the host; the intake on the client), as for A today. A client clear always removes every baseline at once (`snapshot_intake.cpp:118-123`). F <= A, and F leaves the ring no later than A. So any window in which the client lacks F after a clear (a reconnect Welcome adopted after the client acked F) is a window in which it also lacks A, which is today's behaviour, and it ends no later than A's.

### Host changes (game_host)

- `SentSnapshot` gains `bool acked = false;` (declared last).
- `k_snapshot_ack` case: when the entry is found, set `entry->acked = true` (before the `last_acked_ns` comparison, so a reordered older ack still marks its tick).
- `sendSnapshotTo`: after A is resolved and `is_full` known, find F as above (linear scan of `joiner.sent` from the back, ring lookup by tick). Pass `with_rounds` into `encode_parts` for the full encode only.
- Composition without copies: a new RAII helper in the anonymous namespace next to `OwnerRecordSwap`, `RoundSectionsSwap(SnapshotRecords& base_set, SnapshotRecords& rounds_set)`. It `std::swap`s `sections[k_projectiles]` and `sections[k_explosions]` of the two sets and swaps them back in its destructor (deleted copy and move, as `OwnerRecordSwap`). In the `base_swap` path it swaps A's set with F's ring entry's `full` set. In the `base_copy` path it assigns copies of F's two sections into `*base_copy` instead. F's entry is never the current entry (F was acked before this send), and A's set is never F's set (different kinds), so the swap touches neither the target nor the other side. Destruction order restores everything before the parts leave `encode_parts`, also on an exception.
- The header carries `rounds_base_tick_ns` on every part of the snapshot. The part budget follows the header actually sent. The full encode cuts with `k_max_whole_payload_bytes - snapshotPartHeaderBytes(header with the rounds base)`. The lean re-encode for size uses a header without it and cuts with that header's `snapshotPartHeaderBytes`. So `encode_parts` takes the header (or its byte count) it will send. Each part datagram is then at most `k_max_whole_payload_bytes`.
- The `k_full_snapshot_period` Doxygen gains the "Rounds base" paragraph of the API sketch. The `Joiner` comment at `game_host.hpp:1156-1160` mentions that `sent` also records which ticks were acked.

### Client changes (net)

- `decodeSnapshotPartHeader` reads field 1 when flags bit 1 is set. It throws when bit 1 is set without bit 0 (a rounds base without a base), and still throws on bits 2-7.
- `SnapshotBaselines::decode`: parts must also agree on `rounds_base_tick_ns`. The base is the empty records without `base_tick_ns`. Otherwise it is the baseline of `base_tick_ns`, and with `rounds_base_tick_ns` it is `withRoundSections(that, baseline of rounds_base_tick_ns)` (one copy, at most one per full, 5 Hz). It returns nullopt when either named baseline is not held.
- `SnapshotIntake::add`: a part that disagrees on `rounds_base_tick_ns` throws as for `base_tick_ns`. `CompleteDecode` gains `rounds_base_tick_ns`. The reuse check requires both named baselines held.
- `SnapshotIntake::takeNewest`/`rememberComplete` need no code beyond that (they go through `decode`). Their Doxygen says "base or rounds base".

### Header coding

The field follows wire-transport-c's extension rule. It is optional field 1: flags bit 1 is set exactly when `rounds_base_tick_ns` is present, and the field is `zigzag varint (tick_ns - rounds_base_tick_ns)`, written after `map_generation` (and before any later field, such as actions-in-inputs-c's bit-2 field). The difference wraps in 64 bits, as the base difference does, so every int64 pair round-trips. There is no fixed-layout fallback. wire-transport-c lands first, so the header this part extends is always its varint layout.

```
u8 type | u8 flags | zigzag varint tick_ns | [zigzag varint (tick_ns - base_tick_ns), iff bit 0]
       | varint (actions_received + 1) | u8 index | u8 count | varint map_generation
       | [zigzag varint (tick_ns - rounds_base_tick_ns), iff bit 1] | delta
```

- Decode: bit 1 lifts from wire-transport-c's reserved set. Bit 1 without bit 0 throws, and bits 2-7 still throw.
- `k_snapshot_part_header_max_bytes` becomes `1 + 1 + 4 * k_max_varint_bytes + 1 + 1 + 5` (49, from 39), so `SnapshotIntake::k_max_snapshot_tick_bytes`, built from it, grows with it. `snapshotPartHeaderBytes` counts the field and still does not depend on `index` or `count`.
- Size, from the layout: F is 200-400 ms older than the target in a steady session, and at most 63 cadence ticks (315 ticks, 3.15 s) older. Its zigzag difference stays below 2^35. That makes 5 bytes per part, and only on fulls that name a rounds base: at most 5 fulls per second per joiner, times their parts, times 5 B. That is noise next to the about 90 B per round it saves.

### Stress tally

`tallyDelta` takes the first part's `SnapshotPartHeader` instead of `base_tick_ns`. The base is `m_tally_records[base]`, composed with `withRoundSections(..., m_tally_records[rounds])` when the header names a rounds base. It is skipped when either is missing. The call at `:328` passes the decoded header.

### Numbers

| Value | Where | Source |
|---|---|---|
| ring and `sent` depth 64 | `game_host.cpp:49` | existing |
| client baselines 64 | `snapshot_baselines.hpp:49` | existing; the "F is held" argument needs it >= the `sent` depth |
| full every 4th cadence snapshot, cadence 5 ticks | `game_host.hpp:514`, `session_tuning.hpp:19` | existing; F is 200 ms older than the target while the ack returns within one full period, else 400 ms |
| `k_snapshot_part_header_max_bytes` 39 -> 49 | wire-transport-c's layout plus one `k_max_varint_bytes` (10) field | header coding above |

### Public API sketch

`src/unbound/net/messages.hpp`:

```cpp
/// \brief The header of a k_snapshot_part datagram (after its type byte).
struct SnapshotPartHeader {
    // tick_ns, base_tick_ns, actions_received, index, count, map_generation: unchanged.
    /// The full snapshot whose projectile and explosion sections replace the base's in the
    /// part's delta base (withRoundSections, net/snapshot_baselines.hpp); empty: the base's own.
    /// Present only together with base_tick_ns.
    std::optional<std::int64_t> rounds_base_tick_ns;
    bool operator==(SnapshotPartHeader const&) const = default;
};
```

`rounds_base_tick_ns` is declared after `map_generation`, in wire order. So every existing designated initializer, which omits it, still compiles. actions-in-inputs-c's later field goes after it.

```cpp
/// \brief The most bytes a k_snapshot_part header takes: type, flags, four 10-byte varints
///   (tick, base difference, actions_received + 1, rounds base difference), index, count and a
///   5-byte generation varint.
inline constexpr std::size_t k_snapshot_part_header_max_bytes =
    1 + 1 + 4 * k_max_varint_bytes + 1 + 1 + 5;

/// \brief A k_snapshot_part datagram: `u8 type | u8 flags | zigzag varint tick_ns |
///   [zigzag varint (tick_ns - *base_tick_ns), present iff flags bit 0] |
///   varint (actions_received + 1) | u8 index | u8 count | varint map_generation |
///   [zigzag varint (tick_ns - *rounds_base_tick_ns), present iff flags bit 1]`, then `delta`
///   verbatim. Differences and the +1 wrap in 64 bits.
/// \detail Flags bit 0 is has_base. Flags bit k (1 <= k <= 7) marks optional field k; present
///   optional fields follow map_generation in ascending bit order, before the delta. Bit 1 is
///   has_rounds_base (field 1 above). A bit no field is defined for is 0 (bits 2-7 in this
///   build).
/// \pre header.count >= 1, header.index < header.count, and rounds_base_tick_ns is empty when
///   base_tick_ns is empty.
std::vector<std::byte> encodeSnapshotPart(SnapshotPartHeader const& header,
                                          std::vector<std::byte> const& delta);

/// \brief The bytes encodeSnapshotPart writes before `delta` for `header`, rounds base field
///   included.
/// \detail Independent of header.index and header.count; at most
///   k_snapshot_part_header_max_bytes. Pure.
[[nodiscard]] std::size_t snapshotPartHeaderBytes(SnapshotPartHeader const& header);

/// \brief The header of a k_snapshot_part datagram; decode(encode(h, d)) == h for every h that
///   meets encodeSnapshotPart's \pre.
/// \throws std::runtime_error when the datagram is not k_snapshot_part, ends inside the header
///   (the rounds base field included), has a flags bit set that names no defined field (bits 2-7
///   in this build), has flags bit 1 set without bit 0, a malformed varint, a map_generation
///   above UINT32_MAX, count 0, or index >= count.
[[nodiscard]] SnapshotPartHeader decodeSnapshotPartHeader(std::vector<std::byte> const& datagram);
```

`src/unbound/net/snapshot_baselines.hpp`:

```cpp
/// \brief The delta base of a snapshot part whose header names a rounds base: `base` with its
///   projectile and explosion sections (RecordSection::k_projectiles, k_explosions) replaced by
///   those of `rounds`; head, tail and every other section are `base`'s. Pure.
[[nodiscard]] SnapshotRecords withRoundSections(SnapshotRecords base,
                                                SnapshotRecords const& rounds);

// SnapshotBaselines::decodeParts, \detail replaces "The base records are ... no base tick." with:
///   All parts must agree on tick_ns, base_tick_ns, rounds_base_tick_ns, actions_received and
///   count, and have distinct indices. The base records are SnapshotRecords{} when the header has
///   no base_tick_ns; else the baseline held for base_tick_ns, and when the header also has
///   rounds_base_tick_ns, withRoundSections(that baseline, the baseline held for
///   rounds_base_tick_ns). Returns nullopt when base_tick_ns or rounds_base_tick_ns names a
///   tick with no baseline held.
// \throws: "the headers disagree" now includes rounds_base_tick_ns. decode() follows decodeParts.
```

`src/unbound/net/snapshot_intake.hpp`, Doxygen deltas:

```cpp
// add(): "or when the part's count, base_tick_ns, rounds_base_tick_ns or actions_received
//   differ from a held part of the same tick."
// takeNewest(): "a tick without part 0 or whose base or rounds base is not held is skipped and
//   kept".
// rememberComplete(): "A complete tick whose parts do not decode, or whose base or rounds base
//   is not held, is forgotten without being remembered or returned."
```

`src/unbound/server/game_host.hpp`, `k_full_snapshot_period` Doxygen, new paragraph after "Delta rule":

```cpp
/// \detail Rounds base, per joiner: every counted ack (a k_snapshot_ack for a tick of the last
///   64 cadence snapshots sent to that joiner since its Hello or the last changeMap) marks that
///   tick acked, whether or not it is newer than the joiner's current acked tick. A FULL snapshot
///   whose base (Delta rule) is a tick that joiner was sent LEAN also names, as the parts'
///   rounds_base_tick_ns, the newest tick F that joiner was sent FULL (a full sent lean for size
///   counts as lean), has acked, and that is still among the host's last 64 cadence ticks, when
///   there is one. Its parts then encode against withRoundSections(the base's records as that
///   joiner was sent them, F's records), which give it every projectile and explosion record
///   of F. A lean snapshot, a full one without a base or whose base was sent full, a full one
///   with no such F, and a full one re-sent lean for size name no rounds base. Every part of one
///   snapshot carries the same header fields but index. So the world a joiner decodes is still
///   viewedBy(host state at T, its agent id), and every rounds base it is sent names a tick it
///   remembered and still holds.
```

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `3f0aabf` (wire-transport-c adds no target these depend on):
- `//src/unbound/net:messages`: 212 (94 direct includers). One defaulted field, one constant's value and Doxygen, in step 1 on its own commit. Every existing designated initializer of `SnapshotPartHeader` (`game_host.cpp:2008-2014`, tests) omits the new field, which is declared last, so they still compile.
- `//src/unbound/server:game_host`: 64. A private struct member and Doxygen only, in step 3.
- `//src/unbound/net:snapshot_baselines`: 26 (step 2). `//src/unbound/net:snapshot_intake`: 24 (private struct, Doxygen; step 2).
- `tests/stress/stress_client.hpp`: a private signature (step 4).
- Size: 10 changed files in 3 modules (net, server, tests/stress), about 80-110 coder turns. The key change lives in PLAN-wire-snapshot-a, so each part stays under the size limit.

### Derived data

- Kernel identity hashes: unchanged (no sim or `serializeWorldState` change). `kernel_identity_test.cc` is not edited.
- `k_snapshot_format_version`: unchanged.
- Replay layout: unchanged (parts are never recorded; decoded worlds are byte-identical).
- Net message layout: changes (`net/messages.cpp`, the part header's flags bit 1 and field 1, `k_snapshot_part_header_max_bytes`). This breaks cross-build snapshots: a client built before this part rejects every header that names a rounds base (bit 1 reserved), so it drops every such full and its rounds stop updating. This plan appends no `k_game_versions` row and needs none: no playtest build is handed out until the whole series has merged. The orchestrator cuts one row after PLAN-wire-renumber, the last net-layout change, per `docs/ORCHESTRATION.md` "Game version cut". That row also covers what is already on `main` (snapshot format 86, shifted verdict reason bytes).
- Stress tally numbers taken before this part are not comparable for full snapshots (`delta_part_bytes` of the projectile and explosion sections drop by design).

## Acceptance criteria

1. `SnapshotPartHeader` has `rounds_base_tick_ns` declared after `map_generation`. `encodeSnapshotPart`/`decodeSnapshotPartHeader` round-trip it as optional field 1 (flags bit 1, zigzag varint of the wrapped difference, after `map_generation`) in every presence combination the `\pre` allows. Decode throws on bit 1 without bit 0 and on bits 2-7. `k_snapshot_part_header_max_bytes` is `1 + 1 + 4 * k_max_varint_bytes + 1 + 1 + 5`. `snapshotPartHeaderBytes` counts the field. The Doxygen of all four matches the API sketch. The messages.hpp/.cpp diff has no fixed-layout coding of the field.
2. `withRoundSections` exists in `snapshot_baselines.hpp` with the sketch's contract.
3. `SnapshotBaselines::decode`/`decodeParts` compose the base as specified, return nullopt when the rounds baseline is not held, and throw when parts disagree on the rounds base.
4. `SnapshotIntake` treats the rounds base as specified in add, takeNewest and rememberComplete (Doxygen updated).
5. `GameHost` names the rounds base by exactly the rule in the `k_full_snapshot_period` Doxygen. `SentSnapshot::acked` is set by every counted ack. A lean re-encode for size names none. The composition swaps sections through an RAII helper and copies nothing in the `base_swap` path. Each encode's part budget is `k_max_whole_payload_bytes - snapshotPartHeaderBytes` of the header it sends.
6. `tallyDelta` uses the composed base whenever the header names a rounds base.
7. The diff does not touch `kernel_identity_test.cc`, `serialization.*`, `record_delta.*`, `replay/` or `unbound/common/game_version.hpp`.
8. Existing host snapshot tests (`src/unbound/server/snapshot_delta_test.cc`, `snapshot_parts_test.cc`) stay green or are retargeted only where they pin a full snapshot's header to "no rounds base". Only wire-transport-c's "reserved flags bit 1 rejected" case in the messages tests is retargeted (bit 1 alone now throws only without bit 0; bits 2-7 keep their cases). The commit message lists every retargeted test.

## Test contract

`encodeSnapshotPart` / `decodeSnapshotPartHeader`:
- Round trip with (no base, no rounds), (base, no rounds), (base, rounds), for tick 0, a typical match tick, negative ticks, INT64_MAX and INT64_MIN. A rounds base equal to, older than or newer than the tick or the base tick round-trips as given (the header does not order them). So does a rounds base at the opposite int64 extreme from the tick (the difference wraps). Every other header field round-trips unchanged next to it.
- `snapshotPartHeaderBytes` equals the datagram size minus the delta size in every case above, is the same for any index and count, and is at most `k_snapshot_part_header_max_bytes`. An extreme header with base and rounds base both at the opposite extreme from the tick, `actions_received` = UINT64_MAX - 1 and generation UINT32_MAX attains it. A header naming a rounds base is larger than the same header without one.
- The field sits after `map_generation`: for a header with a rounds base, the prefix up to and including the generation varint equals the bytes of the same header without the rounds base, except the flags byte, whose bit 1 is set.
- Rejections (`std::runtime_error`): flags bit 1 set and bit 0 clear; bit 1 set with the field missing (the datagram ends after the generation); bit 1 set with a malformed (11-byte) field varint; each of bits 2-7 set (one case each). A rounds base without a base passed to encode violates `\pre` (undefined, not tested).

`withRoundSections(base, rounds)`:
- The result's projectile and explosion sections equal `rounds`'; head, tail, agents, deployables, flags and rubber patches equal `base`'s.
- `rounds` with empty round sections empties the result's; `base` with round sections has them replaced, not merged.
- `rounds` whose head, agents or tail differ from `base`'s leaves those of `base` in the result.
- Size relation (the reason for the plan): for a target T whose rounds are F's rounds stepped at least 10 ticks forward and a lean A, `encodeRecordDelta(withRoundSections(A, F), T).size() < encodeRecordDelta(A, T).size()`, and both decode to T.

`SnapshotBaselines::decodeParts`:
- Base and rounds base both held: decodes exactly the target the parts were encoded from against `withRoundSections`.
- Rounds base named but not held, base held: nullopt. Base not held, rounds held: nullopt.
- Two parts of one tick disagreeing only on the rounds base: throws.

`SnapshotIntake`:
- `add` of a part disagreeing on the rounds base with a held part of its tick throws, and the part is not held.
- `takeNewest` skips and keeps a tick whose rounds base is not held; once the rounds tick is remembered (same intake), the tick decodes.
- `rememberComplete` forgets, without returning, a complete tick whose rounds base is not held. It remembers one whose rounds base is a tick remembered earlier in the same call.

`GameHost` (through `LoopbackLink` and `TestSnapshotReceiver`, as `snapshot_delta_test.cc` does). Use `GameHost::k_full_snapshot_period` by name.
- A joiner that acks every remembered tick: from the second full on, every full whose base tick was sent lean names a rounds base. That rounds base equals the newest full tick the joiner had acked before that send, and is older than the base tick. Every decoded world equals `viewedBy(host state at its tick, joiner agent)` (the `snapshot_delta_test.cc:594` helper).
- No lean ever names a rounds base. No full whose base was sent full names one. A joiner that acks only lean ticks never gets one.
- Reordered acks: the joiner acks a lean tick, then the older full tick. The next full names that full.
- After `changeMap` and after a new Hello: no full names a rounds base until a full of the new session is acked.
- An acked full older than the last 64 cadence ticks is never named: ack only one full, then only leans for more than 64 cadence ticks.
- The size fallback (`SnapshotSizeFallbackTest` setup): a full re-sent lean names no rounds base, and the next deltas decode.

Smoke: `GameHost` with two bots firing disc launchers and mortars at each other on a fixture map (or scripted fire, as `src/unbound/net/moving_fire_smoke_test.cc`). One joiner on a `LoopbackLink` (`latency_ticks = 3`, `jitter_ticks = 1`, `drop_probability = 0.01`: about 60-80 ms round trip, reordering and 1 % loss) acks every remembered tick for 6 s of host time. At least one full names a rounds base. Every applied complete snapshot equals `viewedBy(host state at its tick)`. The receiver never stalls: the newest applied tick advances at least once per 200 ms of host time after the first second.

Must not be tested: byte counts of real snapshots, the literal 49 or typical header sizes, the stagger phase values, the RTT at which F ages from 200 ms to 400 ms.

## Playtest steps

Fold one check into P-NET-24 (Delta snapshots on a real link), as a sub-bullet:
- Rounds against the acked full (same setup; B over the Internet with the port forwarded, 60 ms or more round trip): A and the bots fire disc launchers, mortars and grenade launchers without pause for 2 minutes, B watching from 30-60 m. A throws rubber at least 3 times where B can see it. Correct: every remote round B sees flies one continuous path from its muzzle to its blast, each blast plays once, rubber patches stay until they fade, and B's world never freezes. Wrong: rounds blink, jump back or vanish five times a second; a blast plays twice or never; B's world freezes for half a second or more during the barrage.

Supersedes no step.

## Sequencing

1. `messages.hpp/.cpp`: the header field as optional field 1 (flags bit 1 lifted from the reserved set, encode, `snapshotPartHeaderBytes`, decode and its bit-1-without-bit-0 rejection), `k_snapshot_part_header_max_bytes` raised by one `k_max_varint_bytes`, Doxygen as in the API sketch; retarget wire-transport-c's reserved-bit-1 case in the messages tests. Builds alone (the field defaults to empty; nothing sets it yet). Own commit (212 rdeps).
2. `snapshot_baselines.hpp/.cpp` (`withRoundSections`, decode composition and agreement) and `snapshot_intake.hpp/.cpp` (agreement, `CompleteDecode`, reuse check, Doxygen). Builds and the tree stays green (no host sends a rounds base yet).
3. `game_host.hpp/.cpp`: `SentSnapshot::acked`, ack marking, `RoundSectionsSwap`, F selection, header field, lean-fallback rule, Doxygen. Retarget any host test that pins "no rounds base".
4. `stress_client.hpp/.cpp`: `tallyDelta` on the composed base.

Not parallel with PLAN-wire-transport-a/b/c/d (the same header, `messages.*`, `game_host.*`), PLAN-actions-in-inputs-a/b/c (`game_host.*`; part c adds header field 2 after this one) or PLAN-wire-renumber (`messages.*`, `game_host.*`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; the "F is held" argument recomputed from the 64/64 depths.
- [x] Every "Current state" claim is cited from code read at `02e1df8`.
- [x] No geometric premise; the base-holding premise is a test (GameHost cases, smoke).
- [x] Playtest folded into P-NET-24, absolute terms, none superseded.
- [x] No new dependency edge.
- [x] Blast radius: `bazel query` rdeps counts measured at `3f0aabf`.
- [x] Simulation untouched; kernel hash unchanged.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty (no version row in this plan; the orchestrator's row after PLAN-wire-renumber covers it).

## Out of scope / follow-ups

- Full snapshots without predictable remote rounds: the joined client feeds them from fire events and snapshots never overwrite them (`docs/status/network.md` line 7). If nothing else on the client reads them, fulls could leave them out, a larger cut than this base change. Needs a read of every client consumer of snapshot rounds first (audit plan B "N77 b").
- Measure after merge (orchestrator or developer): `tests/stress` at 31 clients `--ping 60 --jitter 10 --loss 1 --tally` with real fire, before and after: snapshot bytes per client per second, `delta_part_bytes` of projectiles and explosions, and the `[serve] tick` average on cadence ticks.
