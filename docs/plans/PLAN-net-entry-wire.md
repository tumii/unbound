# PLAN-net-entry-wire: agent entries go out range-coded

Status: ready
Branch: feature/netcode-review
Pair: high
Backlog source: none; second half of piece NR-6 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, findings B2 and C2 of `docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout). The first half is `PLAN-net-entry-coder.md`.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Snapshots and the delay stream write their agent entries with the range coder that `PLAN-net-entry-coder.md` built.
Agent entries are 53 % of the downlink and shrink to about half, so a client needs about a quarter less bandwidth.
The host spends far fewer cycles on an entry, which is a step towards 32 players on a Raspberry Pi 5.

## Scope

- In:
  - `AgentEntryCoding::k_fields` means the new body; the old field body is deleted;
  - the snapshot format version is raised, once for this branch;
  - two leftovers of NR-5a that need the same rebuild: `narrowedRecords` goes, and four comments lose "lean".
- Out:
  - the coder, its table and its training data (first half);
  - every other section, the head and the tail: byte coding as today;
  - replays: they store `encodeByteDelta` of whole worlds and never held a record delta;
  - the game version, which is cut at the branch end.

## Current state

Read at `a079d1267`, plus the plans of NR-1, NR-5a and the first half, which land before this. **Read the merged code first**; where names differ from the ones here, follow it.

- `sync/record_delta.{hpp,cpp}` after NR-1: `encodeRecordDelta`, `decodeRecordDelta`, `appendRecordEntry(out, section, base, target, coding, heads)`, `RecordHeads{base, target}` and `readRecordHeads`, which gives nothing when either head does not read.
- `sync/snapshot_groups` treats an entry as opaque bytes. It needs no change but the type of the heads.
- An agent entry under `k_fields` is: key, marker 0 (equal), 1 (field body) or m >= 2 (byte body of m - 2 bytes).
- Users of `k_fields`: `GameHost` through `SnapshotGroups`; `net/snapshot_baselines.cpp` (decode); `server/delay_ring.cpp` and `net/delay_stream.cpp` (sections `k_full | k_loadouts | k_presentation`, a base 5 ticks old, none for a key batch); `tests/stress/traffic_tally.cpp`.
- `sync/agent_entry.hpp` from the first half: `appendAgentBody`, `readAgentBody`.
- `narrowedRecords` (`sync/serialization.hpp`) has no production caller after NR-5a.
- "Lean" is still said in `unbound/state/world.hpp` (two comments), `physics/flag_step.hpp` and `sync/serialization.cpp` (a comment above the flags in `snapshotRecords`).
- `physics/kernel_identity_test.cc` pins two hashes over serialized worlds, whose header holds the version byte. `docs/STATUS.md` names both and the version.

## Design

### Format

Under `k_fields` an agent entry is `varint key, body`, the body being the one `appendAgentBody` writes. No marker.
An unchanged agent still costs its key plus one byte, and an entry is still at least two bytes, so the decoder's bound on a section count (remaining bytes / 2) stays right.
`k_bytes` does not change. It stays as the coding of the other sections and as the plain reference in tests.

### `record_delta`

- `appendRecordEntry`, for `RecordSection::k_agents` under `k_fields`: the key, then `appendAgentBody`. Every other case as before.
- `decodeRecordDelta`, same case: the key, then `readAgentBody` at the reader's position. Its `max_bytes` is the smaller of `k_max_record_bytes` and what is left of `k_max_rebuilt_snapshot_bytes`; then the record's real size is charged. `DeltaReader` needs one function for that.
- `RecordHeads::base` becomes `std::optional<SnapshotHead>`. `readRecordHeads` gives nothing only when the target's head does not read. Without this an agent without any base snapshot could not be coded by fields, and the first snapshot after a join would hold plain records.
- Delete: `residualImage`, `fromResidualImage`, `predictField`, `positionTravel`, `extrapolatedTicks`, `withinWireSpeed`, `isPositionField`, `fieldValue`, `setField`, `widthMask`, `signExtend`, `BaseLayouts`, the old agent entry function, `readHeads` if still there, `k_max_extrapolated_ticks`, and the `length_bias` parameters if nothing else uses them.
- `agentRecordLayout` loses its production caller and stays: the test of the field table compares against it. Say so in its Doxygen.

### Version

`k_snapshot_format_version` = the value on `main` at that moment, plus one. This is the raise the runway allows once for the branch.
Both hashes in `kernel_identity_test.cc` move with it and only because of it. To show that: with the version put back, both keep their old values. Write that into the commit message.

If `main` raises its version later, the merge takes the larger number plus one and new kernel hashes. `agent_entry_identity_test` does not see the version and must not change then.

### Public API sketch

```cpp
enum class AgentEntryCoding : std::uint8_t {
    /// Agent entries as every other section's: marker 0, or marker m >= 1 with L = m - 1 bytes
    /// by tokens.
    k_bytes,
    /// Agent entries: varint key, then the body appendAgentBody (sync/agent_entry.hpp) writes.
    k_fields,
};

/// \brief The heads of a base and a target, read through readSnapshotHead.
struct RecordHeads {
    /// Empty when there is no base snapshot or its head does not read.
    std::optional<SnapshotHead> base;
    SnapshotHead target;
};

/// \brief The heads, or nullopt when the target's does not read (readSnapshotHead). Pure.
[[nodiscard]] std::optional<RecordHeads> readRecordHeads(std::span<std::byte const> base_head,
                                                         std::span<std::byte const> target_head);
```

`encodeRecordDelta`, the paragraph on `k_fields`, replacing everything from "With `agent_coding` == k_fields" to "holds for both. Deterministic.":

```cpp
/// \detail With `agent_coding` == k_fields each agent entry is varint(key) followed by
///   appendAgentBody(first base record with the key, or none; the target record; both heads as
///   readSnapshotHead reads them). An agent equal to its base costs its key varint plus one byte
///   under both codings, so the identical-records formula above holds for both. Every other
///   section, the head and the tail are written alike under both. Deterministic.
```

`appendRecordEntry`: "`heads` matters only for RecordSection::k_agents under k_fields; empty then means that the target's head did not read, and the record is stored whole."

`decodeRecordDelta`, the `\throws` clause and the paragraph on `k_fields`:

```cpp
/// \throws ... With k_fields also whatever readAgentBody throws on an agent entry; a record it
///   returns counts against k_max_rebuilt_snapshot_bytes like any other.
/// \detail A delta decoded with the other coding than it was encoded with is memory-safe: it throws
///   or returns some records.
```

The paragraph on decoding against another base speaks of byte bodies; add "and, for agent entries under k_fields, as readAgentBody says".

### Blast radius

Direct references in the BUILD files; the coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for each before the first build and puts the numbers into the first commit message.

| Header | Target | References | Step |
|---|---|---|---|
| `unbound/state/world.hpp` | `//unbound/state:world` | 292 | 1, comments only |
| `sync/serialization.hpp` | `//src/unbound/sync:serialization` | 80 | 1 |
| `sync/record_delta.hpp` | `//src/unbound/sync:record_delta` | 14 outside `sync` | 2 |

Size: 9 production files (`record_delta.{hpp,cpp}`, `serialization.{hpp,cpp}`, `snapshot_groups.cpp`, `world.hpp`, `flag_step.hpp`, `tools/entry_tables/main.cpp`, `sync/BUILD.bazel`), the kernel test, and tests that name a deleted symbol. About 60 coder turns.

### Derived data

- `k_snapshot_format_version`: raised. Recordings of earlier builds no longer open, as after every raise.
- `k_kernel_identity_hash`, `k_ski_lock_identity_hash`: new values. The simulation does not change.
- `docs/STATUS.md` version block: the orchestrator, at the merge.
- Game version and `k_game_versions`: at the branch end.
- Training files and the table: unchanged.

## Decisions taken for this plan

The developer delegated these; each is binding for the coder.

1. **`k_fields` keeps its name.** It still means "field by field", and about 30 files name it.
2. **The delay stream changes with the snapshots.** Keeping the old field body for it alone would keep the whole old coder.
3. **No fallback to the shorter of two codings.** Comparing would cost the time this piece saves, and a stored record exists only for records outside the table.
4. **The version is raised here, though no record changes its layout.** The version stands for "both sides read the same bytes the same way", and the tables are part of that. The runway lets the first piece that needs it take the raise.

## Acceptance criteria

1. Every existing test of `net`, `server`, `session` and `tests/stress` that does not name a deleted symbol passes without edits, `traffic_tally_test` included.
2. `grep -rn "residualImage\|k_max_extrapolated_ticks\|narrowedRecords" src tests tools` finds nothing.
3. `grep -nw "lean" unbound/state/world.hpp src/unbound/physics/flag_step.hpp src/unbound/sync/serialization.cpp` finds nothing.
4. `k_snapshot_format_version` is `main`'s value plus one, and the commit message states that both kernel hashes keep their old values with the version put back.
5. On both training files a public entry written by `appendRecordEntry` takes at most the size criterion of the first plan, measured against the size of the old coding that its `report` printed.
6. `agent_model_data.inc` and the constant in `agent_entry_identity_test` are not in the diff.

## Test contract

Do not test: exact entry sizes other than an unchanged agent's, `k_snapshot_format_version` as a number, table values.

**1. `record_delta_test`**
- Goes, because its subject is gone: the cases on residual images, zigzag tokens, marker 1, the position window, and the size bound of `k_fields` against `k_bytes` (`AnAgentMovingAtItsVelocity...`, `OutsideThePredictionWindow...`, `FieldResiduals...`, `WrappedFields...`, `AVelocityChangingLinearly...`, `AnAllZeroFieldBody...`, `MarkerOne...`, `WithHeadsThatDoNotRead...`).
- Stays, for both codings: round trips, the identical-records formula, first base record of a double key, wrong base, wrong coding, the rebuilt limit.
- New: an agent entry equals `varint(key)` followed by `appendAgentBody` of the same inputs. Without a base snapshot, with a base lacking the agent, with a base head that does not read, with a target head that does not read.
- `readRecordHeads`: target 13 bytes: nothing. Base 13 bytes or empty: a value with an empty `base`.
- Rebuilt limit under `k_fields`: agents that alone exceed `k_max_rebuilt_snapshot_bytes` throw, coded by fields and stored whole.

**2. Hostile input** (`record_delta_test`)
- Deltas of a 32-agent world with 1 to 8 flipped bits, cut short, or decoded against another base: `decodeRecordDelta` throws `std::runtime_error` or returns. Fixed seeds, a few seconds.
- The same through `SnapshotBaselines::decodeParts`, where the decoded records also pass `deserializeWorldState`: throws or returns.

**3. Delay stream** (`delay_stream_test`, `delay_ring_test`)
- Key batch and following batches over a stepped world with cooldowns running: the rebuilt world bytes equal `serializeWorldState` of the recorded world.

**4. Sizes** (`entry_tables_test`)
- The size case compares with the old coding's two mean sizes as constants, since the old coding is gone. They come from the `report` output in the first plan's commit; that commit is named next to them only in the commit message, not in the code.

**Smoke scenario** (loopback, a real `GameHost`, two joiners with latency, jitter and 1 % loss, bots that move, fire, ski and grapple, at least 600 ticks): every complete decoded snapshot equals the world `GameHost`'s class Doxygen describes. `snapshot_delta_test` and `snapshot_encode_oracle_test` already have this shape; extend one rather than adding a third.

## Playtest steps

None. The coding is exact, and the tests hold that. Smoothness on a real link is covered by existing steps; none is superseded.

## Sequencing

Needs NR-1, NR-5a and the first half merged, and the first half's `report` numbers.

1. **Shared headers, one commit.** Raise the version, re-pin both kernel hashes, delete `narrowedRecords` with its cases in `snapshot_records_test.cc`, reword the four comments. This rebuilds most of the tree once.
2. **The switch, one commit.** `RecordHeads`, `appendRecordEntry`, `decodeRecordDelta`, the Doxygen above, the deletions, the BUILD deps, the heads in `snapshot_groups.cpp`. `report` drops the columns of the old coding, and `tools/entry_tables` the BUILD deps only they needed. Delete the test cases that name a deleted symbol, and no others; list failing cases that describe the old format in the commit message for the tester.
3. **Delay stream.** Look at its line in the first plan's `report`.
   - At most today's size: nothing to do.
   - Up to 10 % above: go on, and say so in the hand-over.
   - More: `BLOCKED`.
4. **Measure** (orchestrator, at the merge, on a quiet slot). The stress harness with `--clients 32 --duration 30 --ping 60 --jitter 5 --tally` on `ubd_drop`, once on the commit before step 2 and once on the tip.
   - Sanity: the public entry mean of the run before is between 33 and 40 B; the report says bots cost 36.5 B. Otherwise the setup differs; fix that first.
   - Public entry mean after at most 0.65 of before: as planned; both numbers and the KB/s per client go into the runway's "Measured facts". The limit is looser than for recordings, because the table never saw circling bots.
   - Above that: keep the merge, since recordings of people are the goal, and tell the planner.
   - Host CPU: note the average and maximum tick of both runs. No limit; the branch end judges it.

For the orchestrator at the merge:
- `docs/STATUS.md`: version, both hashes. `docs/status/network.md`, "Snapshots": the agent entry coding. `docs/MAP.md`: `record_delta`, `serialization` without `narrowedRecords`.
- `docs/STATUS.md`, the line "A serialized-field change bumps the snapshot version ...": an agent field also needs a row in `sync/agent_fields.hpp`, a line in `sync/agent_walk.hpp` and `bazel run //tools/entry_tables -- train`.
- Tell the session of `feature/visual-fidelity-opus-5-6` the same: its queued weapon switch is such a field. Until it is added, entries are stored whole: correct, but several times larger, and `agent_fields_test` fails.

## Follow-ups

- The runway's NR-9 (spreading snapshots over the ticks) causes more misses in the shared entries. Its plan can use the nanoseconds per entry from the first half's `report`.
- `AgentEntryCoding` could go if tests stopped using `k_bytes` for agents. For the cleanup plan, only if cheap.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed function in the API sketch has `\brief`.
- [x] Every number has a source, and every criterion was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan; what NR-1, NR-5a and the first half change is cited from their plans.
- [x] Size and speed premises are measured in the first half, before this plan starts; step 4 measures the wire, with a sanity line and a rule for each outcome. Derived data is listed.
- [x] Playtest steps: none.
- [x] No "with tests" in coder steps; no issue IDs or scene shots.
- [x] No new dependency edge between packages; no include cycle.
- [ ] Blast radius: references counted in the BUILD files, transitive counts missing (no Bazel during planning; the coder adds them). Shared headers are a step of their own.
- [x] Simulation invariants hold: the simulation is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
