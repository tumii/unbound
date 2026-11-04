# PLAN-net-2-delta-every-snapshot: every snapshot as a record delta against the acked baseline

Status: ready (runs after `PLAN-net-1-record-delta-codec.md` has merged)
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md (netcode review, planning session 11-04; decisions in `docs/plans/PLAN-runway.md`, "Netcode review")
Concept sources: guidance/unbound - netcode.csv row "filter-based approach (server)": "server receives incremental updates (often) + state-snapshots (not so often)". No `guidance/deviation-*.md` touches it yet.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second plan of the netcode series: it puts net-1's codec on the wire.

## Goal

Every snapshot after a joiner's first, lean or full, goes out as a record delta against the newest snapshot that joiner acked, and the host keeps one shared ring of recent snapshots instead of 64 per joiner. This fixes a defect that makes today's full snapshots go out raw almost always, and is the first large cut toward a 32-player snapshot of about one datagram (developer: 32 players now, nothing that blocks 64).

## Scope

- In:
  - `SnapshotBaselines` (new, `net`): the client's one decode path for raw and delta snapshots and its baseline store, used by the joining client's session and by the stress client. Both kinds go through `decode`, and `remember` takes what `decode` returned, so a later plan can add fields to the decoded snapshot (net-3: which agent was written in owner form) without touching either client.
  - `GameHost`: a shared ring of the last 64 cadence snapshots' records (lean and full per tick); per joiner only the ticks and kinds it was sent; an ack counts only for a tick that joiner was sent; every non-first cadence snapshot is a `k_delta_snapshot` against the joiner's newest acked tick when that tick is still held and the delta datagram is smaller, else a raw `k_snapshot`.
  - The joining client (`app/session.cpp`) and the stress client (`tests/stress/stress_client.cpp`) decode raw and delta snapshots through `SnapshotBaselines::decode`, and remember and ack every snapshot they apply.
  - `net/messages.hpp`: the delta datagram's Doxygen names the record delta.
  - Closes issue 26-08-04-08 (per-joiner baseline caches).
- Out:
  - The local simulated-ping path in `session.cpp` (lines 1796-1816) keeps raw snapshots.
  - The two-tier cadence (`k_full_snapshot_period = 4`, first snapshot full) and the snapshot rate (`k_snapshot_hz = 20`) stay.
  - Fragmentation, loss handling, event batching: plan 4 of the series (26-10-26-03 stays open).
  - The replay recorder and codec keep `sync/byte_delta`.

## Current state

- Cadence: `k_snapshot_hz = 20` (`app/session.cpp:99`), `GameHost::k_full_snapshot_period = 4` (`server/game_host.hpp:173-175`). Each cadence tick the host serializes `full_bytes` (`k_full`) and `lean_bytes` (`k_agents_only | k_deployables`) once (`game_host.cpp:1315-1318`).
- `GameHost::sendSnapshotTo` (`game_host.cpp:1068-1113`):
  - a lean goes out raw, never as a delta (`:1081-1083`);
  - a full is byte-delta'd only when the joiner's `last_acked_ns` names a tick in its own `sent_snapshots`, which caches fulls only (`:1088-1112`, capacity `k_max_cached_snapshots = 64`, `:33`);
  - and only when the delta plus 9 bytes is smaller than the full (`:1099`).
- The ack handler sets `last_acked_ns` to the newest acked tick, whatever it is (`game_host.cpp:861-869`). The client acks every snapshot it applies (`session.cpp:2796`), three of four of them leans. So when a full is due, `last_acked_ns` is almost always a lean's tick, the lookup misses, and the full goes out raw. Defect; the tests do not see it because `SendsDeltaSnapshotsOnceAcked` (`game_host_test.cc:325-372`) acks the first snapshot, which is a full.
- `changeMap` clears each joiner's `last_acked_ns`, `sent_snapshots` and `snapshots_sent` (`game_host.cpp:565-567`).
- `LoopbackLink` has a per-datagram `drop_probability` (`net/loopback_link.hpp:23`).
- Joining client (`session.cpp`):
  - `snapshot_baselines` is a `std::map<int64, bytes>` of up to 64 entries (`:2728-2729`), filled with `serializeWorldState(snapshot)` with the default `k_full` mask, whatever the snapshot's own sections were (`:2792`);
  - `k_delta_snapshot` looks up the base tick, skips when absent, and rebuilds with `decodeByteDelta` (`:2961-2975`);
  - the map has `clear()` on a map change (`:2871`);
  - every dispatch is wrapped in `try`/`catch` that drops a datagram that fails to decode (`:3178-3180`).
- Stress client (`tests/stress/stress_client.cpp:308-344`): acks each raw `k_snapshot`, counts `k_delta_snapshot` arrivals and drops them.
- Issue `low-26-08-04-08-snapshot-baseline-cache-per-joiner.md`, linked at `game_host.hpp:564`.
- Probe (planning session, before this series): `stress_harness --clients 32 --duration 15 --map maps/drop.fpsmap`: about 355 KB/s server out per client.

## Design

### Modules and files

- New target `//src/unbound/net:snapshot_baselines` (`net/snapshot_baselines.hpp`, `.cpp`). Deps: `:messages`, `//src/unbound/sync:serialization`, `//src/unbound/sync:record_delta`, `//src/unbound/sync:snapshot_records`, `//unbound/state:world`. Edge `net -> sync` is allowed (`scripts/dependency_rules.txt:57`). It lives in `net`, not `client`, because `client -> sync` is not an allowed edge.
- `server/game_host.hpp/.cpp`, `server/BUILD.bazel`: the ring, the per-joiner kinds, the ack rule, the send rule; `:game_host` drops `//src/unbound/sync:byte_delta` and gains `//src/unbound/sync:record_delta` and `:snapshot_records`; `:game_host_test` (`server/BUILD.bazel:299`) swaps `byte_delta` for whatever its adapted cases use.
- `app/session.cpp`, `app/BUILD.bazel`: `snapshot_baselines` becomes a `SnapshotBaselines`; drop the `byte_delta` dep.
- `tests/stress/stress_client.cpp/.hpp`, `tests/stress/BUILD.bazel`: a `SnapshotBaselines` member; deltas rebuilt, applied and acked like raw snapshots.
- `net/messages.hpp`: Doxygen of `encodeSnapshotAck` and `encodeDeltaSnapshot` only.

### Host rule

- Ring: each cadence tick (`m_ticks_since_start % m_snapshot_period_ticks == 0`), before the per-joiner sends, the host pushes `{tick_ns, snapshotRecords(state, k_full), snapshotRecords(state, k_agents_only | k_deployables)}` into one ring of at most `k_max_cached_snapshots` (64) entries, oldest dropped. The raw bytes it sends are `joinSnapshotRecords` of those records.
- Per joiner: `sent` = a deque of `(tick_ns, kind)` for the last 64 cadence snapshots sent to it, replacing `sent_snapshots`. `snapshots_sent` and the full/lean choice stay as they are.
- Ack: a `k_snapshot_ack` sets `last_acked_ns` only when its tick is in that joiner's `sent` and is newer than the current `last_acked_ns`; any other ack is ignored.
- Send: for a joiner's non-first cadence snapshot, when `last_acked_ns` is set, is in `sent`, and the ring still holds that tick, the base is that ring entry's records of the kind recorded in `sent` for it. The host sends `encodeDeltaSnapshot(base tick, encodeRecordDelta(base, target), actions_received)` when that datagram is shorter than the raw `k_snapshot` datagram of the target; otherwise, and without a usable base, the raw `k_snapshot`.
- `changeMap` clears the ring, and per joiner `last_acked_ns`, `sent` and `snapshots_sent` (its next snapshot is a raw full, as today).

### Client rule

- `k_snapshot` and `k_delta_snapshot` both go through `SnapshotBaselines::decode(datagram)`; `nullopt` (a delta whose base is not held) skips the datagram as today; a value goes through one `apply_authoritative(ReceivedSnapshot const&)` path.
- `apply_authoritative`, after applying (not for a snapshot it skips as older than the last applied), calls `remember(received)` and then acks as today. `remember` stores `snapshotRecords(world, sections)` with the snapshot's own decoded sections: the client's records for a tick then equal the host's records for the same tick and kind, because decoding and re-encoding is exact (the round-trip the existing `session.cpp:2722-2727` comment relies on).
- A map change calls `clear()`.
- "Full" is decided by bits, not by mask equality: `(sections & SnapshotSections::k_full) == SnapshotSections::k_full` in `apply_authoritative` (`session.cpp:2773`), in the local simulated-ping path (`session.cpp:1806`) and in the stress client (`stress_client.cpp:317`), which today compare `sections == SnapshotSections::k_full`. Same result for every mask sent today; plan net-4 adds a section bit to every network snapshot, and an equality test would then read every full as lean.

### Public API sketch

`src/unbound/net/snapshot_baselines.hpp`:

```cpp
/// \brief One snapshot as the client received it: the world, the sections it carried and its
///   actions-received marker.
struct ReceivedSnapshot {
    WorldState world;
    SnapshotSections sections = SnapshotSections::k_agents_only;
    std::uint64_t actions_received = k_every_action_received;
};

/// \brief The client's snapshot decode and delta baselines: the records of the snapshots it
///   remembered, by tick, and the decode of a raw or delta snapshot datagram.
/// \detail Holds at most k_capacity ticks; remembering beyond that drops the oldest tick. Not
///   thread-safe; one per client session.
class SnapshotBaselines {
   public:
    /// \brief How many snapshots are kept: as many as the host's ring holds.
    static constexpr std::size_t k_capacity = 64;

    /// \brief Decodes a k_snapshot or k_delta_snapshot datagram.
    /// \detail k_snapshot: `world` and `sections` as `decodeSnapshot`, `actions_received` as
    ///   `decodeSnapshotActionsReceived`. k_delta_snapshot: nullopt when no baseline is held for
    ///   its base tick (`decodeDeltaSnapshotBaseTick`); otherwise `world` and `sections` are
    ///   `deserializeWorldState(joinSnapshotRecords(decodeRecordDelta(baseline, delta)))` and its
    ///   sections, `actions_received` as `decodeDeltaSnapshotActionsReceived`. Remembers nothing.
    /// \throws std::runtime_error when `datagram` is of another type, its delta does not decode
    ///   (decodeRecordDelta), or its world bytes do not decode (deserializeWorldState).
    [[nodiscard]] std::optional<ReceivedSnapshot> decode(std::vector<std::byte> const& datagram) const;

    /// \brief Remembers `snapshot` as the baseline of its tick:
    ///   `snapshotRecords(snapshot.world, snapshot.sections)`.
    /// \detail Replaces a baseline already held for `snapshot.world.tick`; when this makes more
    ///   than k_capacity, the baseline with the lowest tick is dropped. `actions_received` is not
    ///   part of the baseline.
    /// \pre `snapshot.sections` does not have `k_presentation` (the network never sends it).
    void remember(ReceivedSnapshot const& snapshot);

    /// \brief Forgets every baseline.
    void clear();

    /// \brief The number of baselines held.
    [[nodiscard]] std::size_t size() const;
};
```

`src/unbound/server/game_host.hpp`, changed Doxygen (the class comment's `tick()` bullet, `k_full_snapshot_period`, `changeMap`, and the `Joiner` members' comment at `:591-601`):

```cpp
/// \brief Two-tier cadence: a joiner's first snapshot and every k_full_snapshot_period-th one
///   after it is FULL (every section); the others are LEAN (agents and deployables).
/// \detail Delta rule, per joiner: an ack (k_snapshot_ack) counts only when its tick is one of
///   the last 64 cadence snapshots this host sent that joiner since its Hello or the last
///   changeMap, and is newer than the joiner's current acked tick; other acks are ignored. Every
///   cadence snapshot but a joiner's first is sent as a k_delta_snapshot naming the joiner's
///   newest counted ack as its base tick, its delta `encodeRecordDelta(records of the base,
///   records of this snapshot)` where each side's records are `snapshotRecords` of the host's
///   state at that tick with the sections that joiner was sent then (full or lean), when the base
///   tick is still among the host's last 64 cadence ticks and the delta datagram is shorter than
///   the raw k_snapshot datagram of this snapshot; otherwise the raw k_snapshot. Lean and full
///   snapshots follow the same rule.
static constexpr int k_full_snapshot_period = 4;
```

`changeMap`'s Doxygen: "clears ... every joiner's snapshot delta baseline" becomes "clears the host's snapshot ring and every joiner's sent ticks and acked tick (so its next snapshot is a raw FULL; an ack for an earlier tick is ignored)".

`src/unbound/net/messages.hpp`, `encodeSnapshotAck`: "the server may then send later snapshots as a byte-delta (sync/byte_delta) against the acked baseline's serialized bytes" becomes "as a record delta (sync/record_delta) against the records of the acked snapshot". `encodeDeltaSnapshot`: "then the byte-delta" becomes "then `encodeRecordDelta(base records, target records)`".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `net/snapshot_baselines.hpp` (new) | `//src/unbound/net:snapshot_baselines` | new |
| `server/game_host.hpp` (private members, Doxygen) | `//src/unbound/server:game_host` | 43 |
| `net/messages.hpp` (Doxygen only) | `//src/unbound/net:messages` | 101 |
| `app/session.cpp` (no header change) | `//src/unbound/app:session` | 34 |

- Size: about 12 files (2 new, `game_host.hpp/.cpp`, `session.cpp`, `stress_client.cpp/.hpp`, `messages.hpp`, 4 BUILD files) plus existing tests that follow the API (`game_host_test.cc`: `SendsDeltaSnapshotsOnceAcked`, `DeltaBaselinesFollowEachClientsOwnAck`). About 80-100 coder turns.
- Four packages (net, server, app, tests/stress) is over the three-module guide. The wire change has to land on host and both clients at once (the old byte delta and the record delta do not decode each other), and each of the four edits is small. Splitting would leave `main` with a host and a client that cannot talk.
- `messages.hpp` is a Doxygen-only edit in the last step.

### Derived data

- Snapshot layout and `k_snapshot_format_version` (75): unchanged. Kernel hash: unchanged. Replays: unaffected.
- Wire: `k_delta_snapshot`'s payload changes from a byte delta to a record delta; there is no protocol version, so a build before this plan and one after cannot play together.
- STATUS "Netcode and prediction" (snapshots bullet) and MAP's net entry: orchestrator.
- Issue 26-08-04-08: deleted with its link at `game_host.hpp:564`.

## Acceptance criteria

- After a joiner acks a LEAN snapshot, its next cadence snapshot (lean or full) is a `k_delta_snapshot` naming that tick, and the rebuilt world equals the host's state at that tick (`worldSignature`, `game_host_test.cc`).
- An ack for a tick the host never sent that joiner (or sent before the last `changeMap`) changes nothing: the next snapshot is what it would have been without it.
- After `changeMap`, each joiner's next snapshot is a raw `k_snapshot` with every section.
- With two joiners acking different ticks, each delta names that joiner's own tick and rebuilds exactly.
- An ack older than the host's last 64 cadence ticks gives a raw `k_snapshot`.
- `GameHost` holds no per-joiner snapshot bytes (read in `game_host.hpp`: the `Joiner` struct has no `sent_snapshots`), and issue 26-08-04-08 is deleted with its link.
- The joining client applies rebuilt deltas through the same path as raw snapshots and acks them (end-to-end test over `LoopbackLink`, see the smoke scenario).
- No `sections == SnapshotSections::k_full` comparison is left in `session.cpp` or `stress_client.cpp` (`grep`); "full" is the bit test of the client rule.
- Stress probe: `bazel-bin/tests/stress/stress_harness --clients 32 --duration 15 --map maps/drop.fpsmap`, run once on `main` before the change and once after, on the same machine: server out per client after is at most half of before. Both summary lines are quoted in the commit message of the last step.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`SnapshotBaselines` (built with `GameHost`-free worlds, `makeAgent`, `serializeWorldState`, `snapshotRecords`, `encodeRecordDelta`, `encodeSnapshot`, `encodeDeltaSnapshot`):
- Raw: `decode(encodeSnapshot(w, m, a))` gives `w` (compared by `worldSignature` and by re-serialization), `m` and `a`, for `m` full and lean; it remembers nothing (`size()` unchanged).
- Round trip: `remember({w0, m0, a0})`, then a datagram `encodeDeltaSnapshot(tick of w0, encodeRecordDelta(snapshotRecords(w0, m0), snapshotRecords(w1, m1)), a)`; `decode` gives `w1`, `m1` and `a`. Classes: full base and full target; lean base and full target; full base and lean target; an agent added; an agent removed.
- Remembering a decoded raw snapshot: `remember(*decode(raw datagram of w0))`, then a delta against tick of w0 decodes exactly.
- Unknown base tick: `nullopt`.
- Capacity: after remembering ticks 1..65, a delta against tick 1 gives `nullopt`, against tick 2 decodes; `size()` is 64.
- Same tick remembered twice: the second replaces the first (a delta encoded against the second decodes exactly).
- `clear()`: `size()` 0, every delta `nullopt`.
- Throws: a datagram of another type (e.g. `encodeSnapshotAck`); a delta datagram whose delta is cut short; a raw datagram whose world bytes are cut short.
- Undefined, do not test: `remember` with `k_presentation`.

`GameHost` (through `LoopbackLink`, as the existing `game_host_test.cc` cases):
- Each acceptance case above that names `GameHost`, with `snapshot_period_ticks` small enough to see several cadence ticks in a short loop.
- Lean and full alike: a run of 8 cadence snapshots after one ack, with the client acking each rebuilt one, sees only `k_delta_snapshot` datagrams, each naming the previous snapshot's tick, each rebuilding to the host's state.

Smoke (end to end): a `GameHost` (`snapshot_period_ticks = 5`) with 8 agents and a test client over a `LoopbackLink` with `drop_probability = 0.05`, 400 ticks with movement inputs. The test client decodes every `k_snapshot` and `k_delta_snapshot` with `SnapshotBaselines::decode` (skipping `nullopt`); a decoded snapshot is applied to a `GameClient` when newer than the last applied, then remembered and acked (`encodeSnapshotAck`). Expected: the client applies snapshots throughout (at least one per 20 ticks after the first second), at least half of the applied ones arrived as `k_delta_snapshot`, and the last applied world equals the host's state at its tick.

Do not test: exact delta sizes, the ring's internal layout, which ring entry is evicted beyond what the acceptance cases show, the stress probe's numbers (the commit message carries them).

## Playtest steps

- P-NET-24 Delta snapshots on a real link: machine A runs `./play --host` on `drop` with `bots = 6`; machine B joins over the LAN, then over the Internet with the port forwarded. Play 5 minutes each: ski, jet, fight the bots, die and respawn, then have A run `/force map cave`. Correct: remotes and bots move as smoothly as before this change, the map change lands both on cave's spawn screen, no freezes. Wrong: B's world freezes for half a second or more while A's keeps moving (B lost its baseline and waits), remotes stutter after a respawn, or B stays on drop after the map change.

## Sequencing

1. `net/snapshot_baselines.hpp/.cpp` and the `:snapshot_baselines` target. Builds alone; nothing uses it yet.
2. Host, joining client and stress client together, plus the existing `game_host_test.cc` cases that follow the API:
   - `GameHost` ring, per-joiner `sent`, ack rule, send rule, `changeMap` clears, Doxygen in `game_host.hpp`; delete issue 26-08-04-08 and its link;
   - `session.cpp` on `SnapshotBaselines`;
   - `stress_client` on `SnapshotBaselines`;
   - BUILD deps: drop `byte_delta` where it becomes unused, add the new ones.

   One step, because a host and a client on different delta formats cannot talk and the existing end-to-end tests (`session_test.cc`, `udp_session_test.cc`, `ws_session_test.cc`) need both ends. Before the step, run the stress probe on `main` and keep its summary line.
3. `net/messages.hpp` Doxygen (rebuilds 101 targets once); run the stress probe again and quote both summary lines in this step's commit message.

Does not run beside a plan that edits `server/game_host.*` or `app/session.cpp`.

## Out of scope / follow-ups

The rest of the series is listed in `PLAN-net-1-record-delta-codec.md`, "Out of scope / follow-ups": per-viewer snapshot, facts as events with a client fold, transport (independent datagrams, projectiles out of snapshots, compact events), remote extrapolation with carried controls, and later countdowns to deadlines.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (The bandwidth premise: planning-session probe, and a before/after probe in the commit message.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (four packages, justified above).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
