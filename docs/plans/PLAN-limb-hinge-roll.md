# PLAN-limb-hinge-roll: arm and leg bones roll with their elbow and knee hinge

Status: ready (start only after PLAN-suit-mesh-pipeline is merged)
High pair: no
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "the medium version adds the scale plate (it is not perfect in the art work, but the direction is okay)"
- "AFTER the basic animations and basic proportions are less comic, we shall add the meshes, for L/M in the first run"
Concept sources: `docs/art/deep-core-armor-design-language.md` section 3.3 "Limbs: elongated hexagonal plates overlapping along the thighs and shins, with layered segments on the forearms and upper arms."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

An upper arm, forearm, thigh or shin bone gets a defined roll about its own length: its side axis follows the elbow's or knee's hinge.
Until now that roll is "whatever the shortest rotation gives", which is harmless for the round limb meshes but would make a limb's armour plates swim around it as the arm moves.
This is the prerequisite of the plate plan and changes no picture by itself.

## Scope

- In: the axes of the eight limb bones (both upper arms, forearms, thighs, shins) in `posedSkeleton` and `torsoSkeletonPose`.
- Out (non-goals and follow-ups):
  - No forearm twist toward the hand (pronation); the forearm rolls with the elbow hinge only.
  - No change to any joint position, to the hand or foot bones, to `humanArmPoses` or to the leg targets.
  - No mesh, renderer or simulation change.

## Current state

- `animation/skeleton_pose.hpp` `posedSkeleton`: an arm bone's axes are the torso skeleton's turned by the shortest rotation that takes its rest direction onto its posed direction; the roll is explicitly not promised.
- `animation/body_motion.hpp` `torsoSkeletonPose`: the thigh's and the shin's axes by the same rule under a drop or a stride.
- `render/suit_mesh.hpp`: limb meshes are circular about their segment, so they do not show the roll.
- The rest pose: the upper arm points down, the forearm forward; the thigh down to a knee 20 mm forward, the shin down and back to the ankle. In both limbs the rest hinge axis (the normal of the plane through the three joints) is close to the body's `right`.

## Design

A limb is two bones and three joints `J0`, `J1`, `J2` (shoulder, elbow, wrist; hip, knee, ankle). With `d_a = unit(J1 - J0)`, `d_b = unit(J2 - J1)`:

- Hinge axis `n = unit(cross(d_a, d_b))`, its sign flipped if needed so that `dot(n, r) >= 0`, where `r` is the reference side: the rest hinge axis carried by the parent frame (the rest hinge `n0`, computed the same way from the rest joints, expressed in the torso skeleton's chest axes for an arm and in the root axes for a leg).
- Straight limb: when `|cross(d_a, d_b)| < k_limb_straight_sine`, `n` is `r` made orthogonal to `d_a` and normalised (and to `d_b` for the second bone).
- Each bone's frame is the rotation that takes its rest pair (rest direction, rest hinge `n0` made orthogonal to it) onto its posed pair (posed direction, `n` made orthogonal to it), applied to the parent's axes. It is fully determined: no roll is left free.

A limb at rest gets exactly the parent's axes, as before. Origins do not change.

### Numbers

| Value | Where | Source |
|---|---|---|
| `k_limb_straight_sine` = 0.02 | `skeleton_frame.hpp` | engineering: below about one degree of bend the hinge is taken from the body's side |

### Public API sketch

No signature changes. In `posedSkeleton`'s `\detail` the "Arm axes" paragraph, and in `torsoSkeletonPose`'s leg paragraph the axes sentence, become:

```cpp
///   - Limb axes. For a limb with joints `J0`, `J1`, `J2` (shoulder, elbow, wrist; hip, knee,
///     ankle), `d_a = unit(J1 - J0)`, `d_b = unit(J2 - J1)`, and the same from the rest joints
///     (`d_a0`, `d_b0`, `n0 = unit(cross(d_a0, d_b0))`, all expressed in the parent's axes: the
///     chest's for an arm, the root transform's for a leg): the hinge `n = unit(cross(d_a, d_b))`,
///     negated when `dot(n, r) < 0` with `r` the world direction of `n0`; when `|cross(d_a, d_b)|
///     < k_limb_straight_sine`, `n = r`. The first bone's axes are the parent's turned by the
///     rotation that takes `d_a0` onto `d_a` and `n0` (made orthogonal to `d_a0`) onto `n` (made
///     orthogonal to `d_a`); the second bone's likewise with `d_b0`, `d_b`.
///   Consequences: every limb frame is orthonormal and right-handed; a limb whose three joints
///   are at rest relative to its parent has exactly the parent's axes; each bone maps its rest
///   direction onto its posed direction; for a bent limb both bones map the rest hinge onto the
///   same world hinge `n`, which is perpendicular to both segments; the frames are continuous in
///   the joints except where the limb passes through straight with the hinge reversing.
```

The sentence "The roll of an arm bone about its own segment is whatever the shortest rotation gives; no other roll is promised." is deleted.

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. The origins of every bone, every `BodyPartPose` point and every picture are unchanged.
2. For every arm hold and every leg pose the earlier plans produce, both bones of a bent limb share one hinge axis perpendicular to both segments.
3. A limb at rest has its parent's axes exactly.
4. A marker fixed on the outside of the upper arm in the rest pose (the bone's `right` for the right arm) stays on the outside of the elbow's bend plane in every hold: it never crosses to the inner side.
5. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass; nothing outside `src/unbound/animation/` is modified.

## Test contract

- `posedSkeleton` (`:skeleton_pose_test`), per suit, for each `HandHold` and a mid-switch state: the consequences above for both arms; the rest arm equals the chest's axes; origins equal `humanArmPoses`' joints as before.
- `torsoSkeletonPose` (`:body_motion_test`), per suit: the same for both legs under a drop, under a stride at several phases, and under both; zero drop and stride give the root's axes.
- Boundary: a limb constructed almost straight on either side of the threshold gives finite, orthonormal frames; exactly straight gives the reference side.
- Continuity: a sweep of a wrist target along an arc keeps the hinge's direction changing by less than the sweep's own step allows (no flip while the limb stays bent on one side).
- Existing tests that asserted the shortest-rotation axes are rewritten to the new rule; the coder lists them.
- Smoke scenario: the existing `stepWorld` smokes of `:skeleton_pose_test` and `:body_motion_test` with the added check that every limb frame is orthonormal and both bones of a bent limb share their hinge.
- Must not be tested: the threshold's value; the roll of a straight limb beyond being finite and orthonormal.

## Playtest steps

None of its own: nothing visible changes. The plate plan's playtest covers the effect.

## Sequencing

1. A shared helper for the two-vector rotation in `skeleton_frame.hpp`; arms in `posedSkeleton`; tests.
2. Legs in `torsoSkeletonPose`; tests.

Each is one commit. Not parallel with any plan that edits `skeleton_pose.hpp`, `skeleton_frame.hpp` or `body_motion.hpp`.

Orchestrator write-back: STATUS.md.

## Out of scope / follow-ups

- Forearm pronation (the forearm's plates turning with the hand).
- A clavicle, so shoulder plates rise with a raised arm.
- PLAN-deep-plates, next.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no function is added; the changed paragraph is given).
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
