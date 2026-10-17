# PLAN-unbound-self-contained: //unbound reaches nothing in //src (core into //unbound/common, structure data into //unbound/structure)

Status: ready
High pair: no
Backlog source: none (the developer, 2026-10-17, through the orchestrator: "plan the removal of the dependencies from //unbound/ into //src/unbound/ that the series introduced, so the series ends with the //unbound packages self-contained"). Closes docs/issues/low-26-10-17-02-kinematics-world-target-coarse.md.
Concept sources: none (architecture only).
Owner of the plan: planner + developer.

Plan 2 of the dependency cleanup series: runs right after PLAN-state-datums phase 4 has merged and before PLAN-shell-orchestrator and PLAN-rules-module (developer, 2026-10-17: the repo-wide include rename collides with any parallel plan; the two later plans are written against the paths this plan creates).

## Goal

`//unbound/state` and `//unbound/kinematics` are the datum and shared-geometry layers, but both still reach into the legacy `//src` tree: `state -> //src/unbound/core`, `kinematics -> //src/unbound/core` and `kinematics -> //src/unbound/world` (one function, `deployableSolid`, needs `StructurePrimitive`, so kinematics pulls the whole map library into its closure). This plan moves `core` into `//unbound/common` and the three pure structure-data headers into a new `//unbound/structure`, so that no `//unbound` package depends on anything in `//src`. One structural assertion then enforces that for the whole tree. Behaviour, formats and the kernel hash do not change.

## Scope

- In:
  - `src/unbound/core/{types,vec3,angle,interp}.hpp` and their three tests move to `unbound/common/`. `src/unbound/core/units.hpp` merges into `unbound/common/units.hpp`. `//src/unbound/core` is deleted.
  - `src/unbound/world/{structure_primitive,structure_style,layer_style}.hpp` move to a new package `//unbound/structure`, which depends on nothing.
  - `src/unbound/testing/quantity_matchers.hpp` moves to a new package `//unbound/test_support` (the kinematics tests use it; a `//unbound/testing` name would collide with `//src/unbound/testing` in `scripts/depgraph.py`'s collapsed package names).
  - Every include and BUILD dep is rewritten. `scripts/dependency_rules.txt` and `scripts/check_structural_deps.sh` are updated, and one new assertion is added for all of `//unbound`.
- Out:
  - Moving any other `//src` package into `//unbound` (world, physics, ...).
  - Namespace changes: the moved headers keep their namespaces exactly as they are.
  - Renaming types (`Vec3i`, `Slice`, ...), splitting `types.hpp`, and fixing the issues linked from the moved code (26-09-30-08, 26-10-01-08, 26-09-08-01, 26-07-20-01). Their links move with the code.
  - `docs/MAP.md`, `docs/STATUS.md` and `docs/GUIDELINES.md` (the orchestrator writes them at merge; GUIDELINES "Simulation invariants" names `core/units.hpp` twice, which becomes `unbound/common/units.hpp`).

## Current state

- `//src/unbound/core` (`src/unbound/core/BUILD.bazel`): one public `cc_library` `core` with `angle.hpp`, `interp.hpp`, `types.hpp`, `units.hpp` and `vec3.hpp`. Its deps are `//unbound/common:units` and `@mp-units`. Tests: `angle_test`, `interp_test`, `vec3_test`. The headers include each other: `interp -> units, vec3`, `vec3 -> types, units`. `core/units.hpp` re-exports `unbound/common/units.hpp` ("the rest of this header is still to be migrated") and adds `SecondF64`, `TickOrigin`/`k_tick_origin`, `TickPoint`, `ExactLength`, `Length`, `ExactSpeed`, `Acceleration`, `SquareMeterPerSecondSquaredF64`, `PerSecondF64`, `PerSecondSquaredF64` and the helpers `fromNanos`, `toNanos(TickPoint)`, `tickFromNanos`, `exactLengthFromMm`, `toMillimeters`, `milliMetersF64`, `toMillimetersF64`, `momentumFromRaw`, `toRawMomentum`, all in plain `namespace unbound`. `common/units.hpp` puts its contents in `namespace unbound { inline namespace common {`.
- About 560 `#include "src/unbound/core/..."` lines (263 of them `units.hpp`) and about 21 BUILD files with `//src/unbound/core` deps, after phase 4 also in `unbound/state/agent_presentation.hpp` and `unbound/kinematics/presentation_fold.hpp`.
- `src/unbound/world/structure_primitive.hpp` (`StructureKind`, `ArcEdge`, `StructurePrimitive`; it includes `structure_style.hpp`), `structure_style.hpp` (`StructureStyle`; it includes `layer_style.hpp`) and `layer_style.hpp` (`LayerRgba`, `LayerStyle`; no include). All three are pure data in plain `namespace unbound` and are headers of the `//src/unbound/world:world` target. 61 files include them: world 23, physics 16, render 9, preview 3, overview 1, kinematics 1, tests/render_sim 1, tools/scene_viewer 1. `structure_primitive.hpp` carries `\todo ISSUE 26-07-20-01`.
- `unbound/kinematics/BUILD.bazel` `:deployable` depends on `//src/unbound/world` for `deployableSolid` only (`# ISSUE 26-10-17-02` there). The kinematics tests use `//src/unbound/testing:quantity_matchers` (testonly; it depends on gtest and mp-units only; 12 BUILD files use it).
- Rules: `scripts/dependency_rules.txt` has the wildcard `* -> core` ("reserved for core"), `core -> common`, many explicit `X -> common` lines, and `kinematics -> world`. `scripts/depgraph.py` and `scripts/depgraph_test.py` mention `* -> core` in docstrings. `scripts/check_structural_deps.sh` assertion 9 allows `//src/unbound/core` for state; assertion 10 allows `//src/unbound/core/...` and `//src/unbound/world/...` for the kinematics libraries.

## Design

### Packages after this plan

- `//unbound/common` gains the targets `:types` (`types.hpp`), `:vec3` (`vec3.hpp`; deps `:types`, `:units`), `:angle` (`angle.hpp`, plus whatever it includes today), `:interp` (`interp.hpp`; deps `:units`, `:vec3`), and the tests `angle_test`, `interp_test`, `vec3_test`. `:units` keeps its name and gains core's contents.
  - `unbound/common/units.hpp`: core's aliases and helpers are appended below the existing `inline namespace common` block, in their own plain `namespace unbound { ... }` block, with their comments unchanged. The coder must not wrap them into `inline namespace common`. That is a mechanical guarantee: `angle.hpp` and `vec3.hpp` hold a `namespace detail`, and under the inline namespace it would become ambiguous with `//unbound/game`'s `unbound::detail`. The four moved headers therefore also keep plain `namespace unbound`. The comment "the rest of this header is still to be migrated" is deleted.
  - The package's `default_visibility` already covers `//src`, `//tests`, `//tools` and `//unbound`. The new targets need no extra visibility.
- `//unbound/structure` (new package). Targets: `:layer_style`, `:structure_style` (dep `:layer_style`), `:structure_primitive` (dep `:structure_style`). No deps outside the package. `default_visibility` is the same list as `//unbound/common`'s. The include paths become `unbound/structure/<name>.hpp`.
- `//unbound/test_support` (new package). One target `:quantity_matchers`: `testonly = True`, deps gtest and mp-units. `default_visibility` is the same list as `//unbound/common`'s.
- `//src/unbound/world:world` loses the three headers from `hdrs` and gains the deps `//unbound/structure:structure_primitive` (plus `:structure_style`/`:layer_style` where world's own sources include them directly).
- `//unbound/kinematics:deployable`: the dep `//src/unbound/world` becomes `//unbound/structure:structure_primitive`, and the `# ISSUE 26-10-17-02` comment is deleted.
- Every target that includes a moved header names the header's own target directly, never `//src/unbound/world` or an aggregate as a stand-in (MAP.md: "Every user declares the header's target directly"). The BUILD rewrite therefore follows each target's includes: a `//src/unbound/core` dep becomes exactly the `//unbound/common` targets for the core headers that target's sources and headers include. A target that includes no core header any more drops the dep (`unused_deps.py --check` catches the rest).

### Include rewrite

- `src/unbound/core/X.hpp` becomes `unbound/common/X.hpp` for X in types, vec3, angle, interp. `src/unbound/core/units.hpp` becomes `unbound/common/units.hpp`, and where a file then includes `unbound/common/units.hpp` twice, the duplicate is removed.
- `src/unbound/world/{structure_primitive,structure_style,layer_style}.hpp` becomes `unbound/structure/<same>.hpp`.
- `src/unbound/testing/quantity_matchers.hpp` becomes `unbound/test_support/quantity_matchers.hpp`.
- The coder runs the rewrite as a one-off script that is not checked in (`tools/refactor/` is deleted by PLAN-state-datums phase 4), and the commit message records the command. Include order is left to the pre-commit hook's clang-format. Worktrees under `.claude/` and `bazel-*` are excluded.
- Text outside code that names a moved path is updated in the same commit: `docs/issues/*` "Where:" lines, comments, and `scripts/depgraph.py`'s docstring example (`//src/unbound/core:core -> //unbound/common:units`, now an example of an in-package edge, so it is replaced by a current cross-package example). `scripts/depgraph_test.py`'s `//src/unbound/core:*` label strings are synthetic test fixtures for the collision check and stay. `docs/MAP.md`, `docs/STATUS.md` and the plans are not touched (orchestrator-owned).

### Rules and assertions

- `scripts/dependency_rules.txt`:
  - The wildcard `* -> core` becomes `* -> common` and its comment is updated ("common is the leaf of units, ticks, math and the game tables every package may read").
  - Every now-redundant explicit `X -> common` line and the `core -> common` line are deleted.
  - Added: `structure` as a leaf: `world -> structure`, `kinematics -> structure`, plus one line per other package whose libraries or binaries now depend on it directly (physics, the render targets at target granularity, preview, overview, tools/scene_viewer, as `scripts/dependency-graph.sh --check` reports). `scripts/depgraph.py` graphs only `cc_library`/`cc_binary` rules, so test-only users (the kinematics tests on `test_support`, `tests/render_sim` on `structure`) need no line.
  - `kinematics -> world` is deleted.
  - The header comment's "`* -> rhs` ... reserved for `core`" becomes "reserved for `common`".
- `scripts/depgraph.py` docstrings: `* -> core` becomes `* -> common`. The code does not change; it treats any `("*", rhs)` pair generically.
- `scripts/check_structural_deps.sh`:
  - Assertion 9: "`//unbound/state` depends on nothing in `//src`" (`deps(//unbound/state/...) intersect //src/...` empty).
  - Assertion 10: the allowed set for the kinematics libraries becomes `//unbound/{kinematics,state,modelling,common,game,structure}/...`, and the comment's "its tests may also use //src/unbound/testing" is deleted.
  - New assertion 12: `//unbound/structure` depends on nothing outside itself (`deps(//unbound/structure/...) intersect (//src/... + //unbound/...) except //unbound/structure/...` empty; fails when the package matches no target).
  - New assertion 13: no target under `//unbound` depends on anything in `//src` (`deps(//unbound/...) intersect //src/...` empty; fails when the query errors or `//unbound/...` matches no target). It covers tests too.
  - Assertions 6 and 7 stay as they are (they are now implied by 13, but they name their package's own contract).

### Numbers

None. No format, hash or tuning value changes.

### Public API sketch

No declaration changes. The moved headers keep every declaration, its namespace and its Doxygen; only the include paths and Bazel labels change:

| Old include | New include | New label |
|---|---|---|
| `src/unbound/core/types.hpp` | `unbound/common/types.hpp` | `//unbound/common:types` |
| `src/unbound/core/vec3.hpp` | `unbound/common/vec3.hpp` | `//unbound/common:vec3` |
| `src/unbound/core/angle.hpp` | `unbound/common/angle.hpp` | `//unbound/common:angle` |
| `src/unbound/core/interp.hpp` | `unbound/common/interp.hpp` | `//unbound/common:interp` |
| `src/unbound/core/units.hpp` | `unbound/common/units.hpp` | `//unbound/common:units` |
| `src/unbound/world/structure_primitive.hpp` | `unbound/structure/structure_primitive.hpp` | `//unbound/structure:structure_primitive` |
| `src/unbound/world/structure_style.hpp` | `unbound/structure/structure_style.hpp` | `//unbound/structure:structure_style` |
| `src/unbound/world/layer_style.hpp` | `unbound/structure/layer_style.hpp` | `//unbound/structure:layer_style` |
| `src/unbound/testing/quantity_matchers.hpp` | `unbound/test_support/quantity_matchers.hpp` | `//unbound/test_support:quantity_matchers` |

## Acceptance criteria

1. `src/unbound/core/` no longer exists. `bazel query //src/unbound/core/...` fails with "no targets found" or "no such package".
2. `structure_primitive.hpp`, `structure_style.hpp` and `layer_style.hpp` exist only under `unbound/structure/`, and `quantity_matchers.hpp` only under `unbound/test_support/`.
3. `grep -rn 'src/unbound/core\|world/structure_primitive\|world/structure_style\|world/layer_style\|testing/quantity_matchers' src unbound tools tests scripts` finds nothing except `scripts/depgraph_test.py`'s fixture label strings.
4. Every declaration of the moved headers is in the same namespace as before (a reviewer diffs each moved file against its origin: only include lines and the deleted "still to be migrated" comment differ; for `units.hpp` the appended block is byte-identical to core's apart from its includes).
5. `scripts/check_structural_deps.sh` holds assertions 9 and 10 as tightened, plus 12 and 13, and passes. Assertion 13 fails when a test target under `//unbound` is given a `//src` dep (the coder checks this once by hand and says so in the commit message).
6. `scripts/dependency_rules.txt` has `* -> common` and no `* -> core`, `core -> common` or `kinematics -> world`. `scripts/dependency-graph.sh --check` passes.
7. docs/issues/low-26-10-17-02-kinematics-world-target-coarse.md is deleted, together with its link in `unbound/kinematics/BUILD.bazel`.
8. The kernel identity hash, the snapshot format and the replay format are unchanged. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- No new behaviour, so no new unit tests. The moved `angle_test`, `interp_test` and `vec3_test` run unchanged from `//unbound/common`. The kinematics tests run unchanged against `//unbound/test_support:quantity_matchers`.
- The structural assertions are this plan's tests: 9, 10, 12 and 13 as specified under Design, each failing (not passing vacuously) when its package matches no target.
- Smoke: `tools/run_tests.sh` (all targets plus `//:smoke`) passes with the kernel identity hash test unchanged. That shows the move changed no compiled behaviour.
- Do not test include paths, target names or the rules file's line set.

## Playtest steps

None. Nothing a player can see changes.

## Sequencing

Each step is one commit that builds and passes `tools/run_tests.sh` on its own. Start only after PLAN-state-datums phase 4 has merged. Nothing runs in parallel (the include rewrite touches most packages).

1. **Structure data.** `git mv` the three headers to `unbound/structure/`. Add `unbound/structure/BUILD.bazel`. Drop the headers from `//src/unbound/world:world`'s `hdrs` and add the structure deps to world. Rewrite the 61 includes and give each including target its direct structure dep. `kinematics:deployable` drops the world dep. Update the rules (`world -> structure`, `kinematics -> structure`, the other users; delete `kinematics -> world`). Assertion 10 narrows and assertion 12 is added. Delete issue 26-10-17-02 and its link.
2. **Test support.** `git mv` `quantity_matchers.hpp` to `unbound/test_support/`. Add the package, rewrite the 12 BUILD deps and the includes (no rules lines: only tests use it). Delete the target from `src/unbound/testing/BUILD.bazel`.
3. **Core into common.** `git mv` the four headers and three tests to `unbound/common/` and append core's `units.hpp` contents to `unbound/common/units.hpp` as specified. Add the targets, delete `src/unbound/core/`, and rewrite every include and BUILD dep (per-target, by its includes). The rules change `* -> core` to `* -> common` and drop the redundant lines. Update the depgraph docstrings.
4. **Assertions.** Assertion 9 tightened, assertion 13 added. Run the hand check of criterion 5 and revert it.

If the coder is stopped between steps, the tree is green. Step 3 cannot be split: a transitional copy of the core headers would define the same types twice, which is an ODR violation. It is therefore one atomic commit, made reproducible by the script, so a failed attempt is reset and re-run, never patched piecemeal.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no declaration changes).
- [x] Every number has a source (none).
- [x] No new dependency edge violates MAP.md; no include cycle (`structure` and `test_support` are leaves; `common` keeps its leaf position with `* -> common`; edges into `//src` are removed, none are added).
- [x] Simulation invariants in GUIDELINES.md hold (pure moves; the kernel hash is unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
