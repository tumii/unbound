# PLAN-net-15-snapshot-parts-on-the-wire: every cadence snapshot as parts that fit one datagram

Status: ready (runs after PLAN-net-13-snapshot-parts-codec and PLAN-net-14-partial-snapshot-apply have merged)
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md; the netcode review in `PLAN-runway.md`. Decisions by the developer:
- "no fragmentation of a snapshot" at 64;
- session 11-04f: lost parts leave their agents as predicted;
- session 11-04f: a snapshot without a usable base is a delta against empty records, cut into parts like every other.

Concept sources: guidance/unbound - netcode.csv rows "doctrine / filter-based approach (server): server receives incremental updates (often) + state-snapshots (not so often) …" and "movement: no instantanious movement (warping) possible …". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The host sends every cadence snapshot as `k_snapshot_part` datagrams of at most 1192 bytes, each decodable alone. That includes a joiner's first snapshot and every snapshot whose base the host no longer holds: those are deltas against empty records.

The session and the stress client receive through `SnapshotIntake`. They apply the newest tick whose part 0 arrived (partial when some other part is missing, through net-14) and ack only complete ticks.

Results:
- No snapshot is fragmented at 64 clients.
- A lost datagram costs only the records it carried.
- A join full is usable part by part, which closes issue 26-10-26-03.

## Scope

- In:
  - `GameHost::sendSnapshotTo` sending parts (no raw `k_snapshot` and no `k_delta_snapshot` on the cadence);
  - the session's network path on `SnapshotIntake`;
  - the stress client and harness on `SnapshotIntake`, with part counts in the summary;
  - probe runs, lossless and lossy;
  - closing 26-10-26-03;
  - P-NET-29.
- Out:
  - deleting `k_delta_snapshot`, `encodeDeltaSnapshot`/`decodeDeltaSnapshot*` and `SnapshotBaselines::decode` (follow-up cleanup; they stay compiled and unused on the cadence);
  - the local in-process path, which keeps raw `k_snapshot` (`session.cpp:1800, 1868`);
  - the Welcome;
  - rounds out of snapshots.

## Current state

- `GameHost::sendSnapshotTo(Joiner&, RecordDeltaMemo&)` (`src/unbound/server/game_host.cpp:1093-1145`, contract in the `k_full_snapshot_period` `\detail` "Delta rule", `game_host.hpp:178-199`):
  - picks lean or full by the joiner's own counter;
  - builds the target with `viewerRecords`;
  - with a held acked base, sends `k_delta_snapshot` when shorter than the raw, else the raw `k_snapshot`, built only then;
  - records `SentSnapshot{tick, full, viewer}`.

  An ack counts only for a sent tick and only forward (`:898-907`). The server BUILD does not depend on `//src/unbound/net:fragment` today.
- Session network path (`src/unbound/app/session.cpp`):
  - holds `SnapshotBaselines snapshot_baselines` (`:2728`), cleared on reconnect or map change (`:2868`);
  - decodes `k_snapshot`/`k_delta_snapshot` per datagram (`:2952-2960`) and calls `apply_authoritative` (`:2764-2793`);
  - `apply_authoritative` skips ticks at or below `last_applied_snapshot_ns`, calls `client->applySnapshot(snapshot, full, actions_received)`, eases the ego correction, resyncs the lead, then `snapshot_baselines.remember(received)` and acks.
- Stress client (`tests/stress/stress_client.cpp`):
  - holds `SnapshotBaselines m_baselines`;
  - per `k_snapshot`/`k_delta_snapshot` datagram (`:387-430`): decode, `recordSnapshot(datagram, type, sections)` (size and fragment count per kind, `:231-238`), apply metrics (`snapshots_applied`, gaps), `tallyDelta` with `--tally`, remember, ack.
- `TrafficTally` (`tests/stress/traffic_tally.hpp`) has `SnapshotKind{k_raw_full, k_raw_lean, k_delta_full, k_delta_lean, k_undecoded}` from `snapshotKind(type, sections)`. The harness prints one "Snapshots <kind>" line per kind (`stress_harness.cpp:135-195`).
- After net-13: `encodeRecordDeltaParts`, `k_snapshot_part`, `SnapshotPartHeader`, `k_snapshot_part_header_bytes = 28`, `SnapshotBaselines::decodeParts`, `SnapshotIntake`. After net-14: `GameClient::applySnapshot(…, complete)`.
- Baselines:

  | Run | Budget | Lean | Full | Applied | Max gap | Raw fulls |
  |---|---|---|---|---|---|---|
  | net-12, 32 clients | 8.8 % | 1,056 B (6.9 % multi-datagram) | 2,347 B (97 %) | — | — | — |
  | net-12, 64 clients | 34.2 % | 2,095 B (2.04 datagrams) | 4,597 B (4.34 datagrams) | — | — | — |
  | net-9, 32 clients `--loss 5` | — | — | — | 8,597 of 9,280 ticks | worst 201 ms, mean 152 ms | 20, about 10.8 KB each |

  There is no lossy 64-client run before this plan.

## Design

### Host

`sendSnapshotTo`:
- **Base.** The base records are the acked base exactly as today when it is held; otherwise `SnapshotRecords{}` with no base tick.
- **Parts.** `encodeRecordDeltaParts(base, target, AgentEntryCoding::k_fields, memo, k_max_whole_payload_bytes − k_snapshot_part_header_bytes)`, which is 1164 bytes. Every part is sent as `encodeSnapshotPart({tick, base tick or none, actions_received, i, n}, part)`, in index order.
- **No raw cadence snapshot.** The "delta when shorter, else raw" rule goes. A delta against a held base is never needed to fall back: an unchanged byte costs nothing in either form, and empty records are always available.
- **Bookkeeping.** `SentSnapshot` and the ack rule are unchanged.

The server BUILD gains `//src/unbound/net:fragment` for `k_max_whole_payload_bytes`.

### Session

- `snapshot_baselines` becomes `SnapshotIntake snapshot_intake`, cleared where the baselines were (`:2868`).
- `k_snapshot_part` datagrams go to `snapshot_intake.add` (a throw is caught like other malformed datagrams).
- After the loop that drains one poll's datagrams (the loop holding `:2952`):
  1. `if (auto r = snapshot_intake.takeNewest(last_applied_snapshot_ns))`: apply it with `apply_authoritative(*r)`, except an incomplete tick (`!r->complete`) that lacks the local agent while the client has one (`local_id != k_unspawned_agent_id` and `client->state()` holds it). Such a tick is not applied: it is treated as a lost snapshot, `last_applied_snapshot_ns` is not advanced, and its parts stay held, so a late part can still complete it for the ack (and for applying, if no newer tick has come).
  2. `for (std::int64_t tick : snapshot_intake.rememberComplete()) link.send(encodeSnapshotAck(tick));`
- Why the skip: net-14 replays an uncovered local agent from its predicted state, and its logged shots are then rejected by the action gate in that replay (fresh-projectile-id check). Remotes would be re-predicted without the player's own hits for one snapshot. Skipping such a tick keeps today's lost-snapshot behaviour for exactly those ticks. It costs, at 64 clients and 5 % loss, about 5 % × (1 − 1/parts) of ticks, roughly 3.5 points of applied ticks on a real client. The stress client has no prediction and applies every tick with part 0. Owner-first packing, which would remove the cost, needs a part-format change and is a follow-up.
- `apply_authoritative` passes `received.complete` to `applySnapshot`. It treats `full` as before, since `applySnapshot` itself ignores `full` for an incomplete tick. It no longer remembers or acks.

The `k_snapshot`/`k_delta_snapshot` cases stay until the cleanup; the host no longer sends them.

### Stress client and harness

- **Receive path.** It mirrors the session: `SnapshotIntake m_intake`; `add` per part; after each receive batch, `takeNewest` (counted in `snapshots_applied`, gaps as today, plus `partial_applied` when not complete), then `rememberComplete()` (ack each; `tallyDelta` on each remembered tick with `--tally`, using its decoded records against its base's records as today).
- **Tally.** `SnapshotKind` gains `k_part_delta` and `k_part_empty_base`. `snapshotKind` gets `std::optional<bool> part_has_base` (empty for the old types). `recordSnapshot` records each part datagram under its kind, with its own size and fragment count.
- **New `TrafficTally` fields**, merged by sum:
  - `parts_per_tick`: one entry, the header `count`, for each tick whose part 0 arrived;
  - `partial_applied`.
- **Summary.** The harness prints, under the "Snapshots" lines:
  - "Snapshot parts: ticks=N mean=… max=… partial_applied=…";
  - the kind lines `part_delta` and `part_empty_base` in the existing "Snapshots <kind>" format.

### Expected effect

These are estimates from net-12's sizes.
- 64 clients: a lean is about 2 parts, a full about 4 to 5, a join about 21; 32 clients: mostly 1 part per lean.
- Every part datagram on `drop` is whole: multi-datagram 0 %.
- Under 5 % loss a tick is used when part 0 arrives, so about 95 % of ticks are applied at both counts. The net-9 32-client lossy run applied 92.6 %. At 64 clients a whole fragmented lean (2.04 datagrams) or full (4.34) survives only about 90 % or 80 % of the time.
- Host Budget about as net-12's: the memo still encodes each entry once per pass; packing adds a head body per part.

### Public API sketch

No new public declarations in `src/`. Changed Doxygen:

```cpp
// game_host.hpp, k_full_snapshot_period, the delta rule becomes:
/// \detail Delta rule, per joiner: an ack (k_snapshot_ack) counts only when its tick is one of
///   the last 64 cadence snapshots this host sent that joiner since its Hello or the last
///   changeMap, and is newer than the joiner's current acked tick; other acks are ignored.
///   Every cadence snapshot is sent as the k_snapshot_part datagrams of
///   `encodeRecordDeltaParts(base, target, AgentEntryCoding::k_fields, memo,
///   k_max_whole_payload_bytes - k_snapshot_part_header_bytes)`, in index order, each with header
///   {tick, base tick, actions_received, index, count}: base is the records of the joiner's newest
///   counted ack as that joiner was sent it (its kind and viewer then) when that tick is still
///   among the host's last 64 cadence ticks, else SnapshotRecords{} with no base tick (a joiner's
///   first snapshot always); target is this snapshot's records for that joiner (Per viewer, below).
///   No k_snapshot or k_delta_snapshot is sent on the cadence.
```

`tests/stress/traffic_tally.hpp`:

```cpp
/// \brief A received snapshot datagram's kind for the tally.
enum class SnapshotKind : std::uint8_t {
    k_raw_full, k_raw_lean, k_delta_full, k_delta_lean, k_undecoded,
    /// A k_snapshot_part whose header names a base tick.
    k_part_delta,
    /// A k_snapshot_part against empty records (no base tick).
    k_part_empty_base,
};

/// \brief The tally kind of a snapshot datagram: for k_snapshot_part, k_part_delta when
///   `part_has_base` is true, else k_part_empty_base (`sections` is ignored); for k_snapshot and
///   k_delta_snapshot as before (raw or delta, full when `(sections & k_full) == k_full`,
///   k_undecoded without sections). Pure.
/// \pre type is k_snapshot, k_delta_snapshot or k_snapshot_part; part_has_base has a value
///   exactly when type is k_snapshot_part.
[[nodiscard]] SnapshotKind snapshotKind(MessageType type, std::optional<SnapshotSections> sections,
                                        std::optional<bool> part_has_base = std::nullopt);

// in TrafficTally:
    /// The header `count` of every tick whose part 0 arrived, in arrival order.
    std::vector<std::size_t> parts_per_tick;
    /// Ticks applied from some but not all of their parts.
    std::int64_t partial_applied = 0;
```

`TrafficTally::merge` appends `parts_per_tick` and adds `partial_applied`. `StressClientMetrics`' Doxygen names both.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 45 (Doxygen only) |
| `tests/stress/traffic_tally.hpp` | `//tests/stress:traffic_tally` | 5 |
| `tests/stress/stress_client.hpp` | `//tests/stress:stress_client` | 2 |

`session.cpp` is a `.cpp`.

Size:
- files: 9 (`game_host.hpp/.cpp`, `src/unbound/server/BUILD.bazel`, `session.cpp`, `stress_client.hpp/.cpp`, `traffic_tally.hpp/.cpp`, `stress_harness.cpp`), plus the deleted issue file;
- modules: 3 (server, app, tests/stress);
- about 90 to 120 coder turns.

Three modules is at the limit. The host and both receivers must switch in one merge, because the wire changes.

### Derived data

| Item | Effect |
|---|---|
| Snapshot version, kernel hash, replay format | Unchanged: world bytes unchanged; snapshot datagrams are not recorded. |
| Wire | The cadence changes to `k_snapshot_part`; old and new builds do not interoperate (no protocol version). |
| STATUS "Netcode and prediction" | The orchestrator rewrites the snapshots bullet: parts, empty-base joins, partial apply, acks on complete ticks, the probe numbers. |
| MAP | Records `net/snapshot_intake`'s users. |
| PLAYTEST | Gets P-NET-29. |
| Issues | 26-10-26-03 closes (file deleted, and its code link at `game_host.cpp` removed: `grep -rn "26-10-26-03" src`). |

## Acceptance criteria

1. `sendSnapshotTo` sends only `k_snapshot_part` datagrams on the cadence, per the Doxygen above. `grep -n "encodeSerializedSnapshot\|encodeDeltaSnapshot" src/unbound/server/game_host.cpp` finds no call in `sendSnapshotTo`.
2. The session's network path holds a `SnapshotIntake`:
   - parts go through `add`;
   - after each drained batch, at most one tick is applied (`takeNewest`, passing `complete`), never an incomplete tick lacking the client's own agent (Design, Session), and every tick returned by `rememberComplete()` is acked;
   - nothing else remembers or acks a cadence snapshot.
3. The stress client follows the same rule; the tally and summary carry the fields and lines above.
4. Issue 26-10-26-03's file and its code link are deleted.
5. A commit message on the branch holds six runs, built with `bazel build //...` and run from the worktree root with nothing else building: `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15` with:
   - (a) `--clients 32`;
   - (b) `--clients 64`;
   - (a') `--clients 32 --tally`;
   - (b') `--clients 64 --tally`;
   - (f) `--clients 32 --loss 5`;
   - (g) `--clients 64 --loss 5`.

   For each run it lists:
   - the "Avg tick … Budget", "Server bandwidth", "Received payload by type" and "Snapshot gaps" lines;
   - the "Snapshots part_delta" and "Snapshots part_empty_base" lines;
   - the "Snapshot parts" line.

   Required:
   - a, b: Budget at most 9.8 % and 36.2 %, net-12's 8.8 % and 34.2 % plus its run-to-run spread (rerun range 8.6 to 8.8 % at 32) and a point of margin;
   - a, b, f, g: no "snapshot" or "delta_snapshot" message received;
   - a, b: multi-datagram share 0.0 % on both part kinds;
   - f: snapshots applied at least 8,723, which is 94 % of 9,280 (expected about 95 % at 5 % loss of part 0), against net-9's 8,597;
   - g: snapshots applied at least 17,446, 94 % of 18,560 ticks.
6. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`GameHost` (existing tests retargeted, plus a smoke).** Existing host tests that read `k_snapshot` or `k_delta_snapshot` from the cadence, such as `game_host_test.cc` `SendsDeltaSnapshotsOnceAcked` and the net-12 three-joiner smoke, are retargeted by the coder to `SnapshotIntake`, keeping their intent. The coder lists them under "Tests I rewrote or deleted".
- **First snapshot.** A joiner's first cadence snapshot is a set of `k_snapshot_part` datagrams without a base tick, which a fresh `SnapshotIntake` turns into a complete world equal to `viewedBy(host state, joiner's agent)`.
- **After an ack.** After acking a tick, the next snapshot's parts name that base tick.
- **Datagram size.** Every part datagram is at most `k_max_whole_payload_bytes` for a host with 64 agents on `makeFlatMap()` (`makeAgent` in a grid, 5 m up).
- **Base gone.** When the acked tick has left the host's 64-tick ring (ack once, then never again for 70 cadence ticks), parts have no base tick again.

**Session.** Not unit-testable as a whole; P-NET-29 covers it. The skip rule (an incomplete tick without the local agent is not applied) is checked by the reviewer against the Design text.

**Stress.**
- `snapshotKind` for `k_snapshot_part` with true and false.
- `TrafficTally::merge` appends `parts_per_tick` and adds `partial_applied`.
- A two-client harness run (as `tests/stress` already has) applies snapshots and receives no `k_snapshot`/`k_delta_snapshot`.

**Partial tick end to end (host test).** A host with 64 agents on `makeFlatMap()`, one joined client acking through a `SnapshotIntake`. Take a cadence snapshot of at least two parts. The test withholds its last part from the intake.
- `takeNewest` returns `complete == false`.
- A `GameClient` that applied the previous complete tick still holds all 64 agents after `applySnapshot(…, complete = false)`.
- `rememberComplete()` acks that tick only after the withheld part is added.

**Must not be tested:** Budget, exact part counts, probe numbers.

## Playtest steps

- **P-NET-29 Snapshot parts on a real link.**
  - Setup: machine A runs `./play --host` on `drop` with `bots = 16`; machine B joins over Wi-Fi far from the access point, or over the Internet with the port forwarded.
  - Join mid-match: B's world appears at once and fills in without a stall of more than a second.
  - Play 5 minutes as each suit among the bots, watching groups of remotes.
  - Correct: remotes move smoothly; when a packet is lost, a few remotes keep moving on their own for a moment and then continue without a jump; B's own movement is unchanged.
  - Wrong: a remote vanishes and reappears; remotes jump back; B's own agent snaps after a lost packet; the join stalls for seconds (parts never complete).
  - Over-corrected: remotes visibly drift through walls before snapping (a part missing for many snapshots in a row means acks never complete; note the link).

## Sequencing

1. **Host:** `sendSnapshotTo` sends parts; the server BUILD dep; the Doxygen; retarget the host tests listed.
2. **Session:** the intake path and the batch-end apply and ack.
3. **Stress:** client, tally and harness.

Commit after each step builds. Steps 1 to 3 are one wire switch: `tools/run_tests.sh` must be green after step 3. After step 1 alone, the session and stress smoke tests that join a host fail; do not push or merge before step 3. Then:

4. Remove issue 26-10-26-03 and its code link. Commit.
5. **Probe:** the six runs, in an empty commit "stress: snapshot parts probe".

## Open questions

None.

## Out of scope / follow-ups

- **Cleanup (low pair).** Retire `k_delta_snapshot` (9) and its encode and decode functions, the session's and stress client's `k_snapshot`/`k_delta_snapshot` cadence cases, and `SnapshotBaselines::decode`'s delta branch.
- **Owner record first in part 0.** This would make the session's skip of incomplete ticks lacking the local agent almost never fire. It needs the parts format to carry the owner's position, because the world's agent order must stay the server's on complete ticks for exact reconciliation. Take it up if P-NET-29 or a lossy 64-client playtest shows the skipped ticks.
- **Lossy part 0 at 64.** If run g shows many partial ticks with part 0 lost (applied below 95 %), part 0 could repeat the frame in a second datagram.
- **Cost bars.** The cheap-host marks in the runway (about 25 % at 64 on the dev machine for a small web host) are recorded against b's Budget; another cost plan follows if the developer wants 64 on such a host now.

## Ready checklist (planner)

- [x] Changed Doxygen sketched; no new public functions outside `tests/stress`.
- [x] Every number has a source (net-12 `64a1839`, net-9 probe files); the bars recomputed from them.
- [x] "Current state" cited from code read for this plan (`game_host.cpp:898-907, 1093-1145`; `session.cpp:2728, 2764-2793, 2868, 2952-2960`; `stress_client.cpp:231-238, 387-430`; `stress_harness.cpp:135-195`).
- [ ] Applied-fraction premise (part 0 lost about 5 % at `--loss 5`) is derived, not probed; run f and g measure it.
- [x] P-NET-29 is the next free NET step (P-NET-28 is the last); issue 26-10-26-03 exists.
- [x] New edge server -> net:fragment is within `server -> net` (allowed).
- [x] Blast radius filled in; at the module limit with the reason stated.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
