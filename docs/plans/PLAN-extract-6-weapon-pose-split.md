# PLAN-extract-6-weapon-pose-split: physics keeps the muzzle geometry, the drawn weapon moves to //src/unbound/pose

Status: ready (developer approved the extraction series 2026-09-27)
High pair: no
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md ("no bleed from physics defines outwards")
Concept sources: docs/reports/2026-09-25-refactor-series.md "Dependency audit" move (9) ("splitting weapon_pose/weapon_shape at the muzzle/throw geometry the sim reads"); csvs/unbound - netcode.csv row "hit-dection | based on uncertainties; preliminary by client but ground-truth is the server's state" (the muzzle geometry is sim state, the drawn barrel is not).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The extraction series (context, same in every plan of it)

Developer decisions (2026-09-26): game rules go to `//unbound/game`, pure weapon definitions go to `//unbound/common/weapon`, and presentation goes to `//src/unbound/pose` (created by extract-5; it depends on `physics:types`, `core`, `common` and `game`; only render and tools depend on it). Plans run strictly serially; this is the last one. **It starts after PLAN-extract-5-pose-package has merged.**

### Move rules (binding)

1. **Move only.** No behaviour, name, signature or Doxygen change except include paths and a header's file comment. Splitting one header into two is allowed. Each declaration moves with its Doxygen.
2. **Names stay** (namespace `unbound`); call sites change only their `#include`.
3. **No forwarding headers.** Every include is rewritten in the same step. Acceptance greps are anchored on full declaration text or full include paths.
4. **BUILD.** Every target that includes a moved declaration's new header gets a direct dep on its new target. A target left with no `src/unbound/physics/` include drops its physics deps, and the commit message lists them.
5. **Edges are explicit.** Every package edge the depgraph reports as new gets a line in `scripts/dependency_rules.txt`, named in the commit message. Never claim "no new edge".
6. **Checks after every step:** `bazel test //...`; `scripts/dependency-graph.sh --check` shows exactly the 11 known render violations; `scripts/check_structural_deps.sh` run directly.
7. **Kernel identity.** `//src/unbound/physics:kernel_identity_test` passes with its committed hash unchanged. With the unedited `net_session_test` and `client_actions_smoke_test`, this is the real-path smoke. Also `render:weapon_presentation_snapshot_test` passes unedited except includes (the render-side smoke).
8. **Tests move with the declarations they cover**; a test file covering both halves is split into two `*_test.cc` files, with bodies unchanged.

## Goal

`physics/weapon_pose.hpp` (596 lines) and `physics/weapon_shape.hpp` (727 lines) hold two things. One is the geometry the simulation needs: where the eye is, where the weapon envelope is held, and where the muzzle, the throw origin and the grapple muzzle are. That decides where shots start, so it is sim state. The other is how a weapon is drawn: parts tables, barrel spin, switch blends, the melee blade and stowed poses. After this plan physics keeps only the first; the second joins the pose package.

## Scope

- In: split both headers by the **allocation rule**; create `pose/weapon_motion.hpp` (from `weapon_pose.hpp`) and `pose/weapon_parts.hpp` (from `weapon_shape.hpp`) in a new `//src/unbound/pose:weapon` target (or inside `:pose`, whichever keeps `arm_pose.hpp`'s deps direct); rewrite render and tools includes; split the tests.
- Out: any change to the geometry itself, `thruster_layout.hpp` (stays, sim-reachable), render's own pose helpers.

### Allocation rule (decides every declaration)

A declaration (function, type or constant) of either header **stays in physics** iff it is used, directly or through another staying declaration, by:
(a) a non-test source of `//src/unbound/physics:sim` or `:types` (other than these two headers' moving parts);
(b) any non-test source outside `render`, `pose` and `tools/scene_viewer` (server, client, net, sync, app, input, ...).
Every other declaration **moves**. When in doubt the compiler decides: move a declaration, and if a physics or non-render target stops building, it stays. The coder lists the final allocation in the commit message.

Expected result (from reading the headers on 2026-09-26; the rule wins):
- Stays in `physics/weapon_pose.hpp`: `WeaponBoxPose`, `k_weapon_pose_near_vertical_dot`, `AimBasis`/`aimBasis`, `HeadingBasis`/`headingBasis`, `aimDirFromYawPitch`, `aimDirFromViewAngles`, `meleeSwingLeft`/`meleeSwingDirection`/`meleeSwingNormal` (if the melee hit reads them), `eyePoint`, `suitOffsetScale`, `weaponPose`, `heldWeaponPose`, `muzzlePoint`, `throwOrigin`, `grappleMuzzlePoint`.
- Stays in `physics/weapon_shape.hpp`: `WeaponMount`, `weaponBoxHalfExtents`, `heldMount`, `idleMount`, `heldMountForSlot`, `idleMountForSlot`, the muzzle and throw-origin offsets (`k_hand_muzzle_*`, `k_shoulder_muzzle_*`, `k_throw_origin_*`), the mount gaps `weaponPose` reads (`k_side_mount_gap_mm`, `k_back_mount_*`), `k_melee_pivot_below_eye_mm` if the melee hit reads it, and `k_grapple_launcher_half_extents_mm` if `grappleMuzzlePoint` reads it.
- Moves to `pose/weapon_motion.hpp`: `WeaponPartPose`, `WeaponPartPoses`, `weaponPartPoses`, `chaingunSpinAngle`, `crossbowSpinAngle`, `idleWeaponPose`, `slotSwitchProgress`, `blendWeaponPose`, `meleeSwingProgress`, `meleeBladePose`, the per-slot pose array function (~line 558).
- Moves to `pose/weapon_parts.hpp`: `k_chaingun_barrel_draw_radius_mm`, `k_slot_switch_ticks`, `k_stow_gap_mm`, `k_stow_drop_mm`, `k_arm_grip_inset_mm`, `WeaponPartShape`, `WeaponPart`, `k_weapon_part_max`, every `k_*_parts` table, the file-local `k_pi`, `weaponParts`, `chaingunBarrelCount`.

## Current state

- Sim readers of `weapon_pose.hpp`: `world_step.cpp`, `flag_step.cpp`, `action_gate.cpp`, `projectile.cpp`, `physics_world.cpp` (`muzzlePoint`, `throwOrigin`, `grappleMuzzlePoint`, `aimDirFromViewAngles`, the melee directions). Sim readers of `weapon_shape.hpp`: `action_gate.cpp`, `physics_world.cpp`, and `weapon_pose.hpp` itself.
- Non-sim readers: render `entity_effects.cpp`, `renderer.cpp`, `renderer2d_impl.cpp`, `melee_trail.hpp`, `disc_pose.cpp` and tests; `server/game_server_test.cc` (`weapon_shape.hpp`); `pose/arm_pose.hpp` (after extract-5).
- `k_slot_switch_ticks` is read only by `weapon_pose.hpp` (`slotSwitchProgress`), `arm_pose.hpp` and tests.
- Tests: `physics:weapon_pose_test`, `physics:weapon_shape_test`; render `weapon_presentation_snapshot_test`.

## Design

`src/unbound/pose/BUILD.bazel` gains a `:weapon` library (headers `weapon_motion.hpp`, `weapon_parts.hpp`, deps `//src/unbound/physics:types`, `//src/unbound/core`, `//unbound/common:weapon`, `//unbound/common:suit`). `:pose` (`arm_pose.hpp`) depends on it if `arm_pose` uses moved names. The two physics headers keep their names and paths (their staying halves); nothing in physics includes a pose header.

Expected new edges (the depgraph wins): render targets owning `renderer2d_impl.cpp`, `melee_trail.hpp` and `disc_pose.cpp` `-> pose` if extract-5 did not add them; `server -> pose` must **not** appear. If `game_server_test.cc` needs a moved name, that test case moves to a render or pose test (report it).

### Public API sketch

No API change.

## Acceptance criteria

1. Every declaration listed under "Moves" (as finally allocated by the rule) is absent from `src/unbound/physics` (anchored grep on its declaration, e.g. `grep -rn 'WeaponPartPoses weaponPartPoses(' src/unbound/physics` is empty) and present in `src/unbound/pose`.
2. No target outside `render`, `pose` and `tools/scene_viewer` depends on `//src/unbound/pose/...` (`bazel query 'rdeps(//..., //src/unbound/pose/...)'` reviewed in the report).
3. `kernel_identity_test` passes with the unchanged hash; `render:weapon_presentation_snapshot_test` passes; `bazel test //...` is green.
4. The commit message lists the final allocation, the new rules lines and the targets that dropped physics.

## Test contract

Test cases follow their declarations (split files as needed, bodies unchanged). No new tests.

## Playtest steps

None. No art-critic batch is needed: no pixel changes, and the snapshot test guards the drawn poses.

## Sequencing

1. `weapon_pose.hpp` split first (`pose/weapon_motion.hpp`, which may still include the physics `weapon_shape.hpp` for the parts tables: pose → physics is allowed); render and pose includes; test split. After this step no physics code reads the parts tables.
2. `weapon_shape.hpp` split (`pose/weapon_parts.hpp`); `pose/weapon_motion.hpp` and render switch to it; test split. The reverse order would break physics, whose `weaponPartPoses` reads the parts tables until step 1.

Each step builds and passes alone. Last in the series.

## Open questions

None for the coder.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
