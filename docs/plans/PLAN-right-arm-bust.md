# PLAN-right-arm-bust: swivel the gun arm's elbow clear of the breasts (FB-10)

Status: ready
Pair: normal
Backlog source: issue `docs/issues/low-26-12-19-02-female-right-arm-enters-breasts-airborne.md`, quoted:
> On a female body the right (gripping) arm's core enters the breast forms by up to 38.4 mm (light) and 43.8 mm (medium); the heavy stays clear (-12.9 mm). Worst case: airborne at 40 m/s with a side arm. […]
> Done when the right arm stays within the 10 mm allowance (`k_held_bust_overlap_mm`) on every suit, airborne included.

Developer decisions that bind (runway `PLAN-RUNWAY-female.md`, "Decisions that bind"; FB-8 answers):
- one shared skeleton and pose set for both genders;
- shared pose changes of about 5 to 9 cm are accepted;
- a core arm may lie up to 10 mm inside the breasts.

Concept sources: none (presentation only).
Branch: `feature/female`. It shares no file with FB-11 (`PLAN-suit-mesh-background.md`).

## Goal

The right (gun) arm of every suit, both genders, keeps its core within `k_held_bust_overlap_mm` of the female breast form in every pose:
- Where today's pose is deeper than that, the elbow turns about the shoulder→wrist axis just far enough to clear.
- The shoulder, the wrist, the hand and the gun do not move.

## Scope

- In:
  - a new leaf target `//src/unbound/animation:arm_bust` holding the bust depth, moved from `held_arm_model`, plus the swivel and the clearance angle;
  - the swivel applied to the right arm in `detail::solvedHoldArms`;
  - the held-arm model reporting `k_bust` for the right arm as well as the left;
  - closing issue 26-12-19-02.
- Out (follow-ups):
  - the right arm during a weapon switch, a reload or a melee swing (not measured);
  - the left arm's own pose, already cleared by FB-8b;
  - a male-only pose set;
  - the speed-lance hold.

## Current state

- `src/unbound/animation/human_arm_pose.cpp:137-173` `detail::solvedHoldArms` is the last step of both `settledHoldArms` (`:182`) and the live `humanArmPoses` (`:601`).
  - The right arm is `ready_right` or the `solvedArmPose(... targets.right ...)` grip at `:165-171`, and carries `// ISSUE 26-12-19-02`.
  - Nothing checks the right arm against the bust.
- `src/unbound/animation/held_arm_model.hpp:159-176`: `k_held_bust_overlap_mm = 10.0` and `heldArmBustDepthMm(suit, arm, pose)`, with the full contract in its Doxygen.
  - The helpers `bustPointDepthMm` and `segmentBustDepthMm` are at `held_arm_model.cpp:254-283`.
  - The segment sampling is `ceil(length / 5.0)` steps, and every arm segment's rest length is a multiple of 5 mm (`suit_geometry.hpp:360-519`: upper arm 325, 355, 385 mm; forearm 255, 280, 305 mm).
  - `held_arm_model.cpp:405-410` reports `k_bust` only for the left arm.
- Target `:held_arm_model` has 22 rdeps (tests and `tools/arm_layout`); `:human_arm` has 205 and does not depend on the female body or bust. No sim, server or net target depends on `:human_arm` (`bazel query rdeps`: only render, animation, app, tools, dist and smoke).
- `HumanArmPose` is in `human_arm_types.hpp` (`:human_arm_types`) and `SkeletonPose` in `skeleton_frame.hpp` (`:skeleton_frame`).

### Measured (probes, BASE 3a50d42a0 for rounds 1 and 2, 2946ef682 for round 3)

`probes/right-arm-1/` (diagnostic):
- **Today's right-arm depth, worst over every `heldCases(k_full)` case:**

  | Suit | Worst | Where it exceeds 10 mm |
  |---|---|---|
  | light | 38.4 mm | 16 airborne cases |
  | medium | 43.8 mm | 16 airborne and 21 standing cases |
  | heavy | −12.9 mm | never |

- **With no body motion:** 4.6 / 18.6 / −18.4 mm.
- **Swivel:** every deep case clears with a swivel between −5° and −20°, causing no new hold violation.

`probes/right-arm-2/`: the rule below, applied in the test.
- Worst depth: 10.000 / 10.000 / −12.853 mm.
- No case is left above 10 mm, the rule never hits the −30° cap, and no new violation appears.
- Smallest angle: −19.76° (light), −18.63° (medium).
- Largest elbow move: 49.1 / 52.7 mm (outward and forward).
- Cost per call (fastbuild): about 1.5 µs when clear, about 35 µs (max 46) when swivelling.

`probes/right-arm-3/`: the rule in production `solvedHoldArms`.
- Through `settledHoldArms`, the worst depth is 10.0 / 10.0 / −12.9 mm, with 0 samples over 10 in every family.
- `bazel run -c opt //tools/arm_layout:search -- --hold --report`: `k_hold_cover_residuals` (394 entries) and `k_hold_yields` (174) are identical to the shipped tables, both at baseline and with the rule.
- Full suite: 1073 of 1074 pass. The one failure is `skeleton_pose_test`; both its invariance tests (translate the body, turn the heading) are off by up to 1.2e-5 against 1e-9, at "medium slot 1 pitch −30".
- Diagnosis: the 5 mm sample count flips between `n` and `n + 1` when a swivelled segment's length (a multiple of 5 mm) lands a rounding error above or below that multiple. The depth function then differs, and the bisection takes a different branch.

`probes/right-arm-4/` (BASE 7975bec6d; cumulative patch on round 3), the step-count fix:
- **Before the fix:** 270 posed segment lengths landed just above a multiple of 5 mm during `skeleton_pose_test`, confirming the cause.
- **With `ceil(length / 5 − 1e-6)`** in both depth samplers:
  - the full suite passes, 1074 of 1074, `skeleton_pose_test` included;
  - the right arm's worst depth is unchanged at 10.0 / 10.0 / −12.9 mm, with 0 samples over 10 in every family.

## Design

All of it is in module `animation`. The new leaf target `:arm_bust` (srcs `arm_bust.cpp`, hdrs `arm_bust.hpp`) has these deps:
- `:human_arm_types`, `:skeleton_frame`;
- `//unbound/common:enum`, `:gender`, `:suit`, `:units`, `:vec3`;
- `//unbound/modelling:female_body`, `:female_bust`, `:frame_offset` (if `FrameOffsetMm` needs it), `:suit`.

Take the exact labels from `held_arm_model`'s deps, which already include these.

1. **Move** `k_held_bust_overlap_mm`, `heldArmBustDepthMm` (contract unchanged apart from the step count below) and its two helpers from `held_arm_model.hpp/.cpp` into `arm_bust.hpp/.cpp`:
   - `held_arm_model.hpp` includes `arm_bust.hpp` and `:held_arm_model` depends on `:arm_bust`, so every existing caller and test compiles unchanged;
   - drop any dep that `held_arm_model` no longer uses (`female_bust`, perhaps `female_body`), so that `scripts/unused_deps.py --check` passes.
2. **Step count:** every 5 mm segment sampling uses `ceil(length_mm / 5 - 1e-6)` steps (the Doxygen's "`ceil(|elbow - shoulder| / 5 mm) + 1` points" becomes "`ceil(|elbow - shoulder| / 5 mm - 1e-6) + 1` points"). A length within 1e-6 × 5 mm above a multiple of 5 mm then counts as that multiple, and the depth is invariant under translating and turning the body (the `skeleton_pose_test` failure of round 3). Probe `right-arm-4` confirms this: with the fix, the full suite passes.
3. **`swivelledElbow(arm, deg)`**:
   - The elbow turns by `deg` about the unit axis `a = (wrist − shoulder)/|wrist − shoulder|`, right-handed.
   - With `c` the foot of the elbow on that axis, `u` the unit of `elbow − c` and `r = |elbow − c|`, the new elbow is `c + r(cos θ · u + sin θ · (a × u))`.
   - When `r < 1e-9 mm`, the arm comes back unchanged.
   - Work in mm doubles relative to the shoulder (subtract `shoulder` first), so the result does not depend on where the body stands.
4. **`bustClearSwivelDeg(suit, arm, pose)`**:
   - 0 when `heldArmBustDepthMm(suit, arm, pose) <= k_held_bust_overlap_mm`;
   - else `k_bust_swivel_max_deg` (−30) when the arm swivelled by −30° is still deeper than the allowance;
   - else bisect on [−30, 0] for 24 iterations, keeping the clear end, and return it.

   The returned angle always clears when it is above −30.
5. **`solvedHoldArms`:** after the right arm is solved (both the ready and the grip branch), compute `θ = bustClearSwivelDeg(state.spawn.suit_type, poses.right, torso)` and, when `θ != 0`, `poses.right = swivelledElbow(poses.right, θ)`.
   - The female bust is the obstacle for every body: the pose set is shared, so male arms move too, by at most 53 mm (developer-accepted).
   - Remove the `// ISSUE 26-12-19-02` link.
   - `:human_arm` gains the dep `:arm_bust`.
6. **`held_arm_model.cpp:405`:** the `k_bust` check runs for both arms (drop `left &&`, keeping `targets != nullptr`). The `HeldArmViolationKind::k_bust` Doxygen reads "an arm deeper than …" and the `k_held_bust_overlap_mm` Doxygen reads "the female core arm". By step 4 no right-arm case reaches the allowance, so the hold report and `HoldMatrixTest` stay unchanged.

Cost: only an arm deeper than 10 mm pays for the bisection (about 35 µs in fastbuild); every other arm pays one depth call (about 1.5 µs).

### Public API sketch

```cpp
// src/unbound/animation/arm_bust.hpp  (namespace unbound, target :arm_bust)

/// \brief How deep (mm) a core arm may lie inside the female breasts.
inline constexpr double k_held_bust_overlap_mm = 10.0;

/// \brief The furthest (degrees, negative) `bustClearSwivelDeg` turns an elbow.
inline constexpr double k_bust_swivel_max_deg = -30.0;

/// \brief (Moved from held_arm_model.hpp; contract unchanged except:) each segment is sampled at
///   `ceil(|b - a| / 5 mm - 1e-6) + 1` evenly spaced points. So the depth is invariant, up to
///   rounding, under translating `pose` and `arm` together or turning both about a vertical axis.
/// \pre `suit` valid; `pose`'s chest axes orthonormal; `arm` posed on `pose`.
[[nodiscard]] double heldArmBustDepthMm(suit::SuitType suit, HumanArmPose const& arm,
                                        SkeletonPose const& pose);

/// \brief `arm` with its elbow turned `deg` degrees about the unit axis from `arm.shoulder` to
///   `arm.wrist`, right-handed: with `c` the elbow's foot on that axis, `u` the unit of
///   `elbow - c` and `r = |elbow - c|`, the elbow becomes `c + r (cos t u + sin t (a x u))`.
///   Every other member is copied, and `shoulder` and `wrist` are unchanged. So the upper-arm and
///   forearm lengths are kept. `deg == 0` or `r < 1e-9 mm` returns `arm` unchanged. Pure.
/// \pre `arm.shoulder != arm.wrist`.
[[nodiscard]] HumanArmPose swivelledElbow(HumanArmPose arm, double deg);

/// \brief The elbow swivel (degrees, in [k_bust_swivel_max_deg, 0]) that keeps `arm` within
///   `k_held_bust_overlap_mm` of the breasts on `pose`:
///   - 0 when `heldArmBustDepthMm(suit, arm, pose) <= k_held_bust_overlap_mm`;
///   - `k_bust_swivel_max_deg` when even `swivelledElbow(arm, k_bust_swivel_max_deg)` is deeper;
///   - otherwise an angle `t` in (−30, 0) with `heldArmBustDepthMm(suit, swivelledElbow(arm, t),
///     pose) <= k_held_bust_overlap_mm`, found by 24 bisection steps on [−30, 0], so `t` lies
///     within 30 / 2^24 degrees of the clear end of the last bracket.
///   Pure.
/// \pre as `heldArmBustDepthMm`; `arm.shoulder != arm.wrist`.
[[nodiscard]] double bustClearSwivelDeg(suit::SuitType suit, HumanArmPose const& arm,
                                        SkeletonPose const& pose);
```

`human_arm_pose.hpp` (Doxygen of `settledHoldArms` and `humanArmPoses`): add "The right arm's elbow is then swivelled by `bustClearSwivelDeg` (arm_bust.hpp), shared by both genders; its shoulder and wrist are unchanged."

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `arm_bust.hpp/.cpp` (new) | `//src/unbound/animation:arm_bust` | new: `:human_arm`, `:held_arm_model` and theirs |
| `human_arm_pose.cpp`, `human_arm_pose.hpp` (Doxygen only) | `//src/unbound/animation:human_arm` | 205 |
| `held_arm_model.hpp/.cpp` | `//src/unbound/animation:held_arm_model` | 22 |
| `animation/BUILD.bazel` | | |

Seven files, one module. `human_arm_pose.hpp`'s change is comment-only, but it still rebuilds its 205 dependents once. About 50 coder turns.

### Derived data

- `k_hold_cover_residuals`, `k_hold_yields`: unchanged (round 3 regenerated both and found them identical). `HoldMatrixTest` is the guard.
- Joint-limit tables, layouts, snapshots, wire, kernel hash: untouched (presentation only).

## Acceptance criteria

- On every suit and every `heldCases(suit, HeldCaseSet::k_full)` case, the right arm of `settledHoldArms` satisfies `heldArmBustDepthMm(suit, right, torso) <= k_held_bust_overlap_mm`, where `torso` is `torsoSkeletonPose(state, aim.frame, motion)`. A test asserts this.
- `skeleton_pose_test`, `HoldMatrixTest` and every hold-yield test pass unchanged.
- `grep -rn "26-12-19-02" src docs` finds nothing, and the issue file is deleted.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

**`swivelledElbow`** (for each suit, on `detail::readyArmPose(torso, side)` of both sides, and on the right arm of a standing grip):
- Shoulder and wrist are bit-equal to the input.
- `|elbow − shoulder|` and `|wrist − elbow|` equal the input's to 1e-6 mm.
- 0° returns the input unchanged.
- θ then −θ returns the elbow to 1e-6 mm, for θ in {−30, −10, 10, 45}.
- Sign: for θ = 90°, `elbow' − c` is parallel to `a × (elbow − c)` (dot with its unit at least 1 − 1e-9).
- An arm whose elbow lies on the shoulder→wrist axis comes back unchanged.
- Translating the arm by any vector translates the result by it, to 1e-6 mm.

**`bustClearSwivelDeg`:**
- **Clear class** (depth at or below 10 mm): returns exactly 0. Use the ready arms and the heavy's right arm of any case.
- **Deep class:** take a light or medium standing grip arm and swivel it by +θ0, θ0 from 5° to 40° in 5° steps. Keep the arms with depth > 10. Each returns `t` with:
  - `k_bust_swivel_max_deg < t < 0`, and the swivelled arm's depth at most 10;
  - when `t > k_bust_swivel_max_deg + 1e-3`, `swivelledElbow(arm, t + 1e-3)` is deeper than 10 − 1e-6 (the angle is the smallest clearing one, up to the bisection's resolution).
- **Unclearable class:** an arm whose depth stays above 10 at −30°, built by placing the elbow at the breast centre with the shoulder→wrist axis through it. It returns `k_bust_swivel_max_deg`.
- **Boundary:** depth ≤ 10 mm returns 0; depth > 10 mm returns a non-zero angle. Build the inputs by swivelling an arm across the 10 mm crossing, read with `heldArmBustDepthMm`, not by literal coordinates.

**`heldArmBustDepthMm`:**
- Existing `held_arm_bust_test` cases keep passing.
- New: translating `pose` and `arm` together by (1200, −700, 300) mm, the `skeleton_pose_test` offset, changes the depth by at most 1e-6 mm, on segments whose length is an exact multiple of 5 mm.

**Smoke:** for every suit and every `heldCases(suit, k_full)` case, the right arm of `settledHoldArms(state, aim, held, steady, pole, motion)` is within the allowance. The probe found the worst cases are airborne side arms. Give the test target `size = "enormous"`, because round 3's run of this took 259 s in fastbuild. Also check that `heldArmPoseViolations` reports no `k_bust` violation for `BodySide::k_right` on those cases.

Do not test: the exact angles or elbow coordinates of a case, the 24 iteration count, or timings.

## Playtest steps

None new. The developer sees this in `P-REN-149` (held in the runway), and the change to its known line is listed under "For the orchestrator at merge".

## Sequencing

1. Add the `:arm_bust` target, move `k_held_bust_overlap_mm`, `heldArmBustDepthMm` and its helpers there, and change the step count. `held_arm_model.hpp` includes the new header, and the BUILD deps are fixed up. The tree is green, with unchanged behaviour except the step count.
2. Add `swivelledElbow`, `bustClearSwivelDeg` and `k_bust_swivel_max_deg`. Nothing calls them yet; the tree is green.
3. `solvedHoldArms` applies the swivel; `:human_arm` gains `:arm_bust`; remove the ISSUE link and update the Doxygen in `human_arm_pose.hpp`.
4. Run the `k_bust` check for both arms in `held_arm_model.cpp`, and update the two Doxygen lines.

## Open questions

None.

## For the orchestrator at merge

- Delete `docs/issues/low-26-12-19-02-female-right-arm-enters-breasts-airborne.md`.
- In the runway's held `P-REN-149`, drop the known line "the right (gun) arm may enter the breasts when airborne with a side arm".
- `docs/status/animation.md`: the right arm's elbow swivels clear of the female breast form (10 mm allowance), for both genders.
- Runway: FB-10.

## Ready checklist (planner)

- [x] Every function has `\brief`, and `\pre` where real.
- [x] Numbers come from probes right-arm-1/2/3 (paths and BASEs above).
- [x] The "Current state" is cited from code read on 26-12-19.
- [x] The hold tables are probed as unchanged.
- [x] Round 4 confirms the step-count fix (1074 of 1074 pass).
- [x] Every criterion holds per suit (the heavy is never swivelled; its depth is −12.9 mm).
- [x] No sim, wire or threading change; one module; seven files.
- [x] Open questions are empty.
