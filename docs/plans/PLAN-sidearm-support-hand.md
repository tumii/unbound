# PLAN-sidearm-support-hand: the left hand supports the side-arm hand

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md ("pistol: secondary hand position supports the pistol hand ... -> same arm pose applies to all side-arms")
Concept sources: guidance/unbound - armors - public summary.csv row "side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time" and row "targeting laser,"wrist mounted on left arm, thus also available at any time, even when holding any weapon ..."" (the laser keeps precedence). No deviation or under-playtest file touches them. Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-3, decisions 8, 9, 18).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

With a side arm drawn, the free left hand stops hanging forward at the waist and wraps the gripping right hand in a two-handed pistol grip, on every side arm. It eases in and out like the left hand's steady on small and medium guns, over the view-pitch range where the arm can take that pose without breaking a joint limit or entering the body. The laser, the reload and every other left-hand rule still take the hand. Presentation only. The heavy suit gets no support interval yet (its left arm enters the body by about 2 mm at the current side-arm hold); the straighter hold of `PLAN-sidearm-hold.md` (SA-4) is expected to open it.

## Scope

- In:
  - `HandHold::k_support`, the left hand's hold on a side arm.
  - The support target and its reach margin (`steady_hold.hpp`): mirror of the right hand's grip on the trigger box's left face, pushed out by the right fingers' thickness, fingers turned 25 degrees forward-up, back of the hand to the gun's left, `k_fist`.
  - `settledHoldTargets`: on the side-arm carrier, with the laser not shown, the left hand eases between the ready pose and the support target with weight `min(steadyWeight(support margin), steadyPitchWeight(interval, view pitch))`, the same blend as the steady.
  - `held_arm_model`'s reach check counts a `k_support` arm like `k_grip` and `k_steady`.
  - `searchSteadyIntervals` covers the side-arm carrier's guns (no longer skips them) and checks their palm step on the side-arm carrier too.
  - `k_steady_pitch_intervals` gets the printed side-arm rows (light and medium; heavy rows only if the search prints non-empty ones).
  - The side-arm entries of `k_hold_cover_residuals` regenerated (the supporting hand raises look-down cover).
  - Side-arm put-away, left hand: on a switch away from the side-arm slot the left hand turns from the support it showed (its settled left target of the side-arm slot) to its target of the other rules over the gun's swing back, so it never jumps at the switch (today nothing moves it off: the next slot's rules start it at the ready target).
  - Doxygen of `humanArmPoses` ("Holds from c_class"), `settledHoldArms`, `k_steady_pitch_intervals` and `searchSteadyIntervals`.
- Out:
  - Moving the heavy's (or any suit's) side-arm hold to make room for the support (SA-4).
  - A new finger pose for the support hand (it closes as `k_fist`; finger contact with the right hand is not promised).
  - The six stale heavy rows of `k_steady_pitch_intervals` for small and medium guns (filed separately; leave them as they are).
  - Reload, switch and carry rules: unchanged; they start from the settled left target as they do today, which is now the support where it applies.

## Current state

- `src/unbound/animation/human_arm_pose.cpp` `detail::settledHoldTargets` (target `//src/unbound/animation:human_arm`): for `k_side_arm`, `k_small`, `k_medium` the right hand grips (`gripTarget`), then `if (carrier == Category::k_side_arm) break;`; for small and medium the eased steady follows: `weight = min(steadyWeight(steadyMargin(...)), steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)))`, `turnedHand(targets.left, steady_target, weight, chest.right, -chest.right)`, hold `k_steady` from `weight >= 0.5`, `left_eased = weight < 0.5`. After the switch, `laserShown(state)` or the arm carrier replaces the left target by `k_laser`. Locals in scope: `suit`, `reach` (`upper_arm_length + forearm_length`), `ready_left`, `chest`, `targets.grip_box` (the held box with grip half extents), `held_weapon`, `steady_pitch`.
- `src/unbound/animation/human_arm_pose.hpp` "Holds from `c_class`": `k_side_arm -> right k_grip on grip(B, weapon, right) ..., left k_ready`.
- `src/unbound/animation/human_arm_types.hpp` (target `:human_arm_types`): `enum class HandHold : std::uint8_t { k_ready, k_grip, k_steady, k_laser, k_melee, k_reload, k_lance, k_buckler }`; no `switch` over it in production code.
- `src/unbound/animation/grip_point.hpp` `gripPalmPoint(box, type, suit, side)`: `fistGripPoint(box, type, grip_span) + box.right * s * (k_weapon_trigger_half_extents.right + palm_half.up)`, `s = -1` for the left hand. `unbound/modelling/suit/hand.hpp`: every digit's half thickness is `t = Lh / 16`. `src/unbound/animation/hand_target.hpp`: `wristToPalm(suit)`, `handFromWrist(suit, wrist, forward, up, grip)`.
- `src/unbound/animation/steady_hold.hpp`: `k_steady_reach_fraction` 19/20, `steadyWeight(margin)` (eases over `k_steady_release_band` 50 mm), `steadyPitchWeight(interval, pitch)` (eases over `k_steady_release_pitch_band` 5 degrees), `steadyViewPitchDeg`.
- `src/unbound/animation/held_arm_model.cpp` (target `:held_arm_model`) line 338: the reach violation is checked for an arm whose hold is `k_grip` or `k_steady`. `heldCases` already includes every side-arm gun on the side-arm carrier (standing) and the pistol in the moving families.
- `tools/arm_layout/layout_search.cpp` `searchSteadyIntervals`: `if (c.carrier == weapon::WeaponCategoryType::k_side_arm) continue;` skips side arms; the palm-step round loops over `{k_small, k_medium}` only.
- `unbound/modelling/suit/steady_pitch.hpp` (target `//unbound/modelling:suit`) `k_steady_pitch_intervals` (30 rows): small and medium guns only; its Doxygen says every side arm has `k_no_steady_pitch` "since a side-arm carrier never steadies". `steadyPitchInterval(suit, weapon)` gives `k_no_steady_pitch` for an unlisted gun, so a side arm without a row keeps today's one-handed hold.
- ISSUE 26-09-19-01 (h), first item: "with the side arm drawn the free arm points straight forward at waist height with an open hand". This plan fixes it on the light and medium suits; the orchestrator updates the item.
- After `PLAN-sidearm-revolver.md` the side arms are pistol, revolver, shotgun, thumper, ball launcher, wrist crossbow, wrist crossbow ex. This plan needs that plan merged (both rewrite side-arm data in `modelling:suit`/`hold_table`; the revolver needs its own interval row).

## Design

### Probe results

`generated/probe/sidearm-support-1/` and `sidearm-support-2/` (BASE `ea1d20d`, no fixes; sanity: the search reproduces the committed light and medium rows exactly; the six stale heavy small/medium rows are a pre-existing mismatch, reproduced on an unmodified tree). With the rule of this plan (round 2's cumulative `probe.patch` is the rule, without the palm-step extension):

| Suit | Side-arm support intervals printed by `search --steady` |
|---|---|
| light | pistol, shotgun, ball launcher, wrist crossbow, wrist crossbow ex -80..80; thumper -80..85 |
| medium | pistol, wrist crossbow -40..50; shotgun, thumper, ball launcher, wrist crossbow ex -89..50 |
| heavy | empty for every side arm: the left arm overlaps the body or the right arm by up to 2.0 mm (`k_limb`) at every standing pitch from -65 to 89 (1.99 mm at level aim), and meets joint limits from -70 to -45; no reach violation |

With those rows compiled in (`generated/probe/sidearm-support-3/`, BASE `ea1d20d`, no fixes; control: the unmodified tree reproduces the committed 17 side-arm residuals; a static_assert proved the rows were built), the left hand enters the first-person view at look-down and the side-arm hold report changes:
- light "hard 0 residuals 3" -> "residuals 2": the thumper -75 cover residual (0.303) disappears (now 0.125); thumper -85 and -80 stay;
- medium "residuals 0" -> "residuals 5", all cover: shotgun -65 0.304, thumper -65 0.327, thumper -60 0.322, ball launcher -65 0.302, wrist crossbow ex -65 0.304;
- heavy unchanged (no support);
- no hard failure; no residual inside [-30, 30]. Key cover at -30 / 0 / +30: light 0.100 -> 0.134 / 0.076 -> 0.080 / 0.097 unchanged; medium 0.105 -> 0.138 / 0.066 -> 0.069 / 0.082 unchanged; at -60 light 0.247 -> 0.296, medium 0.260 -> 0.322.
- `hold_search_test` fails until `k_hold_cover_residuals` is regenerated (the stale light thumper -75 entry and the missing medium entries).
- Existing tests that fail with the rule and rows in (`generated/probe/sidearm-envelopes-2/` control run, BASE `ea1d20d`, 6 of 456 targets in `//src/unbound/{animation,app,render,physics}/...`, `//tools/arm_layout/...`, `//unbound/...`), each to be updated by the coder keeping its intent unless the cause below proves a defect:
  - `tools/arm_layout:hold_search_test` (residuals; regenerated in step 4);
  - `animation:held_arm_model_test` `SteadyPitchTableTest.EveryCarriedGunOfEverySuitIsListedAndNoSideArm` (pins "no side arm" in the table; now side arms are listed);
  - `tools/arm_layout:held_search_test` `LightSteadySearchTest.OneEntryPerSteadiedGunAscending` (12 entries instead of 6: side arms now searched);
  - `animation:hand_follow_test` `ResolveHandFollowTest.APlainSwitchOfEachSuitNeverOffsetsTheHandsAt240Hz`: the left hand jumped off the support at a switch away from the side arm; the side-arm put-away rule above fixes it, the test stays as it is and must pass;
  - `render:entity_effects_test` `WristAnchoredBeamTest.TheStartFollowsTheNamedAgentsHeldMotion` ("0 m vs 1 mm"): its agent's left wrist is now on the support, which follows the held gun, not the body motion. If the test's agent shows the laser, the support must not engage (laser precedence) and this is a defect in the rule; otherwise move the test's setup off a settled side arm (laser shown or a tube gun);
  - `animation:human_arm_pose_test` `AMeleeSwingPutsTheLeftHandOnTheSwingUntilItsProgressReachesOne`, `EveryCarrierClassHoldsPerTheTableAfterTheSwitch`, `HalfwayThroughASwitchEveryTargetIsTheMidpointFromTheReadyWrist`: they expect the ready left hand with a light or medium side arm; update to the support where the rule now gives it.

The revolver (not on the probe's base) shares the pistol's geometry, so its rows and residuals are expected to equal the pistol's; the coder takes whatever the search and the report print.

### Rule

- Support target on the grip box `B` of side arm `w` for suit `suit`: `f = B.forward cos(phi) + B.up sin(phi)` with `phi = k_support_tilt_deg` (25 degrees, engineering: the thumbs-forward grip puts the support wrist below and behind the strong one); `u = -B.right`; palm `P = gripPalmPoint(B, w, suit, k_left) - B.right * 2 t` (`t` the index digit's half thickness: the right hand's fingers lie between the trigger box's left face and the left palm); wrist `W = P - f * wristToPalm(suit)`; grip `k_fist`. Reach margin `reach * k_steady_reach_fraction - |W - left shoulder|`.
- `settledHoldTargets`, side-arm carrier: the steady's code path with the support target and margin in place of `steadyBox`/`leftSteadyPoint`/`steadyMargin`: `w = min(steadyWeight(margin), steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)))`; `w <= 0` -> unchanged (ready); `w >= 1` -> hold `k_support`, target the support target; else `turnedHand(ready, support, w, chest.right, -chest.right)`, hold `k_support` from `w >= 1/2`, `k_ready` (eased) below. The laser rule after the switch overrides it as today.
- Search: side-arm guns join `searchSteadyIntervals`; the palm-step round also runs for the side-arm carrier (capacity `sidearm`), so the support eases within `k_steady_palm_step_max_mm` like the steady.
- Side-arm put-away, left hand (`humanArmPoses`, in the "Side-arm put-away" rule, applied after the incoming-tube and "any other switch" rules and before the reload and melee rules): with `t_s` the put-away's progress (`slotStowProgress`, as that rule reads it), `S_out` the left target `settledHoldArms` gives for the same state with `live.slots.current = presentation.previous_slot` and `held = firingWeaponPose(state, aim, presentation.previous_slot)` (the support, an easing support, the ready pose or the laser), and `T_left` the left target of the rules above: left target `turn(S_out, T_left, share(t_s, 0, k_sidearm_swing_back_end))`, hold `T_left`'s from share 1/2 on (`S_out`'s below). So the first tick of the put-away shows exactly the hand the settled side arm showed, and from `k_sidearm_swing_back_end` (13/30 of the put-away) on the other rules alone place it. Not when the side arm is put away from the hand carry (`carryPutAwaySlot`): the carry rules keep the left hand as today. Speeds: support to ready is about 300 mm and a 120-degree turn over 65 ms (13/30 of 150 ms), about 5 mm/ms and 2 degrees/ms, far below `hand_follow.hpp`'s jump thresholds (60 mm/ms, 20 degrees/ms).
- The draw into a side arm needs no new rule: from a tube gun the outgoing tube rule's left part ends on `T_left` (the support) over the tube path; from any other slot "any other switch in progress" blends `blend(ready_T, support, t)` over the side-arm draw (50 ms after `PLAN-sidearm-pistol-numbers.md`: about 6 mm/ms).

### Public API sketch

```cpp
// src/unbound/animation/human_arm_types.hpp
/// ... `k_support` the left hand wrapped round the right hand on a side arm (two-handed pistol
///   grip, the side-arm counterpart of `k_steady`).
enum class HandHold : std::uint8_t {
    k_ready, k_grip, k_steady, k_laser, k_melee, k_reload, k_lance, k_buckler, k_support
};

// src/unbound/animation/steady_hold.hpp

/// \brief How far the supporting left hand's fingers are turned up from the side arm's barrel
///   toward its `up`, degrees: the thumbs-forward grip puts the support wrist below and behind
///   the gripping wrist. Engineering.
inline constexpr double k_support_tilt_deg = 25.0;

/// \brief The left hand's support target on the side arm `weapon` whose grip box is `grip_box`
///   (`settledHoldTargets`' `targets.grip_box`): `forward = grip_box.forward cos(phi) +
///   grip_box.up sin(phi)` (`phi = k_support_tilt_deg` in radians), `up = -grip_box.right`, palm
///   `gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * 2 t` (`t =
///   suitHand(suit).digits[index].half_thickness`), wrist `palm - forward * wristToPalm(suit)`,
///   grip `k_fist` (`handFromWrist`). Reads only `grip_box`'s centre and axes; moves rigidly with
///   it. Its palm lies on the gun's left (`dot(palm - right palm, grip_box.right) < 0`, `right
///   palm = gripPalmPoint(grip_box, weapon, suit, k_right)`), at `2 (k_weapon_trigger_half_extents.right
///   + palm_half.up) + 2 t` from the right palm along `-grip_box.right` and level with it along
///   `grip_box.forward` and `grip_box.up`. Pure.
/// \pre `weapon::describe(weapon).category == k_side_arm`; `grip_box`'s axes unit and orthogonal;
///   `suit` valid.
[[nodiscard]] HandTarget supportHandTarget(suit::SuitType suit, WeaponBoxPose const& grip_box,
                                           weapon::WeaponType weapon);

/// \brief The reach margin of the left hand's support: `reach * k_steady_reach_fraction - |W -
///   left_shoulder|` with `reach = upper_arm_length + forearm_length` of `suit` and `W` the wrist
///   of `supportHandTarget(suit, grip_box, weapon)`. Positive inside the reach share, 0 on it,
///   negative beyond. Pure.
/// \pre as `supportHandTarget`.
[[nodiscard]] MilliMeterF64 supportMargin(suit::SuitType suit, WeaponBoxPose const& grip_box,
                                          weapon::WeaponType weapon,
                                          Vec3<Length> const& left_shoulder);

// src/unbound/animation/human_arm_pose.hpp, "Holds from `c_class`":
///   `k_side_arm` -> right `k_grip` on `grip(B, weapon, right)` at every pitch, its elbow bent
///   toward the hold's pole; left: the eased support (`settledHoldArms`): with the laser not shown
///   and `w = min(steadyWeight(supportMargin(suit, B', weapon, left shoulder)),
///   steadyPitchWeight(steadyPitchInterval(suit, weapon), steadyViewPitchDeg(state)))` (`B'` the
///   grip box): `w == 0` -> the ready pose exactly, hold `k_ready`; `w == 1` -> exactly
///   `supportHandTarget(suit, B', weapon)`, hold `k_support`; `0 < w < 1` -> `turn(ready_T,
///   support_T, w)`, hold `k_support` when `w >= 1/2`, else `k_ready` (eased, not the ready pose).
///   A side arm without a row in `k_steady_pitch_intervals` (every heavy side arm on the shipped
///   tables) is held one-handed (`w == 0`). The laser rule overrides it.

// tools/arm_layout/layout_search.hpp, searchSteadyIntervals \brief:
/// \brief The steady and support intervals of `type` on its own holds, one entry per gun a
///   side-arm, small or medium carrier of `type` holds in `heldCases(type, k_full)` (ascending
///   `WeaponType`). ... the palm-step round runs on every side-arm, small or medium carrier the
///   suit has that holds the gun.

// unbound/modelling/suit/steady_pitch.hpp, k_steady_pitch_intervals \brief:
/// \brief The searched intervals (`search --suit <suit> --steady`): per suit, the guns that suit's
///   own side-arm, small and medium carriers hold; on a side-arm carrier the interval is where the
///   left hand supports the right (`HandHold::k_support`), on small and medium where it steadies
///   the gun. A gun not listed has `k_no_steady_pitch` (held one-handed). ...
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `animation/human_arm_types.hpp` | `//src/unbound/animation:human_arm_types` | 182 |
| `animation/steady_hold.hpp`, `human_arm_pose.hpp`/`.cpp` | `//src/unbound/animation:human_arm` | 181 |
| `animation/held_arm_model.cpp` | `//src/unbound/animation:held_arm_model` | 19 |
| `modelling/suit/steady_pitch.hpp` (data rows) | `//unbound/modelling:suit` | 603 |
| `tools/arm_layout/layout_search.cpp`/`.hpp` | `//tools/arm_layout:layout_search` | 6 |

`steady_pitch.hpp` gets data rows only, in the last step. Size: 7 files in two modules (animation, tools) plus the data rows; estimate 50 to 80 coder turns.

### Derived data

- `k_steady_pitch_intervals`: side-arm rows added from the search (expected: the probe's light and medium rows plus the revolver's equal to the pistol's).
- `k_hold_cover_residuals` (`modelling/suit/hold_table.hpp`, target `//unbound/modelling:hold_table`, 522 dependents, data only): side-arm entries regenerated by `search --hold --class side --report` (expected per the probe: light loses thumper -75, medium gains five look-down cover entries; plus the revolver's equal to the pistol's); `hold_search_test` is the check.
- Kernel hash, snapshot, replay: unchanged (presentation only; `stepWorld` reads no hand pose).
- Joint-limit tables: unchanged (the search reads them).

## Acceptance criteria

1. `HandHold::k_support` exists; `supportHandTarget`, `supportMargin` and `k_support_tilt_deg` are declared in `steady_hold.hpp` as sketched.
2. On the light and medium suits, every side arm settled at level aim with the laser off has its left arm on `supportHandTarget` with hold `k_support`; with the laser shown the left arm is the laser arm.
3. Every heavy side arm settled at level aim keeps the left arm in the ready pose (no row, or the search's row if it prints one).
4. `k_steady_pitch_intervals` contains a row for every side arm of the light and medium suit, each containing level aim with `k_steady_release_pitch_band` to spare (`steadyPitchWeight(interval, 0) == 1`); the existing small and medium rows are unchanged.
5. `searchSteadyIntervals` no longer skips the side-arm carrier; `bazel run //tools/arm_layout:search -- --suit <suit> --steady` prints the table's rows for that suit's side arms.
5b. At the first tick of a switch away from a settled side arm, the left hand is where the settled side arm had it (support or ready); from `k_sidearm_swing_back_end` of the put-away on, the other rules alone place it; `hand_follow_test`'s plain-switch cases pass unchanged at 60 and 240 Hz.
6. `hold_search_test` passes with the regenerated side-arm entries of `k_hold_cover_residuals`; the report prints no hard failure and no side-arm residual at a view pitch inside [-30, 30]; no hold row changed (`k_hold_curves` untouched).
7. `tools/run_tests.sh` passes; the three merge-gate scripts pass.

## Test contract

- `supportHandTarget(suit, B, w)`: for every suit and every side arm, at a generic box pose: `forward` and `up` unit and orthogonal; `up == -B.right`; the angle between `forward` and `B.forward` equals `k_support_tilt_deg` and `dot(forward, B.up) > 0`; palm minus `gripPalmPoint(B, w, suit, k_right)` equals `-B.right * (2 (k_weapon_trigger_half_extents.right + palm_half.up) + 2 t)` within 1e-6 mm; grip `k_fist`; translating and rotating `B` moves the target rigidly.
- `supportMargin`: equals `reach * k_steady_reach_fraction - |wrist - shoulder|` for a shoulder near, at and beyond the reach share (one case each: positive, 0 within 1e-6, negative).
- `settledHoldArms` / `humanArmPoses` with a settled side arm (`slotSwitchProgress == 1`, no reload, no melee):
  - light pistol, view pitch 0, laser off: left hold `k_support`, left palm on `supportHandTarget`'s palm (1e-6 mm);
  - same with the laser shown: left hold `k_laser`;
  - heavy pistol, pitch 0: left arm equals the ready pose;
  - light pistol at a pitch outside its row (below the row's `min_deg` minus the pitch band): ready pose;
  - medium pistol at a pitch inside the 5-degree band at a row end: hold `k_ready` or `k_support` by `w`'s side of 1/2, palm strictly between the ready palm and the support palm;
  - a pistol reload running: the reload rule's target (unchanged behaviour).
- Search: with the shipped table, the `steady` entries the search prints for each suit equal the table's rows for the side arms (one test per suit, reading through `searchSteadyIntervals` and the baked joint-limit table as `tools/arm_layout` tests do).
- Held-arm report: with the shipped table, `heldArmReport(..., k_full)` has no left-arm violation of a side-arm case inside its row's interval.
- Side-arm put-away, left hand: light pistol settled with the support, switch to a tube gun at `now = switched_at`: the left target equals the settled support (1e-6 mm); at put-away progress `k_sidearm_swing_back_end` and after, it equals the target the other rules give; in between the palm lies on the `turn` between them. Same from a heavy pistol (ready left): the first tick shows the ready pose.
- `resolveHandFollow` over every plain switch of every suit's layout loadout (the existing `hand_follow_test` cases) never offsets the hands at 60 and 240 Hz.
- Smoke: light suit, pistol drawn by a switch from the disc launcher, view pitch 0, laser off: during the draw the left hand turns from the outgoing gun's left target toward the support, and at `slotSwitchProgress == 1` it is on the support; drawing the arm-slot gun afterwards releases it without a jump.
- Must not be tested: the interval values, `k_support_tilt_deg`'s value, pixel cover.

## Playtest steps

P-ARM-72 (two-handed side arm), scene viewer and game, light and medium suits:
1. `./play --host` on `drop`, light suit, pistol drawn, third person (side and front): the left hand closes round the right hand from the gun's left side, a little lower, fingers forward-up; both arms read as a two-handed pistol grip at level aim, at 45 degrees up and 45 degrees down. Wrong: the left hand still hanging forward at the waist; the left hand inside the gun or the right hand's back. Over-corrected: the left hand in front of the muzzle.
2. Same in first person: the left hand appears below and left of the right hand without covering the sights; looking down it releases smoothly (no pop) near 80 degrees on the light; on the medium it releases near 40 degrees down with the pistol and near 89 with the shotgun. Looking about 60 degrees down, the left hand fills more of the lower screen than before (measured cover up to about 0.33 there): acceptable; it must not reach the screen centre.
3. Show the laser: the left arm leaves the gun and points the laser; hide it: the hand returns.
4. Heavy suit with the pistol: the left hand stays at the ready pose (expected until the hold is reworked).

## Sequencing

1. Types and target: `HandHold::k_support`; `k_support_tilt_deg`, `supportHandTarget`, `supportMargin` in `steady_hold.hpp`/`.cpp`; `held_arm_model.cpp` reach check. Build, `bazel test //src/unbound/animation/...`. Commit.
2. Rule: `settledHoldTargets` side-arm branch; the side-arm put-away's left-hand part; Doxygen of `humanArmPoses`, `settledHoldArms`. No row exists yet, so `w == 0` everywhere and the support never shows; the put-away part already changes one thing: after a side arm, a left target that is not the ready pose (the laser of an arm-slot gun, a steady) is reached by a turn over the swing back instead of a jump at the switch. `bazel test //...`; update tests that pinned that jump. Commit.
3. Search: `searchSteadyIntervals` includes the side-arm carrier (guns and palm-step round); its Doxygen. `bazel test //tools/arm_layout/...`. Commit.
4. Rows and residuals: `bazel run //tools/arm_layout:search -- --suit light --steady`, then `medium`, then `heavy` (each a few seconds); add the printed side-arm rows to `k_steady_pitch_intervals` after each suit's existing rows (leave every small and medium row as it is, the stale heavy ones included), update the array size and the table's Doxygen. Then `bazel run //tools/arm_layout:search -- --hold --class side --report` (about 10 s) and replace the side-arm entries of `k_hold_cover_residuals` with the printed ones, keeping the array's order and updating its size. `bazel test //...`; update existing tests that expected the left arm at the ready pose with a light or medium side arm. Then `tools/run_tests.sh` and the three merge-gate scripts. Commit.

Every step leaves the tree green (step 4's rows and residuals go into one commit: either alone fails `hold_search_test`). Needs `PLAN-sidearm-revolver.md` merged; may run beside `PLAN-sidearm-heavy-bullet.md` (no shared file); not beside `PLAN-sidearm-envelopes.md` (SA-2 re-runs this search).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`sidearm-support-1`, `-2` for the intervals, BASE `ea1d20d`, sanity passed for light and medium, the heavy mismatch pre-existing; `sidearm-support-3` for cover, control passed, rows proven compiled in).
- [x] Playtest and issue IDs are free or exist (P-ARM-72 free, P-ARM-71 is taken by `PLAN-handover-large-hang.md`; ISSUE 26-09-19-01 exists); no scene-script shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (`steady_hold` already lives in `:human_arm` with `grip_point` and `hand_target`); no include cycle.
- [x] Blast radius filled in; the wide `modelling:suit` edit is data rows in the last step; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
