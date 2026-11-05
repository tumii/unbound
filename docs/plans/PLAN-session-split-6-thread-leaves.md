# PLAN-session-split-6-thread-leaves: `live_profile`, `step_timing_scopes`, `local_death` and `local_respawn` into `//src/unbound/session`

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series"; numbering in PLAN-runway.md.
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

The three thread mains call four `app` targets: `live_profile`, `step_timing_scopes`, `local_death`, `local_respawn`. The session package may not depend on `app` (assertion 20), so no thread main can move until these four are in the package. The old plan 6 (local thread) is therefore preceded by this pure move. The series is now:

| # | Plan | Content |
|---|---|---|
| 0-5 | merged | package, feeds, sounds, world/replay, host commands, request intake |
| 6 | session-split-6-thread-leaves (this) | the four `app` leaves the thread mains call |
| 7 | session-split-7-local | `runPhysicsThread`; with it the helpers it shares with the host and client (`CorrectionSmoother`, `localAgentPositionMm`, `worldHasAgent`, `duelSpawnState`, `toAgentIdentity`) |
| 8 | session-split-8-host | `LiveSpool`/`publishLiveOrSpooled`, `runHostThread` |
| 9 | session-split-9-client-move | `runClientThread`, `replay_thread`; `app/session.*` deleted |
| 10 | session-split-10-client-receive | the client's message dispatch as state plus function |

## Goal

The four leaves move into the session package, content unchanged, so plans 7 to 9 can move the thread mains without an `app` edge. `live_profile` and `step_timing_scopes` also serve `main.cpp`, the two app workers, `replay_thread` and `tools/bench`. Those users now depend on the session package, which `app -> *` allows; bench needs one rules line.

## Scope

- In:
  - `git mv` into `src/unbound/session/`, same file names and the same namespace (`unbound::app`, as every type `shell` and `session` took from `app` kept):
    - `app/live_profile.{hpp,cpp}`, `live_profile_test.cc`;
    - `app/step_timing_scopes.{hpp,cpp}`, `step_timing_scopes_test.cc`;
    - `app/local_death.{hpp,cpp}`, `local_death_test.cc`;
    - `app/local_respawn.{hpp,cpp}`, `local_respawn_test.cc`.
  - Targets `//src/unbound/session:live_profile`, `:live_profile_test`, `:step_timing_scopes`, `:step_timing_scopes_test`, `:local_death`, `:local_death_test`, `:local_respawn`, `:local_respawn_test`.
  - Include and dep rewrites at every user.
  - Rules line `tools/bench -> session`.
- Out:
  - Any line of `session.cpp` beyond includes.
  - A namespace rename to `session::` (a later pass over everything `shell` and `session` took from `app`).
  - Moving `live_profile` to `//unbound/profile`; the developer may want that later, see follow-ups.
  - Behaviour changes.
  - Docs (orchestrator).

## Current state

At `main` 81a4b59 (session-split 0 to 5 merged).

| Leaf | Files (lines) | Target deps | Includers | BUILD users |
|---|---|---|---|---|
| `live_profile` | `.hpp` (51), `.cpp` (25), test | `//unbound/profile:data`, `:thread_profile` | `app/knowledge_worker.hpp`, `app/overlays_worker.hpp`, `app/main.cpp`, `app/replay_thread.cpp`, `app/session.cpp`, `tools/bench/bench_runner.cpp` | app targets `session` (l.60), `replay_thread` (l.256), `knowledge_worker` (l.424), `overlays_worker` (l.445), `main` (l.1165), `live_profile_test` (l.1977); `tools/bench/BUILD.bazel` l.54 |
| `step_timing_scopes` | `.hpp`, `.cpp`, test | `//src/unbound/physics:types`, `//unbound/profile:thread_profile` | `app/session.cpp`, `tools/bench/bench_runner.cpp`, `tools/bench/bench_runner_test.cc` | app `session` (l.61), `step_timing_scopes_test` (l.1989); `tools/bench/BUILD.bazel` l.55 and l.107 |
| `local_death` | `.hpp`, `.cpp`, test | `//src/unbound/shell:killcam`, `:death_cause`, `:session_datums`, `//unbound/game:match_event`, `//unbound/common:units` | `app/session.cpp` | app `session` (l.71), `local_death_test` (l.238) |
| `local_respawn` | `.hpp`, `.cpp`, test | `//src/unbound/rules:spawn_gate`, `:spawn_select`, `:spawn_state`, `//src/unbound/server:game_server`, `//src/unbound/shell:session_datums`, `//unbound/common:units` | `app/session.cpp` | app `session` (l.72), `local_respawn_test` (l.210) |

- None of the twelve files carries an `ISSUE` link.
- No source, script or test outside `#include` lines names the four paths. `scripts/unused_deps_allow.txt` names none of the four targets.
- Each target has a BUILD comment, which moves with it:
  - `local_respawn`: "# Local play's ego respawn in place through the spawn gate, selectSpawn and resetAgent.";
  - `step_timing_scopes`: "# stepWorld's timing side channel as sim.* scopes on the calling thread's profile.";
  - `live_profile`: "# A thread's profile install guard and its rate-limited live summary, shared by the session thread mains and main.cpp.";
  - `local_death`: "# The session threads' local-death rules ...".
- Each test's other deps are outside `app`. Assertion 20 holds for them in the session package.
- Namespaces: `live_profile`, `step_timing_scopes` and `local_respawn` use `namespace unbound::app {`; `local_death` uses `namespace unbound { namespace app {`.
- Rules: the `session` block already has every edge these targets need (`physics`, `profile`, `rules`, `server`, `shell`, `game`). `tools/bench` has `-> app` and no `-> session`.
- `docs/issues/low-26-11-03-18-bots-never-respawn.md` names `local_respawn`.

## Design

- **New targets** in `src/unbound/session/BUILD.bazel`, each with today's deps (labels local to `app` made local to `session`), its BUILD comment and `visibility = ["//visibility:public"]` for the libraries. Test targets keep their deps.
- **The moved files** change only their `#include "src/unbound/app/<leaf>.hpp"` lines to `src/unbound/session/<leaf>.hpp`.
- **Users:**
  - Rewrite the include line in `app/knowledge_worker.hpp`, `app/overlays_worker.hpp`, `app/main.cpp`, `app/replay_thread.cpp`, `app/session.cpp`, `tools/bench/bench_runner.cpp`, `tools/bench/bench_runner_test.cc`.
  - In `app/BUILD.bazel`, delete the eight `app` targets. Each of `session`, `replay_thread`, `knowledge_worker`, `overlays_worker` and `main` replaces `":<leaf>"` with `"//src/unbound/session:<leaf>"`.
  - In `tools/bench/BUILD.bazel` (l.54, 55, 107), `//src/unbound/app:<leaf>` becomes `//src/unbound/session:<leaf>`.
- **Rules:** in `scripts/dependency_rules.txt`, `tools/bench` block, add `tools/bench -> session`. `tools/bench -> app` stays: bench still uses `app:ballistic_tilt`, `app:knowledge_worker`, `app:overlays_worker`, `app:preview_overlays` and `app:world_overlays`.

### Public API sketch

No declaration changes:

```cpp
// src/unbound/session/live_profile.hpp        (was app/live_profile.hpp)
// src/unbound/session/step_timing_scopes.hpp  (was app/step_timing_scopes.hpp)
// src/unbound/session/local_death.hpp         (was app/local_death.hpp)
// src/unbound/session/local_respawn.hpp       (was app/local_respawn.hpp)
```

### Blast radius

- No header content changes.
- `live_profile.hpp`'s users (`main`, `replay_thread`, the two workers, `app:session`, bench) recompile once for the include path.
- Size: 23 files: 12 `git mv`, 7 include rewrites, 3 BUILD files (`app`, `session`, `tools/bench`), 1 rules line. Modules: `session`, `app`, `tools/bench`. Mechanical, the same operation as plan 1; about 30 to 40 coder turns.

### Derived data

None.

### Docs (orchestrator, on landing)

- MAP.md `### session`: add the four leaves.
- MAP.md `app`: the Session and Profiling bullets drop them.
- The `tools/bench` line notes its `session` deps.
- `docs/issues/low-26-11-03-18-bots-never-respawn.md`: path of `local_respawn` if it gives one.

## Acceptance criteria

- The twelve files exist under `src/unbound/session/` and not under `src/unbound/app/`. `git diff -M main` of each shows only `#include` lines changed.
- `grep -rn 'app/live_profile\|app/step_timing_scopes\|app/local_death\|app/local_respawn\|app:live_profile\|app:step_timing_scopes\|app:local_death\|app:local_respawn' src tools tests scripts` prints nothing.
- `bazel query 'deps(//src/unbound/app:session, 1) intersect //src/unbound/app/...'` prints only `//src/unbound/app:session` itself.
- `scripts/dependency_rules.txt` has `tools/bench -> session`.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No declaration changes and no new tests. The four moved test targets run unchanged under `//src/unbound/session:`. Do not add tests about locations or edges.

## Playtest steps

None.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check`.

1. `local_death` and `local_respawn` (users: `session.cpp` only).
2. `step_timing_scopes` (users: `session.cpp`, bench). Rules: `tools/bench -> session`.
3. `live_profile` (users: `session.cpp`, `main.cpp`, `replay_thread.cpp`, the two workers, bench).

Parallel runs:
- Runs alongside anything that does not edit these twelve files, the include blocks of the seven users, or the BUILD targets named above.
- Not alongside another session-split plan.

## Out of scope / follow-ups

- Plans 7 to 10 (table under "Series").
- `live_profile` depends only on `//unbound/profile`, and the app workers and bench use it for profiling, not for anything session-specific. Its natural home may be `//unbound/profile`, but that is a namespace move as well (`app::ProfileInstall`). It belongs to the later namespace pass, for the developer to decide then.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No declaration changes.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Users and BUILD lines by grep at 81a4b59.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle. (`tools/bench -> session`; the session edges exist.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (23 files, all mechanical.)
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
