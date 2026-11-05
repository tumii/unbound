# PLAN-session-split-9b-comments: comments follow the session code into its package; three session smoke tests move beside it

Status: ready
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series: PLAN-session-split-0-package.md "Series"; numbering in PLAN-runway.md. Developer, 2026-11-05: 9b also moves the three session smoke tests out of `app`.
Concept sources: none (comments and test locations only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`src/unbound/app/session.{hpp,cpp}` no longer exist. Forty comment lines in 24 files still name them, or name `session.cpp` or `session.hpp`, for things that now live elsewhere. CLAUDE.md asks comments to describe the project as it is. This plan points each one at the file that holds what it means.

It also moves `live_spooling_smoke_test`, `killcam_smoke_test` and `highlight_smoke_test` from `app` into `//src/unbound/session`, beside the session-feed code they test. Comments only, plus three renames; no code changes.

## Scope

- In:
  - The 41 replacements of the table below, each a literal substring swap inside one comment.
  - `git mv src/unbound/app/{live_spooling,killcam,highlight}_smoke_test.cc src/unbound/session/`, with their targets moved from `app/BUILD.bazel` to `src/unbound/session/BUILD.bazel` unchanged.
- Out:
  - Any code, any other comment, and rewording beyond the swap.
  - The namespace pass (`app::` types in `shell` and `session`).
  - Plan 10.

## Current state

At `main` 0f6e596 (session-split 0 to 9 and 7b merged). `grep -rn -e '[^_/a-z]session\.cpp' -e '[^_/a-z]session\.hpp' -e 'app/session' src tools tests unbound scripts` prints exactly the lines of the table (excluding `#include` lines, of which there are none left).

Facts the replacements rest on, each checked at 0f6e596:
- `nowNs()` the session threads stamp with is `src/unbound/session/session_feed.hpp` l.37.
- The `static_assert` on `app::k_killcam_round_end_slack_ns` is in `src/unbound/session/session_tuning.hpp` l.15.
- `toAgentIdentity` is in `session/session_agent.hpp`; `publish_local_tag` is a lambda in `session/local_session.cpp`.
- `runPhysicsThread` is in `session/local_session.hpp`; `runClientThread` in `session/client_session.hpp`; `runHostThread` in `session/host_session.hpp`.
- `IdentityRequest`, `TeamRequest`, `ChatRequest`, `ReplayRequest`, `SpawnReleaseRequest`, `KillCamRequest`, `LocalPlayerView` and `PlayerIdentity` are in `shell/session_datums.hpp`.
- `MatchViewState` is in `render/session_types.hpp` l.84, built by `makeMatchView` in `session/session_feed.hpp`.
- `state.spawn.arm_weapon = armWeapon(loadout)` is in `rules/spawn_state.cpp` l.25.
- `pushMineSoundCues` is in `session/session_sounds.hpp`.
- The client lead constants (`k_max_lead_ticks`, `k_max_predict_steps_per_loop`, `k_ping_interval_ns`) are locals of `runClientThread` in `session/client_session.cpp` l.411-413.
- The three smoke tests include no `src/unbound/app/` header; their `app/BUILD.bazel` targets depend on no `app` label, with no `size`, `data` or `tags`.

## Design

### Replacements

Each row: file, line at 0f6e596, the exact substring to replace, and its replacement. Nothing else on the line changes. A changed line that would exceed 100 columns is rewrapped within its own comment block. Lines in shared headers are marked **S**: they go in step 2.

| # | File | Line | Replace | With |
|---|---|---|---|---|
| 1 | `src/unbound/server/game_host.cpp` | 866 | `see app/session.cpp's join order` | `see session/client_session.cpp's join order` |
| 2 **S** | `src/unbound/render/view_state.hpp` | 80 | `(see session.cpp)` | `(see session/client_session.cpp)` |
| 3 **S** | `src/unbound/render/session_types.hpp` | 17 | `(app/session.hpp)` | `(//src/unbound/session)` |
| 4 **S** | `src/unbound/render/session_types.hpp` | 53 | `steady_clock convention (session.cpp)` | `steady_clock convention (session/session_feed.hpp)` |
| 5 **S** | `src/unbound/render/session_types.hpp` | 65 | same as 4 | same as 4 |
| 6 **S** | `src/unbound/render/session_types.hpp` | 150 | same as 4 | same as 4 |
| 7 **S** | `src/unbound/ui/bodiless_kind.hpp` | 6 | `the session code that produces it (session.cpp)` | `the session code that produces it (the thread mains in //src/unbound/session)` |
| 8 | `src/unbound/ui/join_flow_test.cc` | 251 | `session.hpp's LocalPlayerView` | `shell/session_datums.hpp's LocalPlayerView` |
| 9 **S** | `src/unbound/shell/playback_command.hpp` | 6 | `(session.hpp)` | `(session/client_session.hpp, session/host_session.hpp)` |
| 10 **S** | `src/unbound/shell/killcam.hpp` | 56 | `app/session.cpp asserts` | `session/session_tuning.hpp asserts` |
| 11 **S** | `src/unbound/shell/session_datums.hpp` | 235 | `toAgentIdentity in session.cpp` | `toAgentIdentity in session/session_agent.hpp` |
| 12 **S** | `src/unbound/shell/connect_progress.hpp` | 7 | `(app/session.cpp's runClientThread)` | `(session/client_session.hpp's runClientThread)` |
| 13 | `src/unbound/client/BUILD.bazel` | 204 | `app/session.cpp's client thread` | `session/client_session.cpp's client thread` |
| 14 | `src/unbound/client/remote_projectile_reconstructor_smoke_test.cc` | 25 | same as 13 | same as 13 |
| 15 | `src/unbound/client/remote_projectile_reconstructor_smoke_test.cc` | 62 | same as 13 | same as 13 |
| 16 | `src/unbound/tutorial/director_test.cc` | 40 | `app/session.hpp's runPhysicsThread` | `session/local_session.hpp's runPhysicsThread` |
| 17 | `src/unbound/tutorial/channels.hpp` | 7 | same as 16 | same as 16 |
| 18 | `src/unbound/tutorial/course_test.cc` | 1122 | `(session.cpp's state.spawn.arm_weapon =` | `(rules/spawn_state.cpp's state.spawn.arm_weapon =` |
| 19 | `src/unbound/tutorial/course.hpp` | 33 | `(app/session.cpp's ` | `(session/local_session.cpp's ` |
| 20 | `src/unbound/app/config_menu.cpp` | 128 | `IdentityRequest in session.hpp` | `IdentityRequest in shell/session_datums.hpp` |
| 21 | `src/unbound/app/main.cpp` | 153-154 | `app/session.{hpp,cpp} holds the per-net-role` ... `all three feed` | `//src/unbound/session holds the per-net-role` ... `all of them feed` |
| 22 | `src/unbound/app/main.cpp` | 801 | `IdentityRequest in session.hpp` | `IdentityRequest in shell/session_datums.hpp` |
| 23 | `src/unbound/app/main.cpp` | 809-810 | `TeamRequest in` / `session.hpp)` | `TeamRequest in` / `shell/session_datums.hpp)` |
| 24 | `src/unbound/app/main.cpp` | 815 | `session.hpp's ChatRequest` | `shell/session_datums.hpp's ChatRequest` |
| 25 | `src/unbound/app/main.cpp` | 822 | `session.hpp's ReplayRequest` | `shell/session_datums.hpp's ReplayRequest` |
| 26 | `src/unbound/app/main.cpp` | 830 | `session.hpp's SpawnReleaseRequest` | `shell/session_datums.hpp's SpawnReleaseRequest` |
| 27 | `src/unbound/app/main.cpp` | 833 | `session.hpp's KillCamRequest` | `shell/session_datums.hpp's KillCamRequest` |
| 28 | `src/unbound/app/main.cpp` | 1517 | `(session.cpp's nowNs()` | `(session/session_feed.hpp's nowNs()` |
| 29 | `src/unbound/app/main.cpp` | 1766 | `(session.cpp's MatchViewState)` | `(render/session_types.hpp's MatchViewState, from session/session_feed.hpp's makeMatchView)` |
| 30 | `src/unbound/app/cli_args.hpp` | 16 | `session.cpp's simulated ping` | `session/local_session.cpp's simulated ping` |
| 31 | `src/unbound/net/net_session_test.cc` | 1830 | `(app/session.cpp's own join order)` | `(session/client_session.cpp's own join order)` |
| 32 | `src/unbound/net/net_session_test.cc` | 2087 | `(app/session.cpp)` | `(session/client_session.cpp)` |
| 33 | `src/unbound/net/net_session_test.cc` | 2272 | `(app/session.cpp)` | `(session/client_session.cpp)` |
| 34 | `src/unbound/net/net_session_test.cc` | 2353 | `(app/session.cpp)` | `(session/client_session.cpp)` |
| 35 | `src/unbound/session/BUILD.bazel` | 105 | `session.cpp's producers` | `the session threads' producers (session_sounds.hpp's pushMineSoundCues)` |
| 36 | `src/unbound/session/mine_sound_edges.hpp` | 13 | `session.cpp's producers` | `the session threads' producers (session_sounds.hpp's pushMineSoundCues)` |
| 37 | `src/unbound/session/client_session_test.cc` | 577 | `app/session.cpp does not rebuild` | `session/client_session.cpp does not rebuild` |
| 38 | `src/unbound/session/client_session_test.cc` | 797 | `(session.hpp's` | `(session/client_session.hpp's` |
| 39 **S** | `src/unbound/config/game_config.hpp` | 32 | `session.hpp's` (before `IdentityRequest` on l.33) | `shell/session_datums.hpp's` |
| 40 **S** | `src/unbound/config/game_config.hpp` | 912 | `app/session.hpp` (before `` `PlayerIdentity::uid` `` on l.913) | `shell/session_datums.hpp` |
| 41 | `src/unbound/session/client_session.hpp` | 20-21 | `the client lead` / `below in client_session.cpp` | `the client lead` / `in runClientThread, client_session.cpp` |

Row 41 is plan 9's reviewer nit: the lead constants are locals of `runClientThread`, not "below".

### Smoke tests

- `git mv` the three `.cc` files.
- Move their three `cc_test` blocks from `src/unbound/app/BUILD.bazel` to `src/unbound/session/BUILD.bazel` unchanged. Labels are already absolute `//src/unbound/session:` and others; any `":x"` label pointing at an `app` target would contradict "Current state" and must be reported, not rewritten.

### Blast radius

- Step 1: 16 files whose targets have at most about 20 dependents (tests, `.cpp` files, `tutorial:channels` 8, `tutorial:course` 17, `session:mine_sound_edges` 13, `session:client_session` 5, `app:cli_args` 6), plus the three renames and two BUILD files.
- Step 2 (**S**): eight shared headers in seven targets, `render:api` (178 rdeps: `view_state.hpp`, `session_types.hpp`), `ui:bodiless_kind` (88), `config` (86), `shell:connect_progress` (85), `shell:session_datums` (83), `shell:killcam` (48), `shell:playback_command` (41), all in one commit, so the tree rebuilds once.
- Size: 24 edited files plus 3 renames. All literal, so Pair low; about 25 to 35 coder turns, mostly the two builds.

### Derived data

None.

### Docs (orchestrator, on landing)

- MAP.md `### session`: the three smoke tests are listed with the session package's tests.
- `PLAN-session-split-0-package.md` stays until plan 10 lands (the series' last plan).

## Acceptance criteria

- `grep -rn -e '[^_/a-z]session\.cpp' -e '[^_/a-z]session\.hpp' -e 'app/session' src tools tests unbound scripts` prints nothing.
- `git diff main --stat` lists the 24 files of the table (`src/unbound/session/BUILD.bazel` among them, row 35), the three renames and `src/unbound/app/BUILD.bazel`.
- Every non-rename hunk of `git diff -M main` touches only comment lines (`//`, `///`, or `#` in BUILD files).
- `src/unbound/app/` has no `live_spooling_smoke_test.cc`, `killcam_smoke_test.cc` or `highlight_smoke_test.cc`. `bazel query 'tests(//src/unbound/session/...)'` lists the three.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

None: no code changes. The three moved smoke tests run unchanged.

## Playtest steps

None.

## Sequencing

1. Rows without **S** (rows 1, 8, 13-38, 41), the three smoke-test renames and their BUILD blocks. Build and `tools/run_tests.sh`.
2. Rows marked **S** (2-7, 9-12, 39, 40), in one commit. Build and `tools/run_tests.sh`.

Parallel runs:
- Runs alongside plan 10 if plan 10 does not edit `client_session.hpp` l.20-21, `client_session_test.cc` or `src/unbound/session/BUILD.bazel` in the same region; otherwise after it.
- Plan 10 edits `client_session.cpp` and adds new files, so the expected overlap is `src/unbound/session/BUILD.bazel` only, and the second to merge keeps both sides.

## Out of scope / follow-ups

- Plan 10 (client receive), the series' last plan.
- The `app::` namespace on types `shell` and `session` took from `app`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No declarations.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Rows from the grep at 0f6e596; rdeps by query.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (24 one-line comment edits plus 3 renames; literal, so Pair low.)
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
