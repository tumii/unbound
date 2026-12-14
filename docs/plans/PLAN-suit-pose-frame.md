# PLAN-suit-pose-frame: one torso, arm and weapon-box solve per drawn suit and frame

Status: ready
Pair: normal (a contained render change, but the 3D draw path has no test seam, ISSUE 26-10-12-01; bit-identity of the draws is checked by reading and by screenshots, which wants the normal reviewer)
Backlog source: `docs/plans/PLAN-RUNWAY-perf.md` piece P6b (client pose pipeline, audit plan D in `docs/reports/2026-12-10-performance-audit.md`; low-26-09-27-00 (b)).
Concept sources: none (presentation only; no concept row governs how poses are computed).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the RX 7700 XT at medium detail the CPU share of the frame is the binding budget (1.91 ms of 2.78 ms), and most of it is `render.agents`. Each drawn suit re-solves the same pure poses several times per frame:
- `torsoSkeletonPose` 25 times;
- `humanArmPoses` 7 times;
- the whole `weaponBoxPoses` twice.

Solving the torso, the human arms and the weapon boxes once per drawn suit, and handing them to the draw functions that re-solve them today, removes about 260 µs of `render.agents` per frame of the judging scene. The pixels stay identical.

## Scope

- In:
  - `render::SuitPoseFrame` and `render::suitPoseFrame`: torso, arms and weapon boxes of one drawn suit, solved once.
  - `addSuitBody`, `addWeaponBoxes` and `addCarrierArms` take the frame instead of re-solving.
  - `sidearmHarnessDraw` and `meleeRailDraw` gain overloads on a solved torso and arm.
  - `largeGripperPose` gains an overload on solved weapon boxes and torso.
  - The 3D renderer builds one frame per drawn remote suit, one for the ego's third-person body and one for the self's held items.
  - Every draw stays bit-identical.
- Out (follow-ups, see the end):
  - the re-solves inside `weaponBoxPoses` (`idleWeaponPose`, `meleeSlotBox`, `tubeSwitchPoses`), which need overloads in `animation/weapon_motion.hpp` (148 dependents);
  - the torso inside `thrusterPodPoses`, `largeArmPose` and `tubeCurves`;
  - the buckler projector's arm solve;
  - `resolveHandFollow`;
  - the tube arms' draw building;
  - the 2D renderer;
  - a pose level of detail (P5).

## Current state

- `src/unbound/render/entity_effects.cpp`:
  - `addSuitBody` solves `humanArmPoses` once through `solvedBody` (line ~2056: arms, then `posedSkeleton(state, aim, arms, motion)`, `bodyPartPosesOn`, `humanHandPoses`).
  - `addWeaponBoxes` (line ~1061) calls `weaponBoxPoses(state, aim, now, motion, presentation)`.
  - `addCarrierArms` (line ~1620) calls, in order:
    - `addSidearmHarness`: `sidearmHarnessDraw`, which runs `sidearmSnapPoseOf` and so re-solves the torso and arms;
    - `addMeleeRail`: `meleeRailDraw`, `torsoSkeletonPose` plus `humanArmPoses(...).left`;
    - `addTubeArms`;
    - `largeArmPose`, then `largeGripperPose(*arm, state, aim, now, motion, presentation)`, which calls `weaponBoxPoses` a second time when the large carrier slot is set (`src/unbound/animation/gripper_pose.hpp:347`).
- `src/unbound/animation/weapon_motion.hpp:640`, `sidearmSnapPoseOf`: when `sidearmHandShare(state, presentation, now)` is engaged, `sidearmSnapPose(suit, w, forearmBone(torsoSkeletonPose(state, aim.frame, motion), A.right, k_right), A.right, *share)` with `A = humanArmPoses(...)` and `w` the weapon in `*sidearmSlot(state)`.
- `src/unbound/animation/skeleton_pose.hpp:148`, `posedSkeleton(state, aim, arms, motion)`: already the "on solved arms" overload, documented bit-identical.
- Callers, all in `src/unbound/render/renderer3d_impl.cpp`:
  - `addSuitBody`: line ~1962 (remote agent loop) and ~2055 (ego, third person);
  - `addWeaponBoxes`: ~1999 (agent loop) and ~1645 (`drawSelfHeld`);
  - `addCarrierArms`: ~2021 (agent loop) and ~1676 (`drawSelfHeld`).

  No test calls these three. `sidearmHarnessDraw` and `meleeRailDraw` are tested in `entity_effects_test.cc`.
- Measured (probe `agent-pose-profile-3`, `probes/agent-pose-profile-3/`, BASE 8119465; scopes recorded inside the agent loop only; 16 drawn heavies, 300 frames, 7700 XT; sanity passed, call counts identical across runs):

  | Function | Calls per suit and frame | µs per call (scope-inflated) | µs per frame, `core16_moving_body` |
  |---|---|---|---|
  | `torsoSkeletonPose` | 25 | 0.72 | 287 |
  | `humanArmPoses` | 7 | 2.10 | 235 |
  | `weaponBoxPoses` | 2 | 8.70 | 278 |
  | `idleWeaponPose` | 4 | 2.02 | 129 |
  | `meleeSlotBox` | 2 | 3.14 | 100 |
  | `sidearmSnapPoseOf` | 1 | 3.77 | 60 |
  | `largeGripperPose` | 1 | 8.75 | 140 |
  | `addCarrierArms` | 1 | 42.3 | 677 |
  | `addTubeArms` | 1 | 22.4 | 359 |
  | `addWeaponBoxes` | 1 | 11.2 | 179 |
  | `addSuitBody` | 1 | 7.1 | 114 |

  Base `render.agents` is 1354 µs. Scopes nest, so the rows overlap.
- Issue low-26-09-27-00 (b) lists these re-solves; this plan removes part of them and narrows the item (Sequencing step 3).

## Design

Modules `render` (entity_effects, backend_3d) and `animation` (`gripper_pose.hpp` only). No new target, no new dependency edge: `render:entity_effects -> animation` is allowed (`scripts/dependency_rules.txt`). If `:entity_effects` lacks the `animation` target of `torsoSkeletonPose` (`:body_motion`), `humanArmPoses` (`:human_arm`) or `weaponBoxPoses` (`:weapon`), add it.

Savings by construction, from the per-call costs above:
- the second `weaponBoxPoses`: 8.70 µs × 16 = 139 µs;
- the side-arm snap's torso and arm solves: (0.72 + 2.10) × 16 = 45 µs;
- the melee rail's: 45 µs;
- `addSuitBody`'s arm solve, now taken from the frame: 34 µs.

That is about 263 µs per frame of `core16_moving_body`, about 19 % of `render.agents`. The frame itself costs what `addSuitBody`, `addWeaponBoxes` and the rail paid once already. The acceptance bound is 150 µs, because the scope costs inflate the per-call figures.

Rules:
1. `suitPoseFrame` evaluates exactly `torsoSkeletonPose(state, aim.frame, motion)`, `humanArmPoses(state, aim, now, motion, presentation)` and `weaponBoxPoses(state, aim, now, motion, presentation)`. Every use of the frame replaces a call with the same arguments, so every draw is bit-identical.
2. A function taking a frame does not solve the torso, the arms or the weapon boxes again.
3. Old signatures:
   - `sidearmHarnessDraw` and `meleeRailDraw` keep theirs as wrappers that solve and call the new overload, so the rule lives in one place.
   - `largeGripperPose(arm, state, aim, now, motion, presentation)` becomes a wrapper that keeps today's laziness for the boxes: `weaponBoxPoses` only when `detail::gripperCarrierSlot(state, k_large)` has a value, otherwise an all-empty array. It takes the torso eagerly; that costs 0.7 µs on the rail path and only reaches callers outside this plan.
   - `addSuitBody`, `addWeaponBoxes` and `addCarrierArms` change signature (a trailing `SuitPoseFrame const& poses`); their only callers are the renderer's six sites.
4. Renderer, `renderer3d_impl.cpp`:
   - In the agent loop, after `BodyMotion const motion = motionOf(...)` and only for agents not culled, build `render::SuitPoseFrame const poses = render::suitPoseFrame(agent.state, agent.presentation, remote_aim, frame_tick, motion);` and pass it to `addSuitBody`, `addWeaponBoxes` and `addCarrierArms`. Culled agents build none.
   - In the ego's third-person branch, build a frame from `s.ego, s.ego_presentation, ego_aim, frame_tick, ego_motion` for `addSuitBody`.
   - In `drawSelfHeld`, inside `if (draw_held)` and before `addWeaponBoxes`, build one from `d.state, d.presentation, d.aim, frame_tick, d.motion` and use it for both `addWeaponBoxes` and `addCarrierArms`. The variable must be in scope for both, so build it once at the top of `drawSelfHeld` when `draw_held` holds.
5. Inside `addCarrierArms`:
   - the side-arm harness uses `sidearmHarnessDraw(state, presentation, now, poses.torso, poses.arms.right)`;
   - the rail uses `meleeRailDraw(state, poses.torso, poses.arms.left)`;
   - the gripper uses `largeGripperPose(*arm, state, poses.weapon_boxes, poses.torso)`.

   `addWeaponBoxes` iterates `poses.weapon_boxes`. `addSuitBody` builds its body from `poses.arms` (`posedSkeleton(state, aim, poses.arms, motion)`, then as today).
6. No comment names this plan, a probe or a measurement date (`check_docs_refs`).

### Public API sketch

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief The poses every draw of one suit shares in one frame, solved once: the torso skeleton,
///   the human arms and the weapon boxes.
struct SuitPoseFrame {
    unbound::SkeletonPose torso;
    unbound::HumanArmPoses arms;
    std::array<std::optional<unbound::WeaponBoxPose>, unbound::k_inventory_slot_count> weapon_boxes;
};

/// \brief The shared poses of `state` drawn at `now` with `aim`, `motion` and `presentation`.
/// \pre `aim.frame` unit; `state.live.slots.current < k_inventory_slot_count`; every field of
///   `motion` finite (as `humanArmPoses` and `weaponBoxPoses`).
/// \detail `torso = torsoSkeletonPose(state, aim.frame, motion)`, `arms = humanArmPoses(state,
///   aim, now, motion, presentation)`, `weapon_boxes = weaponBoxPoses(state, aim, now, motion,
///   presentation)`, each bit for bit. Pure: equal arguments give equal frames.
[[nodiscard]] SuitPoseFrame suitPoseFrame(unbound::PlayerState const& state,
                                          unbound::AgentPresentation const& presentation,
                                          unbound::WeaponAim const& aim, unbound::TickPoint now,
                                          unbound::BodyMotion const& motion);

/// \brief `sidearmHarnessDraw(state, presentation, aim, now, motion)` on an already solved torso
///   and right arm: with `torso == torsoSkeletonPose(state, aim.frame, motion)` and `right ==
///   humanArmPoses(state, aim, now, motion, presentation).right` it equals that call bit for bit
///   and solves neither. With `s = sidearmHandShare(state, presentation, now)`: nullopt when `s` is
///   empty or `*s >= 1`, or when `state` has no side-arm slot; else `{sidearmSnapPose(suit, w,
///   forearmBone(torso, right, k_right), right, *s).ring, k_sidearm_ring_bar_radius,
///   k_forearm_mount_color}` with `w` the weapon in `*sidearmSlot(state)`. Pure.
/// \pre `torso` and `right` as above for some aim, motion and the same `state`, `presentation`
///   and `now`; other values give a harness on those poses, with no promise beyond the formula.
[[nodiscard]] std::optional<SidearmHarnessDraw> sidearmHarnessDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::TickPoint now, unbound::SkeletonPose const& torso, unbound::HumanArmPose const& right);

/// \brief `meleeRailDraw(state, presentation, aim, now, motion)` on an already solved torso and
///   left arm: nullopt when the melee slot holds `k_none`; else `{meleeRailBox(suit,
///   forearmBone(torso, left, k_left)), k_forearm_mount_color}`. With `torso ==
///   torsoSkeletonPose(state, aim.frame, motion)` and `left == humanArmPoses(state, aim, now,
///   motion, presentation).left` it equals that call bit for bit and solves neither. Pure.
[[nodiscard]] std::optional<MeleeRailDraw> meleeRailDraw(unbound::PlayerState const& state,
                                                         unbound::SkeletonPose const& torso,
                                                         unbound::HumanArmPose const& left);

// addSuitBody, addWeaponBoxes, addCarrierArms: their current parameter lists plus a trailing
//   `SuitPoseFrame const& poses`. Each one's Doxygen gains:
/// \pre `poses == suitPoseFrame(state, presentation, aim, now, motion)` for this call's
///   arguments; then the draws are those the call made before, in the same order, bit for bit, and
///   the call solves no torso, arm or weapon box itself (`addCarrierArms` still solves
///   `largeArmPose` and the tube curves). Other frames: draws of those poses, no further promise.
```

The existing `\detail` texts that say "`humanArmPoses(...)`" or "`weaponBoxPoses(...)`" are rewritten to name `poses.arms` or `poses.weapon_boxes`.

`src/unbound/animation/gripper_pose.hpp`:

```cpp
/// \brief `largeGripperPose(arm, state, aim, now, motion, presentation)` on already solved weapon
///   boxes and torso: with `slot = detail::gripperCarrierSlot(state, k_large)`, when `slot` has a
///   value and `boxes[*slot]` is engaged, `railClawPose(detail::railArmClaw(), arm.joint[2],
///   *boxes[*slot])`; else the cradle grip on `torso`'s chest (`gripperAxes(arm.joint[1],
///   arm.joint[2], nullopt, chest.right, chest.up)`). With `boxes == weaponBoxPoses(state, aim,
///   now, motion, presentation)` and `torso == torsoSkeletonPose(state, aim.frame, motion)` it
///   equals the overload above bit for bit and solves neither. Pure.
/// \pre `arm` as the overload above.
[[nodiscard]] inline GripperPose largeGripperPose(
    LargeArmPose const& arm, PlayerState const& state,
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const& boxes,
    SkeletonPose const& torso);
```

The 6-argument `largeGripperPose(arm, state, aim, now, motion, presentation)` keeps its Doxygen and becomes the wrapper of Design rule 3.

### Blast radius

| Header | Bazel target | Dependents (`rdeps`) |
|---|---|---|
| `src/unbound/animation/gripper_pose.hpp` | `//src/unbound/animation:gripper` | 37 |
| `src/unbound/render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 30 |

`renderer3d_impl.cpp` is a source file. Untouched on purpose: `weapon_motion.hpp` (148), `human_arm_pose.hpp` (200), `tube_switch.hpp` (207), `body_motion.hpp` (242).

Size: 4 source files (`gripper_pose.hpp`, `entity_effects.hpp`, `entity_effects.cpp`, `renderer3d_impl.cpp`), plus at most `src/unbound/render/BUILD.bazel` and the issue file. 2 modules, about 60 coder turns.

### Derived data

None, checked:
- Presentation only: no kernel hash, golden, wire or snapshot change.
- No baked tables.
- The render gate's baselines judge `render.gpu_wait` and the CPU share, which can only fall.
- No relation test moves: every pose is bit-identical.

## Acceptance criteria

- `addSuitBody`, `addWeaponBoxes` and `addCarrierArms` take a trailing `SuitPoseFrame const&`. Their bodies in `entity_effects.cpp` contain no call to `torsoSkeletonPose`, `humanArmPoses`, `weaponBoxPoses`, `sidearmSnapPoseOf` or the 6-argument `largeGripperPose`, directly or through `solvedBody`, `sidearmHarnessDraw`'s or `meleeRailDraw`'s solving overloads.
- In `renderer3d_impl.cpp` `drawWorld`, the agent loop calls `suitPoseFrame` once per non-culled agent and never for a culled one. `drawSelfHeld` calls it at most once.
- `gripper_pose.hpp` holds the new overload, and the 6-argument one calls it. `weapon_motion.hpp`, `human_arm_pose.hpp`, `tube_switch.hpp` and `body_motion.hpp` are byte-identical to `main`.
- `tools/run_tests.sh` passes, and so do `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check`.
- **Pixels.** The orchestrator runs `scene_viewer` after merge, on the 7700 XT, with the P-PERF-16 arguments (`core16_moving_body` and `core16_moving`, `--at 1000,2000,3000`), on the merge base and on the branch. The PNGs are byte-identical. Earlier probes found same-machine screenshots pixel-identical (`pass-split-1` `shots_md5.txt`).
- **Time.** In the same session: `core16_moving_body` `render.agents` per-frame mean, 3 interleaved runs, median, is at least 150 µs below the merge base (by construction about 263 µs).

## Test contract

New tests in `src/unbound/render/entity_effects_test.cc` and `src/unbound/app/gripper_pose_test.cc`. "Equal" means bitwise per double field and equal per engaged flag.

- **`suitPoseFrame`.**
  - Inputs: for each suit (light, medium, heavy) and a loadout with a melee weapon, a side arm and a large weapon where the suit carries one, take these states:
    - settled on each slot;
    - mid-switch (`slotSwitchProgress` in (0, 1));
    - mid-stow of the previous slot;
    - buckler up;
    - speed lance out.

    Use zero and a non-zero `BodyMotion`, and the default and a switched `AgentPresentation`.
  - Assert: `torso`, `arms` and `weapon_boxes` equal the three functions of its `\detail` on the same arguments. Do not test the members' meaning beyond that equality.
- **`sidearmHarnessDraw(state, presentation, now, torso, right)`.**
  - Inputs: the existing harness classes: no side arm; resting (`s < 1`); on the draw arc; gun in the hand (`s == 1`, nullopt); put-away arc. Each with zero and non-zero motion.
  - Assert: equal to the 5-argument form when `torso` and `right` come from `suitPoseFrame` of the same arguments.
  - Also assert that a different torso (from another `aim.frame`) gives the harness built by the documented formula on that torso. This proves the overload solves nothing itself.
- **`meleeRailDraw(state, torso, left)`.**
  - Inputs: melee slot `k_none` (nullopt) and occupied, settled and swinging, zero and non-zero motion.
  - Assert: equal to the 5-argument form under the same pairing. Also assert the different-torso case.
- **`largeGripperPose(arm, state, boxes, torso)`.**
  - Inputs: a heavy with the large slot occupied (rail claw path); the large slot set but its box empty (cradle path); mid-switch onto and off the large weapon; non-zero motion.
  - Assert: equal to the 6-argument form when `boxes` and `torso` come from `weaponBoxPoses`/`torsoSkeletonPose` of the same arguments.
  - Also assert, with `boxes` all empty, the cradle pose on the given `torso`'s chest.
- **Precondition violations.** A frame from other arguments is not undefined behaviour; the result follows the formula. Tested only through the "different torso" cases above.
- **Must not be tested:** call counts, timings, draw lists of `EntityRenderer` (no seam, ISSUE 26-10-12-01), exact pose values.
- **Smoke:** `//:smoke` through `tools/run_tests.sh` (the 3D renderer path in the app), plus the orchestrator's pixel and time criteria above.

## Playtest steps

None: every draw is bit-identical, and the pixel criterion checks that on the judging scene. No `P-*` steps are superseded.

## Sequencing

1. `animation/gripper_pose.hpp`: the new `largeGripperPose` overload; the 6-argument form becomes the wrapper of Design rule 3. Builds alone (`bazel build //src/unbound/animation/... //src/unbound/app:gripper_pose_test`). One commit, 37 dependents.
2. `render/entity_effects.{hpp,cpp}` and `render/renderer3d_impl.cpp`, together, because the signature change and its callers must build in one step:
   - `SuitPoseFrame`, `suitPoseFrame`;
   - the `sidearmHarnessDraw` and `meleeRailDraw` overloads, with the old forms as wrappers;
   - the three signatures and their bodies;
   - the six call sites;
   - `BUILD.bazel` deps if needed.

   Run `bazel build //...` and `bazel test //src/unbound/render/... //src/unbound/app:gripper_pose_test`. One commit.
3. `docs/issues/low-26-09-27-00-pose-and-beam-recompute-cost.md`: replace item (b)'s text with the remaining work (no history, present state only):
   > `- [ ] (b) [weaponBoxPoses; tube poses; thrusterPodPoses; humanArmPoses] Each drawn suit still re-solves the torso and arms inside weaponBoxPoses (idleWeaponPose's melee and side-arm rests, meleeSlotBox, tubeSwitchPoses' key poses), in thrusterPodPoses, largeArmPose and tubeCurves, in the buckler projector while the buckler is up, and in resolveHandFollow; about 25 torso and 7 arm solves per suit and frame before the shared SuitPoseFrame. Measure, then pass the solved torso and arms down.`

   (Update the counts to what remains if the coder measures them; otherwise keep the sentence as given.)
4. Tester: the tests of the Test contract.

Runs in parallel with `PLAN-thruster-firing-slides.md`, which touches only `animation/thruster_firing.cpp`, and with `PLAN-bounds-grid-reach.md`. Disjoint files.

## Open questions

None.

## Out of scope / follow-ups

- **P6c.** The re-solves inside `weaponBoxPoses`: `idleWeaponPose`, 4 calls per suit, 129 µs; `meleeSlotBox`, 2 calls, 100 µs; `tubeSwitchPoses`, 10 calls. They need "on solved torso and arms" overloads in `animation/weapon_motion.hpp` (148 dependents) and `tube_switch.hpp` (207). That is a plan whose first step is the header overloads alone.
- **P6d.** `addTubeArms`: 22 µs per suit, of which `tubeCurves` is under 4. The rest is `tubeDrawSegments` and the body-mode sphere and cylinder draws, which is draw building, not posing.
- The torso in `thrusterPodPoses` (about 12 µs per frame) and in `largeArmPose` (16 µs per frame), and the buckler projector's arm solve while the buckler is up.
- An `EntityRenderer` draw-list seam (ISSUE 26-10-12-01) would let the tester pin draw equality directly.
