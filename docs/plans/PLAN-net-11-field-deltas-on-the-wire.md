# PLAN-net-11-field-deltas-on-the-wire: send delta snapshots with agent field residuals

Status: ready (runs after PLAN-net-10-agent-field-deltas has merged)
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md ("this should make the state leaner again"); the netcode review in `PLAN-runway.md`.
Concept sources: guidance/unbound - netcode.csv row "doctrine / filter-based approach (server): server receives incremental updates (often) + state-snapshots (not so often) …". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Net-10 adds `AgentEntryCoding::k_fields` to the record delta. This plan makes every `k_delta_snapshot` use it on both ends, keeps the stress tally measuring what is actually sent, and records the effect at 32 and 64 clients. Those numbers size net-12, the independent snapshot parts.

## Scope

- In:
  - `GameHost::sendSnapshotTo` encodes with `k_fields`;
  - `SnapshotBaselines::decode` decodes with `k_fields`;
  - the Doxygen of the three headers that name the delta;
  - the stress tally's part and entry bytes under `k_fields`;
  - the retargeted existing tests;
  - two probe runs in the final commit message.
- Out:
  - any change to the codec itself (net-10);
  - snapshot parts (net-12);
  - host-side memoization of public entries;
  - the stress harness's ping issue 26-11-04-06.

## Current state

- `GameHost::sendSnapshotTo` (`src/unbound/server/game_host.cpp:1093-1137`) builds the delta at `:1122` as `encodeDeltaSnapshot(base_ns, encodeRecordDelta(base, target), actions_received)` and keeps the raw `k_snapshot` when the delta is not shorter (`:1126`). Its contract is the `\detail` "Delta rule" of `k_full_snapshot_period` (`game_host.hpp:178-199`, naming `encodeRecordDelta(records of the base, records of this snapshot)` at `:184`).
- `SnapshotBaselines::decode` (`src/unbound/net/snapshot_baselines.cpp:26`) calls `decodeRecordDelta(baseline->second, decodeDeltaSnapshotDelta(datagram))`. Its Doxygen (`snapshot_baselines.hpp:33-49`) names `decodeRecordDelta(baseline, delta)`.
- `encodeDeltaSnapshot`'s Doxygen (`src/unbound/net/messages.hpp:332-334`) names `encodeRecordDelta(base records, target records)`.
- No other production code decodes a `k_delta_snapshot`. `decodeRecordDelta` is called only in `snapshot_baselines.cpp` among `src` files, and record deltas are never recorded in replays (`sendSnapshotTo` uses `m_link->sendTo`, not `feedRecord`).
- Stress tally (`tests/stress/traffic_tally.cpp:48-87`, Doxygen `traffic_tally.hpp:59-77`): `deltaPartBytes` encodes each part alone (empty heads) and subtracts `k_record_section_count + 1`; `deltaEntryBytes` does the same per entry. Under `k_fields`, empty heads make every agent entry a byte body, so the tally would stop measuring the wire.
- Tests that build or decode a host delta with the default coding:
  - `src/unbound/server/game_host_test.cc:365` (`decodeRecordDelta(base_records, delta)`);
  - `src/unbound/net/snapshot_baselines_test.cc:45` and `:236` (`encodeRecordDelta(...)` inside `encodeDeltaSnapshot`);
  - `tests/stress/traffic_tally_test.cc:49` (`sum == encodeRecordDelta(base, target).size()`).

  `per_viewer_test.cc` encodes and decodes with the default on both sides and stays as it is.
- Baseline numbers (net-9 probe on `main` `d02d470`, `generated/net9-probe/a-32-tally.txt` and `b-64-tally.txt`):

  | Clients | Public entry | Owner entry | delta_lean mean | delta_full mean | Budget |
  |---|---|---|---|---|---|
  | 32 | 36.9 B | 46.2 B | 1,211 B (61.1 % multi-datagram) | 2,396 B | 8.3 % |
  | 64 | 37.4 B | 46.7 B | 2,425 B | 4,876 B | 37.1 % |

- STATUS "Netcode and prediction" describes the delta and those numbers. Wire: no protocol version (STATUS "Current versions").

## Design

- `game_host.cpp:1122`: `encodeRecordDelta(base, target, AgentEntryCoding::k_fields)`. The raw fallback rule is unchanged.
- `snapshot_baselines.cpp:26`: `decodeRecordDelta(baseline->second, decodeDeltaSnapshotDelta(datagram), AgentEntryCoding::k_fields)`.
- The Doxygen of `game_host.hpp:184`, `snapshot_baselines.hpp` (`decode`) and `messages.hpp` (`encodeDeltaSnapshot`) names the coding: "`encodeRecordDelta(…, AgentEntryCoding::k_fields)`" and "`decodeRecordDelta(baseline, delta, AgentEntryCoding::k_fields)`".
- Stress tally: one rule for every part, with the heads kept, so agent entries see both ticks.
  - E(b, t) = `encodeRecordDelta(b, t, k_fields).size()`.
  - H = E({base.head}, {target.head}): only the heads, every section empty, no tail.
  - Head part: H − (`k_record_section_count` + 1).
  - Part of section s: E({base.head, base.sections[s]}, {target.head, target.sections[s]}) − H + 1.
  - Tail part: E({base.head, base.tail}, {target.head, target.tail}) − H + 1.
  - Entry i of section s: E({base.head, base.sections[s]}, {target.head, [target.sections[s][i]]}) − E({base.head, base.sections[s]}, {target.head, []}). The count varint is one byte in both.

  The parts still sum to E(base, target), because the grammar is a concatenation of parts. The stress client (`stress_client.cpp:248-252`) is unchanged.
- No version bump. The world bytes are unchanged (snapshot version 75, kernel hash and replay format 5 stay); only the delta between two builds differs, and both ends must run the same build (STATUS: no protocol version).

### Public API sketch

No new declarations. Changed Doxygen:

```cpp
// game_host.hpp, k_full_snapshot_period \detail "Delta rule", the delta clause becomes:
///   … its delta `encodeRecordDelta(records of the base, records of this snapshot,
///   AgentEntryCoding::k_fields)` where each side's records are …

// snapshot_baselines.hpp, decode:
/// \detail … k_delta_snapshot: nullopt when no baseline is held for its base tick
///   (`decodeDeltaSnapshotBaseTick`); otherwise `world` and `sections` are
///   `deserializeWorldState(joinSnapshotRecords(decodeRecordDelta(baseline, delta,
///   AgentEntryCoding::k_fields)))` and its sections, …
/// \throws … its delta does not decode (decodeRecordDelta with k_fields), …

// messages.hpp, encodeDeltaSnapshot:
/// \brief A k_delta_snapshot datagram: the type byte, `i64 base_tick_ns`, `u64 actions_received`
///   (as encodeSnapshot's, outside the delta body), then the delta as given; the game host writes
///   `encodeRecordDelta(base records, target records, AgentEntryCoding::k_fields)`.

// tests/stress/traffic_tally.hpp
/// \brief The bytes encodeRecordDelta(base, target, AgentEntryCoding::k_fields) spends on each
///   part: index 0 the head body, 1 + s for RecordSection s (its count varint and its entries),
///   k_record_section_count + 1 the tail body.
/// \detail The parts sum to encodeRecordDelta(base, target, k_fields).size(). A part depends only
///   on the same part of base and target, except the agent part, which also depends on both
///   heads (their ticks and sections decide field residuals). Pure.
/// \pre base and target satisfy encodeRecordDelta's precondition.

/// \brief The bytes encodeRecordDelta(base, target, k_fields) spends on each entry of `section`,
///   in target order: the entry's key varint and its body.
/// \detail The varint length of the section's record count plus the sum of these equals
///   deltaPartBytes(base, target)[1 + section]. An entry equal to the first base record with its
///   key costs varint length of the key + 1. Pure.
/// \pre as deltaPartBytes.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 108 |
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 45 |
| `src/unbound/net/snapshot_baselines.hpp` | `//src/unbound/net:snapshot_baselines` | 38 |
| `tests/stress/traffic_tally.hpp` | `//tests/stress:traffic_tally` | 5 |

The header edits are Doxygen only.

Size:
- production files: 7 (`game_host.cpp/.hpp`, `snapshot_baselines.cpp/.hpp`, `messages.hpp`, `traffic_tally.cpp/.hpp`);
- retargeted tests: 3;
- modules: 3 (server, net, tests/stress);
- about 40 coder turns.

Three modules is at the size limit. It stays one plan because the host's encode and the client's decode must switch in the same commit, and every edit is one call argument or one Doxygen clause.

### Derived data

| Item | Effect |
|---|---|
| Snapshot version, kernel hash, replay format | Unchanged; checked above. |
| Wire | The `k_delta_snapshot` delta changes, so old and new builds do not interoperate (accepted: no protocol version). |
| STATUS | The orchestrator rewrites "Netcode and prediction": the delta uses field residuals for agent entries, plus the new numbers from the probe. |
| MAP | Records the `record_delta` deps. |
| PLAYTEST | Gets P-NET-28. |

## Acceptance criteria

1. `game_host.cpp` passes `AgentEntryCoding::k_fields` to `encodeRecordDelta`; `snapshot_baselines.cpp` passes it to `decodeRecordDelta`. No other production call site of either function exists in `src/`; check with `grep -rn "codeRecordDelta(" src --include=*.cpp`.
2. The Doxygen of `game_host.hpp`, `snapshot_baselines.hpp`, `messages.hpp` and `traffic_tally.hpp` reads as the sketch.
3. `deltaPartBytes` and `deltaEntryBytes` follow the rule in Design. For a stepped per-viewer base and target, the parts sum to `encodeRecordDelta(base, target, k_fields).size()`.
4. `game_host_test.cc`, `snapshot_baselines_test.cc` and `traffic_tally_test.cc` pass `k_fields` where they build or decode a host delta, with their intent unchanged. The coder lists them under "Tests I rewrote or deleted".
5. The last commit's message holds the key lines of two runs on the merged tree: `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15 --clients 32 --tally` (a) and `--clients 64 --tally` (b). The key lines are:
   - "Server bandwidth";
   - "Avg tick … Budget";
   - the four "Snapshots" lines;
   - "Delta parts";
   - "Agent entries";
   - "Snapshot gaps".

   They must show:
   - run a: public entry mean below 36.9 B, owner entry mean below 46.2 B, delta_lean mean below 1,211 B;
   - run b: public entry mean below 37.4 B, delta_lean mean below 2,425 B.

   The message also states each run's Budget next to net-9's (8.3 % and 37.1 %).
6. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**Retargeted existing tests** (the coder updates them):
- `game_host_test.cc:365` decodes host deltas with `k_fields`;
- `snapshot_baselines_test.cc:45` and `:236` build their delta datagrams with `k_fields`;
- `traffic_tally_test.cc:49` compares with `encodeRecordDelta(base, target, k_fields)`.

**`SnapshotBaselines::decode`**
- A `k_delta_snapshot` built with `k_fields` from a remembered baseline decodes to the encoder's world, sections and owner, for a lean and a full target, a public and an owner viewer, and agents 5 ticks apart that moved.
- A delta built with `k_bytes` whose agent section has a changed entry either throws `std::runtime_error` or decodes to a world different from the target. Assert only "not equal to the target or throws", never which.

**`GameHost` (smoke)**
- Setup: one host on `makeFlatMap()` whose initial world holds the ego and two further agents, all at 5 m height (`makeAgent(x, 5000.0, id)`, as `game_host_test.cc:2236` does), so they fall and land during the run. Snapshot period 5. One client joined over `LoopbackLink`. Run 100 ticks.
- Every snapshot the client receives decodes through `SnapshotBaselines` to `viewedBy(host state at that tick, joiner's agent id)`, with the client remembering and acking each.
- Over the run, at least one `k_delta_snapshot` arrives. The sum of the received delta datagrams' sizes is below the sum of the same datagrams re-encoded by the test with `k_bytes` from the client's baselines and decoded targets.

**`deltaPartBytes` / `deltaEntryBytes`**
- On stepped per-viewer records 5 ticks apart: the parts sum to the `k_fields` size, and the agent entries plus the count varint sum to the agent part.
- An agent entry equal to its base costs varint(key) + 1.
- Changing only a projectile record changes only the projectile part.
- Changing only the target head's tick may change the head part and the agent part, and no other.

**Must not be tested:** the probe's numbers, exact entry sizes from the sim, the Budget.

## Playtest steps

- **P-NET-28 Field-residual deltas on a real link.**
  - Setup: machine A runs `./play --host` on `drop` with `bots = 8`; machine B joins over the LAN, then over the Internet with the port forwarded.
  - Actions on B, as each suit for 3 minutes: ski down and jet up the slopes near bots, chase a bot that jets and turns, grapple around a structure (the rope wraps a pivot), die and respawn, then spectate a bot. On A, respawn twice while B watches A.
  - Correct: remotes and bots move as smoothly as before, with no hitch at snapshot rate; a respawning remote appears at its spawn at once; a grappling remote's rope wraps as on A; B's own movement is unchanged.
  - Wrong: a remote shakes or steps at 20 Hz (a residual applied against the wrong base or tick); a remote appears at its old place after a respawn, or slides there; B freezes or falls back to raw snapshots for seconds (a delta that does not decode).

## Sequencing

1. **Host and client together:**
   - `game_host.cpp` and `snapshot_baselines.cpp` pass `k_fields`;
   - the Doxygen of `game_host.hpp`, `snapshot_baselines.hpp` and `messages.hpp`;
   - retarget `game_host_test.cc` and `snapshot_baselines_test.cc`.

   Run `tools/run_tests.sh`, commit.
2. **Stress tally:** `traffic_tally.cpp/.hpp` per Design; retarget `traffic_tally_test.cc`. Run `bazel test //tests/stress/...`, commit.
3. **Probe:** `bazel build //...` (the harness and `bazel-bin/maps/drop.fpsmap`), then runs a and b from the repo root. Each run takes 15 s plus start-up; the 64-client run uses one process, as in net-9. Put the key lines (acceptance 5) in the message of an empty commit, "stress: field-residual delta probe".

Do not start before net-10 has merged. Step 2 does not depend on step 1 (it calls the codec directly), but the probe needs both.

## Open questions

None.

## Out of scope / follow-ups

- net-12: independent snapshot parts, each at most `k_max_whole_payload_bytes` (1192 B), a lost part costing only its records (closes 26-10-26-03); planned from this plan's run b.
- If run a's Budget is above twice net-9's, the host memo of public entries per (target tick, base tick) comes before net-12.
- Further predictions (owner `prev_position`, count-up timers) only if run a's "Agent entries" line still shows them as the bulk.

## Ready checklist (planner)

- [x] No new public functions; changed Doxygen sketched.
- [x] Every number has a source (net-9 probe files, read for this plan).
- [x] Every "Current state" claim cited from code read for this plan.
- [x] No geometry or search premise. The size gain is net-10's derivation; acceptance 5 makes it a measured result, and it fails visibly if the gain is absent.
- [x] P-NET-28 is the next free NET step (`docs/PLAYTEST.md` ends at P-NET-27); issue IDs named exist.
- [x] No new dependency edge (server, net and tests/stress already depend on `sync:record_delta`).
- [x] Blast radius filled in; Doxygen-only header edits; at the size limit, with the reason stated.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
