# PLAN-steep-aim-standoff: hand-held guns swing out in front of the body at steep pitch

Status: in-progress (STOPPED 2026-09-30 at the plan's fallback 3, waiting for a planner/developer decision: with the standoff applied the right hand cannot reach the grip, see ISSUES "Steep-aim-standoff stopped" and run log 2026-09-30-body-series O2; branch `worktree-agent-a752d07dc261b9417` kept, step 1 green at its head, step 2 as `6f41f65` and its revert. Before the stop: ready, start only after PLAN-animation-split is merged, for the paths; independent of the skeleton, hands and gripper plans)
High pair: yes (it changes where rounds spawn, which the simulation, the client-authored shot check, the aim aids and the drawn weapon all read)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "looking straight up and down are core gameplay mechanics and in the current rigid setup are not possible without clipping"
- "old replays may break, we will add versioning info once the first release happend"
- Steep pitch, asked and answered 2026-09-30: "Move the firing point out": "Simulation change: as the pitch steepens, the hand, sidearm and shoulder mounts swing out in front of the body so the gun stays clear at every pitch. Level aim is unchanged. At straight up or down the muzzle moves by a few hundred millimetres, so disc-jump and straight-up shots leave from a slightly different point. Replays break."
Concept sources: `csvs/unbound - armors - public summary.csv` row "arm array": "when active the gun is held such that the human arms can aim it and pull the trigger."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A gun held in the hands no longer passes through its owner's chest, hip or head when the player looks straight down or straight up.
Today the firing point turns about the shoulder line on a lever of a few centimetres, so at straight down the gun stands inside the right side of the torso; the code's own contract says "downward aims may clip" and checks only 0 to +45 degrees.
The firing point gains a forward standoff that grows with the square of the aim's vertical component: nothing changes at level aim, and at straight up or down the gun stands in front of the body with room for the hand on its grip.

## Scope

- In:
  - `unbound/modelling/suit/suit_geometry.hpp`: a per-suit, per-mount steep standoff (integer mm), derived from the body proportions and the weapon class sizes.
  - `src/unbound/physics/weapon_pose.hpp` `firingPoint`: the standoff applied for the hand and the sidearm mount.
  - The clearance contract of `firingWeaponPose` for hand-held guns extended to every pitch from -89 to +89 degrees.
- Out (non-goals and follow-ups):
  - The two shoulder mounts and the throw point keep their motion exactly (standoff zero). At straight down their lever already puts them in front of the body; at straight up they tip back over the shoulder, which is left as it is.
  - No change to the aim model (`weaponAim`, `roundDirection`, the elevation cap), to `k_suit_geometry_inputs`' firing offsets, or to any body proportion.
  - No body motion. The head and torso following the look is the body-motion plan.
  - No wire-format, map-format or config change.

## Current state

- `physics/weapon_pose.hpp` `firingPoint(state, aim_dir, mount)`: for every mount but `k_throw`, `pivot + b.right * o.right + b.up * (o.up + e - s) + b.forward * o.forward` with `pivot` on the capsule axis at `shoulder_up`, `b = detail::aimBasis(aim_dir, heading.horizontal)`, `o = firingOffset(suit, mount)`, `e` the eye height and `s = shoulder_up`. Its Doxygen promises that the point keeps its distance to both shoulder joint centres over pitch (`FiringPointTest.NonThrowMountsKeepTheirDistanceToBothShoulderJointsOverPitch`).
- Callers, all through this one function: `firingWeaponPose`, `heldWeaponPose`, `muzzlePoint`, `grappleMuzzlePoint`, `throwOrigin` (weapon_pose.hpp); `physics/world_step.cpp`, `physics/projectile.cpp`, `physics/action_gate.cpp` (the client-authored shot check); `physics/ballistic_aim.hpp`; `src/unbound/preview/`; the animation package's arm, hand-over and carrier poses; both renderers.
- `firingWeaponPose`'s clearance contract: "developer 2026-09-28; downward aims may clip", pitches in [0, +45] degrees, checked by `animation/weapon_clearance_test.cc` `FiringWeaponPoseClearanceTest.NoHeldWeaponEntersItsOwnBodyAtLevelAndUpwardAims`.
- Reach: `animation/human_arm_pose_test.cc` `HumanArmReachTest.TheRightShoulderReachesTheGripOfEveryHandHeldWeaponAtEveryPitch`.
- `unbound/modelling/suit/suit_geometry.hpp`: `SuitGeometry`, `makeSuitGeometry`, `firingOffset`, `firingMount`; `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponClassTarget` (class envelopes), `k_weapon_trigger_half_extents`.
- The mounts and who uses them (`firingMount`): `k_sidearm` side-arm carrier; `k_hand` small and medium carriers; `k_left_shoulder` large carrier; `k_right_shoulder` arm slot and grapple; `k_throw` thrown items.
- STATUS.md sections "PLAN-held-weapon-poses", "PLAN-weapon-muzzle-alignment". ISSUES.md: no entry names the downward clipping; the contract sentence is the record.

## Design

### The rule

At a vertical aim the gun's barrel line is parallel to the capsule axis. Its distance in front of the shoulder line is `lift = o.up + e - s` at straight down and `-lift` at straight up (30 to 70 mm for the hand and sidearm mounts). The standoff moves that line to where the gun, the trigger box under it and the hand around the trigger box clear the front of the body.

For the mounts `k_hand` and `k_sidearm` of a suit, with `p` its `body_proportions` (integer mm):

- `held_half_up`: the `up` half extent of the largest class the mount's carriers hold: `weaponClassTarget(k_side_arm).up` for `k_sidearm`; for `k_hand`, `weaponClassTarget(k_medium).up` when the suit has a medium carrier (`capacity.medium > 0`), else `weaponClassTarget(k_small).up`.
- `clear = held_half_up + 2 * k_weapon_trigger_half_extents.up + k_steep_aim_margin`.
- `lift = o.up + eye_height - p.shoulder_up`.
- `down = max(0, p.chest_half.forward + clear - lift)`.
- `up = max(0, max(p.chest_half.forward, p.head_radius) + clear + lift)`.

Every other mount has `up = down = 0`.

`firingPoint` adds, for every mount but `k_throw`: `heading.horizontal * S * aim_dir.z * aim_dir.z`, with `S = up` when `aim_dir.z >= 0`, else `down`. `aim_dir.z` is the sine of the pitch, so the factor is 0 at level aim, a quarter at 30 degrees, a half at 45 degrees and 1 at straight up or down, with zero slope at level.

### Numbers

| Value | Where | Source |
|---|---|---|
| `k_steep_aim_margin` = 20 mm | `suit_geometry.hpp` | engineering: the gap between the hand around the grip and the chest front |
| `2 * k_weapon_trigger_half_extents.up` (80 mm) | the rule | the trigger box hangs that far under the gun, toward the body at a vertical aim, and the hand is around it |
| class `up` half extents 54 / 80 / 95 mm | `weaponClassTarget` | existing class envelopes (developer 2026-09-29, 2026-09-30) |
| the square of `aim_dir.z` | `firingPoint` | engineering: smooth, exactly zero effect at level aim, needs no trigonometric call |

Resulting standoffs with the proportions of PLAN-human-proportions (derived, for orientation only; they follow whatever the table holds):

| Suit | `k_hand` down / up | `k_sidearm` down / up |
|---|---|---|
| Light | 270 / 340 | 209 / 349 |
| Medium | 285 / 405 | 239 / 369 |
| Heavy | 315 / 455 | 279 / 409 |

### What changes for the player and the simulation

- Level aim: nothing.
- Steeper aims: the muzzle of a side arm, small or medium gun moves forward by the standoff times the squared sine of the pitch. Rounds still fly from the muzzle through the aim target (`roundDirection`), so they converge on the crosshair as before; close to the feet the round now arrives at a slant from in front.
- First person: looking down, the gun sits further up the screen than before (it is further in front of the body).
- The client-authored shot check, the ballistic aim, the trajectory preview and the marker laser read the same `firingPoint` and stay consistent.
- `replay_test` replays within one build and must pass. Recorded replays from before diverge (accepted by the developer).

### Files and dependency direction

- `suit_geometry.hpp`: `k_steep_aim_margin`, `SteepStandoff`, `derivedSteepStandoff`, `SuitGeometry::steep` (one entry per `FiringMount`), filled by `makeSuitGeometry`; `firingSteepStandoff`; `static_assert`s. Integer only; it already includes `weapon_geometry.hpp` through `:suit -> :weapon`.
- `weapon_pose.hpp`: `firingPoint` and its Doxygen; `firingWeaponPose`'s clearance paragraph.
- No new target, no new edge.

### Fallbacks

The clearance criterion decides. If it fails at some pitch for some suit and weapon:

1. Raise `k_steep_aim_margin` in steps of 10 mm, at most to 100 mm.
2. If it still fails only at intermediate pitches (between 20 and 70 degrees either way), change the blend factor from `z^2` to `z^2 * (2 - z^2)` (`z = aim_dir.z`; still 0 with zero slope at level and 1 at vertical, three quarters at 45 degrees), reset the margin to 20 and repeat step 1.
3. If `HumanArmReachTest.TheRightShoulderReachesTheGripOfEveryHandHeldWeaponAtEveryPitch` fails, or the clearance still fails: stop and report the suit, weapon, pitch and the overlap or the missing reach. Do not shorten a firing offset, exempt a weapon or narrow the pitch range.

Whatever was applied is written into the Doxygen and the handover.

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp

/// \brief The gap the steep-aim rule keeps between the hand on a gun's grip and the front of the
///   body at a vertical aim.
inline constexpr MilliMeterI32 k_steep_aim_margin = 20 * mm;

/// \brief How far a firing mount stands out in front of the shoulder line at a vertical aim, in
///   addition to its own lever: `up` at straight up, `down` at straight down. Never negative.
struct SteepStandoff {
    MilliMeterI32 up;
    MilliMeterI32 down;
    constexpr bool operator==(SteepStandoff const&) const = default;
};

/// \brief The standoff of a mount with firing offset `offset` on a body `p` whose eye is
///   `eye_height` above the feet, for a held gun whose envelope is `held_half_up` high (half
///   extent). Pure, integer arithmetic.
/// \detail `clear = held_half_up + 2 * k_weapon_trigger_half_extents.up + k_steep_aim_margin`;
///   `lift = offset.up + eye_height - p.shoulder_up`; `down = max(0, p.chest_half.forward + clear -
///   lift)`; `up = max(0, max(p.chest_half.forward, p.head_radius) + clear + lift)`.
///   So at straight down the barrel line is `max(lift, p.chest_half.forward + clear)` in front of
///   the shoulder line, and at straight up `max(-lift, max(p.chest_half.forward, p.head_radius) +
///   clear)`.
/// \pre `held_half_up >= 0`.
[[nodiscard]] constexpr SteepStandoff derivedSteepStandoff(BodyProportions const& p,
                                                           MilliMeterI32 eye_height,
                                                           FrameOffsetMm offset,
                                                           MilliMeterI32 held_half_up);

/// \brief `suitGeometry(t).steep[m]`.
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
/// \detail `k_sidearm`: `derivedSteepStandoff(body_proportions, eye_height, firing[k_sidearm],
///   weaponClassTarget(k_side_arm).up)`. `k_hand`: the same with `firing[k_hand]` and
///   `weaponClassTarget(c).up`, `c = k_medium` when `describe(t).capacity.medium > 0`, else
///   `k_small`. `k_left_shoulder`, `k_right_shoulder`, `k_throw`: `{0, 0}`.
///   Per suit (static_asserted): both values of `k_hand` and `k_sidearm` are > 0.
[[nodiscard]] constexpr SteepStandoff firingSteepStandoff(suit::SuitType t, FiringMount m);
```

```cpp
// src/unbound/physics/weapon_pose.hpp  (the changed and added sentences of firingPoint's Doxygen)

/// \brief The world point a round, cast or throw of `state`'s suit leaves from at `mount`.
///   `k_throw`: unchanged. Every other mount: `pivot + b.right*o.right + b.up*(o.up + e - s) +
///   b.forward*o.forward + h.horizontal * S * aim_dir.z^2` with `h =
///   detail::headingBasis(aim_dir)`, `T = firingSteepStandoff(state.suit_type, mount)` and `S =
///   T.up` when `aim_dir.z >= 0`, else `T.down` (mm); `pivot`, `b`, `o`, `e`, `s` as before.
/// \pre `aim_dir` unit; `mount != FiringMount::k_count`; `state.suit_type` valid.
/// \detail For a level aim (`aim_dir.z == 0`) the standoff term is zero: every mount gives exactly
///   the point it gave without it (for the aim `(1, 0, 0)`: `eye + (o.forward, -o.right, o.up)`).
///   The point is continuous in `aim_dir`, including through level.
///   With `F` the result and `Q = F - h.horizontal * S * aim_dir.z^2`: for two aims of the same yaw
///   whose `|aim_dir.z| <= k_weapon_pose_near_vertical_dot`, the distance from either shoulder
///   joint centre to `Q` is the same (the mount without its standoff turns about the shoulder
///   line). For the mounts with a zero standoff (`k_left_shoulder`, `k_right_shoulder`) `F == Q`.
///   At a vertical aim `(0, 0, -1)` the point lies `lift + T.down` in front of the capsule axis
///   along `h.horizontal`, and at `(0, 0, 1)` `T.up - lift`, with `lift = o.up + e - s` (the
///   heading being `headingBasis`'s fallback there).
///   Translating `state.body.position` translates the result by the same vector. The `k_throw`
///   and heading statements are unchanged.
[[nodiscard]] inline Vec3<Length> firingPoint(PlayerState const& state, Vec3<double> const& aim_dir,
                                              FiringMount mount);
```

`firingWeaponPose`'s clearance paragraph becomes:

```cpp
///   Clearance contract: for every suit and every carrier class `c` of `k_side_arm`, `k_small` and
///   `k_medium` that suit has, every weapon `w` whose category ranks `<= c`, held at the mount
///   `firingMount(c)`, at every view pitch in [-89, +89] degrees with the target on the view ray
///   at least 10 m from the eye: no point of any part of `weaponPartPoses(pose, w, spin, 0, 0)` at
///   any `spin`, except its trigger box, lies strictly inside any part of `bodyPartPoses(state,
///   aim.frame)` other than the arm parts that hold the weapon (upper arm, elbow joint, forearm
///   and the wrist-end part). For `c = k_large` and `c = k_arm` (the railgun) the same holds at
///   view pitches in [0, +45] degrees, as before.
```

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. `firingSteepStandoff(t, m)` is `{0, 0}` for the two shoulder mounts and the throw, positive in both fields for the hand and the sidearm mount, and equals `derivedSteepStandoff` of the suit's own data.
2. At level aim `firingPoint` returns exactly what it returned before, for every mount.
3. For the hand and the sidearm mount, the barrel line at straight down is at least `chest_half.forward + clear` in front of the capsule axis, and at straight up at least `max(chest_half.forward, head_radius) + clear`.
4. The clearance contract of `firingWeaponPose` holds for every side arm, small and medium gun the suit can carry at view pitches -89 to +89 in steps of at most 5 degrees.
5. The right hand reaches the grip of every hand-held gun at those pitches (`HumanArmReachTest`).
6. `muzzlePoint` still equals the drawn muzzle of `firingWeaponPose` at every pitch (the existing muzzle-alignment tests pass unedited).
7. The shoulder mounts and `throwOrigin` return exactly what they returned before at every aim.
8. `unbound/modelling` gains no dependency and no floating point; `bazel build //...`, `tools/run_tests.sh` (including `replay_test`) and `scripts/dependency-graph.sh --check` pass.
9. Pictures at 1280x720 and 1920x1080, side view, each suit holding its default side arm and its largest hand-held gun, at pitches -89, -60, -30, 0, +30, +60, +89: the gun is outside the body in every picture, and the 0 degree picture matches the one from before the change.

## Test contract

Relations only; no standoff value as a literal.

- `derivedSteepStandoff` (`//unbound/modelling:suit_geometry_test`):
  - the formulas recomputed from the arguments;
  - classes: `lift` below, equal to and above `chest_half.forward + clear` (then `down` is positive, zero, zero); `lift` negative enough that `up` clamps to zero; a body whose head radius exceeds its chest depth and one where it does not;
  - both results never negative; constant-expression use.
  - `held_half_up < 0` is undefined, not tested.
- `firingSteepStandoff`: criterion 1 for every suit and mount; the class rule for `k_hand` follows the suit's medium capacity. `FiringMount::k_count` is undefined, not tested.
- `firingPoint` (`//src/unbound/physics:weapon_pose_test`), for every suit and mount:
  - level aims at several yaws equal the no-standoff formula exactly;
  - the `Q` relation (distance to both shoulder joint centres constant over pitch, within the near-vertical band);
  - shoulder mounts: `F == Q`;
  - the two vertical aims: the stated distance in front of the axis, and finite values;
  - continuity: a fine pitch sweep from -89 to +89 has no step larger than the sweep's own resolution allows, including across level;
  - translation; heading covariance (rotating the aim's yaw rotates the point about the vertical through the feet).
  - A non-unit `aim_dir` is undefined, not tested.
- `firingWeaponPose` clearance (`//src/unbound/animation:weapon_clearance_test`): criterion 4 as stated; the large and arm classes at [0, +45] as before.
- Existing suites the coder changes and lists: `FiringPointTest.NonThrowMountsKeepTheirDistanceToBothShoulderJointsOverPitch` (restated on `Q`), `FiringWeaponPoseClearanceTest.NoHeldWeaponEntersItsOwnBodyAtLevelAndUpwardAims` (extended range for the hand-held classes). A test that compares a steep-aim muzzle position against a literal is a tuning pin: replace the literal with the relation or delete it, and list it.
- Smoke scenario: for each suit a world from `testing/map_fixtures.hpp`, one agent on flat ground with a hand-held gun, its view pitched straight down (the elevation cap applies), fires through `stepWorld`: the projectile's spawn position equals `muzzlePoint` of that tick, lies in front of the capsule axis by more than `chest_half.forward`, and the round's direction passes within its documented tolerance of the aim target. The same looking straight up.
- Must not be tested: the standoff numbers, the margin, which blend factor is used beyond the properties above (zero and zero slope at level, full at vertical, continuous), picture content.

## Playtest steps

1. `./play`, local game, third person (Z), each suit. Hold the side arm, then a small and a medium gun. Look slowly from straight down to straight up.
   - Correct: the gun swings out in front as the look steepens and never enters the chest, hip, legs or head; at level it sits exactly where it did.
   - Wrong: a jump in the gun's position at any pitch; the hand losing the grip; the gun inside the body.
   - Over-corrected: the gun visibly far from the body at moderate pitch (it should be half-way out at 45 degrees).
2. First person: look straight down with a disc launcher and disc-jump. It should feel as before; the gun sits higher on the screen. Note if the jump height or the self-damage feels different.
3. Stand against a wall, look straight up and fire: the round leaves in front of the face, not inside the wall; note any shot that is swallowed by the wall where it was not before.
4. Heavy with a large weapon and any suit with the arm railgun: they move exactly as before at every pitch.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `k_steep_aim_margin`, `SteepStandoff`, `derivedSteepStandoff`, `SuitGeometry::steep`, `firingSteepStandoff`, their `static_assert`s and tests. Nothing reads them yet.
2. `firingPoint` applies the standoff, with its Doxygen and its rewritten tests; the clearance test's extended range and `firingWeaponPose`'s paragraph in the same commit (the old range would pass either way, the new one needs the standoff).
3. Fallbacks if needed; literal pins; gates; pictures.

Not parallel with any plan that edits `suit_geometry.hpp`, `physics/weapon_pose.hpp` or `animation/weapon_clearance_test.cc`. It can run before or after the hands and gripper plans; if it runs before PLAN-human-hands, that plan's exempt part is still named `k_hand`.
The art critic judges criterion 9's pictures after the reviewer.

Orchestrator write-back: STATUS.md, PLAYTEST.md (the four steps), MAP.md (`modelling` paragraph: `firingSteepStandoff`).

## Out of scope / follow-ups

- The shoulder mounts above +45 degrees: they tip back over the shoulder toward the pack and the stowed guns; measure once the body-motion plan has landed and decide whether they need a rule of their own.
- Downward aims of the large and arm classes are geometrically in front of the body (their lever is 280 to 515 mm); the promise for them stays [0, +45] until measured.
- The head and torso following the look (body-motion plan).
- A wall in front of the body at steep pitch is now closer to the muzzle; if playtest step 3 shows swallowed shots, the spawn sweep gets its own plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (no edge is added).
- [x] Simulation invariants in GUIDELINES.md hold (`firingPoint` stays a pure function of state and aim; the table data is integer; rounding stays at the existing boundary; no wall clock, RNG or I/O).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
