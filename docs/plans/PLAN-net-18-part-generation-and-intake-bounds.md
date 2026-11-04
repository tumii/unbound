# PLAN-net-18-part-generation-and-intake-bounds: parts name their map generation; the intake bounds what it holds

Status: ready
Pair: normal
Backlog source: issues `low-26-11-04-11-snapshot-intake-bounds.md` and `low-26-11-04-12-old-map-part-after-map-welcome.md`, both filed by net-13 and net-15 for the parts wiring; the netcode review in `PLAN-runway.md`.
Concept sources: guidance/unbound - netcode.csv row "movement: no instantanious movement (warping) possible due to approach …"; an old-map tick applied to a new map is such a warp. No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Snapshot parts (net-15) left three defects in how a client takes them in:
- **Old-map part applied to the new map.** A part of the old map that arrives after a map-change Welcome is applied to the new map. Its tick is far above the new map's, so the client then applies no new-map snapshot until the new clock passes it (26-11-04-12).
- **Unbounded bytes.** The intake bounds ticks and parts but not bytes. A reassembled part can be about 75 KB, so a hostile or broken host can make a client hold about 150 MB (26-11-04-11 a).
- **Re-created ticks.** A late duplicate part of a tick the intake already remembered is held again as a new tick and may be re-acked (26-11-04-11 b). The part header also accepts a nonzero base tick when it says there is none (26-11-04-11 c).

This plan puts the map generation into every part header and teaches the intake the generation, a per-part size bound and a "nothing at or below the newest remembered tick" rule.

## Scope

- In:
  - `SnapshotPartHeader::map_generation`, with the header growing from 28 to 32 bytes;
  - the header check for `has_base`;
  - `SnapshotIntake::setMapGeneration`, the size bound and the stale-tick rule;
  - the host writing the generation;
  - the session and the stress client setting the intake's generation at each Welcome;
  - closing 26-11-04-11 and 26-11-04-12.
- Out:
  - retiring `k_delta_snapshot` (net-19);
  - the Welcome's own world;
  - owner-first packing.

## Current state

- `SnapshotPartHeader` (`src/unbound/net/messages.hpp`, net-13) holds `tick_ns`, `base_tick_ns` (optional), `actions_received`, `index` and `count`.
  - The layout is the type byte, `i64 tick`, `u8 has_base`, `i64 base`, `u64 actions_received`, `u8 index`, `u8 count`.
  - `k_snapshot_part_header_bytes = 28`.
  - `decodeSnapshotPartHeader` rejects another type, a short datagram, has_base > 1, count 0 and index ≥ count. It ignores a nonzero base when has_base is 0.
- `SnapshotIntake` (`src/unbound/net/snapshot_intake.hpp/.cpp`):
  - holds parts of up to `k_max_ticks = 8` ticks;
  - `add` ignores a held (tick, index) and throws on disagreement with a held part;
  - `takeNewest(after_ns)`, `rememberComplete()`, `baselines()`, `heldTicks()`, `clear()`;
  - no byte bound and no memory of remembered ticks (26-11-04-11).
- Host: `GameHost::sendSnapshotTo` packs parts into `k_max_whole_payload_bytes − k_snapshot_part_header_bytes` and writes the header. `m_map_generation` (`game_host.hpp:760`, `mapGeneration()` `:581`) counts map changes and is already in every Welcome (`encodeWelcome`, `messages.hpp:299-302`).
- Session (`src/unbound/app/session.cpp`):
  - the Welcome case computes `new_generation` and `was_map_change` (`:2850-2856`);
  - it clears the intake and sets `last_applied_snapshot_ns = -1` on a reconnect or map change, else skips ticks up to the Welcome's world (`:2906-2918`, ISSUE 26-11-04-12 link);
  - parts go to `snapshot_intake.add` (`:2968-2971`).
- Stress client (`tests/stress/stress_client.cpp:380-392`) clears its intake and tallies on a new Welcome generation.
- `k_max_whole_payload_bytes = 1192` (`src/unbound/net/fragment.hpp:19`). The host never sends a part larger, except net-13's documented oversize part 0 on a deployable-heavy join.

## Design

### Header (`net/messages`)

- **Layout.** `u32 map_generation` is appended after `count`, so the header is 32 bytes and `k_snapshot_part_header_bytes = 32`. The host's part budget becomes 1192 − 32 = 1160 delta bytes; the probe shows parts with p95 1189 B, so the budget shrinks by 4 bytes per part and nothing else changes.
- **New reject.** `decodeSnapshotPartHeader` also rejects `has_base == 0` with a nonzero base field.

### Intake (`net/snapshot_intake`)

- **Generation.** `setMapGeneration(g)`: when `g` differs from the intake's generation (initially 0), it clears every held part, every baseline and the remembered-tick mark, then takes `g`. The same `g` changes nothing. `add` ignores, without throwing, a part whose header generation differs from the intake's.
- **Size bound.** `add` throws `std::runtime_error` for a datagram longer than `k_max_snapshot_part_bytes`, which is `k_max_fragments × k_fragment_chunk_bytes` (64 × 1185 = 75,840, the largest message `fragmentPayload` carries). So with `k_max_ticks = 8` and 255 parts per tick the intake can still hold up to about 155 MB in principle.

  To bound real memory, `add` also throws once the bytes held for one tick would exceed `k_max_snapshot_tick_bytes = 1 << 20` (1 MiB). That is the record delta's own rebuilt-size cap (`k_max_rebuilt_snapshot_bytes`), and a tick's parts never legitimately exceed what they rebuild to by more than their headers. So the intake holds at most 8 MiB.

  Engineering choice: a per-part limit of 1192 would reject the documented oversize part 0, so the limit is per tick.
- **Stale ticks.** `add` ignores a part whose tick is at or below the newest tick `rememberComplete` has returned since the last `clear()` or generation change. A baseline at or above it already exists, and an older tick is never applied.

### Host (`server/game_host`)

The part header carries `m_map_generation`.

### Session and stress client

At every Welcome, after the existing reconnect and map-change handling, the receiver calls `snapshot_intake.setMapGeneration(decodeWelcomeMapGeneration(datagram))` (the session already computes it at `:2850`). The `clear()` on a reconnect stays. On a map change, `setMapGeneration` does the clearing; the session keeps setting `last_applied_snapshot_ns = -1`. The ISSUE 26-11-04-12 link goes.

The stress client does the same, replacing its own clear on a new generation with `setMapGeneration`, and keeps clearing its tally maps.

### Public API sketch

`src/unbound/net/messages.hpp` (changed):

```cpp
struct SnapshotPartHeader {
    // (existing members)
    /// GameHost's map generation when the part was sent (as in the Welcome).
    std::uint32_t map_generation = 0;
};

/// \brief Bytes of a k_snapshot_part datagram before its delta.
inline constexpr std::size_t k_snapshot_part_header_bytes = 32;

/// \brief A k_snapshot_part datagram: the type byte, `i64 tick_ns`, `u8 has_base` (0 or 1),
///   `i64 base_tick_ns` (0 when has_base is 0), `u64 actions_received`, `u8 index`, `u8 count`,
///   `u32 map_generation` (little-endian, k_snapshot_part_header_bytes in all), then `delta`.
/// \pre header.count >= 1 and header.index < header.count; without a base tick the base field is
///   written as 0.

/// \throws std::runtime_error when the datagram is not k_snapshot_part, is shorter than
///   k_snapshot_part_header_bytes, has has_base other than 0 or 1, has has_base 0 with a nonzero
///   base field, count 0, or index >= count.
[[nodiscard]] SnapshotPartHeader decodeSnapshotPartHeader(std::vector<std::byte> const& datagram);
```

`src/unbound/net/snapshot_intake.hpp` (changed and added):

```cpp
/// \brief The longest k_snapshot_part datagram add() accepts: the largest message
///   fragmentPayload carries (k_max_fragments * k_fragment_chunk_bytes).
static constexpr std::size_t k_max_snapshot_part_bytes = k_max_fragments * k_fragment_chunk_bytes;
/// \brief The most bytes of part datagrams held for one tick (the record delta's rebuilt cap).
static constexpr std::size_t k_max_snapshot_tick_bytes = std::size_t{1} << 20;

/// \brief Holds one k_snapshot_part datagram.
/// \detail Ignored, without throwing: a part whose header map_generation differs from
///   mapGeneration(); a part whose tick is at or below the newest tick rememberComplete() returned
///   since construction, the last clear() or the last generation change; a part whose (tick,
///   index) is already held. Eviction when k_max_ticks ticks are held is as before.
/// \throws std::runtime_error as decodeSnapshotPartHeader; when the datagram is longer than
///   k_max_snapshot_part_bytes; when holding it would make its tick's held bytes exceed
///   k_max_snapshot_tick_bytes; or when the part's count, base_tick_ns or actions_received
///   differ from a held part of the same tick. A part that throws is not held.
void add(std::vector<std::byte> datagram);

/// \brief Takes the map generation parts must carry to be held. When `generation` differs from
///   mapGeneration(), first forgets every held part, every baseline and the newest remembered
///   tick (as clear()); the same generation changes nothing.
void setMapGeneration(std::uint32_t generation);

/// \brief The map generation parts must carry; 0 until setMapGeneration.
[[nodiscard]] std::uint32_t mapGeneration() const;

/// \brief Forgets every held part, every baseline and the newest remembered tick; keeps
///   mapGeneration().
void clear();
```

The `snapshot_intake` target gains the dep `//src/unbound/net:fragment`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 108 |
| `src/unbound/net/snapshot_intake.hpp` | `//src/unbound/net:snapshot_intake` | small |

Size:
- files: 8 (`messages.hpp/.cpp`, `snapshot_intake.hpp/.cpp`, `src/unbound/net/BUILD.bazel`, `game_host.cpp`, `session.cpp`, `stress_client.cpp`), plus two issue files deleted;
- modules: 4 (net, server, app, tests/stress);
- about 50 to 70 coder turns.

Four modules exceeds the limit. It stays one plan because the header layout is a wire change the host and both receivers must make together, and the edits outside `net` are one line each: the host writes the generation, and each receiver calls `setMapGeneration`.

### Derived data

| Item | Effect |
|---|---|
| Snapshot version, kernel hash, replays | Unchanged. |
| Wire | The `k_snapshot_part` header grows; old and new builds do not interoperate. |
| STATUS | The parts sentence notes the generation. |
| Issues | 26-11-04-11 and 26-11-04-12 close (files and links). |

## Acceptance criteria

1. The header, constant and reject are as sketched; the host writes `m_map_generation`.
2. `SnapshotIntake` has `setMapGeneration`, `mapGeneration`, the two size constants, the stale-tick rule and `clear`'s new sentence, as sketched.
3. The session and the stress client call `setMapGeneration` at every Welcome. `grep -n "26-11-04-1[12]" -r src tests docs/issues` is empty.
4. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**Header**
- Round-trip with `map_generation` 0, 1 and `UINT32_MAX`.
- The encoded size is `k_snapshot_part_header_bytes` + delta size.
- has_base 0 with base bytes patched nonzero throws.
- 31 bytes throws.

**`SnapshotIntake`**
- Generation:
  - with the intake at generation 3, a part of generation 2 is ignored (`heldTicks()` unchanged, no throw);
  - `setMapGeneration(4)` empties `heldTicks()` and `baselines()`;
  - `setMapGeneration(4)` again changes nothing (parts added in between stay).
- Stale:
  - after `rememberComplete()` returns T, a duplicate part of T and a part of T − 5 are ignored, and a part of T + 5 is held;
  - after `clear()`, a part of T is held again.
- Size:
  - a datagram of `k_max_snapshot_part_bytes` + 1 bytes throws;
  - parts of one tick summing above `k_max_snapshot_tick_bytes` make the part that crosses it throw and leave it unheld;
  - parts up to the limit are held.

**Host:** parts carry `mapGeneration()`, before and after `changeMap` (existing `changeMap` test setups).

**Smoke (session-level substitute).** A host and one client receiver (the test-only `TestSnapshotReceiver` net-15 added, extended to call `setMapGeneration` at each Welcome as the session does):
1. Run 40 ticks, `changeMap`, then deliver one held-back old-map part after the new Welcome.
2. The receiver applies the new map's next snapshot and never the old part's tick.

**Must not be tested:** literal values of the size constants (use the names).

## Playtest steps

None new: P-NET-29's map-change and join steps cover it.

## Sequencing

1. **`messages`:** header field, size, reject. **`game_host.cpp`:** writes the generation. **`snapshot_intake`:** generation, bounds, stale rule, BUILD dep. **Session and stress client:** `setMapGeneration`; remove the issue link. Run `tools/run_tests.sh`, commit. This is one wire switch.
2. Delete the two issue files. Commit.

Runs beside net-16 and net-17 (disjoint files). Net-19 comes after this plan (it touches the same `messages`, `session.cpp` and stress files).

## Open questions

None.

## Out of scope / follow-ups

- net-19: retire `k_delta_snapshot`.
- The Welcome still carries a raw full world with loadouts (about 9 to 14 KB at 64 clients, so up to 12 fragments; resent more under loss: 162 Welcomes for 64 clients at 5 % loss against 140 lossless). A developer decision for a later plan.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; real preconditions stated.
- [x] Numbers sourced (`fragment.hpp`, `record_delta.hpp`'s cap, the net-15 probe `c74104c`).
- [x] "Current state" cited from code read for this plan (`session.cpp:2850-2971`, `stress_client.cpp:380-392`, `game_host.hpp:581, 760`). The clearing claims were checked against the code, per the series log's lesson.
- [x] No geometry or search premise.
- [x] Issues named exist; no "with tests" in coder steps.
- [x] New edge `net:snapshot_intake -> net:fragment` stays inside `net`.
- [x] Blast radius filled in; over the module limit with the reason stated.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
