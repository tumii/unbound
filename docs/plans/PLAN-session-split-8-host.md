# PLAN-session-split-8-host: the live spool and the listen host's thread main into the session package

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series"; numbering (0 to 10, plus 7b) in PLAN-runway.md.
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`src/unbound/app/session.cpp` (1907 lines) now holds three things: the listen host's thread main `runHostThread`, the joining client's `runClientThread`, and the live spool both of them end every iteration with (`LiveSpool`, `publishLiveOrSpooled`). This plan moves:
- the spool to `session/live_spool`, as a leaf both threads include;
- the host to `session/host_session`.

`publishLiveOrSpooled` becomes testable, which is what item (a) of issue 26-09-30-37 says is missing. The plan also folds in the comment nits plan 7's review left. After it, `session.cpp` holds only the client (plan 9). Plan 8 of the session split; pure move.

## Scope

- In:
  - New `src/unbound/session/live_spool.{hpp,cpp}` (`:live_spool`):
    - public: `LiveSpool` and `publishLiveOrSpooled`, with their Doxygen and `\todo ISSUE 26-09-30-37`;
    - file-local: `k_live_buffer_name`, `killerInBuffer`.
  - New `src/unbound/session/host_session.{hpp,cpp}` (`:host_session`): `runHostThread` with its Doxygen from `session.hpp`, the `// ISSUE 26-09-26-14` line above it, and a file-local `k_tick_ns` alias as in `local_session.cpp`.
  - `session.cpp` and `session.hpp` lose the moved code and the includes only it used. `main.cpp` and `session_test.cc` gain one include line each.
  - Comment nits:
    - the four "runPhysicsThread's ... (above)" comments in the moved host code;
    - `local_session.hpp`'s "(ConstraintRequest above)" and "(IdentityRequest above)";
    - `local_death.hpp` l.13;
    - `live_profile`'s BUILD comment.
- Out:
  - `runClientThread`, `connectRefusalFor`, `joinRefusalText`, `recordDeducedBounces`, `spawnRequestFor`, and the comments at `session.cpp` l.1043 and l.1893 (plan 9).
  - Any body change.
  - Items (b), (c) and the highlights bullet of issue 26-09-30-37.
  - Issue 26-11-05-10.
  - Behaviour changes.

## Current state

At `main` 728dd9a (session-split 0 to 7 merged).

- **`src/unbound/app/session.cpp`, anonymous namespace (l.76-373):**
  - l.78-82: the tuning comment (with `ISSUE 26-07-03-00`) and `k_tick_ns` with its `static_assert`;
  - l.84-94 `connectRefusalFor`, `joinRefusalText` (client);
  - l.96-97 `k_live_buffer_name`;
  - l.99-134 `struct LiveSpool` (Doxygen'd members; `RequestCursor playback_cursor`, `killcam_cursor`; `liveSounds()`);
  - l.136-153 `killerInBuffer`;
  - l.155-163 `recordDeducedBounces` (client);
  - l.165-372 `publishLiveOrSpooled`, with a full `\detail` and `/// \todo ISSUE 26-09-30-37` at l.207.
- **Namespace scope:** l.375 `spawnRequestFor` (client); l.394 `// ISSUE 26-09-26-14 ...`, then l.395-779 `runHostThread`; l.779 `// ISSUE 26-09-26-11 ...`, then l.780- `runClientThread`.
- **Uses at 728dd9a** (helpers below l.395, host l.395-779, client l.780-):

  | Name | Host | Client |
  |---|---|---|
  | `k_tick_ns` | 1 | 7 |
  | `LiveSpool` | 1 | 1 |
  | `publishLiveOrSpooled` | 1 | 1 |
  | `k_live_buffer_name`, `killerInBuffer` | only inside the spool code | only inside the spool code |
  | `connectRefusalFor`, `joinRefusalText`, `recordDeducedBounces`, `spawnRequestFor` | 0 | used |

  Inside the host: `ISSUE 26-09-30-36` at l.578.
- **Comments naming `runPhysicsThread` without its file:**
  - in the host: l.524 "same rule as runPhysicsThread's watching_by_choice above", l.536 "runPhysicsThread's identical field for why.", l.544 "see runPhysicsThread's", l.758 "(see runPhysicsThread's identical tail comment)";
  - in the client: l.1043, l.1893.
- **`src/unbound/app/session.hpp`** (279 lines): l.47-56 `spawnRequestFor`; l.60-159 `runHostThread` Doxygen and declaration; l.161-279 `runClientThread`. It includes `session/hosting.hpp` for `runHostThread`'s `ServeSettings` parameter. The reviewer of plan 7 suspects unused includes; `shell/spawn_hold.hpp` is named only in Doxygen.
- **`src/unbound/session/local_session.hpp`:** l.28 "(ConstraintRequest above)" and l.32 "(IdentityRequest above)". Both types are in `shell/session_datums.hpp`.
- **`src/unbound/session/local_death.hpp` l.11-13** comment ends "the three thread mains in app/session.cpp each own one tracker."
- **`live_profile`'s BUILD comment** in `src/unbound/session/BUILD.bazel`: "A thread's profile install guard and its rate-limited live summary, shared by the session thread mains and main.cpp." Its users also include `app:replay_thread`, `app:knowledge_worker`, `app:overlays_worker` and `tools/bench`.
- **Callers of `runHostThread`:** `main.cpp`; `session_test.cc` l.168, 207, 260, in `JoinFunnelBypassRegressionTest.ListenHost*` (three tests). No test calls `publishLiveOrSpooled`.
- **Issue 26-09-30-37** item (a): "`publishLiveOrSpooled` is unreachable from tests; ... The host (server-role) buffer is not compared against `worldAt`; the server-role rebuild test checks the agent id only."

## Design

- **Targets** in `src/unbound/session/BUILD.bazel`, public, deps exactly what their files include (plus what the compiler or `unused_deps.py` adds):
  - `live_spool`: `:session_feed` (`SpoolState`, `SpoolPublisher`, `LiveSoundGate`, `nextSpoolState`, `nowNs`, ...), `:session_view`, `:request_cursor`, `//src/unbound/replay:recording_session`, `:playback`, `//src/unbound/shell:killcam`, `:death_cause`, `:playback_command`, `:session_datums`, `//src/unbound/audio:sound_queue`, `:sound_types`, `//src/unbound/sync`, `//unbound/state:world`, `//unbound/common:units`.
    - BUILD comment: "# The live spool both networked threads end each iteration with: live or spooled publish, kill-cams and highlights over the live buffer."
  - `host_session`: `:live_spool`, `:host_commands`, `:hosting`, `:host_port_mapping`, `:session_tuning`, `:session_world`, `:session_agent`, `:session_replay`, `:session_sounds`, `:session_feed`, `:session_view`, `:request_cursor`, `:local_death`, `:live_profile`, `:step_timing_scopes`, `:mine_sound_edges`, `:sound_feed`, `:voice_feed`, `//src/unbound/server:game_host`, `:bot_roster`, `//src/unbound/net`, `//src/unbound/rules:spawn_state`, `//src/unbound/shell:spawn_hold`, `:session_datums`, `//src/unbound/sync:latched_input_buffer`, `//unbound/profile:thread_profile`, and others as included.
    - BUILD comment: "# The listen host's thread main: plays the local ego on a GameHost and serves joiners over UDP."
- **Moved text.**
  - Bodies, member declarations and Doxygen keep their text. The one exception is the four host comments of "Current state", which gain the file: "runPhysicsThread's ... above" becomes "runPhysicsThread's ... (session/local_session.cpp)", and the others likewise.
  - `LiveSpool`'s Doxygen moves as it is. In the header, `LiveSpool` precedes `publishLiveOrSpooled`.
  - `host_session.cpp`'s anonymous namespace holds `constexpr std::int64_t k_tick_ns = k_physics_tick_ns;`, keeping the one use in the moved body verbatim.
- **`session.cpp`:** delete the moved code; keep `k_tick_ns` (the client uses it); include `session/live_spool.hpp`; drop the includes only the moved code used.
- **`session.hpp`:** delete `runHostThread` with its Doxygen. Drop `session/hosting.hpp` and every other include that `spawnRequestFor` and `runClientThread` no longer need. A type named only in Doxygen needs no include.
- **`main.cpp` and `session_test.cc`:** add `#include "src/unbound/session/host_session.hpp"`; `app:main` and `app:session_test` gain `//src/unbound/session:host_session`.
- **Nits outside the moved code:**
  - `local_session.hpp` l.28 "(ConstraintRequest above)" becomes "(ConstraintRequest, shell/session_datums.hpp)"; l.32 "(IdentityRequest above)" becomes "(IdentityRequest, shell/session_datums.hpp)".
  - `local_death.hpp` l.13: "the three thread mains in app/session.cpp each own one tracker" becomes "each session thread main owns one tracker".
  - `live_profile`'s BUILD comment becomes "# A thread's profile install guard and its rate-limited live summary, shared by the session thread mains, main.cpp, the replay thread, the overlay and knowledge workers and the bench."
- **Rules:** none (every edge exists).

### Public API sketch

```cpp
// src/unbound/session/live_spool.hpp
// The live spool the networked session threads end each iteration with.

/// (LiveSpool moved, Doxygen and members unchanged)
struct LiveSpool { /* ... */ };

/// (publishLiveOrSpooled moved, Doxygen unchanged, including \todo ISSUE 26-09-30-37)
void publishLiveOrSpooled(LiveSpool* spool, replay::RecordingSession& replay,
                          SnapshotBuffer<PlaybackCommand> const* commands,
                          SnapshotBuffer<KillCamRequest> const* killcam_requests,
                          bool release_requested, SessionViewBuilder* live_view,
                          SoundScene live_scene, SnapshotBuffer<SessionView>* session_view_buffer,
                          SoundQueue* sound_queue, SoundSceneQueue* scene_queue);
```

`publishLiveOrSpooled` has pointer parameters but no `\pre` today. Add one line to its Doxygen, the only Doxygen change in the move: `/// \pre spool, live_view, session_view_buffer, sound_queue and scene_queue are non-null; commands and killcam_requests may be null.` (read against its body:
- `spool` and `live_view` are dereferenced on every path;
- `scene_queue` on the live path;
- `sound_queue` and `session_view_buffer` go to `LiveSoundGate::settle`, `SpoolPublisher::publish` and `SessionViewBuilder::publish`;
- the two request buffers go through `RequestCursor::take`, which accepts null;
- both callers pass all five non-null.

Tests do not pass null for them.)

```cpp
// src/unbound/session/host_session.hpp
/// (runHostThread moved from app/session.hpp, Doxygen unchanged)
void runHostThread(/* parameters unchanged */);
```

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `app/session.hpp` (`runHostThread` removed, includes trimmed) | `app:session` | 5 |
| `session/local_session.hpp` (two comment edits) | `:local_session` | `app:main`, its test, the two `dist` targets |
| `session/local_death.hpp` (one comment edit) | `:local_death` | the session threads, its test |
| new `live_spool.hpp`, `host_session.hpp` | new targets | `app:session`, `app:main`, `app:session_test` |

- Size: 12 files: 4 new; `app/session.cpp`, `app/session.hpp`, `app/main.cpp` (one line), `app/session_test.cc` (one line), `app/BUILD.bazel`, `src/unbound/session/BUILD.bazel`, `local_session.hpp`, `local_death.hpp`. Modules: `session`, `app`.
- About 45 to 55 coder turns (two blocks of 280 and 385 lines).

### Derived data

None.

### Docs (orchestrator, on landing)

- MAP.md `### session`: add `live_spool.hpp`, `host_session.hpp`.
- The `app` Session bullet: `session.hpp` holds the joining client.
- Issue 26-09-30-37: item (a)'s first sentence narrows to the thread-level parts once the tests below land (`publishLiveOrSpooled` is reachable and tested; the state table through the real threads, the host buffer against `worldAt` and the rebuild test remain).

## Acceptance criteria

- `live_spool.hpp` declares `LiveSpool` and `publishLiveOrSpooled` with their Doxygen and the added `\pre`. `host_session.hpp` declares `runHostThread` with its Doxygen. `k_live_buffer_name` and `killerInBuffer` are in no header.
- None of the moved names is defined in `src/unbound/app/session.cpp` or declared in `session.hpp`. `session.hpp` does not include `session/hosting.hpp`.
- Each moved body equals its original in `git show main:src/unbound/app/session.cpp`, except the four host comments named above.
- `grep -n 'runPhysicsThread' src/unbound/session/host_session.cpp` shows each mention followed by "(session/local_session.cpp)" on the same or next comment line.
- `grep -n 'above)' src/unbound/session/local_session.hpp` prints nothing; `grep -n 'app/session.cpp' src/unbound/session/local_death.hpp` prints nothing.
- `grep -n 'ISSUE 26-09-26-14\|ISSUE 26-09-30-36' src/unbound/session/host_session.cpp` shows both; `grep -n 'ISSUE 26-09-30-37' src/unbound/session/live_spool.hpp` shows one.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.
- In the coder's commits, `session_test.cc` and `main.cpp` change by one include line each, plus target deps.

## Test contract

- **Moved suites:** new `src/unbound/session/host_session_test.cc` (`cc_test(name = "host_session_test")`; never `//src/unbound/app:*`). Move the three `JoinFunnelBypassRegressionTest.ListenHost*` tests out of `app/session_test.cc`, bodies unchanged, copying shared fixtures. Drop the include line the coder added once nothing there needs it.
- **New `src/unbound/session/live_spool_test.cc` for `publishLiveOrSpooled`.** Each case on a `replay::RecordingSession` with `live_buffer` on, writing to a fresh temporary directory, `beginMap` called, and fed a few worlds through its server or client tick calls as `recording_session_test` does. A `LiveSpool`, a `SessionViewBuilder` live view, a `SnapshotBuffer<SessionView>`, a `SoundQueue` and a `SoundSceneQueue`.
  - **No live reader** (live buffer off): the live view is published to the buffer unchanged, its PlaybackView inactive; the scene queue receives `live_scene` with tape rate 1; a pending kill-cam in `spool->pending_killcam` is dropped.
  - **Live, not watching, with a reader:** the live view is published and its PlaybackView is inactive.
  - **Live, watching** (live view bodiless with `BodilessKind::k_watching`) **with a reader:** PlaybackView active, `live` and `at_live` true, start equal to the reader's start, end and position equal to the live head.
  - **Entering spooled** through the newest `PlaybackCommand` that `nextSpoolState` turns into a spooled state while watching (pick the kind from `nextSpoolState`'s documented table):
    - the published view is the spooled copy: PlaybackView live, not at live;
    - its forced team moves, mode changes and session info equal the live view's;
    - the scene queue gets nothing that iteration.
  - **A command whose `request_id` was already taken** is no command: same result as without one.
  - **Returning to live:** the next published view's `round_epoch` is above the spooled view's (`resetRoundsAbove`), and `spool->live_epoch_ns` is renewed.
  - **Kill-cam requests:** a `k_skip` while no kill-cam runs changes nothing. With `release_requested` true and no kill-cam: nothing changes.
  - Where a case needs an observation that no public header documents (for example, the exact sounds settled through the gate), leave it out and name it in the hand-off. The lesson of this run: check each observable against the headers first.
- **Moved test nits** (test files, the tester's):
  - the moved comment in `local_session_test.cc` that says "k_simulated_ping_ms is currently 60 (session.cpp)" drops the number and file ("k_simulated_ping_ms, session/local_session.cpp");
  - `correction_smoother_test`'s guard `ASSERT_GE(llround(k_decay_per_tick), 1)` is replaced by one that holds for every factor in (0, 1), e.g. `ASSERT_GT(k_decay_per_tick, 0.0); ASSERT_LT(k_decay_per_tick, 1.0);`.
- Do not test: console output, tick timing, `k_live_buffer_name`'s value.

## Playtest steps

None (no behaviour change).

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check`.

1. **`live_spool`.** Move `k_live_buffer_name`, `LiveSpool`, `killerInBuffer`, `publishLiveOrSpooled` (with the added `\pre`). `session.cpp` includes the header; `app:session` dep.
2. **`host_session`.**
   - Move `runHostThread` with its Doxygen, the ISSUE line, the `k_tick_ns` alias and the four comment fixes.
   - Delete the declaration from `session.hpp`; add the `main.cpp` and `session_test.cc` include lines and deps.
3. **Tidy and nits.** Trim the includes of `session.hpp` and `session.cpp` and the deps of `app:session`; the `local_session.hpp`, `local_death.hpp` and `live_profile` BUILD comment edits.

Parallel runs:
- Runs alongside PLAN-session-split-7b-local-commands. 7b edits `local_session.cpp`, `local_commands.*` and `src/unbound/session/BUILD.bazel`; this plan edits `local_session.hpp` and other targets of the same BUILD file, so the second to merge resolves a BUILD-file merge by keeping both sides.
- Not alongside plan 9 or any plan that edits `app/session.cpp`.

## Out of scope / follow-ups

- Plan 9 (client move): `runClientThread`, its four helpers, `replay_thread`, the two remaining comment nits (l.1043, l.1893), and deleting `app/session.{hpp,cpp}`.
- Issue 26-11-05-10: see plan 7b's follow-ups.
- The bound names `release` and `suicide_request` that the request sites use only for the `if` (plan 5's nit): plans 8 and 9 move those sites verbatim, so the nit stays until a later tidy.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (`publishLiveOrSpooled` gains its `\pre`, read against its body.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Use counts and lines by grep at 728dd9a.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (12 files.)
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
