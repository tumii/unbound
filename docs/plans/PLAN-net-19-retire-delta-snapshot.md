# PLAN-net-19-retire-delta-snapshot: remove the k_delta_snapshot message and the raw network snapshot path

Status: ready (runs after PLAN-net-18-part-generation-and-intake-bounds has merged)
Pair: low
Backlog source: the netcode review in `PLAN-runway.md`. Net-15's follow-up: "retire `k_delta_snapshot` (9) and its encode and decode functions, the session's and stress client's `k_snapshot`/`k_delta_snapshot` cadence cases, and `SnapshotBaselines::decode`'s delta branch".
Concept sources: none; a cleanup with no behaviour change.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Since net-15 the host sends every cadence snapshot as `k_snapshot_part`. Nothing sends `k_delta_snapshot` any more, and nothing sends `k_snapshot` to a networked client. Their encoders, decoders and receive branches are dead code that a later format change would still have to keep compiling. This plan removes them. The local in-process path keeps `k_snapshot` (`encodeSnapshot`/`decodeSnapshot`, `session.cpp:1800, 1868`).

## Scope

- In, deleting:
  - `MessageType::k_delta_snapshot` (value 9 becomes a "retired" comment, as values 17, 19 and 20 are);
  - `encodeDeltaSnapshot`, `decodeDeltaSnapshotActionsReceived`, `decodeDeltaSnapshotBaseTick`, `decodeDeltaSnapshotDelta`;
  - `SnapshotBaselines::decode`;
  - the session's network `k_snapshot`/`k_delta_snapshot` case;
  - the stress client's same case;
  - the harness name for 9;
  - the tally kinds `k_raw_full`, `k_raw_lean`, `k_delta_full`, `k_delta_lean`;
  - the matching tests.
- Out:
  - `k_snapshot`, `encodeSnapshot`, `encodeSerializedSnapshot`, `decodeSnapshot`, `decodeSnapshotActionsReceived`, all still used by the local path and the Welcome's decode helpers;
  - any behaviour change.

## Current state

These cite `main` after net-15; net-18 changes none of these lines.
- `src/unbound/net/messages.hpp`:
  - `k_delta_snapshot = 9` at `:54`;
  - `encodeDeltaSnapshot` at `:333-338`;
  - `decodeDeltaSnapshotActionsReceived` at `:562-564`;
  - `decodeDeltaSnapshotBaseTick` and `decodeDeltaSnapshotDelta` at `:574-575`;
  - their definitions in `messages.cpp:220-260`;
  - the "retired" comment style at `:63-69`.
- `src/unbound/net/snapshot_baselines.hpp:41-52`: `decode(datagram)` for `k_snapshot` and `k_delta_snapshot`. Its only production caller is the session (`session.cpp:2962`).
- `src/unbound/app/session.cpp:2957-2966`: `case k_snapshot: case k_delta_snapshot:` decodes through `snapshot_intake.baselines().decode` and applies.
- `src/unbound/server/game_host.cpp:992`: `k_delta_snapshot` in the host's ignored group.
- `src/unbound/replay/stream_memory.hpp:21`: Doxygen names `k_delta_snapshot` among unrecorded types.
- Stress tools:
  - `tests/stress/stress_client.cpp:459-470` and `stress_client.hpp:69-74`: the old case and the `delta_snapshots_received` metric;
  - `stress_harness.cpp:84-87`: names;
  - `traffic_tally.hpp:15-35`: the four old kinds and `snapshotKind`'s old branches.
- Tests using the retired functions:
  - `src/unbound/net/messages_test.cc`;
  - `src/unbound/net/snapshot_baselines_test.cc`;
  - `tests/stress/stress_test.cc`;
  - `tests/stress/traffic_tally_test.cc`.

## Design

Delete exactly the scope list.
- `MessageType` keeps value 9 unused: `// 9 retired: cadence snapshots travel as k_snapshot_part; never renumber a retired value.`
- `StressClientMetrics::delta_snapshots_received` goes, with its harness print if any. `snapshots_received` keeps counting `k_snapshot_part`.
- `SnapshotKind` becomes `{k_part_delta, k_part_empty_base, k_undecoded}`. `snapshotKind(bool part_has_base)` returns one of the first two. `k_undecoded` stays for parts whose header does not decode. The harness prints only those kinds.
- Doxygen that names the retired type (`stream_memory.hpp:21`, `game_host.hpp:194`, `stress_client.hpp:69-74`) drops it.

### Public API sketch

Removed declarations as listed. Changed:

```cpp
// tests/stress/traffic_tally.hpp
/// \brief A received snapshot datagram's kind for the tally.
enum class SnapshotKind : std::uint8_t {
    /// A k_snapshot_part whose header names a base tick.
    k_part_delta,
    /// A k_snapshot_part against empty records (no base tick).
    k_part_empty_base,
    /// A k_snapshot_part whose header does not decode.
    k_undecoded,
};
/// \brief k_part_delta when `part_has_base`, else k_part_empty_base. Pure.
[[nodiscard]] SnapshotKind snapshotKind(bool part_has_base);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 108 |
| `src/unbound/net/snapshot_baselines.hpp` | `//src/unbound/net:snapshot_baselines` | 38 |
| `tests/stress/traffic_tally.hpp` | `//tests/stress:traffic_tally` | 5 |

Size:
- files: about 12 (`messages.hpp/.cpp`, `snapshot_baselines.hpp/.cpp`, `session.cpp`, `game_host.cpp/.hpp` Doxygen, `stream_memory.hpp` Doxygen, `stress_client.hpp/.cpp`, `stress_harness.cpp`, `traffic_tally.hpp/.cpp`) plus the four test files;
- modules: 5 (net, app, server, replay Doxygen, tests/stress);
- about 40 coder turns, almost all deletion.

Over the module limit only by one-line deletions and Doxygen. Splitting would leave a tree where a removed function is still called.

### Derived data

None: no wire bytes change. Value 9 was not sent since net-15. STATUS's netcode paragraph drops any mention of `k_delta_snapshot`.

## Acceptance criteria

1. `grep -rn "k_delta_snapshot\|DeltaSnapshot\|delta_snapshots_received\|k_raw_full\|k_delta_full" src tests` finds only the retired-value comment in `messages.hpp`.
2. `SnapshotBaselines::decode` does not exist; `decodeParts` and `remember` are unchanged.
3. `SnapshotKind` and `snapshotKind` are as sketched.
4. The local path's `k_snapshot` code is untouched (`session.cpp:1800, 1868` still compile and run).
5. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- Tests of removed functions are deleted.
- Tests that built `k_delta_snapshot` datagrams only as a means to feed `SnapshotBaselines` are retargeted to `decodeParts`, keeping their intent.
- `snapshotKind(true)` gives `k_part_delta` and `snapshotKind(false)` gives `k_part_empty_base`.
- The coder lists every deleted or rewritten test under "Tests I rewrote or deleted".

**Must not be tested:** anything about value 9.

## Playtest steps

None.

## Sequencing

1. **Delete and retarget** in one commit: messages, baselines, session case, host label, stress client, harness, tally, Doxygen, tests. Run `tools/run_tests.sh` and the gates, commit.

After net-18 (same `messages`, `session.cpp` and stress files). Disjoint from net-16 and net-17.

## Open questions

None.

## Out of scope / follow-ups

None.

## Ready checklist (planner)

- [x] Changed declaration sketched; removals listed with locations.
- [x] No numbers.
- [x] "Current state" cited from a grep of `main` after net-15.
- [x] No premises needing a probe.
- [x] No playtest or issue IDs.
- [x] No new dependency edge.
- [x] Blast radius filled in; over the module limit with the reason stated.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
