# PLAN-support-arm-pose: a support-arm pose that clears the breasts, shared by both genders

Status: ready
Pair: normal (an animation rule, a model check and a searched table; the art critic also judges the scene, but the result is decided by tests)
Backlog source: none; the developer's request of 26-12-19, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-8): "I would prefer it if we have one shared Skelton and poses for both genders, so if the maile model has their arms moved some cm, that is fine; only large changes should lead to differentiation (2 pose sets)".
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` with `PLAN-female-bust-model` (FB-8a) merged: `unbound::bustForm` and `unbound::eggFormOutsideMm` in `//unbound/modelling:female_bust`.

## Goal

When the left hand steadies or supports a hand-held gun, the left arm of a female agent passes outside her breasts. The core arm sinks at most 10 mm into them. Both genders share one skeleton and one pose set: the male left elbow moves too, and the steady windows narrow only on steep down-aim.

Developer's decisions of 26-12-19:
- one shared pose set; a male elbow shift of up to about 9 cm is accepted ("Shared, accept ~5–9 cm");
- the female *core* arm sinks at most 10 mm into the breasts;
- the support hand letting go on steep down-aim is accepted, as long as nothing changes inside ±30°.

## Scope

- In:
  - `detail::supportElbowHint(chest)`: the left elbow hint of a settled steady or support hold, and of an easing one;
  - the hint rule in `detail::solvedHoldArms`;
  - the held-arm model's left-arm breast check: `heldArmBustDepthMm`, `HeldArmViolationKind::k_bust`, `k_held_bust_overlap_mm`;
  - `k_steady_pitch_intervals` re-searched with that check for every suit;
  - `tools/arm_layout/search_main.cpp`: the new kind's name;
  - the scene `tools/scene_viewer/scenes/female_e_support_arm.sh`.
- Out:
  - The right (gripping) arm. Its core enters the breasts by up to 38.4 / 43.8 mm (light / medium; heavy −12.9, clear), worst airborne at 40 m/s with a side arm (`probes/female-arm-3`). The orchestrator files an issue for it; see Out of scope.
  - The drawn (armoured) arm: it is 10–30 mm thicker than the core and may still touch.
  - The laser hold, reloads, switches, melee, the lance and the buckler: they keep today's hint `-K.right - K.up`.
  - Shoulder-fired large guns: no hand holds them, and the held-arm cases never include the large carrier.

## Current state

- `src/unbound/animation/human_arm_pose.cpp`, in `detail::solvedHoldArms`:
  - line 147: every left hold but `k_reload` uses the hint `targets.left_hint.value_or(-chest.right - chest.up)`; `k_reload` uses the `left_hint` argument;
  - line 178: `settledHoldArms` passes `-chest.right - chest.up` as that argument.
  - The doc of `solvedHoldArms` (`human_arm_pose.hpp` line 126) states the default as `-K.right - K.up`.
- `src/unbound/animation/hand_target.hpp`:
  - line 217: `detail::defaultElbowHint(chest, side)`, `unit(-chest.right - chest.up)` for the left;
  - line 222 onward: `keyElbowHint` and `liftElbowHint`.
  - `HandHold` (`human_arm_types.hpp` line 24): `k_ready, k_grip, k_steady, k_laser, k_melee, k_reload, k_lance, k_buckler, k_support`.
- `src/unbound/animation/held_arm_model.hpp`:
  - line 156: `enum class HeldArmViolationKind : U8 { k_reach, k_limits, k_limb, k_arm_gun }`;
  - `heldArmReport` / `heldArmReportFor` check every arm that is not the ready pose (`poseFinding`, `held_arm_model.cpp` line 280);
  - its A4 promise: no violation on `k_full` except `heldArmRecordedDeviation`.
- `tools/arm_layout/layout_search.cpp` line 733: `searchSteadyIntervals` narrows each gun's interval past every **left, non-laser** violation of any kind, so a new left kind narrows the intervals with no search change.
- `tools/arm_layout/search_main.cpp` line 194: `heldKindName` switches over the four kinds.
- `unbound/modelling/suit/steady_pitch.hpp`: `k_steady_pitch_intervals` has 51 rows, pasted from `bazel run //tools/arm_layout:search -- --suit <suit> --steady`. Its `\todo ISSUE 26-11-28-02` records six heavy rows stale against the search.
- `tools/arm_layout/support_search_test.cc` compares the search with the table for side arms on medium and heavy only.

## Design

Probes `female-arm-1` … `female-arm-4` (`probes/`; BASE `f9add5150`, round 4 `f712fe1ff`, whose sources are identical) measured this design. Each sanity line passed:
- today's rule had 0 left violations on all suits (A4);
- today's rule with no breast check reproduced the light and medium tables exactly through `searchSteadyIntervals`.

**1. The support elbow hint.** `detail::supportElbowHint(chest) = -cos d cos f · chest.right - sin d · chest.up + cos d sin f · chest.forward`, with `d = k_support_elbow_down_deg` (30) and `f = k_support_elbow_forward_deg` (20). It is unit length by construction. Compared with today's `-right - up` (45° down), the elbow points 15° less down and 20° forward.

`solvedHoldArms` uses it as the left hint when `targets.left_hint` is empty and the left hold is `k_steady`, `k_support` or `k_ready` (an eased target: the only way a `k_ready` left arm is solved). Every other hold keeps `-chest.right - chest.up`, and `k_reload` keeps the argument.

The hint is a direction only. Every two-bone solve still meets the same hand target, so the hand, the gun and every sim value are unchanged.

Measured (`probes/female-arm-2`, `-3`), with the male left elbow's shift from today over the steadied standing cases at `k_arm_layout_pitches`:

| | light | medium | heavy |
|---|---|---|---|
| shift, median (mm) | 46.0 | 48.3 | 61.1 |
| shift, max (mm) | 67.6 | 67.3 | 87.8 |
| female core left arm into the breasts, steadied, worst (mm), with today's table | 32.6 | 8.8 | 42.0 |
| male left violations (k_full, today's table) | 0 | 0 | 0 |

The laser keeps today's hint: under the new hint the male laser arm left its joint limits at pitches −80 … −89 (`probes/female-arm-2`, pistol). The female laser arm enters the breasts by at most 0.6 mm with today's hint.

Other directions were measured and rejected, all with the same breast rule (`probes/female-arm-1`, `-2`):
- 45° down and 30° forward keeps the elbow within 47.4 mm, but 14 guns lose steady pitches inside ±30°;
- 30° down and 30° forward moves the elbow up to 100.6 mm;
- backward turns make the breast overlap worse.

**2. The breast check in the held-arm model.** `heldArmBustDepthMm(suit, arm, pose)` is the depth of the female core arm in the breasts placed on `pose`'s chest bone. The model checks it on the left arm of every checked (non-ready) case, laser included. The male poses are the female poses (one skeleton, one pose set), so the check holds the female body's clearance for both genders. A depth above `k_held_bust_overlap_mm` (10) is a `k_bust` violation of that depth.

**3. The re-searched table.** Run `bazel run -c opt //tools/arm_layout:search -- --suit <suit> --steady` for light, medium and heavy (about 1–3 s each in `-c opt`). Paste the output over `k_steady_pitch_intervals`. Probe `female-arm-4` ran exactly this rule; its result, rows that change (all others unchanged):

| suit | weapon | today | new |
|---|---|---|---|
| light | chaingun S | [−70, 70] | [−50, 70] |
| light | disc launcher S | [−89, 75] | [−60, 75] |
| light | shuriken launcher S | [−89, 75] | [−55, 75] |
| light | impaler S | [−55, 40] | [−40, 40] |
| light | imploder S | [−55, 75] | [−50, 75] |
| light | grenade launcher S | [−70, 70] | [−50, 70] |
| medium | imploder M | [−89, 50] | [−80, 50] |
| medium | grenade launcher S | [−89, 50] | [−85, 50] |
| medium | grenade launcher M | [−89, 50] | [−80, 50] |
| heavy | pistol, revolver, shotgun, thumper, ball launcher, impaler XS, imploder XS | [−40, 35] | [−35, 35] |
| heavy | chaingun S | [−75, 40] | [−35, 40] |
| heavy | chaingun M | [−80, 40] | [−35, 40] |
| heavy | disc launcher S | [−75, 45] | [−45, 45] |
| heavy | disc launcher M | [−80, 40] | [−45, 40] |
| heavy | shuriken launcher S | [−70, 40] | [−40, 40] |
| heavy | shuriken launcher M | [−80, 40] | [−40, 40] |
| heavy | impaler M | [−40, 35] | [−30, 35] |
| heavy | imploder M | [−80, 35] | [−30, 35] |
| heavy | grenade launcher M | [−80, 40] | [−30, 40] |

- The heavy's impaler S, imploder S and grenade launcher S stay empty.
- With the new table, the full report (A4) has 0 violations of every kind, `k_bust` included, on all three suits (`probes/female-arm-4`, A4 lines).
- Every non-empty row contains [−30, 30]. The tightest are the heavy impaler M and imploder M, [−30, 35].
- The heavy rows become the search's output, which resolves issue 26-11-28-02 (a)–(c). This plan adds the guard test (d); see the Test contract.

The steady_pitch.hpp file comment gains: "The search includes the held-arm model's breast check (`HeldArmViolationKind::k_bust`), so the left hand lets go where a female support arm would sink into the breasts." Remove `\todo ISSUE 26-11-28-02`.

**Scene `female_e_support_arm.sh`.** It is shaped like `held_a_holds.sh`. Per suit it uses one two-handed gun: light `grenade_launcher_s`, medium `imploder_m`, heavy `imploder_m`, each alone in slot 1 (`--weapons sword,<gun>`):
- `--suit-model mesh`, `--gender male` and then `--gender female`;
- `--do "switch:1@0,look:0,<p>@0" --at 300`, `--size 1280x720`, at pitches −30, 0 and 30, cameras `side` and `front`;
- once more with `--weapons sword,pistol` at pitch 0;
- default `out` `/tmp/unbound_sv/female/female_e_support_arm`, output `<out>/<gender>/<suit>/<gun>/pitch<p>/<camera>/`.

That makes 48 shots (2 genders × 3 suits × 4 settings × 2 cameras).
- Correct:
  - the left hand under the fore-end (or round the right hand on the pistol);
  - the left elbow out to the side and a little forward, the upper arm passing outside the breasts on the female and outside the chest on the male;
  - male and female arms in the same place.
- Wrong:
  - a left upper arm or forearm through a breast or the chest;
  - an elbow above the shoulder or pointing back;
  - the left hand off the gun at these pitches.

### Public API sketch

```cpp
// src/unbound/animation/hand_target.hpp (namespace detail)

/// \brief How far (degrees) the support elbow hint points below the chest's outward axis.
inline constexpr double k_support_elbow_down_deg = 30.0;
/// \brief How far (degrees) the support elbow hint turns from outward toward the chest's forward.
inline constexpr double k_support_elbow_forward_deg = 20.0;

/// \brief The left elbow hint of a settled or easing steady or support hold on the chest `chest`:
///   `-cos d cos f * chest.right - sin d * chest.up + cos d sin f * chest.forward`, `d =
///   k_support_elbow_down_deg`, `f = k_support_elbow_forward_deg`: elbow out, down and a little
///   forward, so the upper arm passes outside a female chest's breasts. Unit when `chest`'s axes
///   are orthonormal. Pure.
/// \pre `chest`'s axes orthonormal.
[[nodiscard]] Vec3<double> supportElbowHint(BoneFrame const& chest);
```

`human_arm_pose.hpp`, the doc of `detail::solvedHoldArms`: replace "else `targets.left_hint` or, when that is empty, `-K.right - K.up`" with:

> else `targets.left_hint` or, when that is empty, `supportElbowHint(K)` for a `k_steady`, `k_support` or (eased) `k_ready` left hold and `-K.right - K.up` for every other.

Check every other sentence in `human_arm_pose.hpp` that states the settled left hint, and change it to match.

```cpp
// src/unbound/animation/held_arm_model.hpp

/// \brief What a settled hold violates: ... (as today) ...; `k_bust` the left arm deeper than
///   `k_held_bust_overlap_mm` inside the female breasts (`heldArmBustDepthMm`).
enum class HeldArmViolationKind : U8 { k_reach, k_limits, k_limb, k_arm_gun, k_bust };

/// \brief How deep (mm) the female core left arm may lie inside the breasts in a held pose.
inline constexpr double k_held_bust_overlap_mm = 10.0;

/// \brief How deep (mm; negative when clear) the female core arm `arm` lies inside the female
///   breasts placed on `pose`'s chest bone: with `p = genderProportions(suit, Gender::k_female)`,
///   `K = pose.bones[k_chest]`, `J = suitSkeleton(suit).joint[k_chest]`, a world point `w` maps
///   to the body-frame point `b = (dot(w - K.origin, K.right), dot(w - K.origin, K.forward),
///   dot(w - K.origin, K.up)) + J` (mm). The result is the largest `r - eggFormOutsideMm(
///   bustForm(suit), b)` over:
///   - the upper arm: `ceil(|elbow - shoulder| / 5 mm) + 1` evenly spaced points from
///     `arm.shoulder` to `arm.elbow`, `r` linear from `p.upper_arm_radius.start` to `.end`;
///   - the elbow: `arm.elbow`, `r = p.elbow_joint_radius`;
///   - the forearm: the same spacing from `arm.elbow` to `arm.wrist`, `r` linear from
///     `p.forearm_radius.start` to `.end`.
///   `eggFormOutsideMm` takes `|right|`, so either arm is measured against both breasts. Pure.
/// \pre `suit` valid; `pose`'s chest axes orthonormal; `arm` posed on `pose`.
[[nodiscard]] double heldArmBustDepthMm(suit::SuitType suit, HumanArmPose const& arm,
                                        SkeletonPose const& pose);
```

`heldArmReportFor`'s `\detail` gains:

> - `k_bust`, left arm only (every checked left arm, the laser included): `D = heldArmBustDepthMm(suit, arm, S)`; an entry when `D > k_held_bust_overlap_mm`, depth `D`.

The A4 promise (`heldArmReport`'s `\detail`) needs no new words: "no violation at all" now includes `k_bust`.

`:held_arm_model` gains the deps `//unbound/modelling:female_bust`, `//unbound/modelling:female_body` and `//unbound/common:gender` (`animation -> modelling` is allowed). `search_main.cpp`'s `heldKindName` gains `case HeldArmViolationKind::k_bust: return "k_bust";`.

### Blast radius

| target | dependents | change |
|---|---|---|
| `//src/unbound/animation:human_arm` (`hand_target.hpp`, `human_arm_pose.hpp`) | 203 | one function, two constants, doc lines |
| `//src/unbound/animation:held_arm_model` | 21 | an enum value, a constant, a function |
| `//unbound/modelling:suit` (`steady_pitch.hpp`, data) | 769 targets; 12 files include the header | the table and its comment |

Files:
- `hand_target.hpp` / `.cpp`;
- `human_arm_pose.hpp` / `.cpp`;
- `held_arm_model.hpp` / `.cpp`;
- `src/unbound/animation/BUILD.bazel`;
- `steady_pitch.hpp`;
- `tools/arm_layout/search_main.cpp`;
- the scene script.

That is 10 files in `animation`, `modelling` (data only) and `tools`. The shared-header edits are step 1 (`human_arm`) and the table (step 2), both API-additive. `steady_pitch.hpp` sitting in `:suit` (769 dependents) is a follow-up.

### Derived data

- `k_steady_pitch_intervals` is re-searched (in scope, step 2).
- The joint-limit tables (`*.jlt`) are anatomy-derived, not pose-derived: unchanged.
- `k_hold_curves` (right arm): unchanged.
- No snapshot or wire change; the left arm is presentation only.
- `docs/status/animation.md`: the orchestrator adds the support elbow and the breast check.

## Acceptance criteria

1. On every suit the held-arm report on the full set (`heldArmReport(table, suit, k_full)`) has no violation outside the recorded deviations, `k_bust` included (test, A4).
2. `k_steady_pitch_intervals` equals `searchSteadyIntervals` for every suit and gun, and every non-empty row contains [−30, 30] (test).
3. A steady or support left arm is solved with `supportElbowHint`; a laser left arm with `-K.right - K.up` (test).
4. The 51 (suit, weapon) rows of the table are the same pairs as before (review of the diff).
5. The art critic judges `female_e_support_arm.sh`.
6. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

**`detail::supportElbowHint(chest)`:**
- for the identity chest and for a chest turned about up and tilted (orthonormal), it equals the formula with the named constants within 1e-12;
- it has unit length within 1e-12;
- its `chest.right` and `chest.up` components are negative and its `chest.forward` component positive.
- Do not test the constants' values.

**`detail::solvedHoldArms`**, settled holds from `detail::settledHoldTargets`:
- a `k_steady` (small or medium gun, pitch 0, inside its interval) and a `k_support` (pistol on the side arm, pitch 0) left arm equal `detail::solvedArmPose(state, ready_left, targets.left, supportElbowHint(K), hold, K.right)` in shoulder, elbow and wrist (bit for bit);
- a `k_laser` left arm equals the same solve with `-K.right - K.up`;
- the right arm equals today's rule (unchanged).

**`heldArmBustDepthMm(suit, arm, pose)`**, every suit:
- the torso of a standing state at pitch 0 (`torsoSkeletonPose`) with its ready left arm (`readyArmPose(torso, k_left)`): the value is below `k_held_bust_overlap_mm`;
- an arm whose shoulder, elbow and wrist all sit at the right breast's centre (body frame `bustForm(suit).center`, mapped through the chest bone): the value is at least `p.elbow_joint_radius`;
- mirroring the arm in the chest's right axis leaves the value equal within 1e-9.

**`heldArmReportFor` / `heldArmReport`:**
- A4 extended: no `k_bust` entry (and no other) on `k_full`, every suit, outside `heldArmRecordedDeviation`.
- The right arm never has `k_bust`.
- A candidate steady table wider than the shipped one (every gun `[-89, 89]`) yields at least one left `k_bust` entry on the light suit (the check is live).

**Table guard (closes issue 26-11-28-02 (d)):**
- for every suit, `searchSteadyIntervals(suit, baked table)` equals `k_steady_pitch_intervals`' rows of that suit (same weapons, same intervals);
- every non-empty row contains [−30, 30].
- Extend `tools/arm_layout/support_search_test.cc` or add a test beside it (`exclusive`, as that one).

**Tests that change:** `left_elbow_ready_test.cc` keeps a local `defaultHint(chest) = -chest.right - chest.up` (line 186). Where it rebuilds a steadied or supported left elbow, it must use `detail::supportElbowHint`. `held_arm_model_test.cc`'s `kindName` gains `k_bust`.

**Do not test:** the male elbow's shift, the probe's depth figures, or the constants.

**Smoke scenario.** `female_e_support_arm.sh` writes 48 shot directories; the art critic judges them.

## Playtest steps

None new. The planner updates the held `P-REN-149` in the runway:
- its known line "the left arm crosses the breasts when aiming" goes;
- "the right (gun) arm may enter the breasts when airborne with a side arm" comes in.

No PLAYTEST.md step is superseded.

## Sequencing

1. `hand_target.hpp` / `.cpp`: the constants and `supportElbowHint`. `human_arm_pose.cpp`: the hint rule in `solvedHoldArms`. `human_arm_pose.hpp`: the doc lines.
   - The tree builds and A4 still holds on today's table: the male has 0 left violations under the new rule (`probes/female-arm-3`, MALEV).
   - Existing tests that rebuild a steadied left elbow with the old hint may fail. The coder hands those to the tester, as "Tests that change" names.
2. `held_arm_model.hpp` / `.cpp` and BUILD: `k_held_bust_overlap_mm`, `heldArmBustDepthMm`, `k_bust`. `search_main.cpp`: the case. Then run the three searches and paste the table into `steady_pitch.hpp` with the comment change.
   - The check and the table land in one step: the check alone fails A4 on today's table.
3. The scene script.

**If an elbow continuity test fails** (a step of the left elbow between frames, e.g. `interrupted_switch_test`, `switch_parts_test`), widen the rule as follows, then re-run the searches:
- the new hint for every left hold but `k_laser` and `k_reload`, which is what probes `female-arm-1` … `-3` ran;
- record it in the doc of `solvedHoldArms`.

## Out of scope / follow-ups

- The right (gripping) arm against the breasts: 38.4 / 43.8 mm on light / medium, airborne with a side arm (`probes/female-arm-3`, RIGHT lines). The orchestrator files an issue, "Female right arm enters the breasts when airborne with a side arm", area animation, `src/unbound/animation/human_arm_pose.cpp`.
- The drawn (armoured) arm against the drawn breasts and armour (not measured).
- `steady_pitch.hpp` is data inside `//unbound/modelling:suit` (769 dependents); a leaf target of its own would make a table change cheap.
- Issue 26-12-17-10 (female support arm crosses breasts) is done with this plan; the orchestrator deletes it at merge, and 26-11-28-02 too.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch with `\brief`, `\pre`.
- [x] Numbers sourced: `probes/female-arm-1` … `-4`, sanity lines passed (A4 0 on today's rule; the search reproduced the light and medium tables).
- [x] Current state cited from code read for this plan (`human_arm_pose.cpp` 147/178, `held_arm_model.hpp` 156, `layout_search.cpp` 733, `search_main.cpp` 194, `steady_pitch.hpp`).
- [x] Geometric premise probed with the shipped rule (round 4: the real search and A4 on the new table).
- [x] Playtest: none new; P-REN-149's held list updated in the runway.
- [x] Scene shot times 300 ms; default out under /tmp.
- [x] Dependency edges: `animation -> modelling` exists.
- [x] Blast radius filled; 10 files; the shared-header edits are step 1.
- [x] Simulation invariants: presentation only; the hand targets, the gun pose and the muzzle are unchanged.
- [x] Acceptance and tests cover the scope.
- [x] Open questions empty.
