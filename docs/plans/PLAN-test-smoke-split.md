# PLAN-test-smoke-split: move load-dependent tests from the unit stage into `//:smoke`

Status: ready
Pair: low
Backlog source: none (issue `docs/issues/low-26-11-24-05-load-dependent-tests-to-smoke.md`, planning session 2026-11-24)
Concept sources: none (build and test tooling; no guidance row, deviation or under-playtest file applies)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The issue: "Under machine load (load average 30-60) these four tests hit TIMEOUT in the full `bazel test //...` unit stage and pass when rerun alone. Developer decision: flaky or load-dependent tests move out of the every-step unit stage into the smoke set (`//:smoke`), which runs once before a plan's or a series' merge."
Coders currently run the whole tree (`tools/run_tests.sh`) at every sequencing-step commit, and four or more tests time out there whenever two coders and a probe share the machine. Each timeout costs a rerun or a fix round that has nothing to do with the plan.
After this plan, `bazel test //...` (the per-step run) skips ten slow, load-dependent tests. `//:smoke`, the second stage of `tools/run_tests.sh`, runs them where few other tests compete with them for the CPU.

## Scope

- In: tag ten tests `manual` + `smoke` and list them in the root `//:smoke` suite; rewrite the comments that explain their old size and timeout choices; update `tools/run_tests.sh`'s header comment; delete issues 26-11-24-05 and 26-11-16-17 and their code links.
- In (developer, after the merge, see "Agent-file and doc edits"): split the per-step whole-tree run from the before-report run in the coder contract and the tester file. In (orchestrator, at the merge): the gate text in `docs/ORCHESTRATION.md` and the tests bullet in `docs/STATUS.md`.
- Out: changing any test's `size`, `timeout` or `shard_count`; making any test faster or cheaper (that is issue 26-09-19-08, which stays open); changing which tests the two current smoke members are; a checker that keeps the `smoke` tag and the suite list in sync (follow-up).

## Current state

- `BUILD.bazel` (root), lines 18-28: `test_suite(name = "smoke", tags = ["manual"], tests = ["//src/unbound/physics:collision_performance_test", "//src/unbound/visibility:knowledge_performance_test"])`, with the comment "The smoke stage: wall-time probes kept out of `bazel test //...` (tagged manual) and run by tools/run_tests.sh only after the unit tests pass."
- The two members carry `tags = ["manual", "smoke"]` (`src/unbound/physics/BUILD.bazel:1436`, `src/unbound/visibility/BUILD.bazel:58`). `bazel query 'attr(tags, smoke, tests(//...))'` returns exactly those two today, so the suite and the tag agree.
- `tools/run_tests.sh`: `bazel test //... "$@"` and then `bazel test //:smoke "$@"`, under `set -euo pipefail`; its header comment calls the first stage "the unit tests".
- The ten tests that move, with their current size and timeout attributes and the evidence for each (wall times are from `bazel-testlogs/**/test.xml` of the last full run in the main checkout, read 2026-11-24):

| Label | size / timeout now | Evidence |
|---|---|---|
| `//src/unbound/render:mount_mesh_test` | default (medium, 300 s) | issue 26-11-24-05: TIMEOUT under load; 94 s recorded |
| `//src/unbound/render:suit_mesh_test` | `timeout = "long"` (900 s) | issue 26-11-24-05; issue 26-11-16-17 (timed out at 300 s before `long`); 274 s |
| `//src/unbound/animation:weapon_clearance_test` | `size = "large"` (900 s) | issue 26-11-24-05; 344 s; BUILD comment: 313 s on a loaded machine |
| `//src/unbound/animation:joint_limits_rigor_test` | `size = "large"`, `shard_count = 16` | issue 26-11-24-05; shard 12 at 896 of 900 s |
| `//src/unbound/animation:joint_limit_build_test` | `size = "large"` | 805 of 900 s |
| `//tools/arm_layout:layout_search_test` | `size = "large"` | 457 of 900 s |
| `//src/unbound/render:pack_ridge_test` | default (medium, 300 s) | 280 of 300 s |
| `//maps/tools:ta_to_source_test` (`py_test`) | default (medium, 300 s) | 217 of 300 s |
| `//src/unbound/render:suit_mesh_quality_test` | `size = "medium"` (300 s) | 161 of 300 s |
| `//src/unbound/world:region_test` | default (medium, 300 s) | issue 26-11-16-17: timed out at 300 s in a full run; 81 s |

- The rule that picked these (developer decision, planning session): a test moves to smoke when it has timed out in a full run at its current size, or when its full-run wall time is over half its current timeout. By this rule `//src/unbound/app:joint_limits_scenarios_test` stays in the unit stage (248 of 900 s since it was sized large).
- Code links to the two issues being closed: `src/unbound/render/BUILD.bazel:2327` (`# ISSUE 26-11-24-05 ...` above `mount_mesh_test`) and `src/unbound/world/BUILD.bazel:411` (`# ISSUE 26-11-16-17 ...` above `region_test`). `grep -rn '26-11-24-05\|26-11-16-17'` outside `docs/` and `.claude/worktrees/` finds only these two.
- Comments that explain a size or timeout as a reaction to load: `src/unbound/render/BUILD.bazel:2396-2398` (above `suit_mesh_test`: "runs past the default limit when the machine is busy") and `src/unbound/animation/BUILD.bazel:1449-1452` (inside `weapon_clearance_test`). Both stay true: sizes do not change.
- Issue 26-09-19-08 (`docs/issues/low-26-09-19-08-slow-and-flaky-tests.md`, cost of the slow tests and the rigor shard check) stays open. Its links at `src/unbound/animation/BUILD.bazel:1447` and `:1960` stay.
- Tooling unaffected: `scripts/unused_deps.py` queries by pattern and includes `manual` targets (its docstring, line 46). `bazel build //...` skips `manual` targets, which is how the two current smoke tests are already handled. `bazel build //:smoke` builds the suite's tests because `--expand_test_suites` is a build option and defaults to true (`bazel help build`).

## Design

- Mechanism: the same as for the two current members. Each of the ten targets gets `tags = ["manual", "smoke"]`, placed where buildifier puts it (the pre-commit hook formats), and its label goes into `//:smoke`'s `tests`, sorted by label. `manual` keeps it out of every wildcard pattern (`//...`, `//pkg/...`); the suite runs it by label.
- Invariant this plan establishes (and the gate text states): the set of tests tagged `smoke` equals `tests(//:smoke)`.
- Root suite comment becomes: "The smoke stage: wall-time probes and load-dependent tests (a test that has timed out in a full run at its size, or whose full-run wall time exceeds half its timeout), kept out of `bazel test //...` by `manual` and tagged `smoke`; tools/run_tests.sh runs it only after the unit tests pass. Every test tagged `smoke` is listed here."
- `tools/run_tests.sh` header comment becomes: "Two-stage test run from the repo root: the unit tests (`bazel test //...`), then, only when they pass, the smoke stage (`bazel test //:smoke`: wall-time probes and load-dependent tests, tagged `manual` so `//...` skips them). Extra arguments go to both invocations. The exit status is the failing stage's: a failing first stage stops the script (set -e), so the smoke stage never runs after it." The commands do not change.
- `suit_mesh_test` comment (render BUILD 2396-2398): append "In the smoke stage for the same reason."; `weapon_clearance_test` comment: append "In the smoke stage for the same reason." No other comment changes.
- No headers, no C++ code, no new dependency edges, no wire, sim or config changes.

### Public API sketch

None. The contract is the build graph:

- `bazel query 'tests(//:smoke)'` returns the two current members plus the ten labels in the table above (12 labels).
- `bazel query 'attr(tags, smoke, tests(//...))'` returns the same 12 labels.
- `bazel query 'tests(//...) except attr(tags, manual, tests(//...))'` contains none of the ten.

### Blast radius

Only BUILD files and one shell comment change. The changed targets are tests, and each has 1 reverse dependency, itself (`bazel query 'rdeps(//..., //src/unbound/render:suit_mesh_test)' | wc -l` = 1). The root suite has none. Files: `BUILD.bazel`, `src/unbound/render/BUILD.bazel`, `src/unbound/animation/BUILD.bazel`, `src/unbound/world/BUILD.bazel`, `maps/tools/BUILD.bazel`, `tools/arm_layout/BUILD.bazel`, `tools/run_tests.sh`, plus two issue files deleted: 9 files, about 15 coder turns. Retagging does not rebuild anything; the test actions keep their cache keys.

### Derived data

None. No hold tables, layouts, maps, kernel hash or snapshot version are touched.

## Acceptance criteria

1. Each of the ten labels in the "Current state" table has `tags = ["manual", "smoke"]` in its BUILD file, and its `size`, `timeout` and `shard_count` attributes are unchanged from `HEAD` (`git diff` shows only added `tags` lines and comment lines in those rules).
2. `bazel query 'tests(//:smoke)'` and `bazel query 'attr(tags, smoke, tests(//...))'` both print the same 12 labels.
3. `bazel query 'tests(//...) except attr(tags, manual, tests(//...))'` prints none of the ten labels.
4. `bazel build //... //:smoke` succeeds, and `tools/run_tests.sh` exits 0, with the ten tests appearing in the second stage's summary.
5. `docs/issues/low-26-11-24-05-load-dependent-tests-to-smoke.md` and `docs/issues/low-26-11-16-17-slow-tests-time-out-uncached.md` are deleted, and `grep -rn '26-11-24-05\|26-11-16-17' --exclude-dir=docs --exclude-dir=.claude .` prints nothing. `python3 scripts/check_docs_refs.py --check` exits 0.
6. The root suite comment and `tools/run_tests.sh`'s header comment read as given in Design.
7. `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` exit 0.

## Test contract

No new tests. The tester's work for this plan:
- Run the three `bazel query` commands of the API sketch and record their output in the report. Do not write a test that pins the suite's member list: the list is expected to change as tests are sized and moved, and a test of it would pin a configuration, not a behaviour.
- Run `tools/run_tests.sh --config=quiet; echo "exit $?"`.
- Must not be tested: individual wall times, timeouts or sizes.

## Playtest steps

None (no player-visible change).

## Sequencing

1. Root `BUILD.bazel`: add the ten labels to `//:smoke`'s `tests` and replace the suite comment. Build check: `bazel build --config=quiet //:smoke`. All ten tests still also run in `//...` at this point; the step is green because a test may sit in both sets. Commit.
2. Add `tags = ["manual", "smoke"]` to the ten rules and append the two comment sentences (`suit_mesh_test`, `weapon_clearance_test`). Remove the `# ISSUE 26-11-24-05` line (render BUILD 2327) and the `# ISSUE 26-11-16-17` line (world BUILD 411), and `git rm` both issue files. Update `tools/run_tests.sh`'s header comment. Check: acceptance 2 and 3, `bazel build --config=quiet //... //:smoke`, `tools/run_tests.sh --config=quiet`, `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`. Commit.

The plan touches only BUILD files of the test targets and the root BUILD, so it can run in parallel with any plan that does not edit the same BUILD rules. Merging may meet textual conflicts in `src/unbound/render/BUILD.bazel` or `src/unbound/animation/BUILD.bazel` where another plan adds deps to the same test rules; resolve them by keeping both edits.

### Agent-file and doc edits (not the coder's; its path guard refuses `docs/` and `.claude/`)

Developer, after the merge (`.claude/skills/` cannot be written from an agent sandbox):
- `.claude/skills/coder-contract/SKILL.md`, "## Build", replace the line "Test one package while iterating (`bazel test --config=quiet //src/unbound/physics/...`); the whole tree runs only at a sequencing step you are about to commit and before you report." with:
  "Test one package while iterating (`bazel test --config=quiet //src/unbound/physics/...`); a package pattern skips the smoke tests (tagged `manual`), so run one you touched by its label. At a sequencing step you are about to commit, run `bazel build --config=quiet //... //:smoke` and `bazel test --config=quiet //...`; `tools/run_tests.sh --config=quiet` (unit stage, then `//:smoke`) runs once, before you report."
- `.claude/agents/tester.md`, the line beginning "- Run the package's tests while iterating and, before reporting, `tools/run_tests.sh`": insert after "Run the package's tests while iterating" the words "(a test tagged `smoke` is `manual`: run it by its label)".
- Unchanged: `coder_low.md` (it already runs `tools/run_tests.sh` only before the report), the reviewer contract, `reviewer_low.md` and `orchestrator.md` (the reviewer and the merge gate keep the full `tools/run_tests.sh`).

Orchestrator, at the merge:
- `docs/ORCHESTRATION.md`, after the paragraph in step 4 that ends "...reports what landed and what to playtest.", add: "Tests run in two stages. The unit stage is `bazel test //...`, run at every coder step. The smoke stage is `//:smoke`: wall-time probes, and every test that has timed out in a full run at its size or whose full-run wall time exceeds half its timeout. Those tests are tagged `manual` and `smoke`, and every test tagged `smoke` is listed in the suite. `tools/run_tests.sh` runs both stages and is run once before a plan's merge: by the coder and the tester before they report, by the reviewer, and as the merge gate on `main`."
- `docs/STATUS.md` line 18: "Tests: `tools/run_tests.sh` = `bazel test //...`, then `//:smoke` (wall-time probes and load-dependent tests, tagged `manual`) only if that passed; coders run `bazel test //...` at each step and the full script before they report."

## Out of scope / follow-ups

- A check (in `scripts/`, part of the merge gate) that the `smoke` tag set equals `tests(//:smoke)`, so a test tagged `smoke` but missing from the suite cannot fall out of both stages. Today acceptance 2 checks it once.
- Making the slow tests cheaper so they can return to the unit stage: issue 26-09-19-08 (b)-(d).
- Cutting the smoke stage's own wall time (dominated by `joint_limits_rigor_test` and `joint_limit_build_test`) belongs to the same issue.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No functions; the query contract is stated.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None apply.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
