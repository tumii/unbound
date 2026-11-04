# PLAN-net-4-per-viewer-snapshots: the host sends each joiner a per-viewer snapshot

Status: ready (runs after `PLAN-net-2-delta-every-snapshot.md` and `PLAN-net-3-per-viewer-records.md` have merged)
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md (netcode review, planning session 11-04; decisions in `docs/plans/PLAN-runway.md`, "Netcode review")
Concept sources: guidance/unbound - netcode.csv row "(user)": "local filter gets updated continuously with local input and as often as possible by server data". No `guidance/deviation-*.md` touches it yet.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Fourth plan of the netcode series: it puts net-3's record forms on the wire. Server module only; both clients already decode per-viewer snapshots after net-2 and net-3.

## Goal

Every joiner gets its own agent whole and every other agent in public form. The fields only the owner's prediction reads no longer cost every client bytes on every snapshot. The host still serializes the world once per cadence tick and keeps one shared ring.

## Scope

- In:
  - `GameHost`: every network snapshot (raw or delta, full or lean) carries `k_per_viewer`, with the joiner's own agent in owner form. A joiner without an agent, or whose agent is not in the world, gets every agent in public form.
  - The shared ring keeps one public record set per kind and one owner record per joiner agent per cadence tick; each `sent` entry records the viewer it was built for, so a delta's base is rebuilt exactly as that joiner received it.
  - `game_host.hpp` Doxygen for the per-viewer rule.
- Out:
  - The Welcome (`encodeWelcome`) and the local simulated-ping path in `session.cpp`: unchanged, no `k_per_viewer`.
  - Spectators getting the followed agent's owner record (a follow-up named in net-3).
  - Any change to the clients (net-2 and net-3 did it) or to `sync`.

## Current state

Net-2 has merged (`e7d371f`); the host lines below are cited from `main`. Net-3's names are that plan's contract.

- `GameHost` (`src/unbound/server/game_host.hpp/.cpp`):
  - each cadence tick pushes `CachedSnapshot{tick_ns, full = snapshotRecords(state, k_full), lean = snapshotRecords(state, k_agents_only | k_deployables)}` into `m_snapshot_ring` (at most `k_max_cached_snapshots`, 64, entries), then joins `full_bytes` and `lean_bytes` once and passes them to every joiner's `sendSnapshotTo` (`game_host.cpp:1306-1325`; `CachedSnapshot` and `m_snapshot_ring` at `game_host.hpp:741-748`);
  - per joiner, `sent` is a `std::deque<std::pair<std::int64_t, bool>>` of (tick, full) (`game_host.hpp:610`), `last_acked_ns` beside it (`:609`); `sendSnapshotTo` at `game_host.cpp:1072`. With per-viewer records the raw bytes differ per joiner, so the join moves into the per-joiner send;
  - an ack counts only for a tick in that joiner's `sent` that is newer than its `last_acked_ns`;
  - a non-first snapshot is a `k_delta_snapshot` against the acked tick's records of the recorded kind when the ring holds that tick and the datagram is shorter, else a raw `k_snapshot` (`joinSnapshotRecords` of the target records);
  - `changeMap` clears the ring and per joiner `last_acked_ns`, `sent`, `snapshots_sent`.
- `Joiner::agent_id` (`game_host.hpp:572`) is empty until the joiner's first spawn and then stays for the session; respawns keep it (`game_host.cpp:808-816`, "first spawn: new id"). The listen host's own player is agent `k_ego_agent_id` (0) and is not a joiner. A dead agent is pruned from `WorldState::agents` until it respawns.
- After net-3 (`sync/serialization.hpp`): `SnapshotSections::k_per_viewer`; `snapshotRecords(state, sections, presentation, owner)`; `ownerAgentRecord(state, sections, agent_id)` (nullopt when no agent has the id), equal to the owner's record in `snapshotRecords(state, sections | k_per_viewer, p, agent_id)`; `viewedBy(state, owner)`. `SnapshotBaselines::decode` reports `owner`, and `remember` re-encodes with it.
- Both clients decide "full" by `(sections & k_full) == k_full` (net-2), so the extra bit keeps fulls full.
- `GameClient` carries a remote's whole look from the newest snapshot (`client/game_client.hpp:140-158`); with public records a remote's carried `aim_target` is empty (net-3 "Field decisions").

## Design

### Host rule

- Ring entry per cadence tick: `tick_ns`; `full` = `snapshotRecords(state, k_full | k_per_viewer)`; `lean` = `snapshotRecords(state, k_agents_only | k_deployables | k_per_viewer)` (no owner: every agent public); `owners` = `ownerAgentRecord(state, k_full | k_network_sections, id)` for every joiner `agent_id` it has a value for. The owner record does not depend on full or lean, because neither has `k_loadouts`. Name the mask the ring uses once (one constant or local in `game_host.cpp`, e.g. `k_network_sections = k_per_viewer`) and build the public sets as `k_full | k_network_sections` and `k_agents_only | k_deployables | k_network_sections`, so a later bit (net-5's) is one edit.
- `sent` entries become `(tick_ns, kind, viewer)`, where `viewer` is the joiner's `agent_id` when the snapshot was sent (empty before its first spawn).
- Records of (entry, kind, viewer): a copy of the entry's `full` or `lean`; when `viewer` is set and the entry holds an owner record for it, the agent record keyed `viewer` is replaced by that owner record. By net-3's relation this equals `snapshotRecords(state at that tick, kind | k_per_viewer, nullptr, viewer)`.
- Target: the records of (this tick's entry, this snapshot's kind, the joiner's `agent_id` now). Base: the records of (the acked tick's entry, the kind and viewer `sent` recorded for it). Delta and raw choice as net-2.
- Memory: one owner record (about 440 bytes) per joiner agent per entry, 64 entries; at 32 joiners about 0.9 MB on top of the public sets.

### Modules and files

- `src/unbound/server/game_host.hpp` (private `Joiner::sent` element, ring entry type, Doxygen) and `game_host.cpp` (`sendSnapshotTo` and the cadence push).
- Existing tests that compare a joined client's world with the host's by every field (not by `worldSignature`) compare against `viewedBy(host state, joiner's agent id)` instead; the coder updates those in `game_host_test.cc` and wherever else they fail.
- No BUILD change expected (`:game_host` already depends on `sync:serialization`, `sync:snapshot_records`, `sync:record_delta` after net-2); none of `app`, `net`, `tests/stress` changes.

### Public API sketch

No new public function. `src/unbound/server/game_host.hpp`, the `k_full_snapshot_period` Doxygen (net-2's text) gains:

```cpp
/// \detail Per viewer: every network snapshot carries SnapshotSections::k_per_viewer. The joiner's
///   own agent (Joiner agent id at send time) is in owner form and every other agent, the listen
///   host's own included, in public form (serializeWorldState); a joiner without an agent, or
///   whose agent is not in the world, gets every agent in public form. So the world a joiner
///   decodes for tick T is viewedBy(host state at T, its agent id). A delta's base is the
///   acked snapshot as that joiner received it (its kind and its viewer then).
static constexpr int k_full_snapshot_period = 4;
```

### Blast radius

| Header | Target | Dependents (of 1121) |
|---|---|---|
| `server/game_host.hpp` (private members, Doxygen) | `//src/unbound/server:game_host` | 43 |

- Size: 2 source files plus existing tests that follow the change (`game_host_test.cc`, possibly session end-to-end tests). One module (server). About 40-60 coder turns.

### Derived data

- Snapshot version 75, kernel hash: unchanged (net-3, "Version and hash").
- Wire: every network snapshot now has `k_per_viewer`; a build before net-3 cannot read it (the wire has no protocol version).
- STATUS "Netcode and prediction" (snapshots bullet: per-viewer records; a remote's aim target is not sent), MAP's sync and server entries: orchestrator.

## Acceptance criteria

- A joiner with an agent receives only snapshots with `k_per_viewer`, raw and delta, full and lean. Decoded through `SnapshotBaselines` each reports `owner` = its agent id, and re-serialized without `k_per_viewer` equals `serializeWorldState(viewedBy(host state at that tick, agent id), kind)`.
- With two joiners A and B, A's snapshots have A in owner form and B public, and B's the reverse; the listen host's agent 0 is public in both.
- A joiner before its first spawn gets every agent public (`owner` empty). The first delta after its first spawn (base sent with no viewer, target with its agent) decodes exactly, and so does the first delta after its agent dies (absent) and respawns.
- `GameHost` holds no per-joiner record sets: the ring holds one public set per kind per tick, plus owner records (read in `game_host.hpp`/`.cpp`).
- Net-2's acceptance cases (ack rules, `changeMap`, ring eviction, per-joiner bases) still hold.
- Stress probe: `bazel-bin/tests/stress/stress_harness --clients 32 --duration 15 --map maps/drop.fpsmap`, once on `main` before this plan and once after, same machine. Both summary lines are quoted in the commit message. No bound: the stress clients keep a fixed aim target, so the gain they show is mostly `prev_position` and the jet drain.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

`GameHost`, through `LoopbackLink` and a test client that decodes with `SnapshotBaselines` and acks each applied snapshot (as net-2's tests), with `snapshot_period_ticks` small. The host's state is kept per tick for comparison. Compare worlds by serializing without `k_per_viewer` (every field):
- One joiner with an agent that moves, jets and aims (controls with an `aim_target`): every received snapshot has `k_per_viewer`, `owner` = its id, the world equals `viewedBy(host state, id)`, and its own agent keeps `prev_position`, drains and `aim_target` while every other agent has them at the public fill.
- Two joiners: each sees itself in owner form and the other in public form.
- Joiner without an agent (connected, no spawn request yet): `owner` empty, every agent public. Then a spawn request: the next deltas decode exactly with `owner` = the new id.
- Death and respawn of the joiner's agent between two acked snapshots: deltas keep decoding exactly.
- Lean and full alike: 8 cadence snapshots after one ack are all deltas and all decode exactly.

Smoke (end to end): net-2's smoke (a `GameHost` with `snapshot_period_ticks = 5`, 8 agents, one test client over a `LoopbackLink` with `drop_probability = 0.05`, 400 ticks with movement inputs), with the client's agent aiming: the last applied world equals `viewedBy(host state at its tick, the client's agent id)`, and at least half the applied snapshots arrived as deltas.

Do not test: exact sizes, the ring's layout, which owner records the ring holds beyond the cases above, the stress numbers.

## Playtest steps

- P-NET-25 Per-viewer snapshots: machine A runs `./play --host` on `drop` with `bots = 4`; machine B joins over the LAN. Play 5 minutes on B as each suit: ski, jet, fire every weapon of the loadout, throw, grapple, die and respawn. On A, stand 3 m from a wall facing B, aim at the wall with the laser on, then at B.
  - Correct: B's own weapons converge on B's crosshair and shots leave the drawn barrel as before; remotes and bots move as smoothly as before. A's gun on B's screen points along A's view; A's laser and a heavy's ballistic tilt look as before.
  - Wrong: B's own weapon or shots jump on each snapshot (B's agent decoded as public); remotes freeze or teleport after a respawn (a delta's base mismatched); a remote's laser or a heavy's tilt flickers.
  - Expected and accepted: a remote's barrels no longer toe in toward a near crosshair point.

## Sequencing

1. Before any edit, run the stress probe on `main` and keep its summary line.
2. `game_host.hpp/.cpp`: ring entry with the public sets and owner records, `sent` with the viewer, the records-of-(entry, kind, viewer) rule for target and base, the Doxygen; update the existing tests that compare full worlds. Run the stress probe again and quote both summary lines in the commit message.

Does not run beside a plan that edits `server/game_host.*`.

## Out of scope / follow-ups

The series after this plan is listed in `PLAN-net-3-per-viewer-records.md`, "Out of scope / follow-ups": wire expiry ticks for countdowns (net-5), transport, remote extrapolation with carried controls, and an optional sim-wide countdowns-to-deadlines refactor. A spectator getting the followed agent's owner record would sit on top of this plan's host rule.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No new function; the Doxygen paragraph states the rule.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (The host's ring, `sent` and ack rule are cited from `main` after net-2; net-3's functions are that plan's contract.)
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-NET-24 is net-2's, P-NET-25 the next); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
