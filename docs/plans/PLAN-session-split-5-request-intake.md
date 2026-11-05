# PLAN-session-split-5-request-intake: one `RequestCursor` for every "new request?" check of the session threads

Status: ready
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series"; current numbering (0 to 9) in PLAN-runway.md.
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every request the shell sends a session thread arrives on a latest-wins `SnapshotBuffer` and carries a `request_id`. `src/unbound/app/session.cpp` repeats the same check 27 times: read the buffer, act only when the id is neither 0 nor the last one acted on, remember the id. It also keeps 25 `last_*_id` locals (8 in local play, 9 on the host, 8 in the client) and two `LiveSpool` fields for this, and wraps the optional channels in `if (buffer != nullptr)`.

This plan replaces all of it with one tested class, `RequestCursor`, so the thread-main moves that follow (plans 6 to 8) carry one line per channel instead of five to seven. It is the series' one behaviour-neutral rewrite before the thread mains move: the `if` bodies keep their statements.

## Scope

- In:
  - New `src/unbound/session/request_cursor.hpp` (header-only, target `//src/unbound/session:request_cursor`) with `RequestCursor`.
  - In `session.cpp`, all 27 sites listed under "Current state" use it.
  - The 25 `std::uint64_t last_*_id` locals and the two `LiveSpool` id fields become `RequestCursor` members or locals.
  - `app:session` gains the dep.
- Out:
  - `time_scale_buffer` (no request id; read every iteration);
  - `tutorial.app_in` (no request id);
  - `input_buffer` (`consume()`);
  - any change to what a branch does;
  - the shell side (`shell/requests.hpp`);
  - moving any function (plans 6 to 8).

## Current state

At `main` f7a546b (session-split 0 to 4 merged). `src/unbound/app/session.cpp` has 2872 lines.

- **Id rule.** `shell/requests.hpp`'s `RequestState` doc says: "The request id counters, one per request kind, each starting at 1 (id 0 means 'never requested' to the session threads, so it is never issued)". `issue(...)` overwrites the id it is handed (also for `cameras.cpp`'s `ConstraintRequest{0, ...}`). `main.cpp` l.969-979 publishes only issued requests. `session_datums.hpp` documents "0 = never requested" on the request structs. So a buffer holds id 0 until its first publish, and then strictly increasing ids.
- **Sites.** Every one has the form `X const x = buffer->read(); if (x.request_id != 0 && x.request_id != last) { last = x.request_id; <body> }`, sometimes inside `if (buffer != nullptr) { ... }`. Exceptions are noted.

  | # | Function | Line | Channel | Last-id variable | Nullable buffer |
  |---|---|---|---|---|---|
  | 1 | `publishLiveOrSpooled` | 331 | `commands` (PlaybackCommand); the read value is assigned to the outer `std::optional<PlaybackCommand> command` | `spool->last_request_id` (LiveSpool l.220) | yes |
  | 2 | `publishLiveOrSpooled` | 348 | `killcam_requests`; assigned to `std::optional<KillCamRequest> killcam_request` | `spool->last_killcam_request_id` (l.230, with doc "The last KillCamRequest request_id acted on (0 = none yet).") | yes |
  | 3 | `runPhysicsThread` | 903-934 | respawn: three branches each test `respawn.request_id != last_processed_request_id` and set it. They are, in order, the tutorial director's `notePick`, the swallow (`session_team == k_spectator_team \|\| respawn.reserve_only`), and the respawn. No `!= 0` test. | `last_processed_request_id` (l.661) | no |
  | 4 | `runPhysicsThread` | 940 | constraint; no `!= 0` test | `last_constraint_request_id` (l.666) | no |
  | 5 | `runPhysicsThread` | 951 | team | `last_team_request_id` (l.668) | no |
  | 6 | `runPhysicsThread` | 973 | suicide | `last_suicide_request_id` (l.669) | no |
  | 7 | `runPhysicsThread` | 983 | spawn release | `last_spawn_release_request_id` (l.670) | yes |
  | 8 | `runPhysicsThread` | 995 | chat | `last_chat_request_id` (l.686) | no |
  | 9 | `runPhysicsThread` | 1043 | voice | `last_voice_request_id` (l.687) | yes |
  | 10 | `runPhysicsThread` | 1070 | identity | `last_identity_request_id` (l.667) | no |
  | 11 | `runHostThread` | 1479 | respawn; no `!= 0` test | `last_processed_request_id` (l.1428) | no |
  | 12 | `runHostThread` | 1503 | constraint; no `!= 0` test | `last_constraint_request_id` (l.1429) | no |
  | 13 | `runHostThread` | 1512 | identity | `last_identity_request_id` (l.1430) | no |
  | 14 | `runHostThread` | 1521 | team | `last_team_request_id` (l.1431) | no |
  | 15 | `runHostThread` | 1536 | suicide | `last_suicide_request_id` (l.1432) | no |
  | 16 | `runHostThread` | 1547 | spawn release | `last_spawn_release_request_id` (l.1433) | yes |
  | 17 | `runHostThread` | 1558 | chat | `last_chat_request_id` (l.1434) | no |
  | 18 | `runHostThread` | 1565 | voice | `last_voice_request_id` (l.1435) | yes |
  | 19 | `runHostThread` | 1575 | replay | `last_replay_request_id` (l.1393) | yes |
  | 20 | `runClientThread` | 2530 | replay | `last_replay_request_id` (l.1743) | yes |
  | 21 | `runClientThread` | 2606 | respawn; no `!= 0` test; inside the `else` of `if (connection_lost)`, so it is not read during an outage | `last_processed_request_id` (l.1957) | no |
  | 22 | `runClientThread` | 2634 | team (same `else`) | `last_team_request_id` (l.1959) | no |
  | 23 | `runClientThread` | 2652 | suicide (same `else`) | `last_suicide_request_id` (l.1960) | no |
  | 24 | `runClientThread` | 2663 | spawn release (same `else`) | `last_spawn_release_request_id` (l.1961) | yes |
  | 25 | `runClientThread` | 2675 | chat (same `else`) | `last_chat_request_id` (l.1973) | no |
  | 26 | `runClientThread` | 2682 | voice (same `else`) | `last_voice_request_id` (l.1974) | yes |
  | 27 | `runClientThread` | 2693 | identity (same `else`) | `last_identity_request_id` (l.1958) | no |

- **Verified by grep** at f7a546b:
  - every listed last-id variable appears only in its declaration and its own site;
  - every request variable (`respawn`, `team_request`, ...) is used only inside its own site's braces (other matches are comments);
  - the client's respawn body passes the whole request to `spawnRequestFor(respawn, clamped)`.
- **Sites 3, 4, 11, 12 and 21** test only `!= last`. Under the id rule (no buffer holds 0 after its first publish), that equals `!= 0 && != last`: before the first publish, `id == 0 == last`.
- **`SnapshotBuffer<T>::read()` is `const`**: `playback_commands` and `killcam_requests` are `SnapshotBuffer<...> const*` and call it.
- **Issue links** inside the bodies stay with their statements: 26-11-03-18 (site 3), 26-10-25-14 (site 9), 26-09-30-36 (site 11).
- Tests: `session_test.cc` drives the three thread mains (`JoinFunnelBypassRegressionTest`, `RunPhysicsThread*Test`, `SessionNetTest`, `RunClientThreadSpawnTest`). The live-spool smoke tests drive `publishLiveOrSpooled` through the host thread.

## Design

```cpp
// src/unbound/session/request_cursor.hpp
// The "act once per new request" rule of the session threads' latest-wins request channels.

/// \brief Remembers the last request id a session thread took from one request channel, and
///   hands out a request only when it is new.
/// \detail A request is new when its `request_id` is neither 0 ("never requested": the shell
///   issues every kind's ids from 1, shell/requests.hpp) nor the id this cursor took last. Only
///   equality with the last id is checked, so a lower non-zero id counts as new.
///   SnapshotBuffer is latest-wins: requests published between two takes are never seen, only
///   the newest. A fresh cursor has taken nothing (lastId() == 0). One cursor per channel; a
///   cursor used on two channels compares their ids with each other.
class RequestCursor {
   public:
    /// \brief The newest request on `buffer` if it is new (see the class), recording its id;
    ///   nullopt otherwise, the last id unchanged.
    /// \detail A null `buffer` (an optional channel the thread was not given) gives nullopt.
    ///   Reads the buffer once (`SnapshotBuffer::read`). `Request` is any type with a
    ///   `std::uint64_t request_id` member.
    template <class Request>
    [[nodiscard]] std::optional<Request> take(SnapshotBuffer<Request> const* buffer);
    /// \brief The id of the last request take() returned, 0 before the first.
    [[nodiscard]] std::uint64_t lastId() const;

   private:
    std::uint64_t m_last_id = 0;
};
```

- `request_cursor.hpp` defines both members inline. Target `cc_library(name = "request_cursor", hdrs = ["request_cursor.hpp"], visibility = ["//visibility:public"], deps = ["//src/unbound/sync"])`, with the BUILD comment "# The session threads' 'act once per new request' rule over a latest-wins request channel."

### Rewrite rule (sites 2 and 4 to 27)

Before:
```cpp
if (buffer != nullptr) {                       // only for a nullable buffer
    X const x = buffer->read();
    if (x.request_id != 0 && x.request_id != last_x_id) {   // or only `!= last_x_id`
        last_x_id = x.request_id;
        <body using x.>
    }
}
```
After:
```cpp
if (std::optional<X> const x = x_cursor.take(buffer)) {
    <body using x->, or *x where the whole request is passed>
}
```
- The body's statements, their order and their comments are unchanged; only `x.` becomes `x->` and a whole-request argument `x` becomes `*x` (site 21: `spawnRequestFor(*respawn, clamped)`).
- The comment above the old read stays above the new `if`.
- The variable name stays (`respawn`, `team_request`, ...).
- Site 1: `std::optional<PlaybackCommand> command = spool->playback_cursor.take(commands);` replaces the `if (commands != nullptr) { ... }` block.
- Site 2: `std::optional<KillCamRequest> killcam_request = spool->killcam_cursor.take(killcam_requests);` replaces the block of the same shape.
- Keep both `std::optional` variables non-const, as today.

### Site 3 (local respawn)

The three branches become one take with the same three branches inside, in the same order:
```cpp
if (std::optional<RespawnRequest> const respawn = respawn_cursor.take(respawn_buffer)) {
    if (tutorial.director != nullptr) {
        <notePick statement, respawn->>
    } else if (session_team == k_spectator_team || respawn->reserve_only) {
    } else {
        <the respawn branch's statements after `last_processed_request_id = ...`, respawn->>
    }
}
```
The empty middle branch stays as written (an empty body): the swallow is a decision, and its comment above the block says why. The three `last_processed_request_id = respawn.request_id;` lines go.

### Cursors

Each thread's `last_*_id` locals become `RequestCursor` locals at the same declaration place, named after their channel:

| Old name | New name |
|---|---|
| `last_processed_request_id` | `respawn_cursor` |
| `last_constraint_request_id` | `constraint_cursor` |
| `last_identity_request_id` | `identity_cursor` |
| `last_team_request_id` | `team_cursor` |
| `last_suicide_request_id` | `suicide_cursor` |
| `last_spawn_release_request_id` | `spawn_release_cursor` |
| `last_chat_request_id` | `chat_cursor` |
| `last_voice_request_id` | `voice_cursor` |
| `last_replay_request_id` | `replay_cursor` |

`LiveSpool::last_request_id` becomes `RequestCursor playback_cursor;`. `LiveSpool::last_killcam_request_id` and its doc line become `RequestCursor killcam_cursor;` with the doc "The kill-cam request channel's cursor."

### Includes, BUILD, docs

- `session.cpp` includes `src/unbound/session/request_cursor.hpp`; `app:session` gains `//src/unbound/session:request_cursor`. No rules change (`session -> sync` exists).
- `publishLiveOrSpooled`'s Doxygen sentence "(nullable buffer; a request_id of 0 or one already seen is no command)" stays true; leave it.

### Blast radius

- `session/request_cursor.hpp` is new; its only user is `app:session` (5 rdeps).
- No changed public header.
- Size: 3 files (`request_cursor.hpp`, `src/unbound/session/BUILD.bazel`, `src/unbound/app/session.cpp`) plus one dep line in `src/unbound/app/BUILD.bazel`; one module plus one BUILD line in `app`.
- About 25 to 35 coder turns: 27 mechanical sites, each listed with its line.

### Derived data

None.

### Docs (orchestrator, on landing)

MAP.md `### session`: add `request_cursor.hpp` (`RequestCursor`: act once per new request id on a latest-wins channel).

## Acceptance criteria

- `src/unbound/session/request_cursor.hpp` declares `RequestCursor` with the sketch's Doxygen.
- `grep -n 'request_id != \|request_id == ' src/unbound/app/session.cpp` prints nothing.
- `grep -nE 'std::uint64_t last_[a-z_]*_id' src/unbound/app/session.cpp` prints nothing.
- `LiveSpool` has `playback_cursor` and `killcam_cursor` and no `last_request_id` or `last_killcam_request_id`.
- `grep -c '_cursor.take(' src/unbound/app/session.cpp` prints 27.
- The local respawn site is one `take` with the three branches in the order tutorial, swallow, respawn.
- The client's sites 21 to 27 are still inside the `else` of `if (connection_lost)`.
- `grep -n 'ISSUE 26-11-03-18\|ISSUE 26-10-25-14\|ISSUE 26-09-30-36' src/unbound/app/session.cpp` shows each inside the same site's body as before.
- `bazel build //...`, `tools/run_tests.sh` (with every existing `session_test`, live-spooling, kill-cam and highlight smoke test unchanged), `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

New `src/unbound/session/request_cursor_test.cc`, `cc_test(name = "request_cursor_test")`. Use a small test-local request type with a `request_id` member and one other field, plus one real type (`TeamRequest`) through a `SnapshotBuffer<TeamRequest> const*`.

- Null buffer: `take` gives nullopt and `lastId()` stays 0. After a real take, a null-buffer take leaves `lastId()` unchanged.
- Fresh buffer (default request, id 0): nullopt, `lastId()` 0.
- First publish with id 1: the request is returned with its other field intact and `lastId()` is 1. A second take without a new publish gives nullopt.
- Ids 1 then 3 published before one take (latest wins): the take returns id 3; id 2 is never seen.
- A lower non-zero id after a higher one (3, then 2): returned, `lastId()` 2.
- Id 0 published after id 5: nullopt, `lastId()` stays 5.
- Two cursors on one buffer: each returns the same new request once.
- No new end-to-end test: the existing thread-main suites in `app/session_test.cc` and the live-spool smoke tests are the smoke for the rewrite, and must pass unchanged.
- Do not test that `session.cpp` uses the class (the acceptance greps do).

## Playtest steps

None (no behaviour change).

## Sequencing

1. Add `request_cursor.hpp` and its target; `app:session` dep; `session.cpp` include. Builds.
2. Sites 1 and 2 (`LiveSpool`) and sites 11 to 19 (host). Builds; `tools/run_tests.sh`.
3. Sites 3 to 10 (local). Builds; `tools/run_tests.sh`.
4. Sites 20 to 27 (client). Builds; `tools/run_tests.sh`.

Parallel runs:
- Runs alongside anything that does not edit `session.cpp`.
- Not alongside another session-split plan.

## Out of scope / follow-ups

- Plans 6 to 9 (PLAN-runway.md). Each moved thread main carries its cursors into its state struct.
- The shell's `RequestState` and the session's cursors are the two ends of one id protocol: shell ids from 1, session never acts on 0. A test that a shell-issued id is never 0 already lives with `shell/requests`; nothing to add.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No precondition: a null buffer is a documented input.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (27 sites = 2 spool + 8 local + 9 host + 8 client; 25 locals = 8 local (l.661, 666-670, 686-687) + 9 host (l.1393, 1428-1435) + 8 client (l.1743, 1957-1961, 1973-1974); all from the grep at f7a546b.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None of the first kind. The equivalence of sites 3, 4, 11, 12, 21 rests on the documented id rule, cited.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
