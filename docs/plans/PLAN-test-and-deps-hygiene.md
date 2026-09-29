# PLAN-test-and-deps-hygiene: the collision performance test as a separate smoke stage, an unused-dependency check, and a current dependency diagram

Status: ready
High pair: no
Backlog source: docs/backlog/side-fixes.md:
> * take collision performance test out of the default unit tests, add it as smoke test category and run only separately once all unit tests ran green.
> * generate me the current dependency diagram after you checked that all bazel-edges are actually backed by headers that are actually used.

Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Scheduling (developer 2026-09-29, "side fixes around the main line"): run **first, before PLAN-dev-time-scale starts**. It edits BUILD files across the tree, and every other plan then starts from a clean edge set. If the main line has already started, it may run in parallel; then the BUILD conflicts are resolved at merge by keeping both sides' real deps.

## Goal

`bazel test //...` stays a fast, deterministic unit-test run: a timing test that failed once under parallel load (ISSUES "Arm-aim-aids leftovers" (h)) no longer makes it flaky. The dependency graph shows only edges that code actually uses, checked by a script, so MAP.md's diagram and the rules file describe reality.

## Scope

- In:
  1. `//src/unbound/physics:collision_performance_test` tagged `manual` and `smoke`; a root test suite `//:smoke` naming it; `tools/run_tests.sh` running `bazel test //...` and, only when that passes, `bazel test //:smoke`.
  2. `scripts/unused_deps.py` (+ unit test): for every first-party cc target, report each direct first-party dep none of whose headers the target's own sources include; `--check` exits 1 on any finding not in an allowlist.
  3. Remove every unused dep it finds (or allowlist it with a reason when removal breaks the build).
  4. Regenerate the package diagram as `docs/graphs/packages.dot` and `.svg`, and remove rules-file lines for package edges that no longer exist.
- Out: changing any code or include; new rules; the pre-commit hook; MAP.md, CLAUDE.md and ORCHESTRATION.md (the orchestrator updates them: the new test command, the smoke stage in the merge gate, the diagram).

## Current state

- `src/unbound/physics/BUILD.bazel` ~598: `collision_performance_test`, a plain `cc_test` whose own comment says it "can be skipped/run on its own"; it measures wall time (13.8 ms against a 10 ms bound once under load).
- `scripts/dependency-graph.sh` wraps `scripts/depgraph.py` (unit-tested by `scripts/depgraph_test.py`). Default mode writes `<out>/packages.dot` (+ `.svg` with `dot`); `--check` checks cycles, the rules file `scripts/dependency_rules.txt`, and runs `scripts/check_structural_deps.sh`. `docs/graphs/before.*` and `after.*` are from 2026-09-03.
- MAP.md: "the query keeps every direct edge among cc targets"; there is no check that a declared dep is used.

## Design

### Smoke stage

- `collision_performance_test`: `tags = ["manual", "smoke"]`. `manual` keeps it out of `//...`.
- Root `BUILD.bazel`: `test_suite(name = "smoke", tests = ["//src/unbound/physics:collision_performance_test"], tags = ["manual"])`. Naming the test explicitly makes it run despite `manual`.
- `tools/run_tests.sh` (bash, `set -euo pipefail`, repo root): `bazel test //... "$@"`, then `bazel test //:smoke "$@"`. The second runs only when the first passed. Exit status is the failing stage's.

### Unused-dependency check

`scripts/unused_deps.py`, same style as `depgraph.py`: a pure core plus a thin CLI.
- Query: every `cc_library`, `cc_binary`, `cc_test` under `//src/...`, `//unbound/...` and `//tools/...`, with `srcs`, `hdrs` and direct `deps` (one `bazel query --output=xml` or `streamed_jsonproto` call; the coder picks one and documents it).
- For each target `T` and each direct dep `D` that is first party (`//src/`, `//unbound/`, `//tools/`, `//third_party/`) and has at least one header (`hdrs` non-empty): `D` is **used** when some file in `T`'s `srcs` or `hdrs` has an `#include "<path>"` whose path equals one of `D`'s header paths (workspace-relative, as the tree spells includes). Deps without headers (`gtest_main`-like, data, embedded shaders) and external deps are never reported.
- Allowlist `scripts/unused_deps_allow.txt`: lines `//a:b -> //c:d  # reason`; `#` comments.
- CLI: default prints `T -> D` findings, one per line; `--check` exits 1 when any finding is not allowlisted, 0 otherwise.
- `scripts/dependency-graph.sh --check` also runs `unused_deps.py --check`, after the existing checks.
- Unit test `scripts/unused_deps_test.py`, wired like `depgraph_test.py`: the core on in-memory fixtures (a used dep, an unused dep, a dep used only by a header of `T`, a header-less dep, an external dep, an allowlisted finding, an include spelled with a different path that must not count).

### Clean-up and diagram

- Run the script; remove every reported dep from its BUILD file. If the build or a test then fails (the dep was needed for linking a symbol the target uses through another header), restore it and allowlist it with the reason.
- Regenerate `scripts/dependency-graph.sh --out docs/graphs` → `docs/graphs/packages.dot` / `.svg`. Remove every line of `scripts/dependency_rules.txt` whose package edge no longer occurs in the graph (tightening; never add). `before.*`/`after.*` stay as the 2026-09-03 record.
- In the final commit message, list the removed deps and the rules lines removed; the orchestrator copies the summary into MAP.md.

### Public API sketch

```python
def unused_deps(targets: dict[str, TargetInfo], headers_of: dict[str, list[str]],
                includes_of: dict[str, set[str]], allow: set[tuple[str, str]]
                ) -> list[tuple[str, str]]:
    r"""\brief Every (target, dep) pair where `dep` is a direct first-party dep of `target` with at
      least one header in `headers_of[dep]` and no file of `target` (`includes_of` keyed by file
      path, values the `#include "..."` paths of that file) includes any of them; allowlisted
      pairs omitted. Sorted by target, then dep. Pure.
    \pre every label in `targets[*].deps` that is first party has an entry in `headers_of`."""
```

## Acceptance criteria

1. `bazel test //...` does not run `collision_performance_test`; `bazel test //:smoke` runs it; `tools/run_tests.sh` runs both stages in order and stops after a failing first stage.
2. `unused_deps.py --check` exits 0 on the tree after the clean-up; `unused_deps_test.py` passes; `dependency-graph.sh --check` runs it and passes.
3. Every allowlist line carries a reason; no finding is silently dropped.
4. `docs/graphs/packages.dot` and `.svg` are regenerated from the cleaned tree; the rules file has no line for a missing edge; `--check` passes.
5. `bazel build //...` and `bazel test //...` are green after the removals.

## Test contract

`unused_deps` on fixtures: used dep → no finding; unused → finding; used only through the target's own header → no finding; header-less dep → none; external dep → none; allowlisted → none; an include of a same-named header in another directory → still a finding; ordering sorted. The CLI's `--check` exit codes on a fixture with and without findings (via the core, not bazel).

Smoke: `tools/run_tests.sh` in the tree.

Do not test: the query invocation against the real bazel server in the unit test.

## Playtest steps

None (tooling). The developer opens `docs/graphs/packages.svg`.

## Sequencing

1. Smoke stage (tag, suite, script). Green alone.
2. `unused_deps.py` + test + allowlist (empty) + the `--check` hook, landing with an allowlist that holds every current finding (so the check passes).
3. Clean-up: remove deps, shrinking the allowlist to the justified entries.
4. Diagram and rules-file tightening.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function has `\brief` and `\pre` where real.
- [x] Every number has a source.
- [x] No new dependency edge (edges only removed).
- [x] Simulation untouched.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
