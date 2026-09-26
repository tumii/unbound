# PLAN-extract-5-pose-package: arm, flag and grapple poses leave physics for //src/unbound/pose

Status: ready (developer approved the extraction series 2026-09-27)
High pair: no
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md ("no bleed from physics defines outwards")
Concept sources: docs/GUIDELINES.md "Architecture" ("separation of concerns and portability to other render/sound etc. engines"; "working horses are audio/render2d/render3d -> these may change at any time"); docs/reports/2026-09-25-refactor-series.md "Dependency audit" move (9); developer 2026-09-26: presentation goes to its own package.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The extraction series (context, same in every plan of it)

Developer decisions (2026-09-26): game rules go to a new `//unbound/game`, pure weapon definitions go to `//unbound/common/weapon`, and presentation goes to a **new package `//src/unbound/pose`** (it may depend on `physics:types`, `core` and `//unbound/common`; render and tools depend on it; nothing below render may). Plans run strictly serially, extract-0 … extract-6. **This plan starts after PLAN-extract-4-flag-deployable-rules-to-game has merged.**

### Move rules (binding)

1. **Move only.** No behaviour, name, signature or Doxygen change except include paths and a header's file comment.
2. **Names stay.** The moved headers keep their namespace (`unbound`); call sites change only their `#include`.
3. **No forwarding headers.** Every include of a moved header is rewritten in the same step. Acceptance greps are anchored on the full include path with its closing quote.
4. **BUILD.** Every target that includes a moved header gets a direct dep on its new target. A target left with no `src/unbound/physics/` include drops its physics deps, and the commit message lists them.
5. **Edges are explicit.** Every package edge the depgraph reports as new gets a line in `scripts/dependency_rules.txt`, named in the commit message. Never claim "no new edge".
6. **Checks after every step:** `bazel test //...`; `scripts/dependency-graph.sh --check` shows exactly the 11 known render violations; `scripts/check_structural_deps.sh` run directly.
7. **Kernel identity.** `//src/unbound/physics:kernel_identity_test` passes with its committed hash unchanged. With the unedited `net_session_test` and `client_actions_smoke_test`, this is the real-path smoke.
8. **Tests move with their header**, named `*_test.cc`; bodies change only in includes and deps.

## Goal

The arm's inverse kinematics, the held flag's lean and the grapple rope's drawn geometry are presentation: no simulation code reads them. They sit in `physics:types`, so every consumer of the world state compiles about 1,100 lines of drawing geometry. Moving them to their own package makes that visible and lets a future renderer reuse them without depending on `render`. This plan moves the headers that are presentation as a whole; extract-6 splits the two mixed headers (`weapon_pose`, `weapon_shape`).

## Scope

- In:
  1. New package `src/unbound/pose/` with `BUILD.bazel`:
     - `:arm_chain`, which moves the `physics:arm_chain` target with `arm_chain.{hpp,cpp}` and `arm_chain_test`;
     - `:pose`, a header-only `cc_library` with `arm_pose.hpp`, `flag_pose.hpp` and `grapple_pose.hpp`, deps `:arm_chain`, `//src/unbound/physics:types`, `//src/unbound/core`, `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/game:flag`, `//unbound/game:arm_item` (as the includes require);
     - tests `arm_pose_test`, `flag_pose_test`, `grapple_pose_test`.
  2. `k_flag_charge_pullback_mm`, `k_flag_held_lean_forward_weight`, `k_flag_held_lean_right_weight` and `k_flag_held_lean_up_weight` move from `physics/flag.hpp` into `pose/flag_pose.hpp` (their only reader), with their Doxygen.
  3. `physics:types` drops these headers and the `:arm_chain` dep.
- Out: `weapon_pose.hpp`, `weapon_shape.hpp` and `thruster_layout.hpp`. `weaponPose` reads `thrusterLayout` for the held weapon's shoulder height, which feeds `muzzlePoint`, so `thruster_layout` is suit body geometry and stays in physics. `weapon_pose`/`weapon_shape` are split in extract-6. Render's own pose helpers (`render/disc_pose`, `bolt_pose`, `hover_mine_pose`) are out of scope.

## Current state

- `physics/arm_chain.{hpp,cpp}`: its own target `//src/unbound/physics:arm_chain` (deps core only), included in physics only by `arm_pose.hpp` (and its tests).
- `physics/arm_pose.hpp` (790 lines): included in physics only by `flag_pose.hpp` and tests. Outside physics: `render/entity_effects.cpp`, `render/renderer.cpp`, `render/weapon_presentation_snapshot_test.cc`.
- `physics/flag_pose.hpp` (235 lines): no physics consumer but its test; render `renderer3d_impl.cpp`, `renderer.hpp`.
- `physics/grapple_pose.hpp` (86 lines): no physics consumer but its test; render `entity_effects.cpp`, `renderer.cpp`.
- The four flag-pose constants are read only by `flag_pose.hpp`.
- `arm_pose.hpp` includes physics `constants.hpp`, `state.hpp`, `thruster_layout.hpp`, `weapon.hpp`, `weapon_pose.hpp`, `weapon_shape.hpp`, `weapon_table` (common by now) and `arm_item` (game by now): pose → physics, pose → game, pose → common.

## Design

Directory `src/unbound/pose/` (namespace `unbound`, as the files are today). `pose` sits between physics and render in the graph.

Expected new edges (the depgraph wins): `pose -> core`, `pose -> physics`, `pose -> common`, `pose -> game`; `render:<target> -> pose` for each render target owning `entity_effects.cpp`, `renderer.cpp` (backend_2d), `renderer3d_impl.cpp` (backend_3d), `renderer.hpp`, and the render test target of `weapon_presentation_snapshot_test.cc`; `tools/scene_viewer -> pose` if it includes any of them. `docs/MAP.md`'s dependency picture gains the `pose` package (the orchestrator writes it; the commit message gives the text).

### Public API sketch

No API change.

## Acceptance criteria

1. Anchored greps empty: `'src/unbound/physics/arm_chain.hpp"'`, `arm_pose.hpp"`, `flag_pose.hpp"`, `grapple_pose.hpp"`; `grep -n 'k_flag_held_lean_forward_weight =' src/unbound/physics` is empty.
2. `physics:types` has no `arm_chain` dep and none of the three headers.
3. No target in `//src/unbound/physics`, `sync`, `net`, `server`, `client`, `world`, `core` or `//unbound/...` depends on `//src/unbound/pose` (the depgraph's check plus `bazel query 'rdeps(//src/unbound/... + //unbound/..., //src/unbound/pose/...)'` reviewed in the report).
4. `kernel_identity_test` passes with the unchanged hash; `bazel test //...` is green.
5. The commit message lists the new rules lines.

## Test contract

Moved tests keep their bodies (`bazel test //src/unbound/pose/...`). No new tests.

## Playtest steps

None. The art critic is not needed: no pixel changes, and the render snapshot test (`weapon_presentation_snapshot_test`) runs unchanged.

## Sequencing

1. One step: create the package, move `:arm_chain`, `arm_pose.hpp`, `flag_pose.hpp` (with the four constants) and `grapple_pose.hpp` with their tests, and rewrite the render includes. Moving `arm_chain` alone first would need a temporary `physics -> pose` edge, so do not split it.

It builds and passes alone. Serial after extract-4, before extract-6.

## Open questions

None for the coder.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
