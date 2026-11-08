# PLAN-anim-split-2-human-arm: human_arm_pose.hpp split into focused leaf headers with .cpp bodies

Status: ready (its blocker `PLAN-hand-carry-2b-put-away` merged as 2db5ea6; "Current state" re-read against `main` 2db5ea6)
Pair: normal. A behaviour-preserving move of about 2100 lines into 14 files of one package: no judgement on design, but enough volume that a dropped Doxygen line or a mis-sorted helper needs a careful coder and reviewer, so not `low`.
Backlog source: none. The developer asked for an architecture round on the animation headers before the `small-6` and `small-7` probes, so those plans and their coders work in small files.
Concept sources: none (presentation code; no sheet row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`src/unbound/animation/human_arm_pose.hpp` is header-only and 2112 lines long (at `0c3d211`; about 900 of them Doxygen). It sits in `//src/unbound/animation:human_arm`, which 131 targets depend on, several of them through other header-only headers (`weapon_motion.hpp`, `skeleton_pose.hpp`, `hand_pose.hpp`).

That costs twice on every edit:
- A plan that changes one blend (`PLAN-small-7-steady-hand-roll` changes how the left hand turns onto the launcher) has its coder load the whole file.
- The edit recompiles every dependent.

This plan splits the header by concern into a data leaf and five leaf headers, moves every non-constexpr body into `.cpp` files, and keeps `human_arm_pose.hpp` as the header that includes them all. No dependent changes.

## Scope

- In:
  - The data types move to `human_arm_types.hpp` (new target `:human_arm_types`).
  - Five leaf headers in `:human_arm`, each with a `.cpp`: `hand_target`, `steady_hold`, `sidearm_hand`, `reload_hand`, `melee_hand`.
  - The hold rules' bodies (`settledHoldTargets`, `solvedHoldArms`, `settledHoldArms`, `humanArmPoses`, the wrist laser) move to `human_arm_pose.cpp`.
  - `human_arm_pose.hpp` keeps the hold rules' declarations and includes every leaf.
- Out:
  - Any change of behaviour, pose, constant, name, namespace, signature or Doxygen text. The roll fix is `PLAN-small-7`.
  - Trimming `human_arm_pose.hpp`'s include list or pointing dependents at the leaf headers (edits dependents; follow-up).
  - Comments in other files that cite `human_arm_pose.hpp` for a name that moves: every name stays reachable through it, so the citations stay true. The comments are in `render/entity_effects.hpp`, `buckler_pose.hpp`, `forearm_mount.hpp`, `modelling/suit/forearm_mounts.hpp`, `tools/arm_layout/layout_search.hpp` and three test files.
  - `hand_pose.hpp`, `weapon_motion.hpp`, `skeleton_pose.hpp` and every other includer: unchanged.
  - `arm_pose.hpp` (`PLAN-anim-split-1-arm-pose`).

## Current state

Read for this plan at `0c3d211`, re-read at `main` 2db5ea6. Since `0c3d211`, `human_arm_pose.hpp` changed only in `PLAN-hand-carry-2b-put-away` (2db5ea6). That merge touched only `humanArmPoses`: its Doxygen (side-arm draw start grip, outgoing tube weapon, the side-arm put-away rule's carry case, the gating paragraph) and its body (`carryPutAwaySlot`, `handPutAwayProgress`, `handCarryPose`, all from the already-included `hand_carry.hpp`). It added no declaration and no include. The file is now 2141 lines (+29, all inside `humanArmPoses`' Doxygen and body), so every line number below up to `settledHoldArms` (1312) is unchanged, and those from `humanArmPoses` on are given at 2db5ea6. Still: 38 `#include` lines, exactly three `[[nodiscard]] constexpr` functions, no template, `static` or `thread_local`.

- `src/unbound/animation/BUILD.bazel:516-553` (unchanged by 2b; two lines higher than at `0c3d211` because `PLAN-anim-split-1-arm-pose` reworded the BUILD comments above it; `:human_arm` has 131 dependents at 2db5ea6): `cc_library(name = "human_arm", hdrs = ["human_arm_pose.hpp"], deps = [...])`, with no `srcs`. Its comment says the target "Must not include body_pose.hpp or weapon_motion.hpp (:body and :weapon depend on it)".
- `human_arm_pose.hpp`, top to bottom (base line numbers):
  - Data types:
    - `HandHold` (60), `HandGrip` (75), `DigitCurl` (79);
    - `constexpr digitCurl` (93);
    - `detail::fingerForwardReach` (123), `detail::handForwardReach` (141);
    - `HumanArmPose` (161), `HumanArmPoses` (173).
  - Constants:
    - `k_steady_reach_fraction` (179), `k_laser_reach_fraction` (182), `k_hold_reach_fraction` (188), `k_steady_release_band` (192), `k_steady_release_pitch_band` (197);
    - `constexpr steadyPitchWeight` (204), `steadyViewPitchDeg` (214);
    - `k_steady_wrist_clearance` (220), `constexpr steadyWeight` (226), `k_steady_end_tolerance_mm` (235).
  - `palmCenter` (239), `forearmBone` (252).
  - `namespace detail` (266-450):
    - `HandTarget` (270), `levelUp` (281), `wristToPalm` (289), `handFromWrist` (296), `blendedHand` (308), `slerpedHand` (329);
    - `readyArmPose` (347), `readyHand` (367), `innerReachForward` (381), `solvedArmPose` (405), `clampedToReach` (432), `readyElbowHint` (443).
  - Side arm:
    - `sidearmInHandBox` (466), `sidearmAttachPoint` (483), `sidearmPivot` (508), `SidearmSnapPose` (537), `sidearmSnapPose` (570);
    - `k_sidearm_reach_end` (621), `k_sidearm_swing_end` (625), `k_sidearm_open_end` (629), `k_sidearm_swing_back_end` (633);
    - `sidearmDrawHandShare` (639), `sidearmPutAwayHandShare` (649), `sidearmDrawOpenShare` (660), `sidearmPutAwayOpenShare` (672).
  - Reload:
    - `k_pistol_magazine_out_mm` (683), `k_pistol_magazine_drop_mm` (688), `k_reload_hand_in` (692), `k_reload_hand_out` (695), `k_pistol_magazine_seated_from` (699), `k_shotgun_break_open_at` (702), `k_shotgun_break_close_from` (705);
    - `detail::shotgunBreakShare` (713), `detail::shotgunBreakMaxRad` (721), `detail::pistolMagazineCenter` (734), `detail::shotgunBreechPoint` (759).
  - `leftSteadyPoint` (782).
  - Melee:
    - `detail::meleeHandDirection` (817), `meleeHandPoint` (851), `meleeGripInHandBox` (876);
    - `k_melee_stow_return_end` (892), `k_melee_stow_open_end` (894), `k_melee_stow_slide_end` (896);
    - `meleeStowGripShare` (901), `meleeStowOpenShare` (912).
  - `namespace detail` (922-1084):
    - `HoldTargets` (933), `defaultElbowHint` (948), `keyElbowHint` (957), `blendedHint` (964), `gripTarget` (978), `frontAttachTarget` (994);
    - `steadyWristDepth` (1008), `steadyTilt` (1023), `steadyBox` (1040), `steadySegmentDistance` (1067).
  - `steadyMargin` (1098).
  - Hold rules:
    - `detail::settledHoldTargets` (1125), `detail::solvedHoldArms` (1204);
    - three `settledHoldArms` overloads (1279, 1295, 1312), `humanArmPoses` (1726 at 2db5ea6);
    - `k_wrist_laser_half_extents` (2065), `wristLaserBox` (2101), `wristLaserPoint` (2134), all at 2db5ea6.
- Every function is `[[nodiscard]] inline` except the three `[[nodiscard]] constexpr` ones (`digitCurl`, `steadyPitchWeight`, `steadyWeight`). No template, no `static`, no `thread_local` (grep at `0c3d211`).
- Call direction between the groups (read from the bodies): only downward, so the split has no include cycle.
  - `steadyTilt` and `steadyBox` call `wristToPalm` and `handForwardReach`.
  - The side arm calls `palmCenter`, `armReadyEase` and `k_tube_in_end`.
  - The melee hand calls `levelUp` and `readyArmPose`.
  - No function before `HoldTargets` calls a hold rule.
- 39 files include `human_arm_pose.hpp`, and many use `detail::` names from it. For example, `app/human_arm_pose_test.cc` uses `detail::steadyBox`, `steadyTilt`, `steadyWristDepth`, `solvedArmPose`, `gripTarget`, `blendedHint`; `tools/arm_layout/hold_search.cpp` uses `detail::gripTarget` and `wristToPalm`; `held_arm_model.cpp` uses `detail::settledHoldTargets`.
  - All of them keep compiling because `human_arm_pose.hpp` includes every leaf.
- `.bazelrc:5-6`: `-O2 -ffp-contract=off` on every Linux build, no `-march`. A body compiled in another translation unit computes the same IEEE results, so the equalities the Doxygen promises bit for bit keep holding. Examples: `settledHoldArms` equals `humanArmPoses`; `forearmBone` equals `posedSkeleton`'s forearm.
- MAP.md (animation, "Arms") describes `human_arm_pose.hpp` as "`settledHoldArms`: grip at every pitch, steady and its eased release; both hands on the held-out speed lance". "Weapons" says "the snap itself is in `human_arm_pose.hpp`".

## Design

One package, `//src/unbound/animation`. One new target, `:human_arm_types`; the rest stays in `:human_arm`.

Where each name lands (header holds declaration, data and Doxygen; `.cpp` holds the body):

| file | names, in base order |
|---|---|
| `human_arm_types.hpp` (target `:human_arm_types`) | `HandHold`, `HandGrip`, `DigitCurl`, `HumanArmPose`, `HumanArmPoses`, `detail::HandTarget` |
| `hand_target.hpp` / `.cpp` | `digitCurl` (constexpr: stays defined in the header), `detail::fingerForwardReach`, `detail::handForwardReach`, `palmCenter`, `forearmBone`, `detail::levelUp`, `wristToPalm`, `handFromWrist`, `blendedHand`, `slerpedHand`, `readyArmPose`, `readyHand`, `innerReachForward`, `solvedArmPose`, `clampedToReach`, `readyElbowHint`, `defaultElbowHint`, `keyElbowHint`, `blendedHint`, `gripTarget`, `frontAttachTarget` |
| `steady_hold.hpp` / `.cpp` | `k_steady_reach_fraction`, `k_steady_release_band`, `k_steady_release_pitch_band`, `steadyPitchWeight` (constexpr, in the header), `steadyViewPitchDeg`, `k_steady_wrist_clearance`, `steadyWeight` (constexpr, in the header), `k_steady_end_tolerance_mm`, `leftSteadyPoint`, `detail::steadyWristDepth`, `detail::steadyTilt`, `detail::steadyBox`, `detail::steadySegmentDistance`, `steadyMargin` |
| `sidearm_hand.hpp` / `.cpp` | `sidearmInHandBox`, `sidearmAttachPoint`, `sidearmPivot`, `SidearmSnapPose`, `sidearmSnapPose`, the four `k_sidearm_*` constants, `sidearmDrawHandShare`, `sidearmPutAwayHandShare`, `sidearmDrawOpenShare`, `sidearmPutAwayOpenShare` |
| `reload_hand.hpp` / `.cpp` | the seven `k_pistol_magazine_*`, `k_reload_hand_*`, `k_shotgun_break_*` constants, `detail::shotgunBreakShare`, `detail::shotgunBreakMaxRad`, `detail::pistolMagazineCenter`, `detail::shotgunBreechPoint` |
| `melee_hand.hpp` / `.cpp` | `detail::meleeHandDirection`, `meleeHandPoint`, `meleeGripInHandBox`, the three `k_melee_stow_*` constants, `meleeStowGripShare`, `meleeStowOpenShare` |
| `human_arm_pose.hpp` / `.cpp` (new `.cpp`) | `k_laser_reach_fraction`, `k_hold_reach_fraction`, `detail::HoldTargets`, `detail::settledHoldTargets`, `detail::solvedHoldArms`, the three `settledHoldArms`, `humanArmPoses`, `k_wrist_laser_half_extents`, `wristLaserBox`, `wristLaserPoint` |

`k_laser_reach_fraction` and `k_hold_reach_fraction` stay with the hold rules: only `settledHoldTargets` and `humanArmPoses` read the first, and the second is a hold rule's bound that the searches and tests read.
`detail::HoldTargets` stays there too: it names `WeaponBoxPose` (kinematics) and is the hold rules' working data, not a neutral type.

Include graph (each arrow "includes"):
- `human_arm_types.hpp` includes `unbound/common` only.
- `hand_target.hpp` includes `human_arm_types.hpp`.
- `steady_hold.hpp`, `sidearm_hand.hpp`, `reload_hand.hpp` and `melee_hand.hpp` each include `hand_target.hpp`.
- `human_arm_pose.hpp` includes all six leaves, plus every include it has today.
- No leaf includes `human_arm_pose.hpp` or another leaf of its own level.
- Each `.cpp` includes its own header first.

Rules for the move, for every name in the table:
1. The declaration keeps its Doxygen verbatim (every `\brief`, `\pre`, `\detail`, `\todo ISSUE` line), its `[[nodiscard]]`, its namespace (`unbound` or `unbound::detail`) and its default arguments (for example `levelUp`'s `up = {0.0, 0.0, 1.0}`, `settledHoldArms`' and `humanArmPoses`' `motion = {}` / `presentation = {}`). The `inline` keyword is dropped from functions.
2. The body moves unchanged to the `.cpp`: same namespace, no default arguments, no `inline`, not `static` and not in an anonymous namespace (tests and tools call the `detail::` ones). Lambdas inside a body move with it.
3. `constexpr` functions (`digitCurl`, `steadyPitchWeight`, `steadyWeight`) stay defined in their header. `inline constexpr` variables, structs and enums stay in their header.
4. A leaf header includes what its declarations name. Its `.cpp` includes what its body uses.
5. Names keep their base order within each file.
6. A `// unbound::detail ...` or other plain `//` comment that sits between two moved names goes with the name below it.

File comments (plain `//`, house style):
- `human_arm_pose.hpp`: keep the existing comment (lines 43-49) and append:
  `// This header holds the hold rules (settledHoldArms, humanArmPoses, the wrist laser) and includes`
  `// the parts they are built from: human_arm_types.hpp (the data), hand_target.hpp (hand targets,`
  `// their blends and the two-bone arm solve), steady_hold.hpp (the left hand's steady),`
  `// sidearm_hand.hpp (the side arm's snap off the forearm), reload_hand.hpp (the pistol magazine`
  `// and shotgun breech) and melee_hand.hpp (the melee hand's arc and put-back).`
- `human_arm_types.hpp`: `// The human arm's plain data: what a hand holds and how it is closed, one posed arm and both, and`
  `// a hand target. No algorithm; the arms are posed in human_arm_pose.hpp.`
- `hand_target.hpp`: `// Where a hand goes and how an arm reaches it: digit curls, the palm, hand targets and their blends`
  `// (blendedHand, slerpedHand), the ready arm, the two-bone arm solve and its elbow hints, the grip`
  `// and front-attach targets on a gun. Presentation only; pure.`
- `steady_hold.hpp`: `// The left hand steadying a held gun: its reach, release bands and pitch weight, the steady box`
  `// and edge, the steady point and margin. Presentation only; pure.`
- `sidearm_hand.hpp`: `// The side arm in the right hand: its box in the closed hand, the snap off the forearm rest and`
  `// the draw and put-away shares. Presentation only; pure.`
- `reload_hand.hpp`: `// The left hand's reload props: the pistol magazine's path and the shotgun's breech break.`
  `// Presentation only; pure.`
- `melee_hand.hpp`: `// The left hand with the melee weapon: its arc point and direction, its grip box in the hand and`
  `// the put-back shares. Presentation only; pure.`

BUILD (`src/unbound/animation/BUILD.bazel`):
- New, directly above `:human_arm`:
  ```
  # The human arm's plain data (HandHold, HandGrip, DigitCurl, HumanArmPose(s), detail::HandTarget):
  # a leaf so neutral consumers can name it without the arm rules. //unbound/common only.
  cc_library(
      name = "human_arm_types",
      hdrs = ["human_arm_types.hpp"],
      visibility = ["//visibility:public"],
      deps = [
          "//unbound/common:units",
          "//unbound/common:vec3",
      ],
  )
  ```
- `:human_arm`:
  - `hdrs` gain the five leaf headers;
  - `srcs = ["hand_target.cpp", "human_arm_pose.cpp", "melee_hand.cpp", "reload_hand.cpp", "sidearm_hand.cpp", "steady_hold.cpp"]`;
  - `deps` gain `":human_arm_types"` and keep every current entry.
  - Its comment becomes:
    ```
    # The suit's two human arms holding what the current carrier holds: grips, the steadying hand, the
    # laser arm, the melee hand; two-bone IK over :arm_chain. human_arm_pose.hpp includes every other
    # header of the target. No file of the target may include body_pose.hpp or weapon_motion.hpp
    # (:body and :weapon depend on it).
    ```
  - If `python3 scripts/unused_deps.py --check` reports a dep of `:human_arm` as unused, report it; do not delete deps in this plan.

No new module edge (`animation -> common` exists; `:human_arm_types` is inside animation). No config, binding, wire, map or replay change. No new number.

### Public API sketch

No new or changed declaration. Every name in the table keeps its current signature (minus `inline`), namespace, default arguments and Doxygen; the tester reads them in the new headers. The only new public thing is the header layout above and the target `//src/unbound/animation:human_arm_types`.

### Blast radius

- `//src/unbound/animation:human_arm` (`human_arm_pose.hpp`): 131 dependents (`bazel query 'rdeps(//..., //src/unbound/animation:human_arm)' | wc -l` at `0c3d211`), of them 84 `cc_test` and 41 `cc_library`.
  - This plan recompiles them once.
  - Afterwards an edit to a leaf `.cpp` recompiles that one translation unit and relinks the 131.
  - An edit to a leaf header still recompiles them all, because the umbrella includes every leaf.
- `:human_arm_types` (new): the same dependents plus `:human_arm`.
- Size: 14 files in one package.
  - New: `human_arm_types.hpp`; `hand_target`, `steady_hold`, `sidearm_hand`, `reload_hand` and `melee_hand` as `.hpp` / `.cpp` pairs; `human_arm_pose.cpp`.
  - Changed: `human_arm_pose.hpp`, `BUILD.bazel`.
  - About 60-100 coder turns.
  - That is two over the dozen-file guide. The developer chose one plan for this header. All twelve extra files are new leaves, no dependent is edited, and each step below is one group, so a killed coder leaves a green tree.

### Derived data

None:
- the poses are bit-identical (same source expressions in another translation unit, `-ffp-contract=off`);
- the hold table (`unbound/modelling/suit/hold_table.hpp`), the tube and arm layouts and their search reports call the same functions with the same results;
- no kernel hash, snapshot version or baked map reads presentation code.

## Acceptance criteria

`BASE` below is `$(git merge-base main HEAD)`.

1. `git diff --name-status BASE HEAD` lists exactly:
   - `M src/unbound/animation/human_arm_pose.hpp`, `M src/unbound/animation/BUILD.bazel`;
   - `A` for each of the twelve new files named in Blast radius;
   - plus the tester's files, if any.
   - No `*_test.cc` and no file outside `src/unbound/animation/` is changed.
2. No header of the target defines a non-constexpr function: `grep -nE '^\[\[nodiscard\]\] inline|^inline [^c]' src/unbound/animation/{human_arm_types,hand_target,steady_hold,sidearm_hand,reload_hand,melee_hand,human_arm_pose}.hpp` prints nothing.
3. Exactly three constexpr functions remain, where the table puts them: `grep -c '^\[\[nodiscard\]\] constexpr'` prints 1 for `hand_target.hpp`, 2 for `steady_hold.hpp` and 0 for the other five headers.
4. The Doxygen is moved, not edited: `diff <(git show BASE:src/unbound/animation/human_arm_pose.hpp | grep '^ *///' | sort) <(cat src/unbound/animation/{human_arm_types,hand_target,steady_hold,sidearm_hand,reload_hand,melee_hand,human_arm_pose}.hpp | grep '^ *///' | sort)` prints nothing.
5. Each name in the Design table is declared exactly once, in the file the table names, in its base namespace.
6. The include graph holds:
   - no new header includes `human_arm_pose.hpp`;
   - `human_arm_types.hpp` includes no `src/unbound/` header;
   - `hand_target.hpp` includes `human_arm_types.hpp` and none of the other four leaves;
   - none of `steady_hold.hpp`, `sidearm_hand.hpp`, `reload_hand.hpp` and `melee_hand.hpp` includes another of the four.
   - Checked with `grep -n '#include "src/unbound/animation/' <header>`.
7. `human_arm_pose.hpp` includes all six new headers, and still includes every header it includes at `BASE`.
8. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new test. The contract is unchanged, and the 84 `cc_test` dependents of `:human_arm` are the regression net, unmodified. Among them:
- `app:human_arm_pose_test`, `app:hand_pose_test`, `app:motion_relations_test`, `app:hand_carry_test`;
- `animation:held_arm_model_test`, `animation:held_arm_report_test`, `animation:sidearm_snap_test`, `animation:reload_motion_test`, `animation:melee_mount_test`, `animation:tube_hold_test`, `animation:weapon_motion_test`;
- `render:entity_effects_test`.

The tester confirms `git diff BASE HEAD -- '*_test.cc'` is empty and reports "no test added: behaviour-preserving move".

Must not be tested: the file layout (which header declares what) and anything not already tested. Pointing existing tests at the leaf headers is part of the include-narrowing follow-up, not this plan.

## Playtest steps

None. Nothing a player sees changes.

## Sequencing

Groups move in dependency order, so each step's new header only names things already moved or outside the file.
After each step `bazel build //...` passes. `tools/run_tests.sh` runs after steps 2, 4 and 7. Commit after each step.

1. `human_arm_types.hpp` and `:human_arm_types`: move the six data types. `human_arm_pose.hpp` includes it; `:human_arm` depends on it. Commit `animation: human_arm_types.hpp, the human arm's plain data`.
2. `hand_target.hpp` / `.cpp`: move the group (header gets declarations and `digitCurl`, `.cpp` gets bodies). `human_arm_pose.hpp` includes `hand_target.hpp`; `:human_arm` gets `srcs = ["hand_target.cpp"]`. Commit `animation: hand_target.hpp, hand targets and the arm solve`.
3. `steady_hold.hpp` / `.cpp`. Commit `animation: steady_hold.hpp, the left hand's steady`.
4. `sidearm_hand.hpp` / `.cpp`. Commit `animation: sidearm_hand.hpp, the side arm's snap and shares`.
5. `reload_hand.hpp` / `.cpp`. Commit `animation: reload_hand.hpp, the magazine and breech props`.
6. `melee_hand.hpp` / `.cpp`. Commit `animation: melee_hand.hpp, the melee hand`.
7. `human_arm_pose.cpp`: the remaining bodies; the appended file comment; the `:human_arm` BUILD comment and full `srcs` list. Commit `animation: human_arm_pose bodies into human_arm_pose.cpp`.

Parallel:
- Not in parallel with any plan that edits `human_arm_pose.hpp`: `PLAN-hand-carry-2b-put-away` (runs first) and `PLAN-small-7-steady-hand-roll` (runs after, rewritten against `hand_target.hpp` and `steady_hold.hpp`).
- Disjoint from `PLAN-anim-split-1-arm-pose` (both edit `animation/BUILD.bazel`, in different blocks), `PLAN-shootout-5-round-gates` and `PLAN-shootout-6-waiting-view`.

For the orchestrator after the merge, MAP.md's animation section:
- "Arms": `human_arm_pose.hpp` (the hold rules: `settledHoldArms`, `humanArmPoses`, the wrist laser; includes the parts) plus the six leaves with one phrase each (from the file comments above), `:human_arm_types` as a data leaf.
- "Weapons": "the snap itself is in `sidearm_hand.hpp`".

## Out of scope / follow-ups

- Include narrowing: dependents that need only data or one leaf (`render/entity_effects.hpp`, `hand_pose.hpp`, `view_cover.hpp`, `tools/arm_layout/*`, tests) include the leaf and depend on `:human_arm_types` or a leaf target. Only then does an edit to one leaf header stop recompiling all 131 dependents. This needs the leaves as separate targets and edits dependents, so it is a plan of its own; `PLAN-small-7` does not need it.
- `weapon_motion.hpp` (877 lines, header-only, `:weapon`, 93 dependents) includes `human_arm_pose.hpp` and is the next header-only candidate. Not drafted.

## Open questions

None.

## Ready checklist (planner)

- [x] No new or changed declaration; the moved ones keep their Doxygen (criterion 4 checks it mechanically).
- [x] Every number has a source (no new number; dependents counted with `bazel query`).
- [x] Every "Current state" claim is cited from code read for this plan (`human_arm_pose.hpp`, `BUILD.bazel`, `.bazelrc`, the users' greps, `PLAN-hand-carry-2b-put-away`'s scope).
- [x] No geometric premise (behaviour-preserving move); derived data listed (none).
- [x] No playtest step; no issue IDs; no scene shots; no "with tests" in coder steps.
- [x] No new module edge; no include cycle (calls between groups run downward only).
- [x] Blast radius filled in; one package; the 14-file size is the developer's choice and stated.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
