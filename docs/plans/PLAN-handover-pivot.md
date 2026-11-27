# PLAN-handover-pivot: tube guns pull off the stow, turn about the tube's U and arc round the hip

Status: ready
Pair: high (recommendation: a rewrite of both tube legs, the key rows and the tube tool, with six test targets to retarget)
Backlog source: docs/backlog/final-backside-redesign.md (series step 9: "handover animations should not be blocked or clip ... the arm can be animated outwards"). Developer, planner session 2026-11-27, on today's medium disc launcher switch on the heavy: "when taking a gun of the stow and when placing it, it snaps in rotation rather than getting slightly lifted (off the stow) and then rotated around the holding point (or even better about the middle of the holding tube's U) so its barrel points downwards; then all the movement of the middle of the U point is around the hip while the gun points down ... With this logic mirrored to the other side".
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)".
Owner of the plan: planner + developer.

## Goal

Today a tube gun turns 90° about its held end within the first and last 10 ms of a switch, so its far end flicks behind the back at up to 784 mm per ms. That flick is the snap the developer sees, and it is also why the heavy's large gun could not be lifted out of the way. With this plan each tube leg is one readable motion about one gun-fixed point, the middle of the holding tube's U:
- the gun pulls straight back off its stow, behind the main thrusters;
- it turns once about the body's forward axis: barrel left to barrel down on the draw, barrel up to barrel left on the put-away;
- the pivot arcs round the hip.

The far end now moves at most 75 mm per ms. Every clearance the switch measure reports holds on every suit and gun, except the two heavy deviations named below, and `PLAN-handover-large-hang` removes the large-gun one.

## Scope

- In:
  - The incoming tube leg and the outgoing tube leg follow the pivot rule (Design).
  - The tube legs take 65 ms of the 150 ms switch (`k_tube_in_end` 13/30, `k_hand_back_end` 17/30). The hand legs between them run faster.
  - The incoming right-hand leg and the outgoing left-hand leg lose their `swing` / `swing_back` spline neighbours and use phantom ends.
  - `TubeSwitchKeys` and `TubeSlotRow` drop `swing` and `swing_back` and gain the per-slot `lift`. `k_tube_stow_turn_delay` is removed.
  - The tube tool keeps its report and loses the swing-anchor search.
  - The measured figures in the Doxygen are refreshed. The driven-point speed promise becomes at most 35 mm per ms.
  - Playtest P-ARM-70. Issue 26-11-26-03 is closed.
- Out:
  - The heavy's large-gun hang (`PLAN-handover-large-hang`, next). Until it lands the heavy's switching gun passes through the hanging large gun; that is recorded below as a deviation.
  - The left hand's finger direction (`PLAN-handover-left-grip`, independent).
  - Gun against gun on interrupted or overlapping switches (26-11-17-12 (a)–(d)).
  - The utility arm's lift pacing (the lift part of 26-10-19-04 (f)).
  - The tube shape rule (`tubeShapeBetween`) and the tube end rules of `tubeCurves`: both are unchanged and read the new boxes as they are.

## Current state

- `src/unbound/animation/tube_switch.hpp`: constants `k_take_over_end` 2/15, `k_tube_in_end` 1/3, `k_tube_stow_turn_delay` 0.7, `k_hand_back_end` 2/3, `k_tube_release_share` 0.4, `k_switch_lift_blend` 0.03.
- `tube_switch.cpp`:
  - `tubeIncomingPoseOn` builds `{stow, swing, hand_over, aim}`. For `p < k_tube_in_end` it runs `legPose(path, 0, 2, …, k_tube_stow_turn_delay, 0)` driven by the rear-face centre; after that it runs the hand leg `legPose(path, 2, 3, share)`.
  - `tubeOutgoingPoseOn` builds `{start|aim, take_over, hand_back, swing_back, stow}`. Its legs are the right hand `0→1`, the left hand `1→2` (muzzle-driven) and the tube `2→4` (muzzle-driven, `delay_last`).
  - `legPose` is a centripetal Catmull-Rom spline at uniform arc length with a slerped frame. The swing key is the spline neighbour of the hand leg at `hand_over`; `swing_back` is the neighbour of the left-hand leg at `hand_back`.
- `unbound/modelling/suit/tube_arms.hpp`:
  - `GunKey`, `TubeSwitchKeys {stow, swing, hand_over, take_over, hand_back, swing_back}`, `TubeSlotRow {swing, stow_right, right_tube}`, `TubeSuitRow`, `k_tube_rows`;
  - `tubeSwitchKeysOf` derives `hand_back` (mirrored `hand_over`, barrel up, `k_tube_hand_back_out` 60 mm out, muzzle at the hand-over height) and `swing_back`;
  - stow rule `tubeStowKey` (barrel left, up `(0,1000,0)` or the flat launchers' 13° tilt); `tubeGraspRight`, `tubeGraspOffset`.
- `src/unbound/animation/tube_layout.hpp`: `measureTubePaths`, `measureTubeClearance`, `measureTubeRightArm`, `measureLiftArmClearance`, `tubeSampleShares`. Their measured figures are in the Doxygen. The driven-point speed is promised at most 18.6 mm per ms, and asserted against 20 mm (`k_max_jump`) in `tube_switch_test.cc:1288`.
- `tools/arm_layout/tube_search.{hpp,cpp}`: `TubeSlotScore`, `tubeSlotScore`, `tubeRowScore`, `TubeSearchResult`, `refineTubeSlot`, `refineTubeRow` (which move only `swing.anchor`), `tubeReport`, `tubeRowText`, and the search constants. `search_main.cpp` `runTubes` refines unless `--report` is given. 5 dependents.
- Readers of the timing constants:
  - `human_arm_pose.cpp` (hand legs, elbow hints) and its Doxygen (`human_arm_pose.hpp:347` cites "`k_hand_back_end` 2/3");
  - `sidearm_hand.hpp:111-113` (`k_sidearm_swing_back_end = k_tube_in_end`, Doxygen "(1/3)");
  - `weapon_motion.hpp:403-476` (open fractions by `k_tube_in_end`, `k_take_over_end`).
  All read the constants symbolically.
- `docs/status/animation.md` "Tube arms" describes the stow-turn delay and the swing-anchor search (the orchestrator updates it).
- Issues touched:
  - 26-11-26-03 is closed;
  - 26-10-19-02 is refreshed;
  - 26-10-19-04 (f) is partly resolved, the lift part stays;
  - 26-11-17-12 (e), the end-of-stow snap, is resolved;
  - 26-11-17-12 (a)–(d) stay.

## Design

### The pivot

The pivot is the stowed U's middle, a point fixed in the gun's frame. For the tube on `side` holding `w` in `slot` of `suit`, the offset about the folded envelope's centre in the gun's (right, forward, up) frame is:
- `(g, -(h.forward + b), h.up - r + b)` for `k_right` (rear end);
- `(g, h.forward + b, h.up - r + b)` for `k_left` (muzzle end);

where `h = weaponFoldedHalfExtents(w)`, `r` is the tube radius (`tubeArm(suit, slot, side)->radius`), `b = tubeBendRadiusMm(r)` and `g = tubeGraspRight(suit, slot, w, r)`. That is one bend radius beyond the grip along the barrel and one bend radius toward the top face: for an untilted gun, the apex of the stowed tube's U.

### The tube leg (one rule, two mirrors)

`L(S, H, o, d, σ, s)`, for `s` in [0, 1]:
- `S` is the stow box, `H` the hand key box (folded envelope);
- `o` is the pivot offset, `d` the slot's `lift` (mm);
- `σ = +1` for the right tube (incoming), `-1` for the left tube (outgoing);
- `ease(u) = u²(3 - 2u)` with `u` clamped to [0, 1];
- the chest axes are `R` (right), `F` (forward) and `U = R × F`, from `torsoSkeletonPose(state, aim.frame, motion)`'s chest bone.

1. Points:
   - `P_s` = pivot of `S`, `P_h` = pivot of `H`;
   - `P_l = P_s - F d` (straight back);
   - control `K = P_l + R σ max(σ (P_h - P_l)·R, 0) + U ((P_h - P_l)·U)`. So `K` keeps `P_l`'s forward coordinate and takes `P_h`'s height and, when outboard, its side offset: the arc goes out and down first, then forward.
2. The pivot position at `s`:
   - lift, `s <= k_tube_lift_end` (0.18): `P_s + (P_l - P_s) ease(s / 0.18)`;
   - hold, `0.18 < s < k_tube_arc_start` (0.35): `P_l`;
   - arc, `s >= 0.35`: the point at arc length `ease((s - 0.35) / 0.65) · len` along the quadratic Bezier `P_l → K → P_h`. The length is tabulated on 64 equal parameter steps and inverted linearly between them.
3. The frame: the shortest-arc slerp of `S`'s and `H`'s orthonormal frames by `ease((s - k_tube_turn_start) / (k_tube_turn_end - k_tube_turn_start))`, start 0.18, end 0.45. So the gun keeps its stow frame while it pulls off, turns about the pivot while the pivot waits and then begins its arc, and holds `H`'s frame from 0.45 on.
4. The box: the frame's axes, the folded half extents, and the centre `pivot - (right o.x + forward o.y + up o.z)`.

How the legs use the rule:
- Incoming tube leg (`p < k_tube_in_end`): `L(stow, hand_over, o_right, keys.lift, +1, p / k_tube_in_end)`, holder `k_right_tube`.
- Outgoing tube leg (`p >= k_hand_back_end`): `L(stow, hand_back, o_left, keys.lift, -1, 1 - shareOf(p, k_hand_back_end, 1))`, holder `k_left_tube`. It is the incoming leg's mirror run backward: arc from the left hand-over, turn (barrel up to barrel left), push forward onto the stow.

Why one axis: stow → `hand_over` is barrel left to barrel down with the grip back (`up = (0,1000,0)` on both), a quarter turn about the body's forward axis. `hand_back` → stow is barrel up to barrel left, the same. The flat launchers add their 13° stow tilt to the slerp.

### Timings (150 ms switch)

| leg | span | ms |
|---|---|---|
| incoming tube | `[0, 13/30)` | 0–65: lift 0–11.7, turn 11.7–29.25, arc 22.75–65 |
| incoming right hand | `[13/30, 1)` | 65–150 |
| outgoing right hand | `[0, 2/15)` | 0–20 |
| outgoing left hand | `[2/15, 17/30)` | 20–85 |
| outgoing tube | `[17/30, 1)` | 85–150: arc 85–127.25, turn 120.75–138.3, push 138.3–150 |

`k_tube_release_share` stays 0.4: the released right tube is at rest at 0.833 (125 ms). The left tube's free end still reaches the hand-back over `[k_hand_back_end - k_tube_in_end, k_hand_back_end]` = [0.133, 0.567].

### Hand legs

The incoming right-hand leg uses the key path `{hand_over, aim}` and the outgoing left-hand leg `{aim|start, take_over, hand_back}`, both with phantom ends (`legPose` as today, fewer keys). The incoming hand leg is therefore the straight segment from the hand-over anchor to the firing box's anchor, at uniform speed. The outgoing right-hand leg keeps `{start, take_over, hand_back}` (its neighbour was `hand_back` already).

### Lifts (`TubeSlotRow::lift`, mm; engineering)

- small slot: the stowed gun's pack-side face (the stow box's most forward point) pulled 15 mm behind the main cluster's rear edge (the most rearward point of any main orb, `k_main_*`, plus `k_tube_gun_inflation_mm`), rounded up to 5. Light 90, medium 90, heavy 195. The heavy's rear mains sit at forward −350 with radius 40, the small stow's face at −218.
- medium slot: at least `2 max stowHalfDepth(small guns) + k_stow_gap + 10` = 151, so it passes behind the small stow while it turns, and at least the small slot's lift. Medium 151, heavy 195.

Probe pivot-2's orb and stow geometry and pivot-3's pass decided these lifts (Probe results).

### Probe results

Probes `generated/probe/pivot-{1,2,3,4}/`, BASE 8e7a322. Every sanity line reproduced today's figures: heavy small main 4.2 and trunks −4.0, light small main 25.1, heavy medium stowed −90.4, forearm 10.6, tubes main 56.4 and extra 38.6.
- Round 1: a 10 or 40 mm lift with the turn at the stow put every small-slot gun 30–64 mm into the main cluster, on every suit.
- Round 2: moving 150–350 mm outward while turning did not help; the main cluster sits directly under the small stow.
- Round 3: pull back, then turn; 65 ms legs; the low arc. It passed.
- Round 4 confirmed the result with phantom-ended hand legs; this plan's rule is round 4's `P5-phantom`.

Least over every suit, slot and gun (`measureTubePaths` at 15 mm, rest trunks as `extra`; `measureTubeRightArm`; `measureLiftArmClearance`; `measureTubeClearance` with the trunks):

| measure | today (65 ms legs) | pivot rule |
|---|---|---|
| gun vs body | 0.0 (at the stow) | 0.0 (at the stow) |
| gun vs main orbs | 0.0 (at the stow) | 0.0 (at the stow) |
| gun vs waist orbs | 5.1 | 48.1 |
| gun vs rest trunks | −4.0 (heavy small, at the stow) | −4.0 (same) |
| gun vs other tube stow | 6.0 | 2.1 (medium medium chaingun S, in 31.0) |
| right upper arm / forearm | 105.7 / 10.4 | 105.7 / 28.0 |
| utility arm inside (ms) / return | 8 / 25.0 | 13 / 25.0 |
| driven point, most per 1 ms (pitches ±60, 0) | 18.6 | 31.5 (heavy medium chaingun S) |
| gun box corner, most per 1 ms | 784.3 | 75.4 |
| tubes vs main orbs / trunks | 57.8 / 38.5 | 63.7 / 30.2 |
| tube shape step − end step | 14.6 | 0.0 |
| gun vs the large gun, today's hang | −90.1 | −88.9 (heavy medium chaingun M, in 8.0); heavy small −63.4 (out 130) |
| gun vs the large gun, segment 2 horizontal | — | 8.0 (heavy medium chaingun M, in 15.25) |

Running the existing tests with the rule as the default (round 4, stage 2) failed these:
- `tube_stow_turn_test`;
- `tube_switch_test`: `IncomingRunsItsHoldersKeysAndTimelineContinuously` (pins 50 ms), `OutgoingRunsItsHoldersKeysAndTimelineContinuously` (20 mm jump bound, 20.09 measured), `WithinALegTheDrivenPointMovesAtUniformSpeed` (tube legs are eased now), `TubeLayoutTest.EverySlotGunsSwitchPathsStayInReachAndLogTheirClearance` (held step 20.66 over 20);
- `tube_arm_lift_test` `JustBeforeTheHandOverTheRightElbowBendsMoreBackThanOut` (window samples none);
- `hand_follow_test` `AJumpInsideAPathIsTakenByTheOffsetWithinTheBound` (no jump frames);
- `app:human_arm_pose_test` `AtTheRightHandOverTheRightArmIsSolvedWithTheKeyHint` (pins 1/3);
- `tube_search_test` `TubeSlotScoreTest.EveryShippedSlotIsAdmissible…` (the score is removed here).
The tube-end tests (continuity, end speed, tangent turn ≤ 6°, shape step) passed.

### Modules and dependencies

`modelling` (`tube_arms.hpp`: data), `animation` (`tube_switch`, documentation in `tube_layout.hpp`, `sidearm_hand.hpp`, `human_arm_pose.hpp`), `tools/arm_layout` (trim). No new edge. The pivot rule lives in `tube_switch.cpp`, and the public pivot point in `tube_switch.hpp` (a test and render reader).

### Public API sketch

`unbound/modelling/suit/tube_arms.hpp`:
```cpp
/// \brief The keys of a stowed gun's paths: `stow` across the pack, `hand_over` beside the right
///   hip where the right hand takes it (barrel down, grip back), `take_over` in front of the upper
///   chest where the left hand takes it over, `hand_back` beside the left hip (barrel up, grip
///   back) where the left tube takes it, and `lift`: how far straight back (mm, along the chest's
///   `-forward`) the tube pulls the gun off its stow before it turns
///   (`tubeIncomingPoseOn`, animation/tube_switch.hpp).
struct TubeSwitchKeys {
    GunKey stow;
    GunKey hand_over;
    GunKey take_over;
    GunKey hand_back;
    MilliMeterI32 lift;
    constexpr bool operator==(TubeSwitchKeys const&) const = default;
};

/// \brief One slot's own rows: its lift (mm, `TubeSwitchKeys::lift`), the stowed envelope centre's
///   `right` and its right tube (the left tube is its mirror image).
struct TubeSlotRow {
    MilliMeterI32 lift;
    MilliMeterI32 stow_right;
    TubeArmGeometry right_tube;
};

/// \brief Light, medium and heavy rows (...the existing tube/stow text, without the swing...).
/// \detail `lift` per slot (engineering, `measureTubePaths`): the small slot's pulls the stowed
///   gun's pack-side face 15 mm behind the main thruster cluster's rear edge (the most rearward
///   point of any main orb plus `k_tube_gun_inflation_mm`), rounded up to 5 mm: light 90, medium
///   90, heavy 195; the medium slot's is at least `2 max stowHalfDepth` over the small slot's guns
///   plus `k_stow_gap` plus 10 (151) and at least the small slot's: medium 151, heavy 195.
inline constexpr std::array<TubeSuitRow, 3> k_tube_rows{ /* lift 90 | 90, 151 | 195, 195 */ };

/// \brief The keys `row` gives `weapon` in `suit`'s `slot`: `stow` the stow rule; `hand_over` and
///   `take_over` the suit's; `hand_back` as today (mirrored `hand_over`, barrel up, grip back,
///   `k_tube_hand_back_out` further out, its muzzle face centre at `hand_over.anchor.up`); `lift`
///   the slot row's.
[[nodiscard]] constexpr TubeSwitchKeys tubeSwitchKeysOf(TubeSuitRow const& row, suit::SuitType suit,
                                                        StowSlot slot, weapon::WeaponType weapon);
```

`src/unbound/animation/tube_switch.hpp`:
```cpp
/// \brief Switch fraction at which the incoming gun reaches the right hand at the right hand-over
///   key: 13/30 (65 ms of the 150 ms switch).
inline constexpr double k_tube_in_end = 13.0 / 30.0;
/// \brief Switch fraction at which the outgoing gun reaches the left tube at the left hand-over
///   key: 17/30 (85 ms of the 150 ms switch).
inline constexpr double k_hand_back_end = 17.0 / 30.0;
/// \brief Shares of a tube leg (engineering, probe-measured): the pivot pulls back over
///   `[0, k_tube_lift_end]`, the gun turns over `[k_tube_turn_start, k_tube_turn_end]`, the pivot
///   arcs to the hand key over `[k_tube_arc_start, 1]`.
inline constexpr double k_tube_lift_end = 0.18;
inline constexpr double k_tube_turn_start = 0.18;
inline constexpr double k_tube_turn_end = 0.45;
inline constexpr double k_tube_arc_start = 0.35;

/// \brief The gun-frame pivot of the tube on `side` holding `weapon` in `slot` of `suit`: (right,
///   forward, up) mm about the folded envelope's centre, `(g, -(h.forward + b), h.up - r + b)` for
///   `k_right` and `(g, h.forward + b, h.up - r + b)` for `k_left`, with `h =
///   weaponFoldedHalfExtents(weapon)`, `r` the tube's radius, `b = tubeBendRadiusMm(r)` and `g =
///   tubeGraspRight(suit, slot, weapon, r)`: one bend radius past the tube's grip along the barrel
///   and toward the top face (the stowed U's middle on an untilted gun). Pure.
/// \pre `tubeArm(suit, slot, side)` engaged; `weapon` not `k_none`.
[[nodiscard]] Vec3<double> tubePivotOffset(suit::SuitType suit, StowSlot slot,
                                           weapon::WeaponType weapon, TubeSide side);

/// \brief The pivot of `box` (a box of `weapon` with any half extents): `box.center` plus
///   `tubePivotOffset(suit, slot, weapon, side)` along `box.right`, `box.forward`, `box.up`,
///   where the centre is taken about the folded envelope (`box.center - box.forward *
///   (half_extents.z - folded h.forward)`), so the pivot sits at the same place on a held,
///   unfolded impaler box as on its folded box. Pure.
/// \pre as `tubePivotOffset`; `box`'s axes unit and orthogonal.
[[nodiscard]] Vec3<Length> tubePivotPoint(WeaponBoxPose const& box, suit::SuitType suit,
                                          StowSlot slot, weapon::WeaponType weapon, TubeSide side);
```
`tubeIncomingPoseOn`, `tubeOutgoingPoseOn` and `tubeSwitchPosesAt` change their Doxygen to the Design's rule. `tubeSwitchPosesAt`'s `\detail` carries the whole rule, worded as in "The tube leg" above, plus these:
- The incoming tube leg is `L(stow, hand_over, o_right, keys.lift, +1, p / k_tube_in_end)`, the outgoing tube leg `L(stow, hand_back, o_left, keys.lift, -1, 1 - shareOf(p, k_hand_back_end, 1))`. The incoming hand leg runs `hand_over → aim`, the outgoing right-hand leg `start → take_over` and the left-hand leg `take_over → hand_back`: Catmull-Rom with phantom ends as today, the left-hand leg muzzle-driven.
- So:
  - over `p_in` in `[0, 0.18 k_tube_in_end]` the incoming box keeps the stow frame and its right pivot moves on the segment from the stow box's pivot to that point moved `lift` along `-F`;
  - over `[0.18, 0.35] k_tube_in_end` that pivot stays at the lifted point;
  - from `0.45 k_tube_in_end` the frame is `hand_over`'s;
  - at `k_tube_in_end` the box is the `hand_over` key's box;
  - the outgoing leg is the same with `hand_back`, the left pivot and the share reversed;
  - every box is continuous in `p`.
- The removed parts: the stow-turn delay, the swing keys, the muzzle-driven tube leg.

`src/unbound/animation/tube_layout.hpp`, `TubePathMeasure::held_step_mm`: unchanged definition. The promise in `k_tube_rows` / `measureTubePaths` reads "at most 35 mm per ms (measured 31.5, heavy medium chaingun S)".

`tools/arm_layout/tube_search.hpp`: keeps `k_tube_report_mm` and `tubeReport(suit, row)`, with its Doxygen unchanged except that it says nothing about refinement. Removed: `TubeSlotScore`, `tubeSlotScore`, `tubeRowScore`, `TubeSearchResult`, `refineTubeSlot`, `refineTubeRow`, `tubeRowText`, `k_tube_budget_s`, `k_tube_grid_reach_mm`, `k_tube_grid_step_mm`, `k_tube_descent_steps_mm`, `k_tube_comfort_mm`, the three weights, `k_tube_search_sample_mm`, `k_tube_search_margin_mm` and `k_tube_search_step_mm`. `search --tubes [--suit S]` prints the report; `--report` is accepted and changes nothing for `--tubes`. The usage text says so.

### Blast radius

| header | target | dependents (of 1641) | change |
|---|---|---|---|
| `unbound/modelling/suit/tube_arms.hpp` | `//unbound/modelling:tube_arms` | 191 | struct fields, rows, Doxygen |
| `src/unbound/animation/tube_switch.hpp` | `//src/unbound/animation:tube_switch` | 189 | constants, two functions, Doxygen |
| `src/unbound/animation/tube_layout.hpp` | `:tube_layout` | 20 | Doxygen figures |
| `src/unbound/animation/sidearm_hand.hpp`, `human_arm_pose.hpp` | `:human_arm` | 182 | Doxygen only |
| `tools/arm_layout/tube_search.hpp` | `//tools/arm_layout:tube_search` | 5 | removals |

Why this is not split further:
- `TubeSwitchKeys` (modelling) and the rule (animation) change together: the rule reads `lift`, and the swing fields go away.
- The tool's search mutates `swing.anchor`, so it cannot outlive them. Its part is deletion.
- The two shared headers change in one commit (step 2), which keeps the tree green.

Size: about 11 source files (3 of them comment-only), 3 modules, 7 test files retargeted or deleted; about 120 coder turns.

### Derived data

- The measured figures in Doxygen (`k_tube_rows`, `measureTubePaths`, `measureTubeClearance`, `measureTubeRightArm`, `measureLiftArmClearance`'s light/medium/heavy inside-ms) are refreshed in step 3 from `bazel run //tools/arm_layout:search -- --tubes --report` and the tube tests' logs. They should match the probe table above to 0.1 mm; a figure off by more than 1 mm is reported, not silently recorded.
- Relation tests whose margins move:
  - right forearm 10.4 → 28.0;
  - other tube stow 6.0 → 2.1 (measured, not asserted);
  - utility arm inside 8 → 13 ms (asserted ≤ `k_switch_lift_inside_max_ms` 17);
  - tubes vs trunks 38.5 → 30.2 (asserted ≥ 0);
  - held step 18.6 → 31.5 (bound 35).
- No hold table, bake, wire field or snapshot version reads these paths (presentation only).
- Scene scripts' "Correct:" headers (`tubes_a_switch.sh`, `tubes_b_hand_back.sh`) describe the old swing and change in step 3.

## Acceptance criteria

- `tube_switch.cpp` has no `swing`, `swing_back` or `k_tube_stow_turn_delay`. `TubeSwitchKeys` and `TubeSlotRow` are as sketched, with `lift` 90 / 90, 151 / 195, 195 (light small; medium small, medium; heavy small, medium).
- For every suit, slot and gun of `tubeSlotGuns`, at pitch 0:
  - the incoming box equals the stow box at `p = 0` and the `hand_over` key's box at `k_tube_in_end`;
  - the outgoing box equals the `hand_back` key's box at `k_hand_back_end` and tends to the stow box as `p → 1`;
  - for `p_in <= 0.18 k_tube_in_end` the frame is the stow frame and the right pivot lies on the segment from the stow pivot to the stow pivot moved `lift` back;
  - for `p_in >= 0.45 k_tube_in_end` the frame is `hand_over`'s.
- `measureTubePaths` with the rest trunks, every suit, slot and gun:
  - body ≥ −0.5;
  - main ≥ 0;
  - waist ≥ 0;
  - trunks ≥ −4.05 (only the heavy small stow, at `p = 0`);
  - `held_step_mm` ≤ 35.
  `tube_switch_test` asserts the held step; the rest is logged in the report.
- `measureTubeRightArm` upper ≥ 0 and forearm ≥ 0 (asserted, as today).
- `measureLiftArmClearance` inside ≤ 17 ms, return ≥ 0 (asserted, as today).
- `measureTubeClearance` `main_mm`, `extra_mm` ≥ 0 and `shape_step_mm - end_step_mm` ≤ 20 (asserted, as today); the tube end promises of `tubeCurves` unchanged and asserted.
- `measureTubePaths`' Doxygen records the heavy deviation: each tube gun drawn from or returned to its stow passes through the gun on the large carrier at today's hang (−88.9 medium slot, in 8.0; −63.4 small slot, out 130). It names `PLAN-handover-large-hang` as the fix, as an ISSUE link to 26-10-19-02, not by plan name.
- `bazel run //tools/arm_layout:search -- --tubes` prints the report with no search; `tube_search.hpp` holds no score or refinement API.
- The issue file 26-11-26-03 and its code link are deleted.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

- `tubePivotOffset`:
  - Classes: each suit's slots × side × a short and a long gun, plus one flat launcher.
  - Assert the formula. Left and right differ only in the sign of `forward`.
  - Precondition: the light's medium slot (no tube) is undefined; do not test it.
- `tubePivotPoint`:
  - Assert the box-frame formula.
  - It moves rigidly with the box.
  - On a held impaler box it equals the point on the folded box with the same rear face.
- `tubeIncomingPoseOn` / `tubeOutgoingPoseOn` / `tubeSwitchPosesAt` (every suit, slot and gun; pitches −60, 0, 60):
  - Assert the phase relations above:
    - stow frame and pivot on the lift segment over the lift phase;
    - pivot fixed over `[0.18, 0.35]`;
    - `hand_over` (`hand_back`) frame from 0.45;
    - key boxes at the leg ends;
    - holders by leg.
  - Continuity: the driven point moves at most 35 mm per 1 ms sample everywhere, and the frame is continuous.
  - The incoming hand leg is the straight segment from the `hand_over` anchor to the firing anchor at uniform speed (5 % tolerance per 1 ms step, as today's uniform-speed test, now only on hand legs).
  - Boundaries: `p` exactly at `k_tube_in_end`, `k_take_over_end`, `k_hand_back_end`, 0 and → 1.
  - Precondition violations as today.
- `tubeSwitchKeys`:
  - `lift` equals the row's;
  - `hand_back` as today;
  - no other field changes.
  - Lifts as relations, not literals: the small slot's lift puts the stowed gun's pack-side face behind every main orb's rear point by at least `k_tube_gun_inflation_mm`; the medium slot's lift is at least the small slot's and at least `2 max stowHalfDepth + k_stow_gap`.
- `tubeReport`: as today's smoke (names the trunk, stowed-gun, share and right-arm fields per gun).
- Smoke: a medium-suit switch from slot 1 to slot 2 run through `tubeSwitchPoses` at 1 ms. The incoming box keeps the stow frame until 11 ms and is barrel down by 30 ms. The outgoing box is on the `hand_back` key at 85 ms and on its stow at 150 ms.
- Do not test: the probe's clearance figures as literals (the report logs them), the ease shape beyond the phase relations, `K`'s exact position, the lift values as numbers.

## Playtest steps

P-ARM-70. Scene viewer, `tools/scene_viewer/scenes/tubes_a_switch.sh` (1280x720, body and mesh, back, side and front). Every suit draws slot 1 at 300; medium and heavy switch to slot 2 at 800.
- Shots on the draw: 300, 310, 320, 330, 340, 350, 360, 370.
- Shots on the put-away: 880, 900, 920, 930, 940, 950.
- Also `tubes_b_hand_back.sh` with its heavy views.

Correct:
- On the draw the gun slides straight back off its stow (300–310), behind the lower-back thrusters. It turns about its right end, barrel swinging down, with the tube's bend barely moving (310–330). It then hangs barrel down and travels round the right hip to beside the thigh (330–365), where the right hand takes it.
- On the put-away the left tube takes the barrel-up gun beside the left hip at 885. It carries it back round the hip, turns it up from below into the stow plane (920–940) and pushes it forward onto its stow (940–950).

Wrong:
- a gun crossing a thruster or the other stowed gun;
- a quarter turn within one frame;
- the gun hanging inside the thruster cluster;
- the heavy's gun through the hanging large gun. This is expected until `PLAN-handover-large-hang` lands; note it but do not fail it.

Over-corrected: the gun swinging far out from the hip (more than a forearm's length), or the turn so slow that the gun is still horizontal beside the hip.

## Sequencing

1. Tool trim (tools only):
   - remove the score and refinement API from `tube_search.{hpp,cpp}`;
   - make `runTubes` print the report only;
   - update the `search_main.cpp` usage and the BUILD comments;
   - delete the score and refinement cases in `tube_search_test.cc` and keep the report cases;
   - list the deleted cases.
   Green on its own.
2. Rule and data (one commit; shared headers):
   - `tube_arms.hpp`: `TubeSlotRow::lift`, `TubeSwitchKeys::lift`, rows, `tubeSwitchKeysOf`; remove `swing` and `swing_back`;
   - `tube_switch.{hpp,cpp}`: constants, `tubePivotOffset`, `tubePivotPoint`, the tube legs, the phantom-ended hand legs; remove `k_tube_stow_turn_delay` and `legPose`'s delay parameters.
   Retarget, keeping each test's intent:
   - `tube_switch_test`: timeline in `k_tube_in_end` terms; jump bound 35 mm for the driven point, the free tube ends keeping 20; uniform speed on hand legs; held step ≤ 35;
   - `tube_arm_lift_test`: the window by `k_tube_in_end`;
   - `hand_follow_test`: a scenario that still produces a jump;
   - `app:human_arm_pose_test`: `k_tube_in_end` symbolically;
   - `tube_arms_test`: the swing and swing-back cases go, `KeysSitWhereTheRowsSay` and `KeysPointAsDocumented` drop the swing.
   Delete `tube_stow_turn_test.cc` and its BUILD target. List everything under "Tests I rewrote or deleted".
3. Documentation:
   - `tube_layout.hpp` and `tube_arms.hpp` measured figures from the report;
   - the deviation text;
   - `sidearm_hand.hpp` "(1/3)" → "(13/30)";
   - `human_arm_pose.hpp:347` "2/3" → "17/30";
   - the `tube_switch.hpp` file comment;
   - the two scene scripts' headers;
   - delete `docs/issues/low-26-11-26-03-switch-gun-through-heavy-hip-thrusters.md` and its `\todo` link in `tube_switch.hpp`.
   Report for the orchestrator:
   - the new 26-10-19-02 (a) and (b) figures;
   - that 26-11-17-12 (e) is resolved;
   - that 26-10-19-04 (f) keeps only the utility arm's lift.

Runs in parallel with `PLAN-handover-left-grip` (disjoint files). `PLAN-handover-large-hang` starts after this lands.

## Out of scope / follow-ups

- `PLAN-handover-large-hang`: the heavy's large gun idles with segment 2 horizontal (developer, 2026-11-27), which turns the large-gun deviation into a promise (8.0 mm measured).
- Gun against gun on interrupted and overlapping switches (26-11-17-12 (a)–(d)).
- The tubes against other stowed guns got worse, −34.9 → −76.2 (heavy small disc launcher S, out; measured, not promised). It is likely the large stand-in at today's hang; re-measure in the large-hang plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes pivot-1..4, BASE 8e7a322; rows; developer decisions), and every criterion was recomputed from them (phase ms from the shares × 65 ms).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results with passed sanity lines; derived data listed.
- [x] Playtest ID free (P-ARM-70); shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is one step; the plan is at the size limit, and the Blast radius section says why it is not split.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
