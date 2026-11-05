# PLAN-session-split-1-feeds: `session_feed`, `sound_feed`, `voice_feed` and `mine_sound_edges` into `//src/unbound/session`

Status: ready (starts after PLAN-session-split-0-package and PLAN-session-input-lead are merged)
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series".
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

Plan 1 of the session split. The series table of plan 0 had one plan 1 for the four feed files and the sound and hit helpers of `session.cpp`. Together that is over 30 files, so it is cut in two. The series is now:

| # | Plan | Content |
|---|---|---|
| 0 | session-split-0-package | Package, assertion 20, `session_view`, `round_ledger`. |
| 1 | session-split-1-feeds (this) | `session_feed`, `sound_feed`, `voice_feed`, `mine_sound_edges` moved, content unchanged. |
| 2 | session-split-2-sounds | `SoundDiffer`, `heldInputForEgo`, `lookAheadExplosions`, `PredictedExplosion`, `pushMineSoundCues`, `isLocalConfirmedHit`, `pushAuthoritativeFeedback`, `publishHitConfirmation`, `produceAuthoritativeSounds` out of `session.cpp` (l.1036-1249) into `session/session_sounds.{hpp,cpp}`. |
| 3 | session-split-3-world-commands | `spawnBots`/`makeWorld`/`resolveBotTeam`; the host and local command executors; `runDedicatedServer`, `host_port_mapping`. |
| 4 | session-split-4-request-intake | One request-intake helper for the three roles. |
| 5 | session-split-5-local | `runPhysicsThread`. |
| 6 | session-split-6-host | `live_spool`, `runHostThread`. |
| 7 | session-split-7-client-move | `runClientThread`, `replay_thread`; `app/session.{hpp,cpp}` deleted. |
| 8 | session-split-8-client-receive | The client's message dispatch as state plus function, unit-tested. |

This plan is a pure move under the series' rule: the moved files keep their text, and test files change only by `git mv` and include lines.

## Goal

The session's view-feed and sound-mapping helpers (about 1780 lines in 11 files) live in the session package, and `app:session` keeps only the thread mains (`session.{hpp,cpp}`). `replay_thread` and the four replay and kill-cam smoke tests stop depending on `app:session`: they include only `session_feed.hpp` and `session_view.hpp`. `rdeps(//..., //src/unbound/app:session)` then holds exactly 6 targets. An edit to a thread main no longer rebuilds the replay thread or its smoke tests.

## Scope

- In:
  - `git mv` into `src/unbound/session/`, same file names:
    - `app/session_feed.{hpp,cpp}`, `app/session_feed_test.cc`;
    - `app/sound_feed.{hpp,cpp}`, `app/sound_feed_test.cc`;
    - `app/voice_feed.{hpp,cpp}`, `app/voice_feed_test.cc`;
    - `app/mine_sound_edges.hpp`, `app/mine_sound_edges_test.cc`.
  - Targets `//src/unbound/session:session_feed`, `:session_feed_test`, `:sound_feed`, `:sound_feed_test`, `:voice_feed`, `:voice_feed_test`, `:mine_sound_edges`, `:mine_sound_edges_test`.
  - Include and dep rewrites at every user.
  - `replay_thread`, `highlight_smoke_test`, `killcam_smoke_test`, `live_spooling_smoke_test` and `replay_thread_smoke_test` drop `:session`.
  - Rules lines `session -> audio`, `session -> game`, `session -> world`.
  - The `app:session` BUILD comment.
  - The allowlist label of `sound_feed_test`.
- Out:
  - Any line of `session.cpp` or `session.hpp` beyond include lines (the sound helpers are plan 2).
  - `replay_thread.*` and `live_profile.*` stay in `app` (plan 7 moves the replay thread).
  - Any rename of a type, function or file.
  - Behaviour changes.
  - MAP.md, STATUS.md and issue-file paths (orchestrator, see "Docs").

## Current state

From `main` 338363f, with PLAN-session-split-0-package's specified result assumed:
- `src/unbound/session/BUILD.bazel` with `session_view`, `round_ledger`, `round_ledger_test`, and `session_view_test` from that plan's tester;
- assertion 20;
- rules lines `session -> kinematics, net, profile, render:api, render:ended_round, replay, shell, state, sync, ui` and `tools/scene_viewer -> session`;
- `app:session` with `srcs = session.cpp, session_feed.cpp`, `hdrs = session.hpp, session_feed.hpp`.

Line numbers below are at 338363f. The coder finds each line by its content.

- `src/unbound/app/session_feed.hpp` (344 lines), `.cpp` (558): part of `app:session` (`app/BUILD.bazel` l.101-112).
  - The header includes `session_view.hpp` (plan 0: `src/unbound/session/session_view.hpp`), `audio/sound_queue.hpp`, `audio/sound_types.hpp`, `net/messages.hpp`, `render/session_types.hpp`, `replay/playback_clock.hpp`, `replay/reader.hpp`, `shell/playback_command.hpp`, `world/chat.hpp`, `unbound/common/vec3.hpp`, `unbound/state/{agent,events,world}.hpp`.
  - The .cpp adds `app/sound_feed.hpp`, `audio/sound_cues.hpp`, `net/game_events.hpp`, `shell/killcam.hpp`, `ui/bodiless_kind.hpp`, `unbound/common/{playback_speed,weapon/weapon_type}.hpp`, `unbound/game/game_mode.hpp`, `unbound/kinematics/tuning.hpp`.
  - Target names: `replay/playback_clock.hpp` and `reader.hpp` are `//src/unbound/replay:playback`; `audio/sound_cues.hpp` is `//src/unbound/audio:sound`; `sound_queue.hpp` is `:sound_queue`; `sound_types.hpp` is `:sound_types`; `render/session_types.hpp` is `render:api`.
  - Its `ISSUE` links (26-09-28-23, 26-09-30-37, 26-09-30-24, 26-09-30-36 in the header; 26-09-30-39, 26-10-11-05 in the .cpp) move with the text.
  - `session_feed_test` (`app/BUILD.bazel` l.203-230) depends on `:session`. Its .cc includes `app/session_feed.hpp` and `app/session_view.hpp` and no other `app` header.
- `app/sound_feed.{hpp,cpp}` (252 + 474 lines), target `app:sound_feed` (`app/BUILD.bazel` l.5-27).
  - Deps: `audio:sound`, `audio:sound_types`, `net:game_events`, `net:messages`, `replay:playback`, `//unbound/game:{match_event,loadout}`, `//unbound/common:{types,units,vec3,weapon}`, `//unbound/state:{agent,events,projectile,world}`.
  - `sound_feed_test` (l.73-88) depends on `physics:sim`, allowlisted at `scripts/unused_deps_allow.txt` l.29 as `//src/unbound/app:sound_feed_test -> //src/unbound/physics:sim`.
  - Includers:
    - `app/`: `main.cpp`, `session.cpp`, `session_feed.cpp`, `sound_feed.cpp`, `sound_feed_test.cc`, `voice_feed.cpp`, `voice_feed_test.cc`;
    - `server/midair_smoke_test.cc` l.17 (target `server:midair_smoke_test`, `server/BUILD.bazel` l.391 lists `//src/unbound/app:sound_feed`).
- `app/voice_feed.{hpp,cpp}` (28 + 40 lines), target `app:voice_feed` (l.2272-2285).
  - Deps: `:sound_feed`, `audio:sound_types`, `ui:voice_menu`, `world:chat`, `//unbound/game:voice_line`, `//unbound/state:agent`.
  - `voice_feed_test` (l.2299-2314). Includers: `session.cpp`, its own files.
- `app/mine_sound_edges.hpp` (88 lines, header-only), target `app:mine_sound_edges` (l.773-783).
  - Deps: `//unbound/common:{units,vec3}`, `//unbound/game:deployable`, `//unbound/state:deployable`.
  - `mine_sound_edges_test` (l.785-797); its l.14 comment names "(app/mine_sound_edges.hpp)".
  - Includers: `session.cpp`, its test.
- Includers of `app/session_feed.hpp`: `main.cpp`, `replay_thread.hpp`, `replay_thread.cpp`, `session.cpp`, `session_feed.cpp`, `session_feed_test.cc`, `highlight_smoke_test.cc`, `killcam_smoke_test.cc`, `live_spooling_smoke_test.cc`.
- `app` targets that depend on `:session` but include neither `session.hpp` nor any `run*Thread`: `replay_thread` (l.351-352: `:live_profile`, `:session`; its files include `session_feed.hpp`, `session_view.hpp`, `live_profile.hpp`), `live_spooling_smoke_test` (l.366), `killcam_smoke_test` (l.391), `highlight_smoke_test` (l.421), `replay_thread_smoke_test` (l.445-446). Each smoke .cc includes `session_feed.hpp` and/or `session_view.hpp` and not `session.hpp` (grep count 0).
- Other mentions outside docs: `server/BUILD.bazel` l.391, `mine_sound_edges_test.cc` l.14, `unused_deps_allow.txt` l.29. Nothing else in `src`, `tools`, `tests`, `scripts` or `unbound` names the four paths except `#include` lines.
- The rules file has no `session -> audio`, `session -> game` or `session -> world` line after plan 0. Assertion 15's sim-side set has no `session`; `server:midair_smoke_test` is a test, which assertion 15 leaves out.

## Design

- New targets in `src/unbound/session/BUILD.bazel`, each `visibility = ["//visibility:public"]`, deps as today with `app`-local labels repointed:
  - `sound_feed` (hdrs/srcs `sound_feed.{hpp,cpp}`, today's deps);
  - `sound_feed_test` (today's deps, `:sound_feed` local);
  - `voice_feed` (deps today's, `:sound_feed` local);
  - `voice_feed_test`;
  - `mine_sound_edges` (`hdrs = ["mine_sound_edges.hpp"]`, today's deps);
  - `mine_sound_edges_test`;
  - `session_feed` (hdrs `session_feed.hpp`, srcs `session_feed.cpp`). Deps are the targets its two files include:
    - `:session_view`, `:sound_feed`;
    - `//src/unbound/audio:sound`, `:sound_queue`, `:sound_types`;
    - `//src/unbound/net:game_events`, `:messages`;
    - `//src/unbound/render:api`, `//src/unbound/replay:playback`;
    - `//src/unbound/shell:killcam`, `:playback_command`;
    - `//src/unbound/ui:bodiless_kind`, `//src/unbound/world:chat`;
    - `//unbound/common:playback_speed`, `:vec3`, `:weapon`;
    - `//unbound/game:game_mode`, `//unbound/kinematics:tuning`;
    - `//unbound/state:agent`, `:events`, `:world`;
    - plus any further target the compiler or `unused_deps.py` shows is needed.
  - `session_feed_test` (today's deps with `:session` replaced by `:session_feed` and `:session_view`).
- The moved files change only their `#include "src/unbound/app/<moved>.hpp"` lines to `src/unbound/session/<moved>.hpp`. The one exception is the comment path "(app/mine_sound_edges.hpp)" in `mine_sound_edges_test.cc`, which becomes "(session/mine_sound_edges.hpp)".
- `app/BUILD.bazel`:
  - delete `:sound_feed`, `:sound_feed_test`, `:voice_feed`, `:voice_feed_test`, `:mine_sound_edges`, `:mine_sound_edges_test`.
  - `:session`: `srcs = ["session.cpp"]`, `hdrs = ["session.hpp"]`. Deps: replace `:mine_sound_edges`, `:sound_feed`, `:voice_feed` with their `//src/unbound/session:` labels and add `//src/unbound/session:session_feed`. Remove deps that only `session_feed.cpp` used (`unused_deps.py --check` names them).
  - `:main` gains `//src/unbound/session:session_feed` and `//src/unbound/session:sound_feed` in place of `:sound_feed`.
  - `replay_thread`, `live_spooling_smoke_test`, `killcam_smoke_test`, `highlight_smoke_test`, `replay_thread_smoke_test`: `":session"` becomes `//src/unbound/session:session_feed` and/or `//src/unbound/session:session_view`, as each target's files include them.
  - The comment over `:session` becomes: "# The session layer's thread mains (local / host / joining client, the dedicated server). SDL-free, so a session can be driven headlessly. Their view, feed and sound helpers are in //src/unbound/session."
- `server/BUILD.bazel` l.391: `//src/unbound/app:sound_feed` becomes `//src/unbound/session:sound_feed`.
- `scripts/dependency_rules.txt`, in the `session` block: `session -> audio`, `session -> game`, `session -> world`. No line `scripts/dependency-graph.sh --check` does not ask for.
- `scripts/unused_deps_allow.txt` l.29: the label `//src/unbound/app:sound_feed_test` becomes `//src/unbound/session:sound_feed_test`; the rest of the line is unchanged.

### Public API sketch

No declaration changes. The four headers keep every declaration and its Doxygen; only their path changes:

```cpp
// src/unbound/session/session_feed.hpp      (was app/session_feed.hpp)
// src/unbound/session/sound_feed.hpp        (was app/sound_feed.hpp)
// src/unbound/session/voice_feed.hpp        (was app/voice_feed.hpp)
// src/unbound/session/mine_sound_edges.hpp  (was app/mine_sound_edges.hpp)
```

### Blast radius

| Changed header | Target today | rdeps today | After plans 0 and 1 |
|---|---|---|---|
| `session_feed.hpp` | in `app:session` | 34 | `session:session_feed`: `app:session`, `main`, `replay_thread`, the 4 smoke tests, its test |
| `sound_feed.hpp` | `app:sound_feed` | 40 | `session:sound_feed` |
| `voice_feed.hpp` | `app:voice_feed` | 37 | `session:voice_feed` |
| `mine_sound_edges.hpp` | `app:mine_sound_edges` | 37 | `session:mine_sound_edges` |

- The today counts are dominated by `app:session`'s dependents.
- Size: 24 files.
  - 11 `git mv`.
  - 8 include rewrites: `main.cpp`, `session.cpp`, `replay_thread.hpp`, `replay_thread.cpp`, three smoke tests, `server/midair_smoke_test.cc`.
  - 3 BUILD files: `session`, `app`, `server`.
  - 2 scripts: rules, allowlist.
- Modules: `session`, `app`, plus one server test line.
- Mechanical, the same operation as plan 0, so about 30 to 45 coder turns.
- No widely shared header changes.

### Derived data

None (no format, version or kernel hash change).

### Docs (orchestrator, on landing)

- MAP.md `### session`: add `session_feed.hpp` (view helpers shared with the replay thread; live spooling), `sound_feed.hpp`, `voice_feed.hpp`, `mine_sound_edges.hpp`.
- MAP.md `app`: the Session bullet drops `session_feed.hpp`; the "Scene and HUD building" bullet drops `sound_feed.hpp`, `mine_sound_edges.hpp`, `voice_feed.hpp`.
- These issue files name a moved path in their "Where" line; update the path:
  - `low-26-10-11-05-killcam-fatal-shot-search-residuals.md`
  - `low-26-10-25-14-voice-local-play-delivery-untested.md`
  - `low-26-10-29-06-tutorial-own-shot-sounds-missing.md`
  - `nit-26-09-30-24-replay-session-feed-nits.md`
  - `nit-26-10-29-19-sound-feed-jetting-redundant.md`

## Acceptance criteria

- The 11 files exist under `src/unbound/session/` and not under `src/unbound/app/`; `git diff -M main --stat` shows them as renames.
- `git diff -M main` of the 11 moved files shows only `#include` lines changed, plus the one comment line in `mine_sound_edges_test.cc`.
- `grep -rn 'app/session_feed\|app/sound_feed\|app/voice_feed\|app/mine_sound_edges\|app:sound_feed\|app:voice_feed\|app:mine_sound_edges' src tools tests scripts unbound` prints nothing.
- `app/BUILD.bazel`'s `:session` has `srcs = ["session.cpp"]` and `hdrs = ["session.hpp"]`, and its comment reads as in the Design.
- `bazel query 'rdeps(//..., //src/unbound/app:session)'` prints exactly these six: `//src/unbound/app:session`, `:session_test`, `:main`, `:server_main`, `//dist:windows_bin`, `//dist:unbound_windows_zip`.
- `scripts/check_structural_deps.sh` passes (assertion 20 covers the new targets and tests).
- `scripts/dependency_rules.txt` has `session -> audio`, `session -> game`, `session -> world` and no `session ->` line the check does not need.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- No `*_test.cc` line changes except `#include` lines and the one comment path.

## Test contract

No declaration changes, and no new tests to write. The moved test targets (`//src/unbound/session:session_feed_test`, `:sound_feed_test`, `:voice_feed_test`, `:mine_sound_edges_test`) run unchanged under their new labels as part of `tools/run_tests.sh`. Do not add tests about file locations or dependency edges.

## Playtest steps

None (no behaviour change).

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check` on its own.

1. **`mine_sound_edges`.**
   - `git mv` the header and test.
   - Add `session:mine_sound_edges` and `:mine_sound_edges_test`; delete the two `app` targets.
   - Rewrite the include in `session.cpp` and in the test (and the test's comment path).
   - `app:session` dep swap.
   - Rules: `session -> game`.
2. **`sound_feed` and `voice_feed`.**
   - `git mv` the six files and add the four targets; delete the four `app` targets.
   - Rewrite includes in `main.cpp`, `session.cpp`, `session_feed.cpp` (still in `app` during this step), the moved files and `server/midair_smoke_test.cc`.
   - Dep swaps in `app:session`, `app:main` and `server:midair_smoke_test`.
   - Allowlist label.
   - Rules: `session -> audio`, `session -> world`.
3. **`session_feed`.**
   - `git mv` the three files; add `session:session_feed` and `:session_feed_test`.
   - `app:session` keeps only `session.cpp`/`session.hpp`.
   - Rewrite includes in `main.cpp`, `session.cpp`, `replay_thread.hpp`, `replay_thread.cpp` and the three smoke tests.
   - `replay_thread` and the four smoke tests drop `:session`; `app:main` gains `session:session_feed`.
   - The `:session` comment.

Parallel runs:
- Runs alongside the step-split series (`physics/` only).
- Must not run alongside another session-split plan, or any plan that edits these 11 files or `app/BUILD.bazel`'s session targets.
- Plan 2 (sounds) starts after this plan merges.

## Out of scope / follow-ups

- Plans 2 to 8 (table under "Series").
- `server:midair_smoke_test` depends on `session:sound_feed`, a test in a sim-side package reaching the session package. This is allowed today (the graph and assertion 15 leave tests out) and is unchanged by the move. If the session package ever reaches `//unbound/profile` through `sound_feed`, that test would link the recorder; not the case today.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No declaration changes.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Line counts by `wc -l`; rdeps by `bazel query` at 338363f; the six remaining `app:session` dependents derived from plan 0's specified deps plus this plan's drops.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None of the first kind.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle. (`session -> audio, game, world`; none of them reaches `session`.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (24 files, all mechanical; same shape as plan 0.)
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
