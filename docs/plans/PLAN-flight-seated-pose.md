# PLAN-flight-seated-pose: knees come forward with the flight lean, and the mains keep firing

Status: ready
Pair: normal
Requires merged: `PLAN-foot-thruster-move` (its numbers were measured with that plan's pod positions; the backpack prune it also needs is on `main`)
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thruster firing); developer decisions of 2026-11-17 in `docs/plans/PLAN-RUNWAY-visual-fidelity.md` (decision 21 and the entries under "Thruster layout and firing")
Concept sources: none (presentation only: body pose and which drawn thrusters light; no `guidance/` row, no deviation file)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In flight the body leans forward up to 15 degrees with straight legs, and from 4 to 6 degrees on every main thruster's straight-down flame meets the boots, so the mains go dark exactly when the suit flies fast.
The developer wants this solved by animation, with the thrusters staying where they are: in flight the legs take a seated pose (thighs forward, shins parallel to the torso) that grows with the lean, and the firing rule knows that pose, so every main fires straight down at every lean the game produces.

## Scope

- In: the flight rule of `bodyMotionTarget` steps both feet forward and up so that the thighs turn forward by `flightTuck(root_pitch)` about the hips.
- In: thruster clearance tables for the tucked legs (one per 5 degrees of tuck), and the renderer's choice of the table by the drawn motion's tuck.
- Out: thruster positions, fields of fire (`thrusterForbiddenMask`), the firing rule's steps (`thrusterFiring`), `torsoSkeletonPose` (unchanged: the pose is expressed with the existing `FootStep`).
- Out: backward and sideways leans (no tuck), the ski lock, walking, the on-foot lean.
- Out: an exact per-frame flame test against posed parts; the first-person camera.

## Current state

- `src/unbound/animation/body_motion_drive.hpp` `bodyMotionTarget`: airborne (neither `body.grounded` nor `presentation.structure_supported`), not ski-locked and not preparing, `root_pitch = k_air_lean_max * clamp(dot(v, h.horizontal) / k_air_lean_full_speed, -1, 1)` (`k_air_lean_max` 15 degrees); both feet are zero unless walking; `feet_level == 0` in every case but on foot.
- `src/unbound/animation/body_motion.hpp`: `FootStep{right, forward, lift, pitch}`; `torsoSkeletonPose`'s leg rule puts the ankle target at `A + T.forward * S.forward + T.right * S.right + T.up * (S.lift + foot_lift)` (the swung case, `feet_level == 0`) and solves the two-bone leg.
- `src/unbound/animation/thruster_firing.hpp/.cpp`: `buildThrusterClearance(suit, length)` is `buildThrusterClearance(suitBody(suit), suitThrusters(suit), length)` with every cell cleared whose representative direction fails `exhaustClearsPack` or `climbsPastLeg` (a file-local rule for foot pods). `thrusterPodAllows` reads `clearance.clear[index]` in the pod's bone axes and tests the flame against every other pod's posed centre.
- `src/unbound/render/entity_effects.hpp`: `SuitMeshIndices::clearance` is `std::array<ThrusterClearance, k_suits>`, filled in `render/renderer3d_impl.cpp` (`first.clearance[s] = buildThrusterClearance(suit, ...)`); `entity_effects.cpp` passes `meshes.clearance[suit_index]` to `thrusterPodPoses(state, presentation, aim, motion, clearance)` with the drawn motion.
- The clearance table has 13 cells per cube edge (`animation/thruster_clearance.hpp`), about 8.5 degrees per cell around straight down.
- Rest joints: `suitGeometry(suit).skeleton.joint[Bone::k_right_thigh]` (hip) and `[Bone::k_right_shin]` (knee); the knee sits 20 mm ahead of the hip, 435 / 475 / 505 mm below it (light / medium / heavy).

## Design

Two modules: `src/unbound/animation` (drive, firing) and `src/unbound/render` (the table's holder). No sim, wire, config or key change.

**Pose.** With `k = knee - hip` at rest (forward `k_f`, up `k_u < 0`) and tuck `phi`:

```
flightTuckStep(suit, phi) = FootStep{right 0,
                                     forward = k_f cos(phi) - k_u sin(phi) - k_f,
                                     lift    = k_f sin(phi) + k_u cos(phi) - k_u,
                                     pitch 0}
```

the knee's displacement when the thigh turns forward by `phi` about the hip. Both feet take it. Because the ankle target moves by exactly that displacement, the two-bone solution is the thigh turned by `phi` and the shin where it was, moved with the knee.

`flightTuck(root_pitch) = min(k_flight_tuck_gain * max(root_pitch, 0), k_flight_tuck_max)`.

**Firing.** `thrusterTuckedBody(suit, phi)` is the rest body with that pose applied (thighs and knee joints turned about the hips, shins, ankles and feet moved by the knee's displacement, foot pods moved with them). `buildThrusterClearance(suit, tuck_step, length)` is today's suit table built on `thrusterTuckedBody(suit, tuck_step * k_thruster_tuck_step)`. The renderer holds `k_thruster_tuck_steps` tables per suit and picks `thrusterTuckStep(suit, motion)`: the drawn motion's tuck, read back from the feet's forward step, rounded down to a step.

Probes:
- `generated/probe/flight-legs-1/` (BASE `4d8a370`): with straight legs the first thing a main's straight-down flame meets is the boot, 0.85 to 1.0 m down the flame, at 4 to 7 degrees of lean; a ski tuck (feet swinging back) is worse; the seated pose gains about half a degree of lean per degree of tuck.
- `generated/probe/flight-pose-1/` (BASE `c959a55`, with the pack prune and the foot pod move applied). Through the production `torsoSkeletonPose`, a step of `flightTuckStep(suit, phi)` on both feet gives a thigh turn of `phi` to 0.01 degrees, a shin turn of 0.00 degrees, no hip movement and no foot turn, at 10, 20, 30, 40 degrees on every suit. Exact clear lean of the worst main at tuck 0 / 10 / 20 / 30 / 40 degrees: light 4 / 9 / 14 / 18 / 23, medium 4 / 8 / 13 / 18 / 22, heavy 5 / 10 / 15 / 20 / 24. Firing by the stepped tables at every lean from 0 to 15 degrees in half degrees, straight-down world exhaust: gain 2.0 leaves dark leans (4.5 and 13 to 14.5 degrees on the light and medium), gain 2.5 and 3.0 none; in no case does a table allow a flame the exact test at the true tuck rejects. Rule fixed before the run: the smallest gain without dark or unsafe leans.

Numbers:

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_flight_tuck_gain` | 2.5 | probe `flight-pose-1` | `body_motion_drive.hpp` |
| `k_flight_tuck_max` | 40 degrees in radians | probe grid's top; 37.5 is reached at the full lean | `body_motion_drive.hpp` |
| `k_thruster_tuck_step` | 5 degrees in radians | probe `flight-pose-1` | `thruster_firing.hpp` |
| `k_thruster_tuck_steps` | 9 (0 to 40 degrees) | from the two above | `thruster_firing.hpp` |

### Public API sketch

`src/unbound/animation/body_motion_drive.hpp`:

```cpp
/// \brief How many radians the hips bend forward per radian of forward flight lean (engineering:
///   the smallest of 2, 2.5, 3 at which every main thruster fires straight down at every lean up
///   to `k_air_lean_max`).
inline constexpr double k_flight_tuck_gain = 2.5;
/// \brief The largest flight tuck, radians (40 degrees).
inline constexpr double k_flight_tuck_max = 40.0 * k_body_motion_degree;

/// \brief How far the thighs turn forward about the hips in flight at root pitch `root_pitch`
///   (radians): `min(k_flight_tuck_gain * max(root_pitch, 0), k_flight_tuck_max)`. 0 for a level
///   or backward-leaning body. Pure.
/// \pre `root_pitch` finite.
[[nodiscard]] constexpr double flightTuck(double root_pitch);

/// \brief The foot step that seats a leg of `suit` at tuck `phi`: the rest knee's displacement
///   when the thigh turns forward by `phi` about the rest hip.
/// \pre `suit` valid; `0 <= phi <= k_flight_tuck_max`.
/// \detail With `(k_f, k_u)` the forward and up components (mm) of `skeleton.joint[k_right_shin]
///   - skeleton.joint[k_right_thigh]` of `suitGeometry(suit)` (`k_u < 0`): `right = 0`, `forward =
///   k_f cos(phi) - k_u sin(phi) - k_f`, `lift = k_f sin(phi) + k_u cos(phi) - k_u`, `pitch = 0`.
///   `phi == 0` gives the zero step; `forward` and `lift` rise strictly with `phi` on the range.
///   On a motion with no root lean, no drop, `feet_level == 0` and this step on both feet,
///   `torsoSkeletonPose` turns each thigh by `phi` about its hip and keeps each shin's and
///   foot's rest orientation (the ankle moves by the same displacement as the knee). Pure.
[[nodiscard]] FootStep flightTuckStep(suit::SuitType suit, double phi);

/// \brief The tuck (radians) the feet of `motion` show: the `phi` in `[0, k_flight_tuck_max]`
///   whose `flightTuckStep(suit, phi).forward` equals `min(motion.left_foot.forward,
///   motion.right_foot.forward)` clamped to the range's step forwards; 0 when `motion.feet_level
///   != 0` or that minimum is not positive.
/// \pre `suit` valid; every field of `motion` finite.
/// \detail With `a = -k_u`, `R = sqrt(k_f^2 + a^2)`, `d = atan2(a, k_f)` and `F` the clamped
///   minimum: `phi = d - acos(clamp((F + k_f) / R, -1, 1))`. So `flightTuckOf(suit, m)` with both
///   feet `flightTuckStep(suit, phi)` and `feet_level == 0` returns `phi` (1e-9); a walking
///   stride, where one foot is behind, gives 0; only the forward steps are read. Pure.
[[nodiscard]] double flightTuckOf(suit::SuitType suit, BodyMotion const& motion);
```

`bodyMotionTarget`'s `\detail`: the flight-lean bullet gains "With that `root_pitch` (the flight rule only: not locked, not preparing, not on foot) both feet are `flightTuckStep(suit, flightTuck(root_pitch))`: the legs come forward into a seated pose with a forward lean; a backward or sideways lean leaves them straight." and the walking bullet's "Otherwise both feet are zero" becomes "Otherwise both feet are the flight rule's (zero without a forward flight lean)".

`src/unbound/animation/thruster_firing.hpp`:

```cpp
/// \brief The tuck between two clearance tables, radians (5 degrees).
inline constexpr double k_thruster_tuck_step = 5.0 * std::numbers::pi / 180.0;
/// \brief How many tuck tables a suit has: steps 0 to 8, tucks 0 to 40 degrees.
inline constexpr std::size_t k_thruster_tuck_steps = 9;

/// \brief The body and orbs of `suit` at rest with the legs seated at tuck `phi`.
struct ThrusterTuckedBody {
    std::vector<BodyPart> parts;
    std::vector<ThrusterGeometry> pods;
};

/// \brief `suitBody(suit)` and `suitThrusters(suit)`, same order and counts, with both legs at
///   tuck `phi`.
/// \pre `suit` valid; `phi` finite.
/// \detail Per side, with `H` the `k_hip_joint` part's `a`, `K` the `k_knee_joint` part's `a`,
///   `turn(p)` the point `p` turned by `phi` about the right axis through `H` (a point below `H`
///   swings forward for `phi > 0`) and `s = turn(K) - K`: the `k_thigh` part's `a` and `b` and the
///   `k_knee_joint` part's `a` and `b` become their `turn`; the `k_shin`, `k_ankle_joint` and
///   `k_foot` parts' `a` and `b` and the centres of that side's foot-role pods (`k_foot_rear`,
///   `k_foot_outer`) move by `s`; every coordinate rounded to whole mm. Every other part and pod
///   is unchanged. `phi == 0` returns the rest body and pods exactly. Pure.
[[nodiscard]] ThrusterTuckedBody thrusterTuckedBody(suit::SuitType suit, double phi);

/// \brief The table of `suit` with the legs at tuck step `tuck_step`.
/// \pre `suit` valid; `tuck_step < k_thruster_tuck_steps`; `length >= 0`.
/// \detail As `buildThrusterClearance(suit, length)` with `thrusterTuckedBody(suit, tuck_step *
///   k_thruster_tuck_step)`'s parts and pods in place of `suitBody(suit)` and
///   `suitThrusters(suit)` for the body and orb tests and for the leg rule of the foot pods; the
///   pack test is the rest one. `tuck_step == 0` equals `buildThrusterClearance(suit, length)`
///   bit for bit. For a chest-borne pod a cell clear at step `n` is clear at every later step
///   wherever only the legs blocked it (the legs only move away from the pods behind the body):
///   measured, not promised.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, std::size_t tuck_step,
                                                       MilliMeterF64 length);

/// \brief The tuck table step for a drawn tuck of `phi` radians: `min(k_thruster_tuck_steps - 1,
///   floor(max(phi, 0) / k_thruster_tuck_step + 1e-9))`. Rounded down, so the table's legs are
///   never further out of the way than the drawn ones. Pure.
[[nodiscard]] constexpr std::size_t thrusterTuckStep(double phi);
```

`src/unbound/render/entity_effects.hpp`: `SuitMeshIndices::clearance` becomes `std::array<std::array<unbound::ThrusterClearance, unbound::k_thruster_tuck_steps>, k_suits>`, `clearance[s][n]` being `buildThrusterClearance(s, n, k_thruster_flame_length_mm)`; `thrusterPodPoses`' `\pre` reads "`clearance` is `buildThrusterClearance(state.spawn.suit_type, thrusterTuckStep(flightTuckOf(state.spawn.suit_type, motion)), ...)`"; its signature is unchanged.

### Blast radius

- `body_motion_drive.hpp` (`//src/unbound/animation:body_motion_drive`): 95 dependents; additions and one changed rule. `thruster_firing.hpp` (`:thruster_firing`): 64 dependents; additions only. `entity_effects.hpp` (`//src/unbound/render:entity_effects`): 22 dependents; one member's type.
- Size: 7 files (`body_motion_drive.hpp`, `thruster_firing.hpp/.cpp`, `entity_effects.hpp/.cpp`, `renderer3d_impl.cpp`, plus any other filler of `SuitMeshIndices::clearance` the build names); two modules; about 90 coder turns.

### Derived data

- No kernel hash, snapshot version, hold table, tube table, layout or baked map: `bodyMotionTarget` and the tables are presentation.
- Start-up cost: 27 clearance tables instead of 3 (the probe built 27 inside a 2.4 s test run).
- Relation tests the pose touches (the tester's, existing): `body_motion_drive` tests that pin "both feet are zero in flight"; any test that reads a posed airborne body with a forward velocity (leaning shots, hold or arm clearance over a run with a jet). The probe did not run the suite on this change: the coder's first full run lists them, and a clearance test that fails because a hand or a held gun now meets a raised thigh is a finding to report, not a figure to relax.

## Acceptance criteria

- Airborne with a forward horizontal velocity `v` (not locked, not preparing): `bodyMotionTarget` returns both feet equal to `flightTuckStep(suit, flightTuck(root_pitch))`; with a backward or purely sideways velocity both feet are zero; grounded, locked and preparing results are unchanged from the parent commit.
- For each suit and `phi` in 10, 20, 30, 40 degrees: `torsoSkeletonPose` with that step on both feet turns the thigh by `phi` within 0.1 degrees and the shin by at most 0.1 degrees.
- `flightTuckOf(suit, m)` returns `phi` for a motion built from `flightTuckStep(suit, phi)`, and 0 for the zero motion and for a walking motion.
- `buildThrusterClearance(suit, 0, L)` equals `buildThrusterClearance(suit, L)` for every suit.
- For every suit and every forward lean from 0 to `k_air_lean_max` in half degrees, with the body pitched by the lean, the feet at `flightTuckStep(suit, flightTuck(lean))` and the table of `thrusterTuckStep(flightTuck(lean))`: `thrusterPodAllows` holds for every main thruster along the straight world-down exhaust.
- With straight legs (the zero motion) the same check fails for at least one main at 8 degrees on every suit (the tuck, not something else, is what frees them).
- The renderer builds and passes the table of the drawn motion's tuck step (`entity_effects.cpp`, `renderer3d_impl.cpp`); no other caller of `thrusterPodPoses` passes a rest table for a tucked motion.
- `tools/run_tests.sh` passes; any existing clearance test changed by the coder is named in the hand-off with its before and after figure.

## Test contract

`flightTuck`: negative, zero and positive pitch; the cap (a pitch above `k_flight_tuck_max / k_flight_tuck_gain`); monotone.

`flightTuckStep`: zero at 0; `forward` and `lift` rising with `phi`; each suit; through `torsoSkeletonPose` the thigh and shin relations above; the hip does not move; left and right equal.

`flightTuckOf`: round trip over the range; `feet_level != 0` gives 0; one foot behind gives 0; a forward step beyond the range's largest clamps to `k_flight_tuck_max`; `lift` is not read.

`bodyMotionTarget`: the equivalence classes airborne forward, airborne backward, airborne sideways, grounded walking, grounded standing, ski-locked, preparing, structure-supported; feet per class as documented; `feet_level` unchanged per class.

`thrusterTuckedBody`: rest at 0; counts and order kept; only leg parts below the hip and foot pods differ; left and right mirror; the knee's displacement equals `flightTuckStep`'s forward and lift within the rounding (1 mm).

`buildThrusterClearance(suit, step, length)`: step 0 identity; for a main thruster the straight-down cell stays clear at every step; preconditions undefined.

`thrusterTuckStep`: 0 below one step, boundaries at whole steps (a value one ulp below a boundary stays in the lower step), the cap.

Smoke: a world stepped with an agent jetting straight up while moving forward at `k_air_lean_full_speed`: the drawn motion reaches the full tuck, and `thrusterPodPoses` with the table of its step reports every main firing.

Not to be tested: the gain's and the step's values, the exact clear leans of the probe, which cells differ between tables.

## Playtest steps

- P-MOV-28 Flight pose and mains (each suit, third person from the side and from behind, then first person looking down): jet straight up from a run and while flying forward fast, hold the jet without steering. Correct: as the body leans into the flight the knees come forward and up, shins hanging parallel to the back, like sitting; the main thrusters behind the hips stay lit and their flames pass behind the heels; slowing down straightens the legs. Wrong: mains flickering or going dark while flying forward with the jet held; a flame through a boot or a foot thruster; legs snapping between straight and seated; a held gun, a hand or the hand-carried gun cutting through a raised thigh. Over: knees so high that the suit reads as curled up at moderate speed.

## Sequencing

1. `body_motion_drive.hpp`: the two constants, `flightTuck`, `flightTuckStep`, `flightTuckOf` (unused yet). Builds alone.
2. `thruster_firing.hpp/.cpp`: the two constants, `ThrusterTuckedBody`, `thrusterTuckedBody`, the stepped `buildThrusterClearance`, `thrusterTuckStep` (unused yet). Builds alone.
3. `entity_effects.hpp/.cpp`, `renderer3d_impl.cpp` and any other filler: the per-step tables and the choice by `thrusterTuckStep(flightTuckOf(suit, motion))`. With no tuck drawn yet every agent uses step 0: no picture change.
4. `bodyMotionTarget`: the flight rule sets the feet. The picture changes here.

Not in parallel with another plan on `body_motion_drive.hpp`, `thruster_firing` or `entity_effects`.

## Open questions

None. (`PLAN-foot-thruster-move` is ready with the pod positions this plan's probe used: medium rear pod at (203, -105, 115), heavy pair at (290, 15, 140) and (290, 145, 140); `generated/probe/foot-move-2/` confirms them. If that plan lands with other positions, `flight-pose-1` is re-run before this one starts.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`render:entity_effects` already depends on `animation:body_motion_drive`'s package and on `thruster_firing`; the coder adds the target dep if it is not listed).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: the raised thighs against the hands, held guns, the hand carry and the forearm armour at any view pitch (no probe; the existing clearance tests and P-MOV-28 are the check); the tables while the drawn motion is between two poses (the drawn feet's lift is not read back, the step is rounded down by up to 5 degrees as the margin); exhausts other than straight world-down (a forward-pointing exhaust at a large angle still finds the mains dark, which the developer accepted); the look.
