# PLAN-ended-round-state: `EndedRound` moves from render to `//unbound/state`

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-02.md, line "rail shall have a minimap visualization matching its beam nature (staying for the same time, giving higher minimap visibility for snipe positions)". This is the first of three plans; see "Out of scope / follow-ups".
Concept sources: none (structure only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`EndedRound` (a projectile round that existed and is gone) is session-produced data that `render`, `shell`, `session` and soon `overview` read. Today it lives in `src/unbound/render/ended_round.hpp`, so a non-render reader such as the overview module cannot name it without a dependency on render.
This plan moves it, unchanged, into `//unbound/state`, the package of pure game-state data. It is a pure move with no behaviour change, kept apart because the header has 282 dependents.

## Scope

- In: `src/unbound/render/ended_round.hpp` becomes `unbound/state/ended_round.hpp` (target `//unbound/state:ended_round`), with identical content apart from the path. Every include, BUILD reference, dependency rule and code comment naming the old path follows.
- Out (non-goals):
  - No change to `EndedRound`'s fields, `k_trail_history_retention_ns`, their docs or their namespace (`unbound`).
  - No forwarding header at the old path.
- Out of scope / follow-ups (the next plans of this chain):
  1. `PLAN-beam-fire-origin`: `RoundLedger` records a beam round's true fire origin.
  2. `PLAN-minimap-rail-beam`: `OverviewFrame` carries rail beams and the minimap draws them.

## Current state

- `src/unbound/render/ended_round.hpp` defines `k_trail_history_retention_ns` and `struct EndedRound`, includes only `unbound/common/{units,vec3,weapon/weapon_type}.hpp`, and is target `//src/unbound/render:ended_round` (`render/BUILD.bazel:20`, deps `//unbound/common:units`, `:vec3`, `:weapon`).
- Includers (`grep -rln 'render/ended_round.hpp' src unbound tools`): `render/renderer_api.hpp`, `render/visuals.hpp`, `shell/frame_scene.hpp`, `shell/session_datums.hpp`, `session/client_session.cpp`, `session/round_ledger.hpp`.
- BUILD references to `//src/unbound/render:ended_round` / `:ended_round`:
  - `render/BUILD.bazel:99` (`:api`) and `:562` (`:visuals`)
  - `session/BUILD.bazel:16` (`:round_ledger`)
  - `shell/BUILD.bazel:104` (`:session_datums`) and `:958` (`:frame_scene`)
  - `session:client_session` (`session/BUILD.bazel:1322`) includes the header but gets it transitively.
- Text reference: `render/visuals.hpp:172` "k_trail_history_retention_ns (render/ended_round.hpp)".
- Rules (`scripts/dependency_rules.txt`): `render:api -> render:ended_round` (545), `render:visuals -> render:ended_round` (546), `shell -> render:ended_round` (623), `session -> render:ended_round` (651). The replacement edges `render:api -> state`, `render:visuals -> state` (542), `shell -> state` and `session -> state` already exist.
- `//unbound/state` reaches nothing in `//src` (`unbound/state/BUILD.bazel` header comment, `scripts/check_structural_deps.sh` assertion 9). The moved header reaches only `//unbound/common`, so that holds.

## Design

- `git mv src/unbound/render/ended_round.hpp unbound/state/ended_round.hpp`. The include guard style stays as is (`#pragma once`).
- `unbound/state/BUILD.bazel`: new `cc_library(name = "ended_round", hdrs = ["ended_round.hpp"], deps = ["//unbound/common:units", "//unbound/common:vec3", "//unbound/common:weapon"])`. The package default visibility applies.
- `render/BUILD.bazel`: delete the `ended_round` target. In `:api` and `:visuals`, replace `":ended_round"` with `"//unbound/state:ended_round"`.
- `session/BUILD.bazel`: in `:round_ledger`, replace the old label; add `"//unbound/state:ended_round"` to `:client_session`.
- `shell/BUILD.bazel`: replace the label in `:session_datums` and `:frame_scene`.
- The six includers include `"unbound/state/ended_round.hpp"`.
- `render/visuals.hpp:172` names `unbound/state/ended_round.hpp`.
- `scripts/dependency_rules.txt`: delete lines 545, 546, 623 and 651 (the four `-> render:ended_round` edges).

### Public API sketch

No change: `unbound::EndedRound` and `unbound::k_trail_history_retention_ns` keep their declarations and Doxygen verbatim; only the path is new.

### Blast radius

`//src/unbound/render:ended_round` has 282 dependents (`bazel query 'rdeps(//..., //src/unbound/render:ended_round)' | wc -l`). All of them rebuild once.
About 12 files, all mechanical, about 15 coder turns. Modules: state, render, shell, session and the rules file.

### Derived data

None. No snapshot, wire or kernel change. `docs/MAP.md` lines 218–219 list `ended_round.hpp` among render's leaves; the orchestrator moves that mention to the state section at merge.

## Acceptance criteria

- `src/unbound/render/ended_round.hpp` no longer exists; `unbound/state/ended_round.hpp` holds the identical declarations.
- `grep -rn 'render/ended_round\|render:ended_round' src unbound tools scripts` prints nothing.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

None new: a pure move. The existing suite is the check.

## Playtest steps

None.

## Sequencing

1. One commit: add the state target and the moved header, switch every include and BUILD label, delete the old target and the four rule lines. The step cannot be split and stay green: the old target and its users must change together.

This conflicts with any plan that edits the include block of `render/renderer_api.hpp`, `render/visuals.hpp`, `shell/frame_scene.hpp`, `shell/session_datums.hpp` or `session/round_ledger.hpp`. Run it before `PLAN-beam-fire-origin` and `PLAN-minimap-rail-beam`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No new API.)
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; no derived data.
- [x] No playtest; no issue IDs.
- [x] No new dependency edge violates MAP.md (state reaches only common).
- [x] Blast radius filled in; the plan is the shared-header step.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria cover the scope.
- [x] Open questions empty.
