# PLAN-session-split-0-package: the `//src/unbound/session` package, with `SessionViewBuilder` and `RoundLedger` as its first targets

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "features": "arch pass: do same for session as was done for main". GUIDELINES.md "Architecture": "the main loop shall be only minimal orchestration, everything that can be made into separate modules shall move there"; "dependencies between modules must be warranted".
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

The session code in `src/unbound/app` is one Bazel target `:session` (`session.cpp`, 3586 lines; `session.hpp`, 538; `session_feed.cpp`, 558; `session_view.cpp`, 186; `session_test.cc`, 2662). It changed in 70 commits from 2026-10-15 to 2026-11-05, against main.cpp's 97 in the same span. Every netcode, rules, replay or kill-cam plan loads it whole. The series moves it, in pieces, into a new SDL- and ImGui-free package `//src/unbound/session` that never depends on `app`. Each later plan creates its new files directly in the package, so `app/session.cpp` shrinks plan by plan instead of moving in one go.

Developer decisions (2026-11-05):
- **Home:** a new package `//src/unbound/session`, not more targets in `app`.
- **Depth:** plans 0 to 6 are pure moves (moved text and evaluation order kept, test files changed only by `git mv` and include or dep lines). Plan 7 turns the joining client's message dispatch into a state datum plus a function with its own tests.
- **Order:** the fix of high issue 26-11-05-01 (the joined client's input lead, `runClientThread`) is planned and merged before plan 1. This plan 0 touches one include line of `session.cpp` and may run before, after or alongside that fix.

| # | Plan | Content |
|---|---|---|
| 0 | session-split-0-package (this) | Package, structural assertion, `session_view` and `round_ledger` moved; include hygiene of the targets that need no session code. |
| 1 | session-split-1-feed-sounds | `session_feed`, `sound_feed`, `voice_feed`, `mine_sound_edges` moved; the sound and hit helpers of `session.cpp` (`SoundDiffer`, `lookAheadExplosions`, `heldInputForEgo`, `isLocalConfirmedHit`, `produceAuthoritativeSounds`, `pushAuthoritativeFeedback`, `publishHitConfirmation`, `pushMineSoundCues`) into `session/session_sounds`. |
| 2 | session-split-2-world-commands | `spawnBots`/`makeWorld`/`resolveBotTeam` into `session/session_world`; the host executor (`executeHostCommand` and its roster helpers, `session.cpp` l.616-877) and the local executor (the `execute_local_command` lambda) into `session/session_commands`; `runDedicatedServer` and `host_port_mapping` into the package. |
| 3 | session-split-3-request-intake | One request-intake helper replaces each role's "read, skip id 0 and the last seen id" blocks (about 8 kinds per role). |
| 4 | session-split-4-local | `runPhysicsThread` (737 lines) into `session/local_session`, with `local_death`, `local_respawn`. |
| 5 | session-split-5-host | `LiveSpool`/`publishLiveOrSpooled` into `session/live_spool`; `runHostThread` (410 lines) into `session/host_session`. |
| 6 | session-split-6-client-move | `runClientThread` (1153 lines) into `session/client_session`; `replay_thread` moved; `app/session.{hpp,cpp}` deleted. |
| 7 | session-split-7-client-receive | The client's message dispatch (18 `case`s) as a joiner state datum plus a receive function, unit-tested. |

Plans 1 to 7 are written after this one lands; their split may still change. Where a later plan moves a file that `app` code outside the session also uses (`live_profile`, `step_timing_scopes`, `sound_feed`), it moves the file into the package and `app` depends on the package (`app -> *` allows that).

## Goal

The session code gets its own package, which by a structural assertion never reaches `app`, SDL or ImGui. Its first two targets are the view builder (`session_view`) and the round ledger it holds (`round_ledger`). The four scene and stress tools, `model_shot` and the four ski smoke tests stop depending on `app:session`, which they include without using. Today every edit to `session.cpp` relinks those targets, including the smoke tests that every physics plan runs. After this plan `rdeps(//..., //src/unbound/app:session)` falls from 34 targets to about 12, none under `//tools` or `//tests`.

## Scope

- In:
  - New `src/unbound/session/BUILD.bazel`.
  - `git mv` of `app/session_view.{hpp,cpp}` and `app/round_ledger.{hpp,cpp}`, `app/round_ledger_test.cc` into `src/unbound/session/` with the same file names. Targets: `//src/unbound/session:session_view`, `:round_ledger`, `:round_ledger_test`.
  - Include-path and BUILD-dep rewrites at every user.
  - The four ski smoke tests name `SessionView` through `shell/session_datums.hpp`.
  - `model_shot.cpp`, `scene_runner.cpp`, `scene_viewer.cpp` and `stress_harness.cpp` drop `#include "src/unbound/app/session.hpp"`. `model_shot`, `scene_runner`, `scene_viewer`, `stress_harness` and `stress_test` drop `//src/unbound/app:session`.
  - New structural assertion 20; assertion 14 also rejects `//src/unbound/session` labels.
  - The dependency rules lines the new edges need.
  - The stale comments that name the moved paths or claim a target cycle.
- Out (non-goals; each is a later plan of the series or a follow-up):
  - Anything in `session.cpp` beyond its include line, and `session_feed.*`, `sound_feed.*`, `replay_thread.*`.
  - Renaming any type, function or target beyond the package path.
  - Behaviour, wire, map or snapshot changes.
  - The MAP.md, STATUS.md and issue-file path updates (orchestrator, see "Docs").

## Current state

All at `main` 338363f.

- `src/unbound/app/BUILD.bazel`:
  - l.90-100: the comment over `:session` says a `session` / `session_view` split "would cycle" because "SessionView's own definition needs session.hpp's LocalPlayerView". That stopped being true when `SessionView` and `LocalPlayerView` moved to `src/unbound/shell/session_datums.hpp`. The same comment says session_feed "lives in this target because its helpers need SessionViewBuilder and session.cpp needs them, so a separate target would cycle".
  - `session_view.hpp` (l.9-23) includes `app/round_ledger.hpp` and otherwise only `render`, `replay:status`, `shell`, `sync`, `ui`, `//unbound/{common,profile,state}` headers. It does not include `session.hpp`.
  - `session_view.cpp` adds `net/messages.hpp` and `//unbound/{common,kinematics,state}` headers.
  - `session_feed.hpp` includes `session_view.hpp`, not `session.hpp`.
  - So `session_view` can be its own target, and no cycle appears.
  - `:session` (l.101-200): `srcs` = `session.cpp`, `session_feed.cpp`, `session_view.cpp`; `hdrs` = `session.hpp`, `session_feed.hpp`, `session_view.hpp`.
- `:round_ledger` (l.733-746) deps: `render:ended_round`, `//unbound/common:{units,vec3,weapon}`, `//unbound/kinematics:projectile`, `//unbound/state:{projectile,world}`. `:round_ledger_test` (l.748) deps include `physics:sim` (allowlisted in `scripts/unused_deps_allow.txt` l.26 as `//src/unbound/app:round_ledger_test -> //src/unbound/physics:sim`).
- Includers of `src/unbound/app/session_view.hpp` (exactly these):
  - `app/`: `main.cpp`, `replay_thread.hpp`, `session.cpp`, `session_feed.hpp`, `session_view.cpp`, `session_test.cc`, `session_feed_test.cc`, `highlight_smoke_test.cc`, `killcam_smoke_test.cc`, `live_spooling_smoke_test.cc`, `replay_thread_smoke_test.cc`, `ski_board_smoke_test.cc`, `ski_lock_smoke_test.cc`, `ski_lock_steer_smoke_test.cc`, `ski_lock_intent_smoke_test.cc`;
  - `tools/scene_viewer/scene_viewer.cpp`.
- Includers of `src/unbound/app/round_ledger.hpp`: `app/round_ledger.cpp`, `app/round_ledger_test.cc`, `app/session_view.hpp`, `tools/scene_viewer/scene_viewer.cpp`.
- The four ski smoke tests use `SessionView` (defined in `shell/session_datums.hpp`) and not `SessionViewBuilder` (`grep -c SessionViewBuilder` = 0 in each). Their BUILD targets (`app/BUILD.bazel` l.1466, 1501, 1526, 1552) depend on `:session`.
- Includers of `src/unbound/app/session.hpp` that use none of its declarations (checked by grepping each file for every name `session.hpp` declares):
  - `app/model_shot.cpp` (l.16);
  - `tools/scene_viewer/scene_runner.cpp` (l.13), which uses `spawnHoldFromDelay` (`shell/spawn_hold.hpp`);
  - `tests/stress/stress_harness.cpp` (l.17), which uses `spawnHoldFromDelay`;
  - `tools/scene_viewer/scene_viewer.cpp`, which uses `SessionView` and `SessionViewBuilder` only.
  - The real users are `main.cpp` (`run*Thread`, `ServeSettings`), `server_main.cpp` (`runDedicatedServer`), `session.cpp` and `session_test.cc`.
- Direct BUILD deps on `//src/unbound/app:session` outside `app/`: `tools/scene_viewer/BUILD.bazel` l.129 (`scene_runner`, with the comment at l.115-117 "resolveLoadout/buildSceneSetup pull in app:session") and l.277 (`scene_viewer`, which also lists `app:round_ledger` at l.275); `tests/stress/BUILD.bazel` l.89 (`stress_test`, whose `stress_test.cc` includes no session header) and l.112 (`stress_harness`). In `app/`, `model_shot` (l.1239) depends on `:session`.
- No other `app` target used by the tools reaches `app:session`. Probe: `set(app:ballistic_tilt app:config_menu app:loadout_screen app:offscreen_renderer app:preview_overlays app:screenshot_writer app:shell_panels app:knowledge_worker app:overlays_worker app:world_overlays app:live_profile app:step_timing_scopes //tests/stress:stress_client //tests/stress:traffic_tally testing:net_test_util) intersect rdeps(//..., app:session)` is empty.
- Comments naming the moved paths:
  - `shell/session_datums.hpp` l.35-37 ("the threads that fill and read them (app/session.hpp, app/session_view.hpp)");
  - `render/ended_round.hpp` l.18 ("Filled by `app/round_ledger.hpp`'s `RoundLedger`");
  - `app/session.hpp` l.117-118 ("`SessionViewBuilder::setWorld`'s own doc, app/session_view.hpp");
  - `app/BUILD.bazel` l.92.
- Neither `session_view.*` nor `round_ledger.*` carries an `ISSUE` link.
- Dependency rules:
  - `scripts/dependency_rules.txt` has `app -> *` (l.11) and per-edge lines for `shell` (l.458-485) and `tools/scene_viewer` (l.495-521; `tools/scene_viewer -> app` and `-> shell` exist).
  - `scripts/depgraph.py` queries `//src`, `//unbound`, `//tools`, `//third_party`, so `//tests/stress` edges are not rule-checked. `pkgOf` collapses `//src/unbound/session:*` to `session`, which no `//unbound` package shares.
  - `session_types.hpp` and `view_state.hpp` are in `render:api`; `snapshot_buffer.hpp` is `//src/unbound/sync:sync`.
- `scripts/check_structural_deps.sh`:
  - assertions 1-19 exist;
  - assertion 14 (l.195-212) keeps `shell` off `app|physics|server|client|net|sync|platform` and off `replay` beyond `:status`/`:format`;
  - assertion 15's sim-side set does not include `session`, so `session -> //unbound/profile` is allowed.

## Design

### Package and edges

- `src/unbound/session/BUILD.bazel`, with this comment heading the file: "The session threads' code: what the per-role simulation threads build, run and publish. SDL- and ImGui-free and below app (scripts/check_structural_deps.sh assertion 20)." Targets:
  - `cc_library(name = "round_ledger", srcs = ["round_ledger.cpp"], hdrs = ["round_ledger.hpp"], visibility = ["//visibility:public"], deps = <today's :round_ledger deps>)`;
  - `cc_test(name = "round_ledger_test", ...)`, today's deps with `:round_ledger` local;
  - `cc_library(name = "session_view", srcs = ["session_view.cpp"], hdrs = ["session_view.hpp"], visibility = ["//visibility:public"], deps = [...])`. Deps are exactly the targets its two files include:
    - `:round_ledger`;
    - `//src/unbound/net:messages`, `//src/unbound/render:api`, `//src/unbound/replay:status`;
    - `//src/unbound/shell:connect_progress`, `//src/unbound/shell:session_datums`;
    - `//src/unbound/sync`, `//src/unbound/ui:bodiless_kind`, `//src/unbound/ui:tutorial_view`;
    - `//unbound/common:playback_speed`, `//unbound/common:units`, `//unbound/common:vec3`;
    - `//unbound/kinematics:constraint`, `//unbound/kinematics:tuning`;
    - `//unbound/profile:data`;
    - `//unbound/state:agent_identity`, `//unbound/state:agent_presentation`, `//unbound/state:debug`, `//unbound/state:world`;
    - plus any target `unused_deps.py` or the compiler shows is included and missing.
- The moved files change only their own `#include "src/unbound/app/..."` lines to `src/unbound/session/...`. No other line changes.
- `app/BUILD.bazel`:
  - `:session` loses `session_view.cpp`/`session_view.hpp` and gains `//src/unbound/session:session_view`;
  - drop it from `deps` if unused, otherwise replace `:round_ledger` with `//src/unbound/session:round_ledger`;
  - `:round_ledger` and `:round_ledger_test` are deleted;
  - every app target whose files include `session/session_view.hpp` directly lists `//src/unbound/session:session_view`. These are `main`, `replay_thread`, `session_test`, `session_feed_test` and the highlight, killcam, live_spooling and replay_thread smoke tests (MAP: "Every user declares the header's target directly").
- New lines in `scripts/dependency_rules.txt`, after the `shell` block, under the comment "# //src/unbound/session: the session threads' code, below app; never reaches app, SDL or ImGui (scripts/check_structural_deps.sh assertion 20).":
  - `session -> kinematics`
  - `session -> net`
  - `session -> profile`
  - `session -> render:api`
  - `session -> render:ended_round`
  - `session -> replay`
  - `session -> shell`
  - `session -> state`
  - `session -> sync`
  - `session -> ui`
  - In the `tools/scene_viewer` block, `tools/scene_viewer -> session`.
  - Add no line for a pair `scripts/dependency-graph.sh --check` does not report.
- `scripts/check_structural_deps.sh`:
  - Assertion 14: add `session` to the forbidden alternation (`(app|physics|server|client|net|sync|platform|session)`), to its comment's list and to its failure text.
  - New assertion 20, after 19 and before the final `echo`. It has the same three-part shape as 14:
    - the package query succeeds and matches at least one `//src/unbound/session` target;
    - `bazel query 'deps(//src/unbound/session/...)'` succeeds;
    - no line of it matches `^(//third_party/sdl3|//third_party/imgui|@+[^/]*(sdl3|imgui)[^/]*//)|^//src/unbound/app[:/]`.
  - Comment: "# 20. //src/unbound/session holds the session threads' code, SDL- and ImGui-free and below app: no target under it, tests included, depends on SDL3 or ImGui (//third_party/sdl3, @sdl3_src, @sdl3_windows, @imgui) or on anything in //src/unbound/app. Fails (never passes vacuously) when the query errors or //src/unbound/session/... matches no target."
  - Failure text: "deps(//src/unbound/session/...) has no SDL3, ImGui or app label".
- `scripts/unused_deps_allow.txt` l.26: the label `//src/unbound/app:round_ledger_test` becomes `//src/unbound/session:round_ledger_test`, rest of the line unchanged.

### Include hygiene

- Ski smoke tests (`ski_board`, `ski_lock`, `ski_lock_steer`, `ski_lock_intent`): `#include "src/unbound/app/session_view.hpp"` becomes `#include "src/unbound/shell/session_datums.hpp"`. In BUILD, `":session"` becomes `"//src/unbound/shell:session_datums"`. Add only the direct includes and deps the compiler asks for, if the old include supplied them transitively.
- `model_shot.cpp`, `scene_runner.cpp`, `stress_harness.cpp`, `scene_viewer.cpp`: delete `#include "src/unbound/app/session.hpp"`. Add a direct include, and its BUILD dep, for each name the compiler then reports, e.g. `shell/spawn_hold.hpp` with `//src/unbound/shell:spawn_hold` for `spawnHoldFromDelay`. `scene_viewer.cpp` includes `src/unbound/session/session_view.hpp` and `src/unbound/session/round_ledger.hpp`.
- BUILD:
  - `model_shot` drops `":session"`.
  - `scene_runner` drops `//src/unbound/app:session`; its comment (l.115-119) loses the sentence about `app:session` and keeps "Testonly ... never linked into a shipped binary." with the rest unchanged.
  - `scene_viewer` replaces `//src/unbound/app:session` and `//src/unbound/app:round_ledger` with `//src/unbound/session:session_view` and `//src/unbound/session:round_ledger`.
  - `tests/stress:stress_test` and `:stress_harness` drop `//src/unbound/app:session`.

### Comments

- `app/BUILD.bazel`, comment over `:session` (replaces l.90-100): "# The session layer's thread mains (local / host / joining client, the dedicated server) and session_feed (the view helpers the thread mains and the replay thread share). SDL-free, so a session can be driven headlessly. SessionViewBuilder is //src/unbound/session:session_view."
- `app/session.hpp` l.117-118: "app/session_view.hpp" becomes "session/session_view.hpp".
- `shell/session_datums.hpp` l.35-37: the sentence ends "Pure data; the session threads that fill them and the render thread that reads them are not needed to name them." (no paths).
- `render/ended_round.hpp` l.18: "Filled by `app/round_ledger.hpp`'s `RoundLedger`" becomes "Filled by `session/round_ledger.hpp`'s `RoundLedger`".
- No comment may say where a file came from (`scripts/check_docs_refs.py`, CLAUDE.md "never its history").

### Public API sketch

No declaration changes. The two headers keep their text; only their path and include lines change:

```cpp
// src/unbound/session/session_view.hpp  (was app/session_view.hpp; content unchanged except includes)
class SessionViewBuilder;  // every member and Doxygen as today
// src/unbound/session/round_ledger.hpp  (was app/round_ledger.hpp; content unchanged except includes)
class RoundLedger;         // every member and Doxygen as today
```

### Blast radius

| Changed header | Target | rdeps today | Note |
|---|---|---|---|
| `app/session_view.hpp` -> `session/session_view.hpp` | `app:session` -> `session:session_view` | 34 (`app:session`) | moved, content unchanged |
| `app/round_ledger.hpp` -> `session/round_ledger.hpp` | `app:round_ledger` -> `session:round_ledger` | 37 | moved, content unchanged |
| `app/session.hpp` | `app:session` | 34 | one comment path; after the plan about 12 |
| `shell/session_datums.hpp` | `shell:session_datums` | 79 | one comment sentence, last step of its own |
| `render/ended_round.hpp` | `render:ended_round` | 186 | one comment path, same last step |

- Size: 33 files.
  - 5 `git mv`, 1 new BUILD.
  - 20 one- to three-line include or dep rewrites: 16 in `app/`, 2 in `tools/scene_viewer`, `tests/stress/stress_harness.cpp`, `tests/stress/BUILD.bazel`.
  - BUILD files: `app/`, `tools/scene_viewer/`.
  - 3 scripts: rules, structural check, unused-deps allowlist.
  - 2 shared-header comments.
- Modules: `session` (new), `app`, `tools/scene_viewer`, `tests/stress`, `scripts`, plus comment-only lines in `shell` and `render`.
- This is over the dozen-file guide. Every file but the new BUILD and the assertion is a mechanical path rewrite, the same shape as the shell package's first phase.
- Splitting the hygiene into a plan of its own would add a review round for about 8 one-line edits.
- Expected coder turns: 40 to 60, most of them builds.
- The two shared-header comment edits (79 and 186 dependents) are the last step, alone, so earlier steps build only the session and app subtrees.

### Derived data

None. No kernel hash, snapshot or replay format version, map, layout or hold table changes. `k_kernel_identity_hash` is untouched (no `physics` file changes). STATUS's version block is unchanged.

### Docs (orchestrator, on landing)

- MAP.md: add a `### session` section after `shell`:
  - targets `session_view` (`SessionViewBuilder`) and `round_ledger` (`RoundLedger`);
  - "below app; never reaches app, SDL or ImGui: assertion 20".
- MAP.md: the dependency-direction block gains `shell <- session <- app, tools/scene_viewer`.
- MAP.md: the `app` "Session" bullet drops `session_view.hpp` and points to the session package; the `round_ledger.hpp` mention moves with it; the `tools/scene_viewer` line (l.245) is updated if it names the path.
- `docs/issues/nit-26-09-19-09-projectile-tracer-nits.md` names `round_ledger`: update its path if it gives one.

## Acceptance criteria

- `src/unbound/session/{session_view,round_ledger}.{hpp,cpp}` and `src/unbound/session/round_ledger_test.cc` exist; `src/unbound/app/session_view.*`, `src/unbound/app/round_ledger*` do not. `git diff -M main --stat` shows the five as renames.
- In the five moved files, `git diff -M main` shows only `#include` lines changed.
- `grep -rn 'app/session_view\|app/round_ledger\|app:round_ledger' src tools tests scripts` prints nothing.
- `grep -rln 'src/unbound/app/session.hpp' src tools tests` prints exactly `src/unbound/app/main.cpp`, `src/unbound/app/server_main.cpp`, `src/unbound/app/session.cpp`, `src/unbound/app/session_test.cc`.
- `bazel query 'rdeps(//..., //src/unbound/app:session)'` contains no label under `//tools/` or `//tests/`, and none of `//src/unbound/app:model_shot`, `:model_shot_test`, `:ski_board_smoke_test`, `:ski_lock_smoke_test`, `:ski_lock_steer_smoke_test`, `:ski_lock_intent_smoke_test`.
- `bazel query 'rdeps(//..., //src/unbound/session:session_view)'` contains none of the four `ski_*_smoke_test` targets.
- `scripts/check_structural_deps.sh` contains an assertion numbered 20 with the comment and failure text of the Design.
  - It passes on the branch.
  - It fails when a `//src/unbound/app` dep is added to `//src/unbound/session:round_ledger` (the reviewer can try this locally and revert).
- Assertion 14's alternation includes `session`.
- `scripts/dependency_rules.txt` has the ten `session -> ...` lines and `tools/scene_viewer -> session`, and no `session ->` line that `scripts/dependency-graph.sh --check` does not need.
- The `app/BUILD.bazel` comment over `:session` contains no "cycle" sentence and reads as in the Design; `tools/scene_viewer/BUILD.bazel`'s `scene_runner` comment no longer names `app:session`.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- No `*_test.cc` line changes in the coder's commits except `#include` lines.

## Test contract

No public declaration changes, so no new behaviour to test. The tester's part:

- Move the unit suites of `SessionViewBuilder` and `SessionView` out of `src/unbound/app/session_test.cc` into a new `src/unbound/session/session_view_test.cc`, as `cc_test(name = "session_view_test")` in `src/unbound/session/BUILD.bazel`:
  - suites `SessionViewBuilderTest`, `SessionViewBuilderSetWorldTest`, `SessionViewBuilderSetLocalPlayerTest`, `SessionViewBuilderSetKillCamTest`, `SessionViewBuilderSetLocalDeathTest`, `SessionViewBuilderPublishTest`, `SessionViewBuilderRoundsTest`, `SessionViewTest`;
  - test bodies and assertions unchanged;
  - helpers they share with other suites are copied, not moved, when other suites still need them.
  - The new test must not depend on `//src/unbound/app:*` (assertion 20 covers tests).
  - If a suite needs a thread main or anything else from `app:session` to run, it stays in `session_test.cc`; name it in the hand-off.
- `SessionViewSmokeTest` (it runs `runClientThread`) stays in `session_test.cc`.
- Do not add tests that check file locations, target names or dependency rules: the structural assertion and the gates do that.

## Playtest steps

None. No behaviour change; nothing a player can see differs.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. **Package and `round_ledger`.**
   - Create `src/unbound/session/BUILD.bazel` with the header comment and `round_ledger`/`round_ledger_test`.
   - `git mv` the three `round_ledger` files and rewrite their include lines.
   - Rewrite the `round_ledger.hpp` include in `app/session_view.hpp` and `tools/scene_viewer/scene_viewer.cpp`.
   - In `app/BUILD.bazel`, delete `:round_ledger`/`:round_ledger_test` and point `:session` at `//src/unbound/session:round_ledger`. In `tools/scene_viewer/BUILD.bazel`, replace `app:round_ledger`.
   - Rename the allowlist label.
   - Add the rules lines `session -> render:ended_round`, `-> kinematics`, `-> state` and `tools/scene_viewer -> session`.
   - Add assertion 20 and the `session` term of assertion 14.
   - Gates: `bazel build //...`, `scripts/dependency-graph.sh --check`.
2. **`session_view`.**
   - `git mv` `session_view.{hpp,cpp}`, add the `session_view` target, and remove both files from `app:session`, which gains the dep.
   - Rewrite the include line in `main.cpp`, `replay_thread.hpp`, `session.cpp`, `session_feed.hpp`, `session_test.cc`, `session_feed_test.cc`, the highlight, killcam, live_spooling and replay_thread smoke tests, and `scene_viewer.cpp`. Add `//src/unbound/session:session_view` to each of their targets.
   - Add the remaining `session -> ...` rules lines that `dependency-graph.sh --check` reports.
   - Fix the `app/session.hpp` l.117-118 path and the `app/BUILD.bazel` `:session` comment.
3. **Ski smoke tests.** Each of the four switches to `shell/session_datums.hpp` and `//src/unbound/shell:session_datums`.
4. **Include hygiene.** `model_shot.cpp`, `scene_runner.cpp`, `stress_harness.cpp`, `scene_viewer.cpp` drop `app/session.hpp` and gain their direct includes. Their targets and `stress_test` drop `app:session`. Rewrite the `scene_runner` comment.
5. **Shared-header comments** (alone; recompiles about 200 targets): `shell/session_datums.hpp` l.35-37 and `render/ended_round.hpp` l.18 as in the Design.

Parallel runs:
- Runs alongside the step-split series (only `physics/` files) and the 26-11-05-01 fix (only the `session.cpp` include line overlaps).
- `PLAN-ski-lock-steer-feel`'s tester may edit `ski_lock_steer_smoke_test.cc`. The second to merge re-applies the one include line.
- Plans 1 to 7 of this series start after this plan and the 26-11-05-01 fix have merged.

## Out of scope / follow-ups

- Plans 1 to 7 (table under "Series"), each planned after the previous one lands.
- After plan 7: the stress client (`tests/stress/stress_client.cpp`, 572 lines) re-implements the joining client's protocol handling (Welcome adoption, the loadout cache, snapshot intake, the input lead). That duplication is how the session and the stress client diverged in high issue 26-11-05-01. Once plan 7 has a joiner receive function, a follow-up plan makes the stress client use it.
- `session.hpp` carries about 230 lines of Doxygen for three function signatures with 20+ parameters each. Plans 4 to 6 give each role a parameter struct. Name that in plan 4, not here.
- Most of the narrative inside the thread mains is `//` inline comments, which GUIDELINES.md "Comments" forbids. The moves keep the text (pure-move rule). Plan 7, and any later state+step plan, turns the comments of the code it rewrites into Doxygen.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No declaration changes.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Line counts from `wc -l`, churn from `git log --since`, rdeps from `bazel query` at 338363f.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (The "no other app target reaches app:session" premise was probed by query.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps. (26-11-05-01 exists; no playtest IDs.)
- [x] No new dependency edge violates MAP.md; no include cycle. (`session -> shell` and `app -> session`; `shell` never reaches `session`, enforced by assertion 14.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (Over the file guide by mechanical rewrites; justified above.)
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code touched.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
