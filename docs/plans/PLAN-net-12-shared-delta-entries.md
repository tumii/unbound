# PLAN-net-12-shared-delta-entries: encode each delta entry once per snapshot pass

Status: ready
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md; the netcode review in `PLAN-runway.md`. Developer decision (session 11-04e): keep `k_fields` on the wire, add a host memo, target the byte-coded Budget at 64 clients.
Concept sources: guidance/unbound - netcode.csv row "doctrine / filter-based approach (server): server receives incremental updates (often) + state-snapshots (not so often) …"; this plan changes no behaviour the row describes, only the host's cost of it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

With field-residual agent entries (`k_fields`), the host's Budget at 64 clients rose from 35.7 % to 70.4 %:
- net-11's probe gives 78.7 % with `--tally`;
- the planner's rerun on `main` `e81998a` gives 70.4 % without it.

The host encodes every joiner's delta from scratch. For each changed agent entry that means two full record decodes (`agentRecordLayout`), a residual image and two candidate bodies, about 4 µs per entry, although a public entry against the same base tick is the same bytes for every joiner. This plan adds a content-keyed memo to the record delta encoder and shares one memo across all joiners of a snapshot pass, so each distinct entry is encoded once per pass. The bytes on the wire stay identical. It closes issue 26-11-04-08 and is the cost base the snapshot parts (net-13) build on, since they also encode per joiner.

## Scope

- In:
  - `RecordDeltaMemo` and an `encodeRecordDelta` overload taking it (`sync/record_delta`);
  - `GameHost` using one memo per snapshot pass;
  - the raw `k_snapshot` built only when it is the datagram sent;
  - probe runs;
  - closing 26-11-04-08.
- Out:
  - any wire or format change;
  - the stress tally's own cost (the clients' tally runs `k_fields` encodes per entry; it inflates `--tally` Budgets and is not host cost);
  - cheaper `agentRecordLayout`;
  - avoiding `viewerRecords` copies;
  - snapshot parts (net-13).

## Current state

- `GameHost` builds the ring entry of each cadence tick (public `full` and `lean` record sets plus one owner record per joined agent, `game_host.cpp:1330-1352`). It then calls `sendSnapshotTo(joiner)` for every joiner (`:1353`, declared `game_host.hpp:704`). `sendSnapshotTo` (`game_host.cpp:1093-1137`):
  - builds the target as `viewerRecords(public set, owners, joiner.agent_id)` (a full copy with the joiner's owner record swapped in, `:64-76`);
  - always builds `raw = encodeSerializedSnapshot(joinSnapshotRecords(target), actions_received)` (`:1107-1108`);
  - when the acked base is still held, builds the base the same way (`:1118-1120`) and calls `encodeRecordDelta(base, target, AgentEntryCoding::k_fields)` (`:1122-1124`);
  - sends the delta datagram when it is shorter than `raw`, else `raw` (`:1126`).

  The ISSUE 26-11-04-08 link sits at `:1121`.
- Per-joiner phase: `is_full` follows each joiner's own `snapshots_sent` (`:1101-1102`). So at one tick joiners differ in target kind and in the kind of their base. All joiners with the same acked tick and kinds share every public agent entry, and every entry of the other sections.
- `encodeRecordDelta` (`src/unbound/sync/record_delta.cpp`):
  - writes the head body;
  - writes each section through `firstByKey` and, for agents under `k_fields`, `putAgentEntry` (`:296-330`), which builds the byte body, then `agentRecordLayout` of the target and the residual image and field body;
  - lays out base records lazily, once per call (`BaseLayouts`, `:185-202`).

  An agent entry's bytes depend only on:
  - its key;
  - the first base record with that key, or its absence;
  - the target record;
  - the coding;
  - under `k_fields`, `readSnapshotHead` of both heads (eligibility, layout sections, tick difference).

  Any other section's entry depends only on its key, its base record or absence, and its target record (`record_delta.hpp` format).
- Measurements, all `drop`, 15 s:

  | Run | Coding | `--tally` | Budget | Avg tick | Server out | Lean mean | Public entry |
  |---|---|---|---|---|---|---|---|
  | 64 clients (`generated/net11-probe/b-64-main-kbytes.txt`) | `k_bytes` | yes | 35.7 % | 3.57 ms | 89.3 MB | 2,426 B | 37.4 B |
  | 64 clients (`b-64-rerun.txt`) | `k_fields` | yes | 78.7 % | 7.87 ms | 84.1 MB | 2,128 B | 32.7 B |
  | 64 clients (planner, `main` `e81998a`) | `k_fields` | no | 70.4 % | 7.04 ms | 82.9 MB | — | — |
  | 32 clients (net-11 run a) | `k_fields` | yes | 11.6 % | — | — | — | — |
  | 32 clients (net-9 run a) | `k_bytes` | yes | 8.3 % | — | — | — | — |

  The extra 3.5 ms per tick at 64 is about 17.5 ms per send tick (period 5) over 64 × 64 = 4,096 entries, so about 4.3 µs per entry.
- Issue 26-11-04-08 (`docs/issues/low-26-11-04-08-field-delta-encoder-cost.md`) names this memo as one way to close it.

## Design

### Memo (`sync/record_delta`)

`RecordDeltaMemo` stores encoded section entries (the key varint plus the body), keyed by everything the entry depends on:
- section, record key and coding;
- for the agent section, `readSnapshotHead` of both heads (an `std::optional<SnapshotHead>` pair);
- the bytes of the first base record with that key, or its absence;
- the target record's bytes.

The overload looks each target entry up before encoding it. On a hit it appends the stored bytes; on a miss it encodes as today and stores the result. Head and tail bodies and the section counts are written fresh; they are a few bytes each. The result equals `encodeRecordDelta(base, target, coding)` byte for byte, whatever the memo holds, because the key covers every input of the entry.

Implementation notes (coder):
- Hash only the fixed part of the key: section, key, coding and the two heads. Keep the candidates of a bucket in a small vector and verify each by comparing base presence, base bytes and target bytes (`std::ranges::equal`). Do not hash record bytes.
- Store copies of the base and target bytes: the memo may outlive the records it was filled from.
- Under `k_fields`, lay out a base record only on a miss (keep `BaseLayouts` for the misses).

### Host (`server/game_host`)

- The send loop (`game_host.cpp:1353`) creates one `RecordDeltaMemo` before the joiner loop and passes it to every `sendSnapshotTo(joiner, memo)`. Each pass has a new target tick, so a memo never helps the next pass, and a fresh local memo per pass is the whole lifetime rule.
- `sendSnapshotTo` encodes the delta through the memo overload with `AgentEntryCoding::k_fields`.
- The raw datagram is built only when it is sent. The comparison uses its size, computed from the records: 1 type byte + 8 bytes `actions_received` (`encodeSnapshot` layout, `messages.hpp:304-308`) + `|head| + Σ over the six sections of (4 + Σ record sizes) + |tail|` (`joinSnapshotRecords`, `snapshot_records.hpp:38-41`). This goes in a file-local helper in `game_host.cpp` whose `\brief` cites both layouts. The send rule ("the delta when shorter, else raw") is unchanged.
- Remove the ISSUE 26-11-04-08 link at `:1121` and delete `docs/issues/low-26-11-04-08-field-delta-encoder-cost.md`.

### Expected effect

These are estimates; the probe measures them.
- At 64 clients, all joiners ack the previous cadence tick (loopback, no ping). Their per-joiner phases give at most 4 (base kind, target kind) groups, so each distinct entry is encoded about 4 times per pass instead of 64.
- Misses: 4 × 64 entries × about 4.3 µs, about 1.1 ms per send tick.
- Hits: 4,096 lookups at about 0.15 µs each (a hash of the fixed key plus about 600 B of comparison), about 0.6 ms.
- Together that is about 0.35 ms per tick, against the 3.5 ms of `k_fields` and the XOR work of `k_bytes` today.
- Expected 64-client Budget without `--tally`: at or below the byte-coded 35.7 %.
- With `--tally`, the clients' own `k_fields` tally work still competes for the 16 cores (measured +8.3 points: 78.7 % against 70.4 %), so that run is reported, not gated.

### Public API sketch

`src/unbound/sync/record_delta.hpp` (additions):

```cpp
/// \brief Encoded section entries remembered across encodeRecordDelta calls, so that an entry
///   seen before is not encoded again. Not thread-safe.
class RecordDeltaMemo {
   public:
    /// \brief Forgets every remembered entry.
    void clear();

    /// \brief The number of remembered entries: one per distinct entry input (see the
    ///   memo overload of encodeRecordDelta) seen since construction or the last clear().
    [[nodiscard]] std::size_t size() const;

   private:
    // implementation-defined
};

/// \brief encodeRecordDelta(base, target, agent_coding), reusing the entries `memo` remembers
///   and remembering the ones it encodes.
/// \detail The result equals `encodeRecordDelta(base, target, agent_coding)` byte for byte for
///   every content of `memo`, including entries remembered from calls with other bases, targets,
///   heads or codings. A section entry's input is: its section, its record key, `agent_coding`,
///   the bytes of the first base record with that key in that section (or that there is none),
///   the target record's bytes, and, in the agent section only, readSnapshotHead(base.head) and
///   readSnapshotHead(target.head). An entry whose input equals a remembered one reuses its bytes;
///   any other is encoded and remembered, adding 1 to `memo.size()`. Head and tail bodies and
///   section counts are not remembered. The memo keeps copies of the record bytes it was given and
///   grows until clear().
/// \pre as encodeRecordDelta(base, target, agent_coding).
[[nodiscard]] std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base,
                                                       SnapshotRecords const& target,
                                                       AgentEntryCoding agent_coding,
                                                       RecordDeltaMemo& memo);
```

`src/unbound/server/game_host.hpp`: the private `void sendSnapshotTo(Joiner& joiner, RecordDeltaMemo& memo);`, with its comment saying that the memo is shared by every joiner of one snapshot pass. The public contract (`k_full_snapshot_period`'s "Delta rule") is unchanged: same datagrams, same choice of delta or raw.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/sync/record_delta.hpp` | `//src/unbound/sync:record_delta` | 53 |
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 45 (private declaration only) |

Size: 4 source files (`record_delta.hpp/.cpp`, `game_host.hpp/.cpp`) plus one issue file deleted; 2 modules; about 60 to 80 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Wire, snapshot version, kernel hash, replay format | Unchanged; the datagrams are byte-identical. |
| P-NET-28 | Still the open real-link check of `k_fields`; no new playtest step. |
| STATUS | The orchestrator updates the "Netcode and prediction" Budget sentence from the probe. |
| Issues | 26-11-04-08 closes (its file and link are removed). |

## Acceptance criteria

1. `record_delta.hpp` declares `RecordDeltaMemo` and the memo overload with the sketch's Doxygen. The other `encodeRecordDelta` and `decodeRecordDelta` declarations and their output are unchanged.
2. `GameHost`:
   - one `RecordDeltaMemo` is created per snapshot pass and passed to every `sendSnapshotTo` call of that pass;
   - `sendSnapshotTo` calls the memo overload with `AgentEntryCoding::k_fields`;
   - `encodeSerializedSnapshot` is called only on the path that sends the raw datagram.
3. `docs/issues/low-26-11-04-08-field-delta-encoder-cost.md` is deleted, and `grep -rn "26-11-04-08" src tests docs` finds nothing outside `docs/reports/`.
4. The last commit's message holds four runs on the branch, built with `bazel build //...` and run from the worktree root with nothing else building. The runs are `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15` with:
   - (a) `--clients 32`;
   - (a') `--clients 32 --tally`;
   - (b) `--clients 64`;
   - (b') `--clients 64 --tally`.

   For each run the message lists the "Avg tick … Budget" and "Server bandwidth" lines and the two delta "Snapshots" lines. Required:
   - b's Budget is at most 35.7 %;
   - a's Budget is at most 8.3 %;
   - b' and a' are reported next to net-11's 78.7 % and 11.6 %.
5. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`encodeRecordDelta(base, target, coding, memo)`**
- The result equals the memo-less call, for each call in a sequence on one memo:
  - the same inputs twice;
  - the same public records with another viewer's owner record swapped in;
  - the same records with only the base head's tick changed, using stepped per-viewer, expiry-tick records where the residuals depend on the tick;
  - the same records with only the target head's sections changed (lean against full);
  - the same inputs with `k_bytes`, then `k_fields`;
  - a target key absent from the base;
  - a base with two records under one key (the first is the base);
  - generic records whose heads do not read.
- `size()`:
  - is 0 after construction and after `clear()`;
  - after one call on a fresh memo, equals the number of target section entries with distinct inputs;
  - repeating the identical call leaves it unchanged;
  - a call differing in one agent record adds exactly 1;
  - a call differing only in the base head's tick adds the number of target agent entries (agent inputs include the heads) and nothing for other sections.

**`GameHost` (smoke)**
- Setup: one host on `makeFlatMap()` with the ego and two further agents at 5 m (`makeAgent(x, 5000.0, id)`), snapshot period 5. Three clients join over `LoopbackLink` at different ticks (so their full/lean phases differ). Each client remembers and acks every snapshot through its own `SnapshotBaselines`. Run 100 ticks.
- Every received snapshot decodes to `viewedBy(host state at that tick, that client's agent id)`.
- Each client receives at least one `k_delta_snapshot`.

**Must not be tested:** timing or Budget, the memo's bucket structure, the raw-size helper by itself (it is file-local; the existing host delta tests cover the send rule).

## Playtest steps

None new. P-NET-28 covers `k_fields` on a real link, and this plan sends the same bytes.

## Sequencing

1. **`record_delta`:** `RecordDeltaMemo` and the overload (header, `.cpp`). The memo-less functions keep their code paths. Build, `bazel test //src/unbound/sync/...`, commit.
2. **`game_host`:**
   - one memo per pass;
   - `sendSnapshotTo(joiner, memo)`;
   - raw built only when sent;
   - remove the issue link and the issue file.

   Run `tools/run_tests.sh`, commit.
3. **Probe:** the four runs, key lines in an empty commit, "stress: shared delta entry probe".

Runs in parallel with any plan that touches neither `src/unbound/sync/record_delta*` nor `src/unbound/server/game_host*`.

## Open questions

None.

## Out of scope / follow-ups

- net-13: independent snapshot parts, each at most `k_max_whole_payload_bytes` (closes 26-10-26-03). It reuses this memo, since parts are encoded per joiner too.
- If b misses 35.7 %, profile one 64-client run (`//unbound/profile`) before planning further cuts. The candidates are `viewerRecords` copying both record sets per joiner (about 2 × 20 KB and 130 allocations per joiner per pass at 64) and a layout pass that does not build a `PlayerState`.
- The stress tally's `k_fields` work inflates `--tally` Budgets; a tally that reuses the client's own decode would make `--tally` runs comparable again.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; the overload's `\pre` names the real precondition.
- [x] Every number has a source (net-11 probe commit `65c6416`, `generated/net11-probe/`, the planner's no-tally rerun on `e81998a`); the per-entry cost and the expected effect were recomputed from them.
- [x] "Current state" cited from code read for this plan (`game_host.cpp:64-76, 1093-1137, 1330-1353`; `record_delta.cpp:185-202, 296-330`; `messages.hpp:304-313`; `snapshot_records.hpp:38-41`).
- [ ] Cost premise probed: the post-memo Budget is an estimate. The no-tally baseline of `k_fields` (70.4 %) is measured; a no-tally `k_bytes` baseline at 64 is not, so 35.7 % (measured with `--tally`) is the conservative bar.
- [x] No playtest IDs needed; the issue named exists; no "with tests" in coder steps.
- [x] No new dependency edge (`server -> sync` exists).
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
