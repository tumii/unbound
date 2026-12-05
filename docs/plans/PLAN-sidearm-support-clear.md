# PLAN-sidearm-support-clear: the side-arm support hand leaves the gun body; hand contacts recorded

Status: replan (back to the planner; the developer held the branch)
Pair: low
Backlog source: docs/plans/PLAN-RUNWAY-sidearms.md, piece SA-6b (the side-arm runway stands in for a backlog draft; decisions with the developer 2026-12-05)
Concept sources: guidance/unbound - weapons - public summary.csv and guidance/unbound - armors - public summary.csv, side-arm rows (side arms are held in hand and carried on the forearm); no deviation file touches them. Presentation only: no concept number changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Replan finding (first coder run)

Branch `worktree-agent-a91abfc68f40abfd4` (held, not merged): `1bad491` the 15 mm drop, `a663471` the Doxygen half (bar-angle bullet, accepted contacts, both issue files and links removed). Step 3 failed:
- `hold_search_test` (side-arm class): 35 `holdUnyieldingFailure`s, support margin below `k_hold_support_margin_min_mm` (50 mm) on key rows, all 7 side arms: light -30 50.0, 0 45.6, +30 46.9; medium -30 49.8, +30 45.6. `--hold --class side --report`: `light side hard 21`, `medium side hard 14`, heavy 0; the 11 residuals unchanged.
- `held_search_test` `LightSteadySearchTest.IsWhatTheTableHolds`: lower bound -75 instead of -70 for revolver, shotgun, thumper, ball_launcher, imploder_xs.
- `support_hold_test`: 5 cases that pin the light pistol's left palm at level aim to `supportHandTarget` exactly; at yaw 0 the light is eased (w 0.978), against `humanArmPoses`' "w == 1 ... on every suit at level aim".
- Pistol `supportMargin` at yaw 0 after the drop: light -20 55.5, -5 50.5, 0 45.6, +5 57.5, +20 65.4, +40 20.8; medium -40 -10.9, -20 57.4, 0 55.9, +20 63.4, +40 15.9; heavy 101 to 141.
`sidearm-contact-7` measured depth and the `k_support` share at yaw 20 only; a new placement probe has to check the 50 mm key-row rule, the steady intervals and the level-aim `w == 1` at yaw 0 together with the depth.

## Goal

When the player holds a side arm in both hands, the left support fist sits 7 to 11 mm inside the gun's body on every suit and side arm. This is a standing clip, visible for as long as the gun is held. Lowering the support palm 15 mm takes the fist out of the gun body.

The plan also closes the side-arm hand-contact issue: the transient contacts the developer accepted are written into the headers. And it states the snap pose's bar-direction promise that ISSUE 26-12-01-09 asks for.

## Scope

- In:
  1. `supportHandTarget` places the support palm `k_support_palm_drop` (15 mm) lower along `-grip_box.up`. The new constant lives in `steady_hold.hpp`.
  2. `supportHandTarget` and `humanArmPoses` promise in their Doxygen that the settled support hand clears the gun's parts other than its grip.
  3. `sidearmSnapPose` promises that its bar direction meets `sidearmArmourExit`'s precondition with at least 45 degrees of room. ISSUE 26-12-01-09 is closed: delete the file and its link.
  4. The accepted side-arm hand contacts are written into the Doxygen of `sidearm_hand.hpp` and `forearm_mount.hpp`. ISSUE 26-11-29-06 is closed: delete the file and its link.
  5. If the hold report's side-arm residuals change, `k_hold_cover_residuals` is updated (conditional; see Sequencing step 4).
- Out (non-goals and follow-ups):
  - The left fist's fingers still pass through the right hand (about 13 mm, the right finger's full thickness) and the left thumb through the grip (up to 15 mm). The fist curls straight into them, wherever the palm sits (probes `sidearm-contact-4` and `-5`). Fixing it needs a support finger shape, a curl search of its own. The orchestrator files it as an issue at merge (see "For the orchestrator").
  - The transient hand-over contacts are accepted and only recorded:
    - the open thumb;
    - the left hand while the gun turns;
    - the reach through the resting gun;
    - the heavy's put-away to its large gun;
    - the XS limbs.

    Do not change any timing, thumb curl or left-hand rule.
  - No change to `k_support_tilt_deg`, `k_support_hand_gap`, the support grip (`k_fist`), `supportMargin`'s formula, `k_steady_pitch_intervals`, `k_hold_curves` or any hold row.
  - SA-4c (the heavy's stance), the tube-gun wrist and the fork's look (ISSUE 26-12-01-08) are other runway pieces.

## Current state

- `src/unbound/animation/steady_hold.cpp:110` `supportHandTarget` places the palm as follows:
  ```
  palm = gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * (2 t + k_support_hand_gap)
  ```
  - `t` is the index half thickness.
  - `forward` is tilted up from the barrel by `k_support_tilt_deg` (25).
  - `up = -grip_box.right`, and the grip is `k_fist`.
  - The Doxygen (`steady_hold.hpp:157-171`) promises the palm is "level with it [the right palm] along `grip_box.forward` and `grip_box.up`".
  - `supportMargin` (`steady_hold.cpp:123`) measures the reach to that target's wrist.
  - `settledHoldTargets` (`human_arm_pose.cpp:70-88`) eases the left hand onto the support by `min(steadyWeight(supportMargin), steadyPitchWeight)`. The hold is `k_support` when the weight is >= 1/2.
- Today the settled support fist cuts the gun body:
  - probe `sidearm-contact-3` (BASE da9f65b), on a 2 mm lattice: the left hand's deepest point in the gun's non-grip parts is 6.9 to 10.8 mm, mostly the index proximal box (hand part 3) in part 0;
  - probe `sidearm-contact-6`, on a 1 mm lattice and a 5-degree pitch grid: 10.82 mm, heavy impaler XS at pitch 15.
- `support_hold_test.cc` pins the palm placement relation in `SupportHandTargetTest.ThePalmLiesBesideTheRightPalmOnTheGunsLeftBeyondTheRightFingers` (line 161). The tester updates that test.
- `src/unbound/animation/sidearm_hand.hpp:164-209` `sidearmSnapPose` builds the ring with `q` = `k` minus its `unit(A' - P)` component, and passes `q` to `sidearmForkWidths`. That needs `sidearmArmourExit`'s cone precondition, which no header promises (`\todo ISSUE 26-12-01-09` at line 206).
- The hand contacts of ISSUE 26-11-29-06 (`docs/issues/low-26-11-29-06-sidearm-hand-contacts.md`; code link `src/unbound/render/entity_effects.hpp:1093`) were measured on today's tree.
  - Probes `sidearm-contact-1` to `-3` (BASE da9f65b):
    - draws and put-aways to and from the melee slot and every tube slot;
    - 3 suits × 7 side arms × pitch -45/0/45;
    - 1 ms steps;
    - hand boxes against the drawn parts with the production fold.
  - The developer accepted every transient contact (2026-12-05):
    - **C1, right thumb, open:** the open `k_open` thumb passes through the side arm's body above the grip on every side arm. This happens while the hand closes in the draw's settle [3/5, 1) and while it opens in the put-away [2/15, 1/6). On the arc [3/10, 3/5) it also cuts the arriving shotgun and thumper.
      - A thumb opened toward the palm side (`k_cradle`'s) clears the settle and the opening, but stands in the gun's arc on every side arm: 17 to 45 mm (`sidearm-contact-3`).
      - A lifted thumb sweeps through the body on its way to the grip.
    - **C2, left hand while the gun turns:** the left hand is still on, or arriving at, the support while the gun turns in the right hand. This is the put-away's straighten and open [0, 1/6) and the draw's settle [3/5, 1). Riding the left hand rigidly with the right one did not clear it (`sidearm-contact-3`, variants 1 and 2).
    - **C3, reach through the resting gun:** at the start of a draw from a tube gun or at high pitch, the right palm passes through the resting side arm in the first 10 ms of the reach.
    - **C4, heavy's put-away to its large gun:** the leaving right palm passes through the side arm on its way back, around 34 to 38 ms.
    - **C5, settled tube hold:** a settled small- or medium-tube hold's right hand touches a resting shotgun or thumper, at most 5 mm on all suits (`sidearm-contact-1` H rows). Toward a tube gun, the palm that has just left brushes the resting gun's muzzle and receiver, which is the same contact.
    - **C6, XS limbs:** the impaler XS' and imploder XS' half-folded limbs pass through the right palm on the arc. This is around 24 to 25 ms of the draw and 34 ms of the put-away.
- STATUS: `docs/status/animation.md` covers this in the "Left-hand support on side arms" and "Side-arm link" bullets.

## Design

Module: `//src/unbound/animation` only, plus one Doxygen `\todo` line removed in `//src/unbound/render:entity_effects`. There is no new dependency edge, nothing sim-visible, no wire change and no threading.

### Probe results the numbers come from

All of these use BASE `da9f65b`; the cumulative patch and output are in `generated/probe/sidearm-contact-<n>/`. The measure is the deepest lattice point of any left-hand box inside a gun part:
- a box part as its box;
- a cylinder or frustum as the cylinder of its larger radial half extent.

`sidearm-contact-7`, a drop sweep. It used a 1 mm lattice and pitch -60..60 step 5 at yaw 20, on every suit and side arm, over the samples where the left hold is `k_support`. The gun parts are `weaponPartPoses(box, w, 0, 0, 0, k_side_arm)` without the trigger part, and without the pistol's last part (its seated magazine):

| drop (mm) | max depth (mm) | support samples (of 392 at drop 0) |
|---|---|---|
| 0 | 10.82 | 392 |
| 10 | 0.82 | 385 |
| 12.5 | -1.68 | 378 |
| 15 | -4.18 | 378 |
| 20 | -9.18 | 378 |

- **Choice:** 15 mm is the smallest drop with at least 2 mm of clearance under a 1 mm bound. The decision rule was fixed before the run, and the developer chose 15 mm.
- **Cost:** the light suit's left hold falls from `k_support` to eased `k_ready` at view pitch -40 and +40 on every side arm. Those are 14 samples at the band edge, where the reach margin already eases the hand off today. Medium and heavy lose none.
- **Sanity:** round 6 and round 7 reproduce each other (392 / 10.82; 378 / -9.18).

`sidearm-contact-6`, the bar angle. It sampled `sidearmSnapPose` on settled side-arm hold arms (zero motion):
- every suit and side arm;
- pitch -60..60 step 5;
- `s` 0..1 step 0.05.

The angle between `q` and the line of `H.axis` (rest frame), minus the cone half-angle `atan(|m|)`, is at least 52.18 degrees (heavy pistol, pitch -60, `s = 1`). So the plan promises more than 45 degrees.

### Numbers

| Constant | Value | Lives in | Source |
|---|---|---|---|
| `k_support_palm_drop` | `15.0 * mm` (`MilliMeterF64`) | `src/unbound/animation/steady_hold.hpp`, beside `k_support_hand_gap` | Engineering, probe `sidearm-contact-7`, chosen by the developer |
| Clearance bound in the promise | 1 mm | Doxygen | Measured -4.18 mm, so 5.18 mm of margin |
| Bar-angle room in the promise | 45 degrees | Doxygen | Measured 52.18 degrees |

### Public API sketch

`src/unbound/animation/steady_hold.hpp`. Add after `k_support_hand_gap`:

```cpp
/// \brief How far the supporting left palm sits below the gripping right palm along the side
///   arm's `up` (mm): so the closed left fist stays out of the gun's body above the grip.
///   Engineering.
inline constexpr MilliMeterF64 k_support_palm_drop = 15.0 * mm;
```

Replace the Doxygen of `supportHandTarget`. The signature is unchanged:

```cpp
/// \brief The left hand's support target on the side arm `weapon` whose grip box is `grip_box`
///   (`settledHoldTargets`' `targets.grip_box`): `forward = grip_box.forward cos(phi) +
///   grip_box.up sin(phi)` (`phi = k_support_tilt_deg` in radians), `up = -grip_box.right`, palm
///   `gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * (2 t + k_support_hand_gap)
///   - grip_box.up * k_support_palm_drop` (`t = suitHand(suit).digits[index].half_thickness`, the
///   right hand's fingers and the gap lying between the trigger box's left face and the left
///   palm), wrist `palm - forward * wristToPalm(suit)`, grip `k_fist` (`handFromWrist`). Reads only
///   `grip_box`'s centre and axes; moves rigidly with it. Its palm lies on the gun's left (`dot(palm
///   - right palm, grip_box.right) < 0`, `right palm = gripPalmPoint(grip_box, weapon, suit,
///   k_right)`), at `2 (k_weapon_trigger_half_extents.right + palm_half.up) + 2 t +
///   k_support_hand_gap` from the right palm along `-grip_box.right`, level with it along
///   `grip_box.forward` and `k_support_palm_drop` below it along `grip_box.up`. Pure.
/// \pre `weapon::describe(weapon).category == k_side_arm`; `grip_box`'s axes unit and orthogonal;
///   `suit` valid.
/// \detail On the game's settled support holds the closed left hand clears the gun's body: for
///   every suit, every side arm `w` in the side-arm slot, the settled hold (`slotSwitchProgress ==
///   1`, the side-arm slot current, no reload, no laser), zero body motion and view pitch in [-60,
///   60] degrees, wherever `humanArmPoses(state, aim, now).left.hold == k_support`: no point of any
///   box of `humanHandPoses(state, aim, now).left` lies more than 1 mm inside any part of
///   `weaponPartPoses(heldWeaponPose(state, aim), w, 0, 0, 0, k_side_arm)` other than its trigger
///   part (the part centred on `triggerGripPoint(heldWeaponPose(state, aim), w)`) and, for
///   `k_pistol`, its last part (the seated magazine); a cylinder or frustum part counts as the
///   cylinder of its larger radial half extent. The left fingers still pass through the right
///   hand and the trigger part (the fist curls into them).
/// \todo ISSUE <new id, filed by the orchestrator> Side-arm support fingers pass through the right hand and the grip
[[nodiscard]] detail::HandTarget supportHandTarget(suit::SuitType suit,
                                                   WeaponBoxPose const& grip_box,
                                                   weapon::WeaponType weapon);
```

- The `\todo` line is added by the orchestrator when it files the issue, not by the coder (see "For the orchestrator"). The coder writes the Doxygen without the `\todo` line.
- `supportMargin`'s Doxygen is unchanged. It already reads the wrist of `supportHandTarget`.

`src/unbound/animation/steady_hold.cpp`, `supportHandTarget`. The palm becomes:

```cpp
    Vec3<Length> const palm = gripPalmPoint(grip_box, weapon, suit, BodySide::k_left) -
                              grip_box.right * ((2.0 * finger) + k_support_hand_gap) -
                              grip_box.up * k_support_palm_drop;
```

`src/unbound/animation/sidearm_hand.hpp`, `sidearmSnapPose`:
- In the "On the game's arms" list, after the second bullet (`no sample of the gun's parts ...`), add this bullet:
  ```
  ///   - the bar direction `q` (`unit(ring.points[1] - ring.points[0])`, see `sidearmRing`) meets
  ///     `sidearmArmourExit`'s precondition with room: with `F = right_forearm`, `v = (dot(q,
  ///     F.right), dot(q, F.forward), dot(q, F.up))` and `H`, `m` as there, the angle between `v`
  ///     and the line of `H.axis`, `acos(|dot(v, H.axis)|)`, exceeds the cone's half-angle
  ///     `atan(|m|)` by more than 45 degrees.
  ```
- Delete the line `/// \todo ISSUE 26-12-01-09 Snap pose bar direction meets the armour-exit precondition unproven`.

Accepted contacts. Doxygen only, no code change. Append these sentences to the existing `\brief` text of each declaration, before its `Pure.`, or at the end where there is no `Pure.`:

- `sidearmDrawArcShare` (C1 arc, C6):
  > On the arc the open right thumb cuts the arriving shotgun's and thumper's receivers, and the impaler XS' and imploder XS' half-folded limbs pass through the right palm (accepted).
- `sidearmDrawGripOpenShare` (C1 settle):
  > While the hand closes on [`k_sidearm_draw_arc_end`, 1) the thumb, opened flat away from the palm (`k_open`), passes through the side arm's body above the grip on every side arm (accepted; a thumb opened toward the palm side instead stands in the gun's arc).
- `sidearmPutAwayOpenShare` (C1 opening):
  > While the hand opens on [`k_sidearm_straighten_end`, `k_sidearm_open_end`) its thumb passes through the side arm's body above the grip (accepted).
- `k_sidearm_swing_back_end` (C2):
  > While the right hand straightens and opens the gun ([0, `k_sidearm_open_end`)) the left hand is still leaving the support, and on the draw it eases onto the support while the gun settles; the turning gun passes through the left hand meanwhile (accepted).
- `k_sidearm_reach_end` (C3):
  > A draw starting from a tube gun's grip or at a high view pitch takes the right palm through the resting side arm early in the reach (accepted).
- `k_sidearm_leave_start` (C4, C5 part):
  > The leaving palm brushes the resting gun's muzzle and receiver on a put-away toward a tube gun, and on the heavy's put-away to its large gun it passes through the side arm on its way back to the forearm (both accepted).
- `src/unbound/animation/forearm_mount.hpp`, `sidearmRestBox` (C5):
  > A settled small- or medium-tube hold's right hand touches a rested shotgun or thumper by at most 5 mm (accepted).

`src/unbound/render/entity_effects.hpp`: delete the line `/// \todo ISSUE 26-11-29-06 Side-arm hand contacts left`. Nothing else in that file changes.

### Blast radius

| Changed header | Target | Dependents (`rdeps`) |
|---|---|---|
| `steady_hold.hpp`, `sidearm_hand.hpp` | `//src/unbound/animation:human_arm` | 194 |
| `forearm_mount.hpp` | `//src/unbound/animation:forearm_mount` | 196 |
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 26 |
| `hold_table.hpp` (only if step 4 applies) | `//unbound/modelling:hold_table` | 588 |

Of 1771 targets, steps 1 to 3 rebuild about 200. Step 4 is conditional and has its own commit.

Size: 5 source files, plus 2 issue files deleted (plus `hold_table.hpp` if step 4 applies). One module and one doc line in render. About 25 coder turns.

### Derived data

- **`k_hold_cover_residuals`** (`unbound/modelling/suit/hold_table.hpp`): the side-arm samples' view cover includes the support hand. `hold_search_test` lists a residual exactly when the report finds one.
  - Today `bazel run //tools/arm_layout:search -- --hold --class side --report` prints 11 side residuals, all heavy gun-share rows at pitch -89 and -85, in 12 s (`sidearm-contact-4`). Gun share does not read the left hand, so they are expected to stay.
  - In scope: re-run the report and update only if it differs (step 4).
- **`k_steady_pitch_intervals`:** unchanged and out of scope. The intervals are pitch rows; the light's lost ±40 comes from the reach margin, not the rows.
  - If `//tools/arm_layout:held_search_test` fails, stop and report. Do not re-search.
- **Kernel hash, snapshot version, wire:** none. Everything here is presentation; no `//unbound/modelling` row the sim reads changes.
- **Relation tests touched:**
  - `SupportHandTargetTest.ThePalmLiesBeside…`, the palm relation. The tester updates it.
  - `SettledSupportTest.*` and `human_arm_pose_test`'s support branch. These are relational (weights, holds) and should pass unchanged. The light at level aim is still `k_support` (`sidearm-contact-7`: only ±40 change).
  - `hand_follow_test`: must pass unchanged.

## Acceptance criteria

1. `steady_hold.hpp` declares `k_support_palm_drop` = 15 mm with the Doxygen above, and `supportHandTarget`'s palm subtracts `grip_box.up * k_support_palm_drop` (diff of `steady_hold.cpp`).
2. `supportHandTarget`'s Doxygen states the drop relation and the settled clearance promise as sketched.
3. The tester's clearance test passes, with a margin: the probe measured -4.18 mm against a 1 mm bound. It checks every suit and side arm, pitch -60..60 at least every 5 degrees, view yaw 20 degrees (the probed yaw), on every sample where the left hold is `k_support`.
4. `sidearmSnapPose`'s Doxygen carries the bar-angle bullet, and the tester's test of it passes (measured 52.18 degrees against more than 45).
5. `docs/issues/low-26-12-01-09-snap-pose-armour-exit-direction.md` and `docs/issues/low-26-11-29-06-sidearm-hand-contacts.md` are deleted. `grep -rn 'ISSUE 26-12-01-09\|ISSUE 26-11-29-06' src unbound tools` returns nothing. `python3 scripts/check_docs_refs.py --check` passes.
6. The seven accepted-contact sentences are present on the named declarations, word for word as above.
7. `tools/run_tests.sh` passes, including `support_hold_test`, `human_arm_pose_test` (app), `hand_follow_test`, `hold_search_test` and `held_search_test`.
8. Either `k_hold_cover_residuals` is unchanged and the step-3 commit message says the side report matched, or the side rows equal the new report and a commit of its own says so.

## Test contract

`supportHandTarget(suit, grip_box, weapon)`:
- **Classes:**
  - every suit × every side arm;
  - a generic grip box at the origin;
  - a rotated and translated grip box.
- **Assert:**
  - `palm == gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * (2 t + k_support_hand_gap) - grip_box.up * k_support_palm_drop` (1e-9 mm);
  - `dot(palm - right_palm, grip_box.up) == -k_support_palm_drop`;
  - `dot(palm - right_palm, grip_box.forward) == 0`;
  - the `grip_box.right` relation unchanged;
  - forward tilt and axes unchanged;
  - rigid motion.

  Update the existing palm test to this relation. Do not pin 15 mm: assert against the constant.
- **Preconditions:** a non-side-arm weapon is undefined (not tested).

Settled clearance (the `\detail` promise of `supportHandTarget`):
- **Grid:** suits × side arms × pitch -60..60 (step <= 5) at view yaw 20 degrees on the settled side-arm hold, zero motion.
- **Skip** samples whose left hold is not `k_support`.
- **Assert:** for every lattice point of every left-hand box (step <= 1 mm), the depth inside each counted part is <= 1 mm. The counted parts are every part except the trigger part (the part whose centre equals `triggerGripPoint`) and the pistol's last part.
- **Also assert:** at least one sample per suit is `k_support`, so the test cannot pass empty.

`sidearmSnapPose` bar angle:
- **Grid:** settled side-arm hold arms (`humanArmPoses(...).right`, `forearmBone(torsoSkeletonPose(state, aim.frame, {}), arm, k_right)`) × suits × side arms × pitch -60..60 (step <= 5) × `s` in [0, 1] (step <= 0.05).
- **Assert:** `q = unit(ring.points[1] - ring.points[0])` gives `acos(|dot(v, H.axis)|) - atan(|m|) > 45 degrees`.

Smoke: a light suit draws its pistol from melee, settles, and is held at level aim. The left hold is `k_support`, and the settled clearance assertion holds on that frame.

Must not be tested:
- the value 15 mm, the 52-degree measure, or the -4.18 mm margin;
- the accepted contacts (prose only);
- that the light's left hand leaves the support at ±40, which is not a promise.

## Playtest steps

P-ARM-83 Side-arm support hand below the gun:
- Settings: scene viewer, mesh suit, 1920x1080; then `./play --host` on `drop`, 720p, first person and third person.
- Base command, run for light, medium and heavy:
  ```
  bazel run //tools/scene_viewer -- --suit light --suit-model mesh --weapons sword,pistol --slot 1 --camera side --at 100
  ```

1. Side and front cameras (`--camera front`) with the pistol, then `--weapons sword,thumper` and `--weapons sword,impaler_xs`:
   - Correct: the left fist sits beside and a little below the right fist, wrapped around it, and no part of the fist is inside the slide, frame or receiver above the grip.
   - Wrong: knuckles or fingers inside the gun's body.
   - Over-corrected: the left fist hangs clearly below the right one, with a gap, not touching it.
2. Light suit, `--do look:0,-40@0` and `look:0,40@0`, pistol: the left hand is half eased off the support (accepted). It must not jump between frames when the pitch sweeps through ±40 in `./play`.
3. In `./play`, first person at level aim with the pistol: the left hand looks the same as before or lower in the view, and nothing new covers the sight.

Known, not judged here: the left fingers pass through the right fingers and the grip (new issue). The transient hand-over contacts are accepted.

## Sequencing

1. `steady_hold.hpp`: add `k_support_palm_drop` and the new `supportHandTarget` Doxygen (without the `\todo` line). `steady_hold.cpp`: the palm line. Build `//src/unbound/animation/...` and commit.
2. `sidearm_hand.hpp`: the bar-angle bullet, delete the 26-12-01-09 `\todo`, and add the six accepted-contact sentences. `forearm_mount.hpp`: the C5 sentence. `entity_effects.hpp`: delete the 26-11-29-06 `\todo`. Delete both issue files. Run `python3 scripts/check_docs_refs.py --check` and commit.
3. Run `bazel run //tools/arm_layout:search -- --hold --class side --report` (about 12 s). Compare its `residual` lines with the side-arm rows of `k_hold_cover_residuals`.
   - If they match, note "side hold report unchanged" in the next commit message.
   - Run `bazel test //tools/arm_layout:hold_search_test //tools/arm_layout:held_search_test //src/unbound/animation/...`.
   - If `held_search_test` fails, stop and report: steady intervals are out of scope.
4. Only if step 3's report differs: set the side-arm rows of `k_hold_cover_residuals` to the report's lines, in the report's order, rounded as the header states. Commit alone ("side-arm cover residuals after the support drop").
5. Run `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check`.

Every step builds on its own. This plan cannot run in parallel with another plan that edits `human_arm_pose.cpp`, `steady_hold.*`, `sidearm_hand.hpp` or `hold_table.hpp`, for example SA-4c.

## For the orchestrator

- **At merge:** file `low-<date>-<NN>-sidearm-support-fingers-through-right-hand.md`.
  - Area arms/animation.
  - Where: `steady_hold.hpp` `supportHandTarget`.
  - Text: the closed left fist's fingers pass through the right hand by about 13 mm and the left thumb through the trigger part by up to 15 mm at every palm placement tried (tilt 25 to -10, drop 0 to 30 mm, out 0 to 8 mm, forward 0 to 50 mm; probes `sidearm-contact-4`, `-5`). Needs a support finger shape (per-digit curls) that wraps the right fist.
  - In the same commit, add the code link `/// \todo ISSUE <id> Side-arm support fingers pass through the right hand and the grip` to `supportHandTarget`'s Doxygen.
- **Docs referencing the closed issues:**
  - `docs/status/animation.md`: the "Side-arm link" bullet's ISSUE 26-11-29-06 sentence, and the support bullet (add the 15 mm drop and the light's ±40 ease).
  - `docs/PLAYTEST.md` P-ARM-78 step 2.
  - `docs/issues/low-26-10-26-08-…` (its sentence on 26-11-29-06).
  - `PLAN-RUNWAY-sidearms.md` (SA-6b done; the support finger shape is the new open item).
- Probe artifacts `generated/probe/sidearm-contact-1..7/` may be kept as cited.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results (`sidearm-contact-1..7`, BASE da9f65b) with passed sanity lines; derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-ARM-83 next free; 26-11-29-06 and 26-12-01-09 exist); no scene shot times other than 100; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the conditional shared-header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
