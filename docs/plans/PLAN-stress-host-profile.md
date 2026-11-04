# PLAN-stress-host-profile: where the host's tick goes, measured in the stress harness

Status: draft (parked by the developer: the design has `server:game_host` depend on `//unbound/profile`, which structural assertion 15 in `scripts/check_structural_deps.sh` forbids for every sim-side package, `//src/unbound/server/...` included; a revision needs another seam, e.g. a scope hook the harness fills, or the developer's word to narrow the assertion)
Pair: low
Backlog source: the netcode review in `PLAN-runway.md`. Developer, session 11-04e: the host must also run on a cheap machine (recorded, not blocking). Session 11-04h: "then the stress harness" profile, before any further cost plan.
Concept sources: none (measurement tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

At 64 clients the host's tick takes 34.8 % of its 10 ms budget on the dev machine (net-15 probe `c74104c`). The runway's cheap-host marks need about 25 % for a small web host and about 15 % for a Pi-class board. Nobody knows which part of the tick costs what, so the next cost cut would be a guess.

This plan does two things:
- it puts named profile scopes around the host tick's phases;
- it lets the stress harness record them with `--profile-out DIR`, write the existing capture files and print a per-scope summary.

Its probe is the input for the next cost plan, like net-9 was for the snapshot cut.

## Scope

- In:
  - `profile::Scope` calls in `GameHost::poll` and `GameHost::tick`;
  - the dependency rule and BUILD dep for them;
  - the harness flag `--profile-out DIR` with capture files and printed summary lines;
  - the probe runs.
- Out:
  - any optimisation;
  - client-side profiling;
  - profiling inside `GameServer` or `stepWorld` (the sim step is one scope here; a later plan may split it once this shows its share).

## Current state

- `//unbound/profile` (MAP `//unbound/profile`, std only):
  - `thread_profile.hpp`: `ThreadProfile(ThreadProfileSettings{thread_name, retain_ns, capture_warmup_ns, budget_ns})`, `beginFrame`/`endFrame(now_ns)`, `install(ThreadProfile*)`, `current()`, `nowNs()`. RAII `Scope(name)` is a no-op when no profile is installed; names must be string literals.
  - `summary.hpp`: `summarize(thread_name, frames, budget_ns) -> ThreadSummary{frames, frame stats, scopes: {name, depth, calls, frames_with, total_ns, share, per_frame}}`.
  - `capture_json.hpp`: `writeCapture(dir, source, threads)`, which writes `trace.json` (Perfetto) and `summary.json`.
  - Targets `:data`, `:summary`, `:thread_profile`, `:capture_json` (`unbound/profile/BUILD.bazel`).
- The dependency rules list each profile user target by target with a comment (`scripts/dependency_rules.txt:98-99, 168-169, 237, 258-263`). There is no `server` entry yet.
- `GameHost::tick` (`src/unbound/server/game_host.cpp:1200-1420`) in order:
  - liveness and releases;
  - `m_server.tick(...)` at about `:1235`;
  - votes, loadout messages and action verdicts;
  - match events and promotions;
  - `toNetEvents` and the recording feed;
  - queueing each joiner's pending events;
  - on the snapshot cadence (`:1338`): building the ring entry (`snapshotRecords` full and lean plus owner records), then per joiner `sendSnapshotTo` and the game-event batches;
  - roster, spawn-marker and stats broadcasts;
  - per joiner, the reliable streams' flush.

  `GameHost::poll` receives and handles every datagram. There are no profile scopes in `server` today.
- The stress harness (`tests/stress/stress_harness.cpp:318-372`) runs `host.poll(); host.tick();` per tick on its main thread and times them for "Avg tick … Budget". The 64 clients run on their own threads in the same process.
- Baseline (`c74104c`):
  - run b, 64 clients: Budget 34.8 %, avg tick 3.48 ms, max 43.2 ms;
  - run a, 32 clients: Budget 8.7 %.

## Design

### Host scopes (`server/game_host`)

`profile::Scope` (string literals, depth as nested):

| Scope | Covers |
|---|---|
| `host.poll` | the whole of `GameHost::poll` |
| `host.sim` | the `m_server.tick(...)` call |
| `host.events` | from `toNetEvents(m_server.events())` through the loop that queues every joiner's pending events, the recording feed included |
| `host.snapshot_records` | building the cadence tick's `CachedSnapshot` (public full and lean records and owner records) and pushing it into the ring |
| `host.snapshot_send` | each `sendSnapshotTo(joiner, memo)` call (one call per joiner per cadence tick; the summary sums them) |
| `host.game_events` | each joiner's game-event batching after its snapshot |
| `host.broadcasts` | roster, spawn-marker and stats broadcasts |
| `host.reliable` | the per-joiner reliable flush loop |

Everything else in the tick (liveness, votes, loadouts, verdicts, promotions) is the frame minus these scopes; the summary's frame time shows it. With no profile installed (the game, tests) each scope is a no-op lookup.

`scripts/dependency_rules.txt` gains, with a comment line in the file's style ("# The host.* scopes of GameHost::poll and tick, recorded when a thread profile is installed (stress harness)."):

```
server:game_host -> profile:thread_profile
```

The coder writes the line in the same form as the existing per-target profile rules. `//src/unbound/server:game_host` gains the dep `//unbound/profile:thread_profile`.

### Harness (`tests/stress`)

`--profile-out DIR` (no default; absent means no profiling):
- a `profile::ThreadProfile` with `thread_name "host"`, no retention limit, `capture_warmup_ns` 1 s (the join burst) and `budget_ns` = the tick (10 ms), installed on the main thread before the loop;
- `beginFrame(nowNs())` before `host.poll()` and `endFrame(nowNs())` after `host.tick()` each tick;
- after the run, `writeCapture(DIR, "stress_harness", {profile.capture()})`;
- printed after the existing summary, from `summarize("host", capture.frames, 10 ms)`:
  - one line `Profile frame: frames=N mean=…us p95=…us max=…us over_budget=…`;
  - then one line per scope of depth 0, in descending `share`: `Profile <name>: share=…% calls=… per_frame mean=…us p95=…us`.

`tests/stress` BUILD gains the profile deps it uses. `unused_deps` checks `tests/stress`.

### Public API sketch

No public declarations change. The harness flag goes into its usage text: `--profile-out DIR  record the host tick's profile scopes into DIR (trace.json, summary.json) and print their summary`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| none | `game_host.cpp` is a `.cpp` | `//src/unbound/server:game_host` gains one dep: 45 dependents relink |

Size: 4 files (`game_host.cpp`, `src/unbound/server/BUILD.bazel`, `scripts/dependency_rules.txt`, `tests/stress/stress_harness.cpp`) plus `tests/stress/BUILD.bazel`; 2 modules plus the rules file; about 30 to 40 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Wire, formats, kernel hash | None. |
| MAP | The profile users line (`//unbound/profile <- …`) gains `server:game_host` and `tests/stress`. |
| STATUS | The profiling bullet: the stress harness can profile the host. |

## Acceptance criteria

1. The eight scopes exist exactly as named and placed in Design.
2. The dependency rule and BUILD deps are added, and `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
3. `--profile-out DIR` writes `DIR/trace.json` and `DIR/summary.json` and prints the lines specified.
4. A commit message on the branch holds three runs of `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15`, built with `bazel build //...` with nothing else building:
   - (a) `--clients 32 --profile-out <a dir under $TMPDIR>`;
   - (b) `--clients 64 --profile-out <dir>`;
   - (c) `--clients 64` without profiling.

   For each it lists the "Avg tick … Budget" line, and for a and b every "Profile" line. Required: c's Budget at most 36.8 %, net-15's 34.8 % plus two points of run spread, so the no-op scopes cost nothing visible.
5. `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- **`GameHost` with a profile.** Install a `ThreadProfile` on the test thread, `beginFrame`, run one host `poll` and a cadence `tick` with one joined client over `LoopbackLink`, then `endFrame`. The capture's frame holds scopes named `host.poll`, `host.sim`, `host.events`, `host.snapshot_records`, `host.snapshot_send` and `host.reliable`, each once. (`host.game_events` and `host.broadcasts` appear when their work runs; do not require them.)
- **Without a profile installed,** the same host steps behave as before (existing tests).
- **Harness.** The existing two-client harness test runs with `--profile-out` into a temp dir and finds both files non-empty.

**Must not be tested:** durations or shares.

## Playtest steps

None.

## Sequencing

1. **Host scopes,** the rule and the BUILD dep. Run `tools/run_tests.sh` and the gates, commit.
2. **Harness flag,** files and summary lines. Run `bazel test //tests/stress/...`, commit.
3. **Probe:** runs a, b and c in an empty commit "stress: host profile probe".

Disjoint from the queued netcode plans except net-18, which edits `game_host.cpp`'s part header line (another part of the file). The orchestrator merges `main` into the later branch.

## Open questions

None.

## Out of scope / follow-ups

- **The next cost plan,** chosen from run b's shares. Candidates already named:
  - `viewerRecords` copying both record sets per joiner (inside `host.snapshot_send`);
  - `agentRecordLayout`'s full decode (inside `host.snapshot_send` on memo misses);
  - the sim step itself (`host.sim`), which would need scopes inside `GameServer`/`stepWorld`.
- **A cheap-host reference run** on a real small VPS, if the developer has one, would replace the planner's per-core conversion factors.

## Ready checklist (planner)

- [x] No public API changes; the flag text and printed lines are specified.
- [x] Numbers sourced (net-15 probe `c74104c`).
- [x] "Current state" cited from the profile headers, rules file, `game_host.cpp` and harness read for this plan.
- [x] No geometry or search premise.
- [x] No playtest or issue IDs.
- [x] New edge `server:game_host -> profile:thread_profile` added to the rules file with a comment, as other profile users are.
- [x] Blast radius filled in; small.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
