# PLAN-animation-split: `pose` becomes `animation`; state-free integer geometry moves into `modelling`

Status: ready
High pair: no
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "current pose becomes animation (if I understood you correctly, that is what it does, how does a move to b"
- "the weapon poses move into modelling, it should just be pure positions, right?"
- "what is NOT fine is that modelling gets deeper dependencies, the plan shall crutinize if there are parts that would better belong to the modelling and pull them out, but not the state-aware parts, and never any floating-point versions."
- "we shall do all plans, one after the other."
Concept sources: none. This is a structural refactor; no `csvs/` row is read or changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The package that turns simulation state into drawn motion is named for what it does (`animation`), and `//unbound/modelling` owns every geometric fact that is state-free and integer.
This is the first of a series (skeleton, body animations, death debris, suit meshes); the later plans add a joint tree to `modelling` and motion to `animation`, so the boundary has to be right and named before they start.
Nothing the player sees or the simulation computes changes.

## Scope

- In:
  - Rename the Bazel package and directory `src/unbound/pose` to `src/unbound/animation`, with every include, label, dependency rule, allowlist line and comment that names it.
  - Move `muzzleIndexForShot` from `src/unbound/physics/weapon_pose.hpp` to `unbound/modelling/weapon/weapon_geometry.hpp`.
  - Move `isDiscLikeProjectile` from `src/unbound/pose/weapon_parts.hpp` to `unbound/modelling/weapon/round_size.hpp`, dropping its dead duplicate clause.
- Out (non-goals and follow-ups):
  - No file inside the package is renamed (`body_pose.hpp`, `arm_pose.hpp`, ... keep their names). No target inside the package is renamed, including `:pose`.
  - `src/unbound/physics/weapon_pose.hpp` stays in physics and keeps its name. Everything in it except `muzzleIndexForShot` is floating-point or reads `PlayerState` (see "Scrutiny record").
  - No new dependency of `//unbound/modelling`. No floating-point declaration is added to it. No `PlayerState`-aware code moves into it.
  - No namespace change: there is no `pose` namespace today and no `animation` namespace is added.
  - No behaviour change of any kind: no new animation, no skeleton change, no value change.
  - `docs/MAP.md`, `docs/STATUS.md`, `docs/ISSUES.md`, `docs/graphs/` are the orchestrator's write-back, not the coder's.

## Current state

- `//src/unbound/pose` (MAP.md "pose"): presentation poses that renderers draw and the simulation never reads. 12 libraries (`arm_chain`, `arm_rig`, `handover`, `body_frame`, `body`, `weapon_progress`, `weapon_parts`, `human_arm`, `weapon`, `carrier_arm`, `pose`, `sub_tick`) and 16 test targets, all in `src/unbound/pose/BUILD.bazel`. Everything is in `namespace unbound` (helpers in `unbound::detail`).
- Users outside the package:
  - Includes of `src/unbound/pose/...`: `render/entity_effects.cpp`, `render/renderer.cpp`, `render/renderer3d_impl.cpp`, `render/renderer.hpp`, `render/melee_trail.cpp`, `render/weapon_presentation_snapshot_test.cc`, `render/entity_effects_test.cc`, `render/melee_trail_test.cc`, `app/preview_overlays.cpp`, `app/preview_overlays_test.cc`, `app/frame_scene.cpp`, `app/frame_scene_test.cc`.
  - Labels: `src/unbound/render/BUILD.bazel` (`//src/unbound/pose:<t>` and four uses of the shorthand `"//src/unbound/pose"`, which means `:pose`), `src/unbound/app/BUILD.bazel` (`:human_arm`, `:sub_tick`).
  - `scripts/dependency_rules.txt`: `app -> pose`, `pose -> modelling`, `pose -> common`, `pose -> core`, `pose -> game`, `pose -> physics`, `render:backend_2d -> pose`, `render:backend_3d -> pose`, `render:entity_effects -> pose`, `render:melee_trail -> pose`, plus comments.
  - `scripts/unused_deps_allow.txt`: nine lines naming `//src/unbound/pose:*` and `src/unbound/pose/*` paths.
  - About 40 comments and Doxygen lines outside the package name a header as `pose/<file>.hpp` (physics, render, app, `unbound/modelling`, `unbound/common`), and 9 inside it.
- `//unbound/modelling` (MAP.md "unbound/modelling"): integer-mm geometry and constexpr lookups, `inline namespace modelling` inside `unbound`. Depends on `//unbound/common` only; `scripts/check_structural_deps.sh` assertion 8 fails on any path from `//unbound/modelling/...` (tests included) to `//src/...` or `//unbound/game/...`.
- `src/unbound/physics/weapon_pose.hpp` (`physics:types`, header-only): the aim model and the firing points the simulation reads. `muzzleIndexForShot` (line 366) is its only declaration that is integer-only and needs nothing but `weaponMuzzles` (`modelling`) and `weapon::describe` (`common`). Used by `muzzlePoint` in the same header and by `physics/weapon_aim_test.cc`, `physics/weapon_pose_test.cc`; named in Doxygen in `physics/action_gate.hpp` and `physics/projectile.hpp`.
- `src/unbound/pose/weapon_parts.hpp`: `isDiscLikeProjectile` returns `kind == k_disc || kind == k_disc`. `weapon::ProjectileType` has no shuriken kind (the shuriken launchers fire `k_disc`), so the second clause is dead. Users: `render/renderer.cpp`, `render/renderer3d_impl.cpp`; test in `pose/weapon_parts_test.cc`; named in `render/disc_pose.hpp` Doxygen. ISSUES.md "`isDiscLikeProjectile` compares `k_disc` twice" is closed by this plan.

### Scrutiny record (what was considered for `modelling` and why it stays)

The rule, from the developer: state-free, no floating point, no dependency beyond `//unbound/common`.

| Declaration | Where | Verdict |
|---|---|---|
| `muzzleIndexForShot` | `physics/weapon_pose.hpp` | Moves. Integer, reads `common` and `modelling` only. |
| `isDiscLikeProjectile` | `pose/weapon_parts.hpp` | Moves. Constexpr over a `common` enum; sits with `discDrawRadius`. |
| `firingMountForSlot` | `physics/weapon_pose.hpp` | Stays. Calls `carrierClass` from `//unbound/game:loadout`, which `modelling` may not reach. |
| `weaponFrameVec`, `aimBasis`, `headingBasis`, `firingPoint`, `muzzlePoint`, `weaponAim*`, `firingWeaponPose`, `heldWeaponPose`, `throwOrigin`, `grappleMuzzlePoint`, `meleeSwing*`, `eyePoint`, `effectiveAimTarget`, `roundDirection` | `physics/weapon_pose.hpp` | Stay. Floating point, and most read `PlayerState`. |
| `thrusterFires` | `pose/thruster_firing.hpp` | Stays. Takes `Vec3<double>`. |
| `k_melee_pivot_below_eye_mm`, `k_arm_hand_radius_scale`, `k_arm_root_joint_radius_scale`, `k_arm_elbow_joint_radius_scale`, `k_arm_body_clip_tolerance_mm` | `pose/weapon_parts.hpp` | Stay. Floating-point typed. Re-expressing them as integer facts belongs to the skeleton plan, which replaces the sizes they scale. |
| `k_pistol_magazine_out_mm`, `k_pistol_magazine_drop_mm`, `k_forearm_rest_gap_mm`, `k_large_draw_bow_mm`, the `k_arm_*_deg` keyframe angles | `pose/human_arm_pose.hpp`, `weapon_motion.hpp`, `arm_rig.hpp` | Stay. Floating point; they describe motion, not geometry. |
| `flagGripPoint`, `k_flag_grip_below_patch_mm` | `pose/flag_grip.hpp` | Stay. Floating point, reads `FlagPose` from physics. |

The coder moves the two rows marked "Moves" and nothing else.

## Design

### Part A: the rename

- `git mv src/unbound/pose src/unbound/animation` (history is kept; file names unchanged).
- Bazel package `//src/unbound/animation`. Every target keeps its name. The shorthand `"//src/unbound/pose"` in `render/BUILD.bazel` becomes the explicit `"//src/unbound/animation:pose"`.
- Include prefix `src/unbound/pose/` becomes `src/unbound/animation/` in every file listed under "Current state" and in the package's own files.
- `scripts/dependency_rules.txt`: every `pose` package token on either side of an edge becomes `animation`; the set of edges is unchanged (none added, none removed). Comments that name the path are updated. `render:disc_pose`, `render:hover_mine_pose` and `render:bolt_pose` are render targets, not this package, and are untouched.
- `scripts/unused_deps_allow.txt`: in the nine `//src/unbound/pose:*` lines, the label and the path in the trailing note change to `animation`; nothing else on those lines changes.
- `src/unbound/animation/BUILD.bazel` header comment, replacing the current one:
  "Animation: how drawn things move between the positions the simulation and `//unbound/modelling` define (poses, keyframes, blends, inverse kinematics). No simulation code reads it. Depends on physics:types, core, //unbound/common, //unbound/game and //unbound/modelling; render and app depend on it; physics must never."
- Comment sweep: every comment or Doxygen line that names a header as `pose/<file>` names it as `animation/<file>`. Names of landed plans (`PLAN-extract-5-pose-package`, ...) and words such as "pose", "posed", `BodyPartPose` are not paths and stay.
- Package name check: `scripts/dependency-graph.sh` exits 2 when a `//unbound/<name>` package collides with a `//src/unbound/<name>` package. `//unbound` has `common`, `game`, `modelling`; `animation` does not collide.

Dependency direction after Part A (unchanged edges, new name):

```
common <- modelling <- physics:types <- animation <- render:(backend_2d, backend_3d, entity_effects, melee_trail), app
core, game <- animation
```

### Part B: two declarations into `modelling`

- `muzzleIndexForShot` moves to `unbound/modelling/weapon/weapon_geometry.hpp`, directly after `weaponMuzzleAnchor`, in the same namespace as `weaponMuzzles`. It becomes `constexpr` (`weapon::describe` and `weaponMuzzles` are constexpr). It is deleted from `physics/weapon_pose.hpp`, which already includes `weapon_geometry.hpp`, so `muzzlePoint` and every physics caller compile unchanged. The Doxygen mentions in `physics/action_gate.hpp` and `physics/projectile.hpp` name the function only and stay.
- `isDiscLikeProjectile` moves to `unbound/modelling/weapon/round_size.hpp`, directly after `discDrawRadius`, body `return kind == weapon::ProjectileType::k_disc;`. It is deleted from `animation/weapon_parts.hpp`. `render/renderer.cpp` and `render/renderer3d_impl.cpp` include `unbound/modelling/weapon/round_size.hpp` for it; `render:backend_2d -> modelling` and `render:backend_3d -> modelling` are already allowed edges. The Doxygen in `render/disc_pose.hpp` loses the words that promise a second kind.
- After the moves the coder removes includes that a file no longer uses and the BUILD deps that only those includes needed, until `python3 scripts/unused_deps.py --check` passes without new allowlist lines.
- No new target, no new edge in `scripts/dependency_rules.txt`, no change to `//unbound/modelling/BUILD.bazel` library deps.

No threads, config keys, bindings, wire format or map format are touched. No constant is added or changed.

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_geometry.hpp

/// \brief Which of `weaponMuzzles(weapon)` a shot leaves from, given the author's spawn count
///   before the shot: `(spawned_before / p) % weaponMuzzles(weapon).size()` with
///   `p = max(1, weapon::describe(weapon).firing.pellets)`.
/// \pre `weapon` is a valid `weapon::WeaponType` (below `k_count`).
/// \detail Always below `weaponMuzzles(weapon).size()`; 0 for every single-muzzle weapon, whatever
///   `spawned_before`. Two consecutive shots of a two-muzzle weapon (the second's `spawned_before`
///   = the first's plus `p`) get different indices. Usable in a constant expression.
[[nodiscard]] constexpr std::size_t muzzleIndexForShot(weapon::WeaponType weapon,
                                                       std::uint64_t spawned_before);
```

```cpp
// unbound/modelling/weapon/round_size.hpp

/// \brief Whether a round of `kind` is drawn as a flat disc: true for `k_disc` only (the disc and
///   shuriken launchers both fire `k_disc`); every other kind, including `k_none` and `k_count`,
///   gives false.
[[nodiscard]] constexpr bool isDiscLikeProjectile(weapon::ProjectileType kind);
```

Every other public declaration keeps its signature and Doxygen; only its include path changes from `src/unbound/pose/<file>` to `src/unbound/animation/<file>`.

## Acceptance criteria

1. `src/unbound/pose/` does not exist; `src/unbound/animation/` holds the same 35 files under the same names, moved with `git mv`.
2. `grep -rn "unbound/pose" src unbound tools tests scripts maps` prints nothing.
3. `grep -rnE "(^|[^a-z_])pose/[a-z_]+\.(hpp|cpp|cc)" src unbound tools tests scripts` prints nothing.
4. `bazel query 'kind(rule, //src/unbound/pose/...)'` fails or is empty, and `bazel query 'kind(rule, //src/unbound/animation:all)'` lists the same target names the pose package had.
5. `scripts/dependency_rules.txt` has the same number of edge lines as before; the only difference in edge lines is `pose` replaced by `animation`.
6. `muzzleIndexForShot` is declared only in `unbound/modelling/weapon/weapon_geometry.hpp` and is `constexpr`; `isDiscLikeProjectile` only in `unbound/modelling/weapon/round_size.hpp`.
7. `git diff` of `unbound/modelling/BUILD.bazel` shows no change to any `cc_library` `deps`; no `double` or `float` appears in the lines added under `unbound/modelling/`.
8. `physics/weapon_pose.hpp` differs only by the removal of `muzzleIndexForShot` and comment path updates.
9. `bazel build //...` and `tools/run_tests.sh` pass, including `//src/unbound/physics:replay_test` with no fixture regenerated.
10. `scripts/dependency-graph.sh --check` passes (package rules, `check_structural_deps.sh` assertions 1 to 8, `unused_deps.py --check`) with no line added to `scripts/unused_deps_allow.txt`.
11. No function body changes except the two moved ones (`isDiscLikeProjectile` loses its duplicate clause; `muzzleIndexForShot` is verbatim plus `constexpr`).

## Test contract

Existing suites move with their package and are not rewritten; the coder lists the two suites it relocates (below) for the tester to audit against the headers.

- `muzzleIndexForShot` (suite in `unbound/modelling/weapon/weapon_geometry_test.cc`; the `MuzzleIndexForShotTest` cases leave `src/unbound/physics/weapon_aim_test.cc`):
  - Class "single-muzzle weapon" (every `WeaponType` whose `weaponMuzzles` has size 1): result 0 for `spawned_before` 0, 1 and a large value.
  - Class "multi-muzzle weapon" (every `WeaponType` whose `weaponMuzzles` has size 2): for `n` and `n + p` with `p = max(1, pellets)` the two results differ, and each is below the size.
  - Boundary: `spawned_before == 0` is in range for every weapon, including `k_none`.
  - Pellet grouping: for a weapon with `p > 1`, every `spawned_before` in `[k*p, (k+1)*p)` gives the same index.
  - One `static_assert` that the call is a constant expression.
  - Precondition violation (`weapon >= k_count`) is undefined and must not be tested.
- `isDiscLikeProjectile` (suite in `unbound/modelling/weapon/round_size_test.cc`; the case leaves `weapon_parts_test.cc`): true for `k_disc`, false for every other value below `k_count`, false for `k_count`.
- The relocated suites depend on `//unbound/common`, `//unbound/modelling` and gtest only. They must not use `//src/unbound/testing` (assertion 8 covers test targets).
- The tests that stay in physics and index `weaponMuzzles(w)[muzzleIndexForShot(w, n)]` (`weapon_aim_test.cc`, `weapon_pose_test.cc`) are unchanged and must still pass.
- Smoke scenario: no new one. The feature is "nothing changed", and the existing end-to-end checks are the proof: `//src/unbound/physics:replay_test`, `//src/unbound/physics:muzzle_alignment_smoke_test`, and the `stepWorld` smokes inside `//src/unbound/animation:human_arm_pose_test`, `:body_pose_test` and `:carrier_arm_pose_test` pass unmodified.
- Must not be tested: which weapons have two muzzles (read it from `weaponMuzzles`), pellet counts as literals, the package path, anything about comments.

## Playtest steps

One check, because nothing should differ:

1. `./play`, local game, medium suit, default loadout, third-person view (Z). Switch through all weapon slots, fire each, throw a grenade, fire a disc launcher.
   - Correct: weapons hand over, arms pose and the disc flies flat exactly as on `main` before the merge.
   - Wrong: any weapon, arm or disc drawn differently, or a disc drawn as a sphere.

No art-critic round: the plan changes nothing a screenshot shows.

## Sequencing

Each step ends with `bazel build //...` and `tools/run_tests.sh` green and is one commit.

1. Part A in one commit. The directory move, the include prefixes, the BUILD labels in `render` and `app`, `scripts/dependency_rules.txt` and `scripts/unused_deps_allow.txt` cannot be split: any subset leaves the tree unbuildable or the merge gate red. The comment sweep goes into the same commit.
2. `muzzleIndexForShot`: add to `weapon_geometry.hpp`, delete from `weapon_pose.hpp`, relocate its test cases.
3. `isDiscLikeProjectile`: add to `round_size.hpp`, delete from `animation/weapon_parts.hpp`, switch the two render includes, fix `render/disc_pose.hpp`'s Doxygen, relocate its test case.
4. Trim unused includes and deps; run `scripts/dependency-graph.sh --check`.

Steps 2 and 3 are independent of each other and both need step 1.

Parallelism: this plan cannot run beside any plan that edits `src/unbound/pose/`, `src/unbound/render/BUILD.bazel`, `src/unbound/app/BUILD.bazel` or the two `scripts/*.txt` files. None of the plans currently in `docs/plans/` does. Land it alone and before the next plan of the series starts.

Orchestrator write-back after the merge: MAP.md (the dependency diagram line for `modelling`, the "pose" section retitled "animation", the `modelling` paragraph gaining the two functions), STATUS.md, ISSUES.md (close "`isDiscLikeProjectile` compares `k_disc` twice"; update the path mentions in "Extraction-series comment sweep"), `scripts/dependency-graph.sh --out docs/graphs`.

## Out of scope / follow-ups

The series this plan opens, in the order the developer set (2026-09-30), each its own plan:

1. Skeleton: a joint tree in `modelling` with human proportions, three-group hands (thumb, index, one block of three fingers) and grippers on the robotic arms. Firing points may move; old replays may break ("old replays may break, we will add versioning info once the first release happend").
2. Body animations: looking straight up and down without clipping, jet lean, ski crouch.
3. Walking and ski-attached to surfaces.
4. Death debris: on death every limb detaches with the body's velocity plus the force of the latest explosion at that time, collides only with the static environment, fades within 5 s; knock-out and disconnect use the same effect without the extra force. No ragdoll.
5. Suit meshes for light and medium, then heavy.
6. Rendering improvements.

Noticed while reading, not done here:

- `firingMountForSlot` could join `modelling` only if the carrier-class rule moved from `//unbound/game:loadout` to `//unbound/common`. Not proposed; it is a game rule.
- The `:pose` target inside the package is a grab bag (`arm_pose`, `flag_grip`, `flag_pose`, `grapple_pose`, `thruster_firing`); splitting it per header is a candidate for the skeleton plan.
- The floating-point size constants in `animation/weapon_parts.hpp` describe geometry and should become integer facts in `modelling` when the skeleton plan replaces the arm sizes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no number is introduced).
- [x] No new dependency edge violates MAP.md; no include cycle (no edge is added).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time; no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
