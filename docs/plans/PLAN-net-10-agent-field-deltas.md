# PLAN-net-10-agent-field-deltas: agent entries as field residuals in the record delta

Status: ready
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md ("this should make the state leaner again"); the netcode review in `PLAN-runway.md` (decided with the developer: 32 players now, nothing that blocks 64, every agent to every client, the fix is the size of each record).
Concept sources: guidance/unbound - netcode.csv rows "doctrine / filter-based approach (server): server receives incremental updates (often) + state-snapshots (not so often) …" and "(user): local filter gets updated continuously with local input and as often as possible by server data". No `guidance/deviation-*.md` or `under-playtest-*.md` touches them yet; the exact-sim deviation is drafted in `PLAN-runway.md` and not yet added by the developer, and this plan does not depend on it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Agent records are about 80 % of every delta snapshot. At 32 clients a public entry costs 36.9 B, an owner entry 46.2 B, and a lean delta 1,211 B, of which 61 % span two datagrams. At 64 clients those figures are 37.4 B, 46.7 B and 2,425 B (net-9 probe, `main` `d02d470`). The record delta compares an agent's bytes with XOR, so a moving agent pays for every changed low byte of its position and velocity. This plan adds a second coding for agent entries: per wire field, the arithmetic difference to the base value, and for the position the difference to where the base body would be after the elapsed ticks. The coding exists only in `sync`; `PLAN-net-11` switches the wire to it and measures it. It is the first step of the snapshot cut the developer chose ("delta, then parts"). The independent snapshot parts follow as net-12.

## Scope

- In:
  - `readSnapshotHead`: the sections and tick of a snapshot head;
  - `agentRecordLayout`: an agent record cut into its fixed-width wire fields, with the indices of its position and velocity;
  - `AgentEntryCoding` with `k_bytes` (today's format, byte for byte) and `k_fields` (agent entries as field residual bodies when that is not longer), as a defaulted last parameter of `encodeRecordDelta`/`decodeRecordDelta`.
- Out:
  - any caller passing `k_fields` (game host, `SnapshotBaselines`, stress tally): that is net-11;
  - field residuals for projectile, deployable or flag records;
  - predicting anything but the position (velocity, count-up timers, `prev_position`): see follow-ups;
  - any change to `serializeWorldState` bytes, the snapshot version, the replay format or the kernel hash.

## Current state

- `src/unbound/sync/record_delta.hpp` holds the format of `encodeRecordDelta(base, target)` and `decodeRecordDelta(base, delta)`: `delta := body(head) section*6 body(tail)`, each section `varint count` and, per target record, `varint key, body`. `body := varint marker`: marker 0 means the record equals its base record; marker m ≥ 1 means L = m − 1 bytes, written as tokens of zero runs and XOR literal runs against pad(base). The loops are in `record_delta.cpp:143-189`. The BUILD deps are `:snapshot_records` and `:varint` (`src/unbound/sync/BUILD.bazel:156-164`).
- Callers:
  - `GameHost::sendSnapshotTo` (`src/unbound/server/game_host.cpp:1122`);
  - `SnapshotBaselines::decode` (`src/unbound/net/snapshot_baselines.cpp:26`);
  - the stress tally (`tests/stress/traffic_tally.cpp:55-83`);
  - tests: `record_delta_test.cc`, `per_viewer_test.cc`, `snapshot_baselines_test.cc`, `messages_test.cc`, `game_host_test.cc` and `traffic_tally_test.cc`.

  This plan changes none of their calls, because the new parameter defaults to `k_bytes`.
- Agent record bytes:
  - `putPlayer` (`serialization.cpp:809-822`) writes `u64 agent_id, u64 projectiles_spawned, u8 suit, u8 team, [loadout], body, vitals, slots, arm, grapple, melee, look`.
  - `putBody` (`:608-625`) starts with position (three i64 mm), then `prev_position` (owner fields only), then velocity (three i64 mm/s).
  - With `k_per_viewer`, a form byte comes first (`putAgentRecordForm`, `:844-853`).
  - Every field is a fixed-width little-endian integer read by `Reader` (`:71-106`; `u16`/`u32`/`u64` are built from repeated `u8()` calls).
  - The agent loop of `deserializeWorldState` (`:1394-1409`) reads the form byte (rejecting values above 1), then `getPlayer(r, with_loadouts, form == 1)`.
  - The head is `u32 magic, u8 version, u8 sections, i64 tick, …` (`snapshotRecords`, `:1305-1313`).
  - `k_inventory_slot_count = 6` (`unbound/game/loadout.hpp:42`) and `k_rope_max_pivots = 2` (`unbound/state/rope.hpp:30`), so a record has about 90 to 110 fields.
- Agent ids are handed out from 1 upward (`game_server.cpp:210`), so a key costs 1 varint byte.
- The sim updates velocity first and then position from the new velocity (`src/unbound/physics/physics_world.hpp:270-275`, "before position integration"). `k_physics_tick_ns` is `unbound/kinematics/tuning.hpp:23`, `k_max_wire_speed_mm_s = 2^31` is in `serialization.hpp`, and `zigzag`/`unzigzag` are in `src/unbound/sync/varint.hpp:26-35`.
- STATUS "Netcode and prediction" describes the delta and the net-9 numbers. Open issues in the area: 26-10-26-03 (large fulls under loss; addressed by net-12, not here), 26-11-04-05 (`deserializeWorldState` contract gaps; unaffected), 26-11-04-06 (stress harness under ping; unaffected).

## Design

### Where the code goes

All changes are in `src/unbound/sync`:
- `serialization.hpp/.cpp` gain two read-only helpers;
- `record_delta.hpp/.cpp` gain the coding;
- `record_delta`'s BUILD gains the deps `:serialization` and `//unbound/kinematics:tuning`. Both are allowed (`sync -> sync`, and `sync -> kinematics` at `scripts/dependency_rules.txt:551`), and `serialization` does not depend on `record_delta`, so there is no cycle.

No new target. `SnapshotHead`, `WireField` and `AgentRecordLayout` stay in `serialization.hpp`: `SnapshotHead` names `SnapshotSections`, which lives there, and no consumer needs the data without the functions.

### Field residuals

For an agent entry with a base record B (the first base record with the key) and target record T, with `k_fields`:
1. **Marker 0** when T equals B (unchanged).
2. Otherwise, the entry is **eligible** when both heads read (`readSnapshotHead`) and `agentRecordLayout(head sections, ·)` gives equal `fields` for B and T. The layout changes only with:
   - a form or loadout-bit change;
   - an optional field appearing or disappearing (`last_damage`, `switched_at`, `laser_mark`, the aim target);
   - a pivot count change.

   For an eligible entry the encoder builds both bodies and writes the **field body** (marker 1) when it is not longer than the **byte body**. The byte body is today's tokens against B with marker L + 2.
3. Otherwise, the byte body with marker L + 2.

So with `k_fields` an agent entry costs at most 1 byte more than with `k_bytes`, and the extra byte occurs only where varint(L + 2) is one byte longer than varint(L + 1).

**Field body.** It is the existing token grammar, against an empty base, over a residual image R with |B| bytes. Each field of B's layout (offset o, width w) holds zigzag(d) little-endian, where d is (T's value − predicted value) mod 2^(8w) read as signed. An unchanged field is all zero bytes, so it costs nothing inside a zero run; a small change costs a token byte plus one literal byte. Reusing the token code means no new grammar for runs.

**Prediction.** Every field predicts B's value, except the three position components. For those, p = B.pos + ((k − 1)·B.vel + (k + 1)·T.vel) / (2·R_tps), truncated toward zero, where:
- k is the number of whole ticks between the two heads;
- R_tps = 1e9 / `k_physics_tick_ns` = 100.

This is exact for a velocity that changes linearly over k velocity-then-position ticks. The derivation: Σ_{i=1..k} v_i·h with v_i = v_B + (i/k)(v_T − v_B) gives (h/2)((k − 1)v_B + (k + 1)v_T).

**When the position is not predicted** (q = 0):
- the target tick is not after the base tick;
- the difference is not a whole multiple of the tick;
- k > `k_max_extrapolated_ticks` = 1024;
- either velocity component exceeds `k_max_wire_speed_mm_s`.

The limit 1024 is an engineering choice: it is above the 320 ticks the host ring spans (64 cadence snapshots at 20 Hz), and it keeps |(k − 1)·v_B + (k + 1)·v_T| ≤ 2^31·2050 < 2^43, so nothing overflows. The decoder rebuilds every non-position field first, then the positions, from the velocity it has just rebuilt.

**Expected effect.** This is an estimate; net-11 measures it.
- A moving public entry today pays about 3 to 4 B per position axis and per velocity axis (token plus 2 to 3 changed low bytes, 9 when a sign flips) plus the marker's 2 B.
- With field residuals, position costs about 2 B per axis (token plus one literal: the residual is jerk, rounding and contact, a few mm) and velocity about 2 to 3 B per axis. The marker is 1 B.
- Estimate: about 25 to 30 B per public entry instead of 37.
- At 32 clients that makes a lean about 0.9 to 1.0 KB instead of 1.2 KB, so a single datagram.
- At 64 clients a lean stays near 1.8 KB, which is why net-12 (parts) follows.

**Cost.** The encoder lays out B and T (one traced parse each) and builds two bodies per changed agent entry, about 2 to 3 times today's work per entry. At 64 clients that is about 82 k entries per second. Net-11 reports the tick budget; per-tick memoization is a follow-up.

### Implementation notes (coder)

- Make `Reader` read from a `std::span<std::byte const>` (callers pass vectors unchanged). Give it an optional trace (`std::vector<WireField>*`). Each of `u8`, `u16`, `u32` and `u64` reads its bytes in one place and appends one `{offset, width}` when tracing; `i8`, `i16`, `i32`, `i64`, `f64` and `boolean` go through them, so every primitive read is exactly one field.
- `agentRecordLayout` runs the agent part of the `deserializeWorldState` loop on the record with a trace:
  - the form byte under `k_per_viewer` (> 1 → nullopt);
  - then `getPlayer(r, with_loadouts, owner_fields)`;
  - no expiry conversion;
  - bytes left → nullopt;
  - any `std::runtime_error` → nullopt.

  `position` = (form byte ? 1 : 0) + 4 + (`k_loadouts` ? number of loadout weapons : 0); `velocity` = `position` + (owner fields ? 6 : 3). The tester's read-back relation catches drift.
- In `encodeRecordDelta` with `k_fields`, lay out each base agent record at most once per call (index by position in the base section).
- Wrapping arithmetic: compute every field difference in `std::uint64_t` and mask to `8w` bits. Compute the tick difference without signed overflow (compare first, subtract in unsigned).

### Public API sketch

`src/unbound/sync/serialization.hpp` (additions):

```cpp
/// \brief The sections byte and tick a snapshot head (SnapshotRecords::head) carries.
struct SnapshotHead {
    SnapshotSections sections = SnapshotSections::k_agents_only;
    std::int64_t tick_ns = 0;
    bool operator==(SnapshotHead const&) const = default;
};

/// \brief Reads the sections and tick of `head`.
/// \detail A head starts `u32 magic, u8 version, u8 sections, i64 tick_ns` (little-endian; the
///   tick at byte offset 6). Returns nullopt when `head` is shorter than 14 bytes, its magic is
///   not the one serializeWorldState writes, or its version byte is not
///   k_snapshot_format_version. `sections` is the byte as written (bits this build does not know
///   are kept); bytes past offset 14 are not read. For every state, sections and owner,
///   `readSnapshotHead(snapshotRecords(state, sections, p, owner).head)` is
///   `SnapshotHead{sections, toNanos(state.tick)}`. Pure.
[[nodiscard]] std::optional<SnapshotHead> readSnapshotHead(std::span<std::byte const> head);

/// \brief One fixed-width little-endian integer of a serialized record.
struct WireField {
    /// Byte offset in the record.
    std::uint32_t offset = 0;
    /// 1, 2, 4 or 8.
    std::uint8_t width = 0;
    bool operator==(WireField const&) const = default;
};

/// \brief An agent record cut into its wire fields.
struct AgentRecordLayout {
    /// Every field in byte order: the first at offset 0, each next one at the previous offset
    /// plus its width, the last ending at the record's size.
    std::vector<WireField> fields;
    /// Index in `fields` of body.position.x; .y and .z are the next two.
    std::size_t position = 0;
    /// Index in `fields` of body.velocity.x; .y and .z are the next two.
    std::size_t velocity = 0;
    bool operator==(AgentRecordLayout const&) const = default;
};

/// \brief `record` cut into the fields deserializeWorldState reads for one agent record of a
///   snapshot with `sections`; nullopt when it is not exactly one such record.
/// \detail One field per primitive read: a u8, i8 or bool is width 1, a u16 or i16 width 2, a
///   u32 or i32 width 4, a u64, i64 or tick width 8. So a point or velocity is three width-8
///   fields, a normal three width-2 fields, and an optional tick or point a width-1 presence field
///   followed, when present, by its fields. With k_per_viewer the first field is the form byte
///   and the rest follow that form (the owner form has prev_position between position and
///   velocity, so `velocity == position + 6`; the public form has `velocity == position + 3`);
///   without it, the owner-form fields without a form byte. k_loadouts adds the loadout's weapon
///   bytes before the body. k_expiry_ticks changes no field: the same state with and without it
///   has the same layout, and no expiry check is applied. The field values are not part of the
///   result. For every record r in `snapshotRecords(state, sections, p, owner)`'s agent section,
///   `agentRecordLayout(sections, r.bytes)` has a value, and the three i64 at `position` and at
///   `velocity` are the agent's position (mm) and velocity (mm/s) as written.
///   nullopt when: a read runs past the end of `record`; a value is one deserializeWorldState
///   rejects in an agent record (form byte above 1, suit, team, weapon or other enum bytes out
///   of range, a coordinate or speed beyond its wire bound, a bool byte above 1 where the decode
///   rejects it, a negative countdown, a pivot count above capacity); or bytes are left after the
///   record. Pure.
[[nodiscard]] std::optional<AgentRecordLayout> agentRecordLayout(
    SnapshotSections sections, std::span<std::byte const> record);
```

`src/unbound/sync/record_delta.hpp` (additions and changed declarations; the existing format Doxygen stays and describes `k_bytes`):

```cpp
/// \brief How encodeRecordDelta and decodeRecordDelta write the entries of the agent section
///   (RecordSection::k_agents). The head, the tail and every other section are written the same
///   way under both.
enum class AgentEntryCoding : std::uint8_t {
    /// Agent entries as every other section's: marker 0, or marker m >= 1 with L = m - 1 bytes
    /// by tokens.
    k_bytes,
    /// Agent entries: marker 0 as k_bytes; marker 1 a field body; marker m >= 2 L = m - 2 bytes
    /// by tokens (a byte body).
    k_fields,
};

/// \brief The most whole ticks between a base and a target head over which k_fields
///   extrapolates an agent's position.
inline constexpr std::int64_t k_max_extrapolated_ticks = 1024;

/// \brief Encodes `target` as edits against `base`, record by record, each record matched to the
///   base record with the same key in the same section.
/// \detail (Existing format paragraph unchanged; it is the k_bytes format.)
/// \detail With `agent_coding` == k_fields, each agent entry with target record T is written as:
///   - when its key has a base record B (the first with that key in the base's agent section)
///     and T equals B: marker 0;
///   - else when the entry is eligible (below) and the field body's length (1 for marker 1 plus
///     its tokens) is at most the byte body's length (varint(L + 2) plus the tokens k_bytes
///     writes against B, L = |T|): marker 1 followed by the field body;
///   - else the byte body: varint(L + 2) followed by the tokens k_bytes writes (against B, or
///     against empty when the key has no base record).
///   Eligible: B exists, readSnapshotHead(base.head) and readSnapshotHead(target.head) both have
///   a value, and agentRecordLayout(base head's sections, B) and agentRecordLayout(target head's
///   sections, T) both have a value with equal `fields`.
///   Field body := tokens (the grammar and canonical form above) of the residual image R against
///   an empty base, until exactly |B| bytes exist. R has |B| bytes; for every field f of B's
///   layout (offset o, width w bytes): t = the unsigned little-endian value of T's bytes
///   [o, o + w), p = the prediction of f, d = (t - p) mod 2^(8w) read as a w-byte two's
///   complement value, and R's bytes [o, o + w) = zigzag(d) (varint.hpp; below 2^(8w))
///   little-endian. A field equal to its prediction is w zero bytes of R.
///   Prediction: B's value of the field, except for the three position fields
///   (layout.position + a, a = 0, 1, 2): p = (B.pos_a + q_a) mod 2^64 with
///   q_a = ((k - 1) * B.vel_a + (k + 1) * T.vel_a) / (2 * (1e9 / k_physics_tick_ns)), divided
///   truncating toward zero, where pos_a and vel_a are the signed i64 values of the position and
///   velocity fields (layout.velocity + a) and k = (target tick_ns - base tick_ns) /
///   k_physics_tick_ns from the two heads. q_a = 0 unless the target tick is after the base tick,
///   their difference is a whole multiple of k_physics_tick_ns, k <= k_max_extrapolated_ticks,
///   and |B.vel_a| and |T.vel_a| are both at most k_max_wire_speed_mm_s. (q is the travel of a
///   body whose velocity changes linearly from B's to T's over k velocity-then-position ticks.)
///   Consequences: an entry costs at most one byte more than under k_bytes, so
///   `encodeRecordDelta(b, t, k_fields).size() <= encodeRecordDelta(b, t, k_bytes).size()` plus
///   the number of agent entries of t; when a head does not read, every agent entry is marker 0
///   or a byte body. A record equal to its base costs its key varint plus one byte under both
///   codings, so the identical-records formula above holds for both. Deterministic.
/// \pre as today (record and rebuilt-size limits), for both codings.
[[nodiscard]] std::vector<std::byte> encodeRecordDelta(
    SnapshotRecords const& base, SnapshotRecords const& target,
    AgentEntryCoding agent_coding = AgentEntryCoding::k_bytes);

/// \brief Rebuilds the target of encodeRecordDelta(base, target, agent_coding) from `base` and
///   the delta: `decodeRecordDelta(b, encodeRecordDelta(b, t, c), c) == t` for both codings and
///   every b and t within the encoder's precondition.
/// \detail (Existing paragraph unchanged for k_bytes.) With k_fields, an agent entry's marker 1
///   needs the base record B (first with the key), readSnapshotHead of base.head and of the
///   already decoded target head, and agentRecordLayout(base head's sections, B); R is rebuilt
///   by tokens against an empty base until |B| bytes exist (|B| charged against
///   k_max_rebuilt_snapshot_bytes before it is allocated); every field but the positions is
///   t = (p + unzigzag(z)) mod 2^(8w), with z the w-byte unsigned value of R at the field;
///   the positions come last, with T's velocity the one just rebuilt. Marker m >= 2 is a byte
///   body of L = m - 2. A delta decoded with the other coding than it was encoded with is
///   memory-safe and either throws or returns some records.
/// \throws std::runtime_error as today, and with k_fields also on an agent entry's marker 1 when
///   its key has no base record, either head does not read, or the base record has no layout.
[[nodiscard]] SnapshotRecords decodeRecordDelta(
    SnapshotRecords const& base, std::vector<std::byte> const& delta,
    AgentEntryCoding agent_coding = AgentEntryCoding::k_bytes);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 126 |
| `src/unbound/sync/record_delta.hpp` | `//src/unbound/sync:record_delta` | 53 |

`serialization.hpp` gets an additive change in step 1, a commit of its own. `record_delta.hpp` follows in step 2.

Size: 5 files (two headers, two `.cpp`, one BUILD), one module, about 80 to 110 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Snapshot format version 75 | Unchanged. `serializeWorldState` and the record bytes are untouched. |
| Kernel hash | Unchanged. |
| Replay format 5 | Unchanged. Replays store world keys and byte deltas, never record deltas: `sendSnapshotTo` sends with `m_link->sendTo`, not `feedRecord` (`game_host.cpp:1130`). |
| Wire | Unchanged: nothing passes `k_fields` until net-11. |
| STATUS and MAP | The orchestrator adds one sentence to the `sync/record_delta` description. |

## Acceptance criteria

1. `serialization.hpp` declares `SnapshotHead`, `readSnapshotHead`, `WireField`, `AgentRecordLayout` and `agentRecordLayout` with the sketch's Doxygen. `k_snapshot_format_version` is still 75.
2. `record_delta.hpp` declares `AgentEntryCoding`, `k_max_extrapolated_ticks = 1024`, and both functions with a last parameter `agent_coding` defaulting to `k_bytes`, with the sketch's Doxygen.
3. `k_bytes` output is byte-identical to today's. Every existing test in `src/unbound/sync`, `src/unbound/net`, `src/unbound/server` and `tests/stress` passes unchanged.
4. `src/unbound/sync/BUILD.bazel`: `record_delta` deps include `:serialization` and `//unbound/kinematics:tuning`. `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.
5. The diff touches only `src/unbound/sync/` (plus tests the tester adds there). `game_host.cpp`, `snapshot_baselines.cpp` and `traffic_tally.cpp` are unchanged.
6. The smoke test (test contract) passes: on stepped sim records, `k_fields` round-trips and is strictly shorter than `k_bytes`.
7. `tools/run_tests.sh` is green.

## Test contract

**`readSnapshotHead`**
- For several sections values (agents only; full | per_viewer | expiry_ticks; loadouts) and ticks (0, a positive multiple of the tick), a head from `snapshotRecords` reads as `{sections, toNanos(state.tick)}`.
- Boundaries: the head cut to its first 14 bytes still reads; cut to 13 bytes, nullopt; empty, nullopt.
- Rejects: byte 0 flipped (magic), nullopt; byte 4 (version) set to `k_snapshot_format_version + 1`, nullopt.

**`agentRecordLayout`**, for records from `snapshotRecords` of a sim-built world. Classes:
- public form; owner form without and with an aim target;
- no `k_per_viewer`; `k_loadouts`;
- grapple pivot count 0, 1 and `k_rope_max_pivots`;
- `last_damage` absent and present; `laser_mark` absent and present.

Relations:
- the fields tile the record (offset 0, contiguous, end at size), with every width in {1, 2, 4, 8};
- the three i64 at `position` and `velocity` read back the agent's position and velocity;
- `velocity − position` is 6 for the owner form and 3 for the public form;
- the same state with and without `k_expiry_ticks` gives equal `fields`;
- the same agent's public and owner records give unequal `fields`;
- the same agent's layouts with pivot counts 0 and 1 are unequal.

Rejects (nullopt):
- an empty record;
- a valid record cut by its last byte;
- a valid record plus one byte;
- the form byte set to 2 under `k_per_viewer`;
- the suit byte set to the suit count;
- a position component written as `k_max_wire_coordinate_mm + 1`.

**`encodeRecordDelta`/`decodeRecordDelta`**
- Both codings round-trip:
  - on the existing generic cases (arbitrary bytes, heads that do not read);
  - on per-viewer, expiry-tick records from a stepped world, base and target at ticks 5 ticks apart, in both orders, with an agent added, removed and reordered;
  - on an owner-form base against a public-form target of the same key (layouts differ: byte body).
- `k_bytes` equals the call without the argument.
- With heads that do not read, a changed agent entry of length L = 125 costs the same under both codings, and L = 126 costs exactly one byte more under `k_fields`.
- On any input, `size(k_fields) <= size(k_bytes) + number of agent entries of target`.
- **Prediction exactness.** Base record B is a hand-built agent with velocity components V that are multiples of 100 mm/s (positive, negative, zero), at tick t₀. The target is the same agent at tick t₀ + k·`k_physics_tick_ns`, position + V·k/100 mm, every other field equal. For k = 1, 5 and `k_max_extrapolated_ticks`, the entry costs varint(key) + 1 (marker) + 1 (token) + varint(|B| − 15), that is, an all-zero R.
- **Prediction off.** Each of the following makes the same moved target cost more than that, and still round-trip:
  - k = `k_max_extrapolated_ticks` + 1;
  - a tick difference of `k_physics_tick_ns` + 1 ns;
  - a target tick equal to the base tick;
  - a target tick before the base tick.
- **Field residual wrap.** A u8 field going 255 → 0 and an i16 going −32768 → 32767 round-trip.
- Decoder rejects (k_fields), each built by hand:
  - marker 1 on an agent entry whose key is not in the base section;
  - marker 1 when the base head is 13 bytes;
  - marker 1 when the base record is one byte (no layout);
  - marker 1 whose tokens run past |B|;
  - a rebuilt total over `k_max_rebuilt_snapshot_bytes` through marker-1 entries.
- A `k_fields` delta decoded with `k_bytes` either throws or returns records, and never crashes; assert only that no exception other than `std::runtime_error` escapes.

**Smoke.** Build a flat map (`makeFlatMap`) with four agents (`makeAgent`, ids 1 to 4, distinct x). Step it with `stepWorld` 15 ticks, agent 1 on `egoInput(t)` and the others on `botInput(t)`. Take `snapshotRecords(world, k_full | k_per_viewer | k_expiry_ticks, nullptr, 1)` at ticks 10 and 15. Then:
- `decodeRecordDelta(b, encodeRecordDelta(b, t, k_fields), k_fields) == t`;
- `encodeRecordDelta(b, t, k_fields).size() < encodeRecordDelta(b, t, k_bytes).size()`.

**Must not be tested:**
- typical residual sizes beyond the stated relations;
- the predictor's accuracy on real motion;
- the value 1024 as a literal (use the constant by name);
- internal helpers (`Reader` tracing).

## Playtest steps

None. Nothing on the wire changes; net-11 carries P-NET-28.

## Sequencing

1. **`serialization`:**
   - `Reader` on a span with an optional trace;
   - `SnapshotHead`, `readSnapshotHead`, `WireField`, `AgentRecordLayout`, `agentRecordLayout` in `serialization.hpp/.cpp`.

   Build `//src/unbound/sync/...`, run `tools/run_tests.sh`, commit. It is additive and green on its own; 126 dependents rebuild once.
2. **`record_delta`:**
   - the BUILD deps `:serialization` and `//unbound/kinematics:tuning`;
   - `AgentEntryCoding` and `k_max_extrapolated_ticks`;
   - the defaulted parameters and the Doxygen in `record_delta.hpp`;
   - the `k_fields` encode and decode in `record_delta.cpp`.

   `k_bytes` paths keep today's code. Run the merge gates and commit.

Runs in parallel with any plan that does not touch `src/unbound/sync`. Net-11 starts after this merges.

## Open questions

None.

## Out of scope / follow-ups

- net-11: pass `k_fields` on the wire (host, `SnapshotBaselines`, stress tally), probe at 32 and 64.
- net-12: independent snapshot parts, each at most `k_max_whole_payload_bytes`, so no snapshot fragments at 64 and a lost datagram costs only its agents (closes 26-10-26-03).
- Predictions beyond the position, if net-11's tally shows they matter:
  - `prev_position` of the owner record from T's position and velocity;
  - count-up timers (`spin_ns`, `charge_ns`, `laser_warmup_ns`) as base + elapsed.
- Host memo: the public entries of one target tick against one base tick are the same for every joiner with that base, so they could be encoded once per tick.
- Projectile records in fulls (about 2.1 KB per full at 64) are mostly new rounds with no base; rounds out of snapshots stays a design round with the developer.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (net-9 figures from the orchestrator's probe summaries; k bound and overflow margin recomputed).
- [x] Every "Current state" claim is cited from code read for this plan.
- [ ] Size premise probed: the 25 to 30 B per public entry is a derivation, not a measurement. The plan's correctness does not rest on it: every entry is at most 1 B longer by construction. Net-11 measures it.
- [x] Playtest and issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the shared-header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
