# PLAN-session-split-9-client: the joining client's thread main and the replay thread into the session package; `app/session.*` deleted

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series"; numbering in PLAN-runway.md.
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The last thread mains leave `app`:
- the joining client's `runClientThread`, with `spawnRequestFor` and its file-local helpers, moves to `session/client_session`;
- the replay playback thread (`app/replay_thread.*`) moves to `session/replay_thread`.

`app/session.{hpp,cpp}` and the `app:session` and `app:session_test` targets are deleted, so `main.cpp` reaches every session thread through `//src/unbound/session`. This ends the move part of the series; plan 10 (the client's message dispatch as state plus function) and 9b (comments that still name the deleted files) follow. Pure move.

## Scope

- In:
  - New `src/unbound/session/client_session.{hpp,cpp}` (`:client_session`):
    - public: `spawnRequestFor` and `runClientThread`, with their Doxygen from `app/session.hpp`, and the `// ISSUE 26-09-26-11` line above `runClientThread`;
    - file-local: `connectRefusalFor`, `joinRefusalText`, `recordDeducedBounces`, a `k_tick_ns` alias as in `local_session.cpp` and `host_session.cpp`, and the tuning comment that names `ISSUE 26-07-03-00`.
  - `git mv` into `src/unbound/session/`: `app/replay_thread.{hpp,cpp}` and `app/replay_thread_smoke_test.cc` (same names; targets `:replay_thread`, `:replay_thread_smoke_test`).
  - `git mv src/unbound/app/session_test.cc src/unbound/session/client_session_test.cc` (target `:client_session_test`), with include-line rewrites only.
  - Delete `src/unbound/app/session.hpp`, `session.cpp` and the `app:session` and `app:session_test` targets.
  - `main.cpp`: include and dep rewrites.
  - Doxygen nits in the moved header and its neighbours (Design).
- Out:
  - Comments elsewhere that name `session.cpp`, `session.hpp` or `app/session.*`: about 40 lines in about 20 files, several in widely shared headers (`render/session_types.hpp`, `render/view_state.hpp`, `shell/session_datums.hpp`, `config/game_config.hpp`). They are plan 9b, a comments-only plan, so this plan keeps a small blast radius.
  - The three session-feed smoke tests that stay in `app` (`live_spooling_`, `killcam_`, `highlight_smoke_test`): see follow-ups.
  - Any body change; behaviour changes; the client dispatch rewrite (plan 10).

## Current state

At `main` 8783206 (session-split 0 to 8 and 7b merged).

- **`src/unbound/app/session.cpp`** (1264 lines):
  - l.85-115 anonymous namespace:
    - l.87-88 the tuning comment ("... folding these into GameConfig is tracked in ISSUE 26-07-03-00");
    - l.90 `k_tick_ns = 10'000'000` and its `static_assert(k_tick_ns == k_physics_tick_ns)`;
    - l.94 `connectRefusalFor`, l.101 `joinRefusalText`, l.107 `recordDeducedBounces` (each with a `\brief`);
  - l.117 `spawnRequestFor`;
  - l.136 `// ISSUE 26-09-26-11 ...`, then l.137-1263 `runClientThread`. Inside it are `ISSUE 26-07-03-02` (l.1108) and `ISSUE 26-11-05-00` (l.1197). `k_tick_ns` is used 7 times in the client.
- **`src/unbound/app/session.hpp`** (158 lines):
  - includes (l.3-15);
  - file comment (l.19-25: "The session layer: the three per-net-role simulation thread mains, ...", stale since plans 7 and 8);
  - `spawnRequestFor` Doxygen and declaration (l.27-34);
  - a note that `toRenderVec3i` lives in `common/vec3.hpp` (l.36-38);
  - `runClientThread` Doxygen and declaration (l.40-157). Its Doxygen says "(IdentityRequest above)" (l.56), though `IdentityRequest` is in `shell/session_datums.hpp`, and "(nullable, as for runHostThread)" without naming `session/host_session.hpp`.
- **`app/BUILD.bazel`:**
  - l.3-29 `:session`, whose deps are all outside `app`;
  - l.125-142 `:replay_thread` (deps all outside `app`);
  - l.224-245 `:replay_thread_smoke_test` (`size = "medium"`, deps `:replay_thread` and non-app targets);
  - `:session_test` (data `//maps:cave_fpsmap`, `//maps:testbed_fpsmap`; its only `app` dep is `:session`).
- **Includers:**
  - `app/session.hpp`: `main.cpp`, `session.cpp`, `session_test.cc`;
  - `app/replay_thread.hpp`: `main.cpp`, `replay_thread.cpp`, `replay_thread_smoke_test.cc`.
  - `replay_thread.{hpp,cpp}` include only session, replay, shell, sync, audio, kinematics and profile headers.
- **`session_test.cc`** (1444 lines): suites `ClientInputLeadSmokeTest` (1), `ConnectProgressSmokeTest` (1), `JoinFunnelBypassRegressionTest` (3 remote-joiner cases), `JoinerSeesHostDeployablesTest` (4), `RunClientThreadSpawnTest` (2), `SessionNetTest` (4), `SessionViewSmokeTest` (1), `SpawnHoldFromDelayTest` (3), `SpawnRequestForSmokeTest` (2), `SpawnRequestForTest` (5). `SpawnHoldFromDelayTest` tests `shell/spawn_hold.hpp`; `src/unbound/shell/spawn_hold_test.cc` exists.
- **Neighbour nits** (reported by plan 8's reviewer):
  - `session/host_session.hpp` has no file comment, and l.30 says "(IdentityRequest above)";
  - `session/local_session.hpp` l.27 is a Doxygen continuation line ("/// shell/session_datums.hpp)") missing its three-space indent;
  - the BUILD comments over `:live_spool` (`session/BUILD.bazel` l.685) and `:live_profile` (l.837) are single lines of about 150 characters.
- **Rules:** every edge the client and replay threads need exists in the `session` block (`client`, `net`, `replay`, `server`, `shell`, `sync`, ...).
- **Issue 26-09-26-11** ("Client generation-drop and duplicate-Welcome logic untestable") is plan 10's target and keeps its link.

## Design

- **`client_session`:**
  - Target in `src/unbound/session/BUILD.bazel`: public, deps today's `app:session` deps plus what the compiler or `unused_deps.py` adds.
  - BUILD comment: "# The joining client's thread main: joins a host over UDP, predicts its ego and reconciles against snapshots."
  - **`client_session.hpp`** opens with this file comment (replacing `session.hpp`'s stale one): "// The joining client's session thread: the k_spawn_request it sends for a pick, and its thread main. Session tuning constants (k_simulated_ping_ms in session/local_session.cpp, the client lead below in client_session.cpp, k_snapshot_hz in session/session_tuning.hpp); folding them into GameConfig is tracked in ISSUE 26-07-03-00." Then `spawnRequestFor` and `runClientThread`, with their Doxygen unchanged except two edits:
    - "(IdentityRequest above)" becomes "(IdentityRequest, shell/session_datums.hpp)";
    - "as for runHostThread)" becomes "as for runHostThread, session/host_session.hpp)".
    - The `toRenderVec3i` note (l.36-38) is not carried over: it names no declaration of this header.
  - **`client_session.cpp`:** the anonymous namespace holds the tuning comment, `constexpr std::int64_t k_tick_ns = k_physics_tick_ns;` (replacing the literal and its `static_assert`; the seven uses stay verbatim) and the three helpers. Then `spawnRequestFor`, the ISSUE line and `runClientThread`, bodies unchanged.
- **`replay_thread`:**
  - `git mv` the three files.
  - The moved files change only `#include "src/unbound/app/replay_thread.hpp"` to `src/unbound/session/replay_thread.hpp`.
  - The targets move with their deps and BUILD comment ("# The replay thread main, playing one decoded file into a SessionView."); `size = "medium"` stays on the smoke test.
- **The test file:**
  - `git mv src/unbound/app/session_test.cc src/unbound/session/client_session_test.cc`.
  - Its `#include "src/unbound/app/session.hpp"` becomes `#include "src/unbound/session/client_session.hpp"`; no other line changes.
  - Target `:client_session_test` in `src/unbound/session/BUILD.bazel` with `app:session_test`'s data and deps, `:session` replaced by `:client_session`.
- **Deletions:** `src/unbound/app/session.hpp`, `session.cpp`; the `app:session`, `app:session_test`, `app:replay_thread` and `app:replay_thread_smoke_test` targets.
- **`main.cpp`:** include `session/client_session.hpp` instead of `app/session.hpp`, and `session/replay_thread.hpp` instead of `app/replay_thread.hpp`. `app:main` replaces `:session` and `:replay_thread` with `//src/unbound/session:client_session` and `:replay_thread`.
- **Neighbour nits:**
  - `host_session.hpp` gains the file comment "// The listen host's session thread: plays the local ego on a GameHost and serves joiners over UDP." under its includes, and l.30's "(IdentityRequest above)" becomes "(IdentityRequest, shell/session_datums.hpp)".
  - `local_session.hpp` l.27 gets its three-space continuation indent ("///   shell/session_datums.hpp)").
  - The two long BUILD comments are wrapped at 100 columns, words unchanged.
- **Rules:** none.

### Public API sketch

```cpp
// src/unbound/session/client_session.hpp
/// (spawnRequestFor moved from app/session.hpp, Doxygen unchanged)
[[nodiscard]] SpawnRequestData spawnRequestFor(RespawnRequest const& respawn, bool clamped);
/// (runClientThread moved from app/session.hpp, Doxygen unchanged but for the two edits above)
void runClientThread(/* parameters unchanged */);

// src/unbound/session/replay_thread.hpp   (was app/replay_thread.hpp; unchanged)
```

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `app/session.hpp` | `app:session` (deleted) | `main`, `session_test`, the two `dist` targets |
| `app/replay_thread.hpp` (moved) | `session:replay_thread` | `main`, its smoke test, the two `dist` targets |
| `session/host_session.hpp`, `session/local_session.hpp` (comments) | their targets | `main`, their tests, the two `dist` targets |

- Size: 13 files.
  - 2 new (`client_session.hpp`, `client_session.cpp`).
  - 4 `git mv` (`replay_thread.hpp`, `replay_thread.cpp`, `replay_thread_smoke_test.cc`, `session_test.cc`).
  - 2 deleted (`app/session.hpp`, `app/session.cpp`).
  - 5 edited: `main.cpp` (include block), `app/BUILD.bazel`, `src/unbound/session/BUILD.bazel` (which also holds the two BUILD comment wraps), `host_session.hpp`, `local_session.hpp`.
- Modules: `session`, `app`. About 45 to 55 coder turns (one 1130-line block).

### Derived data

None.

### Docs (orchestrator, on landing)

- MAP.md:
  - `### session`: add `client_session.hpp` and `replay_thread.hpp`; the package now holds every session thread main.
  - `app` Session bullet: removed. `main.cpp` reaches the session threads through `//src/unbound/session`.
  - The dependency-direction line for `app` is unchanged (`app -> *`).
- `docs/issues/low-26-09-26-11-*.md`: path `app/session.cpp` becomes `session/client_session.cpp`. Do the same for every issue whose "Where" names `app/session.cpp` (`grep -ln 'app/session' docs/issues`).

## Acceptance criteria

- `src/unbound/app/session.hpp`, `src/unbound/app/session.cpp`, `src/unbound/app/session_test.cc` and `src/unbound/app/replay_thread*` do not exist.
- `bazel query '//src/unbound/app:session + //src/unbound/app:session_test + //src/unbound/app:replay_thread'` fails with no such targets.
- `src/unbound/session/client_session.hpp` declares `spawnRequestFor` and `runClientThread` with their Doxygen and the two edits, under the new file comment.
- `runClientThread`'s and each helper's body equals the original in `git show main:src/unbound/app/session.cpp`.
- `client_session.cpp` defines `k_tick_ns` as `k_physics_tick_ns`.
- `grep -n 'ISSUE 26-09-26-11\|ISSUE 26-07-03-02\|ISSUE 26-11-05-00\|ISSUE 26-07-03-00' src/unbound/session/client_session.{hpp,cpp}` shows all four.
- `git diff -M main` of `replay_thread.hpp`, `replay_thread.cpp`, `replay_thread_smoke_test.cc` and `session_test.cc` → `client_session_test.cc` shows only `#include` lines.
- `grep -n 'above)' src/unbound/session/host_session.hpp src/unbound/session/client_session.hpp` prints nothing.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- No new behaviour. The moved `client_session_test` and `replay_thread_smoke_test` run unchanged.
- The tester does one move: the three `SpawnHoldFromDelayTest` cases leave `client_session_test.cc` for `src/unbound/shell/spawn_hold_test.cc`. Any case that duplicates an existing one there is dropped and named in the hand-off.
- Do not add tests about file locations.

## Playtest steps

None.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check`.

1. **`replay_thread`.** `git mv` the three files, move the two targets, and rewrite the includes in `main.cpp` and the smoke test. Repoint `app:main`'s dep.
2. **`client_session`.**
   - Create the two files with the moved code and the edited Doxygen.
   - `git mv` the test file into `client_session_test.cc` with its include rewritten, and add its target.
   - `main.cpp` includes `client_session.hpp`; `app:main` repointed.
   - Delete `app/session.{hpp,cpp}` and the `app:session`/`app:session_test` targets.
3. **Neighbour nits.** `host_session.hpp`, `local_session.hpp`, the two BUILD comments.

Parallel runs: not alongside any plan that edits `main.cpp`'s include block, `app/BUILD.bazel`'s session targets, `host_session.hpp` or `local_session.hpp`.

## Out of scope / follow-ups

- **Plan 9b, session-split-9b-comments** (comments only, Pair low): every comment outside the moved code that names `session.cpp`, `session.hpp` or `app/session.*` gets the file that now holds the thing it means, or loses a reference that is now wrong (`IdentityRequest`, `ChatRequest` and friends are in `shell/session_datums.hpp`). `grep -rn -e '[^_/a-z]session\.cpp' -e '[^_/a-z]session\.hpp' -e 'app/session' src tools tests unbound` at 8783206 lists them. The shared-header lines go in a step of their own.
- **Plan 10, session-split-10-client-receive:** the client's message dispatch as a joiner state datum plus a receive function, unit-tested (issue 26-09-26-11).
- `app`'s three session-feed smoke tests (`live_spooling_smoke_test`, `killcam_smoke_test`, `highlight_smoke_test`) test session-package code and depend on no `app` target; developer, 2026-11-05: plan 9b moves them beside it.
- Plan 7b's reviewer noted that after a map change the view refresh now runs outside the load's `try`. Low confidence, likely unobservable; no change here.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (Moved Doxygen; no new declarations.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Lines and counts by grep at 8783206.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (13 files; the shared-header comment edits are split out to 9b.)
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line. (Each action has one owner: the coder moves, deletes and edits; the tester moves the three spawn-hold cases; the orchestrator does docs and issue paths.)
- [x] Open questions empty.
