# PLAN-sidearm-snap: the side arm rests on a thin harness on top of the right forearm and flips about the wrist into the open hand (and back); the arm moves, the hand opens and closes, all within the existing 20 ms draw

Status: parked (developer: re-plan before it continues). Implementation and fix round 1 sit on branch `worktree-agent-a3a8267f0b23c458c` (worktree `.claude/worktrees/agent-a3a8267f0b23c458c`; green; issue file `high-26-10-19-07-sidearm-harness-clearance.md` and the A8 trims are on it). Why parked: with the rest riding the hand frame (N2), the rested pistol goes through the helmet and visor whenever another gun is held, on every suit; every draw passes that pose and fills a third of the first-person view for a tick; with melee current the rest sits 55-121 mm inside the trunk; the side-arm boxes (pistol 312 mm) are longer than the forearm (about 255 mm); near phi = 0 the gun sits 5 mm inside the open hand; the put-away to a tube gun flips the hand at pitch >= 75 deg; pivot_up sits at its range bound (80 mm) on every suit; the strap reads as a 1-2 px sliver and the hinge not at all. The re-plan decides the rest (not riding the raised hand, or a shorter folded envelope, or a slide along the forearm), adds the head and the first-person view to the search, and makes the strap legible. The scene viewer renders whole 10 ms ticks only, so the snap (draw progress 0.5 to 1) has no picture; the scene script's 2 ms frames do not exist.
High pair: no (presentation only; one new rigid mechanism, a hand open share, the side-arm schedule in two animation headers, one rule change in the right hand's tube put-away; a small search)
Backlog source: the player-model redesign draft, "Step 5" ("the correct animation of the real arms ..."); its file has left `docs/backlog/`, the developer's design below is the source. Plan 5e, the last of step 5.
Concept sources: `guidance/unbound - armors - public summary.csv` row ",side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time"; `guidance/unbound - weapons - public summary.csv` row ",general,"in this category there are quite some unique choices, ...; side arms are mounted to the right arm, always ready"". No `guidance/deviation-*.md` touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions

- S1 (2026-10-05) The design, quoted: "there is a mechanism in the arm that holds the sidearm and snaps it into the open hand/snaps it back (which is why it is so fast), the arm animation is simply moving the arm forward, open the hand, weapon snaps in, close hand, done. Mechanism could be so thin harness, anchored at the upper side of the wrist that swings the sidearm around so that it's handle lands in the hand."
- S2 (2026-10-05) "Keep 15 ms, slow-mo only." The side-arm draw keeps its sim duration, whatever `slotSwitchDuration` gives: today the suit's 150 ms / `k_sidearm_switch_divisor` (10) rounded up to the 10 ms switch granule, so **20 ms** on every suit. At full speed it reads as an instant snap; the sequence is seen in slow motion and replays. No sim change.
- S3 (2026-10-05) "Top of forearm, flip about wrist." The rest moves from the outside to the top of the right forearm, muzzle toward the elbow and upside down. The hinge sits on the thumb side of the wrist, its axis the back-of-hand normal.
- S4 (2026-10-05) Side arms in the utility arm's end effector come later (edge case); not here.
- S5 (2026-10-19) Drawing the side arm from a tube-stowed gun: **the right hand lets go of the outgoing tube gun at once** (switch start). The left hand carries it alone. It blends onto the gun's front attach over `[0, k_take_over_end]` exactly as now. The gun's tube path and its `Holder` labels are unchanged. The right hand is free for the snap. Accepted cost: in slow motion the outgoing gun runs its first leg with only the left hand reaching for it.
- S6 (2026-10-19) The plan was parked until PLAN-hold-aim-fire had decided the drawn side arm's hold. That plan has landed (hold table, `HoldClass::k_side_arm`), and so have the tube arms. This revision is built on both. Status ready.
- Inherited: D-5-2 (relative speed rule), D-5-3 (test-time promises only, joint-limit table with greenlight, no runtime check).

## Planner decisions for this plan

- N1 **The harness is one rigid hinge on the hand.**
  - Pivot `Π` = `wrist + f·pivot_forward + t·pivot_up`, with `f` = `hand_forward` and `t` = the thumb-side direction `cross(hand_up, hand_forward)` of the right hand.
  - Hinge axis `a` = `hand_up` (the back-of-hand normal).
  - The gun at harness angle `φ` is the in-hand pose `B_hand` (N1a) rotated about the line `(Π, a)` by `φ`. `φ = 0` is in the hand; `φ = Θ` is the rest.
  - N1a `B_hand`: the side arm's box with axes `forward = hand_forward`, `right = hand_up`, `up = cross(right, forward)`, placed so that `gripPalmPoint(B_hand, w, suit, k_right) == palmCenter(suit, arm)`. On the settled hold `B_hand` is not required to equal the hold table's `firingWeaponPose` (the hand's axes follow the solved arm, not the gun). The drawn gun on the settled hold stays `heldWeaponPose` (N3a).
  - So the rest is the in-hand pose flipped back over the wrist, and the harness length is exact at every `φ` by construction.
  - Searched per suit: `pivot_forward`, `pivot_up`, `Θ`. Fixed: the axis.
- N2 **The harness rides the hand frame.** The rest follows the right hand in every hold. So the obstacles the search must clear are the held gun of another slot (hold table pose), the tube guns on their switch paths, the forearm and the open hand.
- N3 **The hand opens and closes continuously.** `HumanArmPose` gains `open_share` in [0, 1]. The digit curls are `lerp(digitCurl(grip, d), digitCurl(k_open, d), open_share)` per angle, and `humanHandPoses` passes it to `handPose`.
- N3a **Handing the drawn box over to the hold.** While the side arm is drawn (`t_d < 1`), its box is the harness gun. At `t_d = 1` it is `heldWeaponPose` exactly, as today: fire points (`heldGunMuzzleAnchor`) and the hold table are untouched. The step between `sidearmHarnessPose(.., settled right arm, 0).gun` and `heldWeaponPose` is measured by the model, not hidden (`k_handover` below). The search's objective does not see it; the hold is the hold table's.
- N4 **Schedules** (fractions of the side arm's own progress; each phase eased with `armReadyEase`):
  - Draw (`t_d` = `slotSwitchProgress`, 20 ms):
    - "reach" `[0, 1/2]` (0 to 10 ms): the right hand target blends from `R0` (Design §3) to `grip(B)` (`B` = `firingWeaponPose(state, aim, current)`, the hold table's side-arm pose), and `open_share` goes 0 → 1;
    - "snap" `[1/2, 17/20]` (10 to 17 ms): `φ` from `Θ` to 0, the hand at `grip(B)` and open;
    - "close" `[17/20, 1]` (17 to 20 ms): `open_share` 1 → 0;
    - at `t_d = 1` the right arm is `settledHoldArms`' right arm exactly.
  - Put-away (`t_s` = `slotStowProgress`, the suit's 150 ms):
    - "open" `[0, 1/10]` (0 to 15 ms): `open_share` 0 → 1, the hand still at `grip(B)`;
    - "snap back" `[1/10, 1/3]` (15 to 50 ms): `φ` from 0 to `Θ`. It ends at `k_tube_in_end`, so the flip is done before the hand takes an incoming tube gun at the right hand-over key;
    - the hand leaves at `r = 1/10` for its incoming target `T_in`, arriving at `e`. `e` = `k_tube_in_end` for an incoming tube gun (the hand-over grip, where the incoming rule wants it), `e` = 1 otherwise. The blend is `blend(grip(B), T_in, armReadyEase((t_s − r)/(e − r)))`. The hand stays open and closes (`open_share` 1 → 0) over the last fifth of the blend, `[e − (e − r)/5, e]`.
  - The fractions are engineering choices. They follow the developer's order "move, open, snap, close", and the snap gets the largest share because it is the mechanism's motion.
  - An interrupted switch restarts like a tube switch: a put-away of a side arm that was still mid-draw starts from `φ = 0` (a jump, accepted as on the tubes).
- N5 **The harness draw.** A flat strap from `Π` to the gun's attach point `A`: the centre of `B_hand`'s top face's rear edge, carried rigidly with the gun. Section 8 × 3 mm (engineering: "thin"). It is drawn as an oriented box in the suit's body colour darkened by `k_arm_darken_scale`, with a sphere of radius 4 mm at `Π` (the hinge). It draws in every 3D suit model and in first person, through `addCarrierArms`.
- N6 **Promises (test-time).** Model `animation:sidearm_model`. Predicates are `held_arm_model`'s right-arm kinds plus the gun's and strap's clearance. Speed: arm_layout's R5 (`k_uneven`, `k_long`) per phase.
- N7 **The right hand on a side-arm draw from a tube gun (S5).** In `humanArmPoses` the outgoing-tube rule for the right hand (on `grip(O)` for `t_out < k_take_over_end`, then the blend to `T_right` until `k_tube_in_end`) is skipped when the current slot is the side-arm carrier's. Its left-hand part stays as it is. `R0` is then `grip(O(0), w', right)`, where the hand was. This also closes issue 26-10-13-02 item (f) for every draw (a free hand blends from where it was).

## Goal

The side arm visibly lives on the right forearm, on a slim strap hinged at the back of the wrist. Drawing it follows the developer's sequence: the arm comes forward, the hand opens, the gun flips over the wrist into the palm, and the hand closes. Putting it away is the reverse. At full speed it stays the instant 20 ms snap the concept asks for ("always ready"); in slow motion it reads as a mechanism. The rested gun never clips the forearm, the hand, a held gun or a tube gun.

## Scope

- In:
  - `SidearmHarness` per suit (`pivot_forward`, `pivot_up`, `rest_angle`) in a new modelling leaf header; `sidearmHarnessPose` (gun, strap and hinge at an angle on a hand); the new side-arm rest (`idleWeaponPose` for the `k_side_arm` carrier).
  - The draw and put-away schedules (N4) in `weaponBoxPoses` and `humanArmPoses`; the current harness angle `sidearmHarnessAngle`.
  - N7's right-hand rule on a side-arm draw from a tube gun.
  - `HumanArmPose::open_share`, `blendedDigitCurl`, `handPose` reading it.
  - The strap and hinge draw (`render/entity_effects`, from `addCarrierArms`).
  - The model `:sidearm_model`, the search `--sidearm`, the rows, the assertions.
  - One scene script at 1280×720, slowed by the scene viewer's own time steps (`--at` 2 ms apart).
  - Issue items closed: 26-10-13-02 (f), 26-09-16-02 (f) (the side-arm pistol floating unheld at a switch start), nit-26-09-15-09 (b)'s "the sidearm floats ahead of the hand early in a switch".
- Out:
  - Any sim value (S2): the 20 ms draw and the 150 ms put-away stay; `slotSwitchDuration`, `slotSwitchProgress`, `slotStowProgress` are untouched.
  - The hold table, `firingWeaponPose`, `heldWeaponPose`, fire points.
  - The tube paths (`tubeSwitchPoses`, `Holder`, the keys) and the left hand's tube rules.
  - Side arms in the utility arm (S4). A side-arm weapon on a small or medium carrier (a pistol when the side-arm carrier is taken) is tube-stowed and stays so.
  - The melee forearm rest (left arm): unchanged, `detail::forearmRestPose` stays for it.
  - The 2D view's drawing of the strap. 2D draws weapon boxes only, so the box moves and the strap is 3D only.
  - The hand's grip geometry; the trigger boxes on rest weapons (26-09-16-02 (d), all weapons).

## Current state

- `unbound/game/loadout.hpp`: `slotSwitchDuration` for the slot on the side-arm carrier is `slot_switch_duration / k_sidearm_switch_divisor` rounded up to `k_slot_switch_granularity` (10 ms), so 20 ms. Every suit's `slot_switch_duration` is 150 ms.
- `src/unbound/animation/weapon_progress.hpp`: `slotSwitchProgress` (current slot, 20 ms for the side arm); `slotStowProgress` (previous slot, the suit's 150 ms for a side-arm previous slot).
- `src/unbound/animation/weapon_motion.hpp`:
  - `idleWeaponPose` for the `k_side_arm` carrier is `detail::forearmRestPose(arms.right, ...)`: along the outside of the right forearm (`n` outward rule, `k_forearm_rest_gap_mm`), muzzle toward the hand. The melee weapon shares the helper on the left arm. The function carries `\todo ISSUE 26-09-16-02`.
  - `weaponBoxPoses`: the side-arm slot as current is `blendWeaponPose(idle, heldWeaponPose, t)`, then `heldWeaponPose` at `t >= 1`; as previous it is `blendWeaponPose(firingWeaponPose(.., slot), idle, t_out)`. Tube-stowed slots run `tubeSwitchPoses`; the large slot runs `armReadyPose`.
- `src/unbound/animation/human_arm_pose.hpp`:
  - `HumanArmPose {shoulder, elbow, wrist, hand_forward, hand_up, hold, grip}`; `HandGrip` has `k_open`; `digitCurl(grip, digit)`; `palmCenter`; `gripPalmPoint`; `detail::gripTarget`, `detail::blendedHand`, `detail::frontAttachTarget`.
  - `settledHoldArms` / `detail::settledHoldTargets`: the side arm is right `k_grip` on `grip(B)` (B the hold table's pose), elbow toward `holdElbowPole`, left ready.
  - `humanArmPoses`, switch rules:
    - incoming tube gun: the right hand goes ready → hand-over grip over `[0, k_tube_in_end]`;
    - any other switch (the side-arm draw among them): the right target is `blend(ready_T, T, t)`;
    - outgoing tube gun: right hand on `grip(O)` for `t_out < k_take_over_end` (2/15, 20 ms), then blending to `T_right` until `k_tube_in_end`, "whatever the incoming slot (the side arm ... included)". So today the drawn side arm arrives at 20 ms and the right hand only at 50 ms.
    - The function carries `\todo ISSUE 26-10-13-02 Side-arm draw hand jump and ready-arm lengths`.
- `src/unbound/animation/hand_pose.hpp`: `handPose(suit, side, hand bone, grip)` curls by `digitCurl(grip, d)`; `humanHandPoses` passes `arms.<side>.grip`.
- `src/unbound/animation/tube_switch.hpp`: `k_take_over_end` 2/15, `k_tube_in_end` 1/3, `k_hand_back_end` 2/3; `tubeSwitchPoses`, `tubeSwitchPosesAt`, `tubeOutgoingProgress`, `tubeSlotOf`; `tubeCurves`.
- `src/unbound/animation/tube_layout.hpp`: the tube promise model (gun clearance promised, tube clearance reported), `k_tube_sample_share`.
- `src/unbound/animation/held_arm_model.hpp`: `HeldArmViolationKind {k_reach, k_limits, k_limb, k_arm_gun}`, `heldCases`, `largestWeaponOf`, `placedOn`, `drivenMotionSet`.
- `src/unbound/animation/arm_layout.hpp`: `k_arm_ready_pitches` (13 pitches −89..89); R5 `k_uneven` and `k_long` (the rule text of `armReadyViolations`).
- `src/unbound/animation/arm_ready_pose.hpp`: `armReadyEase` (smoothstep).
- `unbound/modelling/suit/tube_arms.hpp`: the pattern for a per-suit leaf table with its own target (`//unbound/modelling:tube_arms`, `k_tube_rows`, a constexpr lookup).
- `src/unbound/render/entity_effects.hpp`: `addCarrierArms` (tubes, then the heavy's large arm), drawn for remote agents and the ego in every view including first person (`renderer3d_impl.cpp`); `k_arm_darken_scale` in `entity_visual_tuning.hpp`.
- `tools/arm_layout/search_main.cpp`: `search --suit .. | --hold .. | --tubes [--suit S] [--report]`; `tube_search.hpp/.cpp` is the pattern for a mode in its own target.
- `tools/scene_viewer/scenes/*.sh`: scripts call `bazel-bin/tools/scene_viewer/scene_viewer --out --suit --suit-model --weapons --camera --do --at --size`; `--weapons` lists melee, slots 1..4, arm.
- Tests that pin today's side-arm rest or draw and change with this plan (the tester rewrites the side-arm half, the melee half stays): `weapon_motion_test.cc` `IdleWeaponPoseTest.SidearmAndSwordRestAlongTheOutsideOfTheirPosedForearms`, `...TheStrappedSidearmMovesWithTheForearmWhenATwoHandedWeaponIsDrawn`, the switch-tick expectations around line 335. `tube_switch_test.cc` `ASingleGunSwitchRunsOnlyTheTubeGunsPath` pins only the gun poses and holders and stays.
- Issues: low-26-10-13-02 (item (f) closed here, (e) stays), low-26-09-16-02 (item (f) closed here), nit-26-09-15-09 (item (b): the side-arm clause closed here, the rest stays), low-26-10-18-12 (core-body-only clearance; this model shares that limit, see §6).

## Design

### 1. Data (modelling, new `unbound/modelling/suit/sidearm_harness.hpp`, target `//unbound/modelling:sidearm_harness`)

```
struct SidearmHarness { MilliMeterI32 pivot_forward; MilliMeterI32 pivot_up; DegreeI32 rest_angle; };
inline constexpr std::array<SidearmHarness, 3> k_sidearm_harness_rows{...};   // light, medium, heavy
constexpr SidearmHarness sidearmHarness(suit::SuitType);
struct StrapSection { MilliMeterI32 width; MilliMeterI32 thickness; };
inline constexpr StrapSection k_sidearm_strap_section{8 * mm, 3 * mm};
inline constexpr MilliMeterI32 k_sidearm_hinge_radius = 4 * mm;
```

- Static_asserted for every row: `pivot_forward` a multiple of 5 in [−80, 40] (behind or ahead of the wrist along the hand); `pivot_up` a multiple of 5 in [0, 80]; `rest_angle` a multiple of 5 in [120, 230].
- The starting row per suit (engineering: just behind the wrist, on the thumb side, a full flip) is `{−20, round5(forearm_radius.end + 10), 180}`, with `forearm_radius` from the suit's `BodyProportions`. The first commit pastes these literals; step 6 replaces them with the search's output.
- Deps: units and `suit::SuitType` only (leaf).

### 2. Harness pose (animation, `human_arm_pose.hpp`, beside `gripPalmPoint`)

- `sidearmHarnessPose(suit, w, arm, φ)` → `{gun, strap, hinge}`:
  - `B_hand` as N1a;
  - `Π` and `a` as N1, from `sidearmHarness(suit)`;
  - the gun is `B_hand` rotated about `(Π, a)` by `φ` (Rodrigues; centre and axes);
  - the strap is the box of `k_sidearm_strap_section` from `Π` to `A(φ)`. `A` is the attach point (N5) rotated likewise. Its `forward` is `unit(A − Π)`, its `up` (thickness) is `a`, its `right` (width) is `cross(forward, up)`, and its half extents are (width/2, thickness/2, `|A − Π|`/2).
- `:human_arm` gains the dep `//unbound/modelling:sidearm_harness`.
- The rest: `idleWeaponPose` for the `k_side_arm` carrier is `sidearmHarnessPose(suit, w, humanArmPoses(..).right, Θ).gun` (Θ in radians). The side-arm half of the forearm-rest Doxygen and of its clearance contract is deleted (the melee half stays; `k_forearm_rest_gap_mm`'s brief names only the sword).

### 3. Schedules (animation, `weapon_motion.hpp`, `human_arm_pose.hpp`)

- With `ease` = `armReadyEase` and N4's bounds:
  - `sidearmDrawAngle(Θ, t_d)` = `Θ` for `t_d ≤ 1/2`, `Θ · (1 − ease((t_d − 1/2)/(7/20)))` up to 17/20, 0 after.
  - `sidearmPutAwayAngle(Θ, t_s)` = 0 for `t_s ≤ 1/10`, `Θ · ease((t_s − 1/10)/(7/30))` up to 1/3, `Θ` after.
- `sidearmHarnessAngle(state, presentation, now)` → `optional<double>`: nullopt when no occupied slot is on the side-arm carrier, else for that slot: current with `t_d < 1` → `sidearmDrawAngle`; current settled → 0; just-left previous with `t_s < 1` → `sidearmPutAwayAngle`; otherwise `Θ`.
- `weaponBoxPoses`, the side-arm carrier's slot: as current, `sidearmHarnessPose(.., right arm of humanArmPoses, sidearmDrawAngle(Θ, t_d)).gun` while `t_d < 1`, then `heldWeaponPose` (N3a); as previous with `t_s < 1`, `sidearmHarnessPose(.., right arm, sidearmPutAwayAngle(Θ, t_s)).gun`; otherwise the rest. The tube and large branches are unchanged.
- `humanArmPoses`, right arm (the left arm's rules are unchanged; every arm not named here has `open_share` 0):
  - Draw (current slot on the side-arm carrier, `t_d < 1`): the "any other switch" right blend is replaced by:
    - for `t_d < 1/2`: `blend(R0, grip(B), ease(2 t_d))`, hold `k_grip`;
    - from `t_d = 1/2`: `grip(B)`.
    - `R0` is `grip(O(0), w', right)` when a tube gun is outgoing (N7: the right-hand part of the outgoing-tube rule is skipped), else the ready target.
    - `open_share` = `ease(2 t_d)` up to 1/2, 1 up to 17/20, then `1 − ease((t_d − 17/20)/(3/20))`.
    - The elbow hint is the settled hold's (`targets.right_hint`, the side-arm pole) throughout.
  - Put-away (previous slot on the side-arm carrier, `t_s < 1`): the right hand is `grip(B')` (`B'` = `firingWeaponPose(state, aim, previous)`) with hold `k_grip` until `r = 1/10`, then N4's blend to `T_in`. `T_in` is the right target the rules above give for the incoming slot: the hand-over grip for an incoming tube gun (`e = k_tube_in_end`; this replaces that rule's ready start for `t < k_tube_in_end`), the ready target otherwise (`e = 1`). `open_share` follows N4.
  - A settled hold has `open_share` 0.
- Durations, `slotSwitchProgress`, `slotStowProgress` and every tube box are untouched.

### 4. Hands (animation, `hand_pose.hpp`, `human_arm_pose.hpp`)

- `HumanArmPose::open_share` (default 0).
- `blendedDigitCurl(grip, open_share, d)` beside `digitCurl`: per angle `(1 − s)·digitCurl(grip, d) + s·digitCurl(k_open, d)`, `s` = `clamp(open_share, 0, 1)`.
- `handPose(suit, side, hand, grip, open_share = 0.0)` curls by `blendedDigitCurl`; `humanHandPoses` passes `arms.<side>.open_share`.
- At `open_share == 0` every result is bit-identical to today (`blendedDigitCurl` returns `digitCurl` unchanged for `s == 0`, without arithmetic).

### 5. Render (`render/entity_effects.hpp/.cpp`)

- `addSidearmHarness(entity_renderer, state, presentation, aim, now, motion, body_color)`: when `sidearmHarnessAngle` is engaged, it draws the strap of `sidearmHarnessPose(suit, w, humanArmPoses(..).right, φ)` as one oriented box (`addOrientedBox`) and one sphere of `k_sidearm_hinge_radius` at the hinge, both in `body_color` darkened by `k_arm_darken_scale`. Otherwise it draws nothing.
- `addCarrierArms` calls it first (before the tubes) in every suit model. So it draws for remote agents and the ego, first person included. Its Doxygen names the call.

### 6. Model (animation, new `src/unbound/animation/sidearm_model.hpp/.cpp`, target `:sidearm_model`)

- Cases per suit, standing (the `drivenMotionSet` standing state, zero motion), at every pitch of `k_arm_ready_pitches`, for every side-arm weapon `w` (category `k_side_arm`, `WeaponType` order) on the side-arm carrier:
  - Rest: `w` resting while the right hand is (a) ready (melee current), (b) holding, settled, the largest small gun and (when the suit has a medium carrier) the largest medium gun (`largestWeaponOf`), (c) on a tube switch of the largest small gun: drawn from melee and put away to melee, and on suits with a medium carrier switched small ↔ medium both ways, at `t = k/40`.
  - Draw: `w` drawn from (a) the melee slot, (b) the largest small gun (tube outgoing, N7), (c) the arm slot holding the railgun; at `t_d = k/40`.
  - Put-away: `w` put away to (a) the melee slot, (b) the largest small gun (tube incoming), (c) the arm slot; at `t_s = k/40`.
  - Evenness samples at `k/100` per phase.
- Violations `SidearmViolationKind`, one per `(case, partner, sidearm, pitch, kind)` with the worst depth:
  - `k_gun_body`: a side-arm sample inside a core-layer (`buildCoreBody`) trunk, head or leg part;
  - `k_gun_arm`: a side-arm sample inside the right upper arm, elbow or forearm part, or any left-arm part; samples within 10 mm of `Π` are exempt (the hinge);
  - `k_gun_hand`: a side-arm part other than its trigger box inside a right-hand box while `φ > 0`. At `φ = 0` the grip contract governs instead;
  - `k_gun_gun`: a side-arm sample inside another posed gun box (the settled held gun, a tube gun on its path);
  - `k_strap`: a strap sample within 1.5 mm (half its thickness) of a core-layer part other than the right hand and forearm, or inside a posed gun box;
  - `k_limits`, `k_limb`, `k_reach`: `held_arm_model`'s, for the right arm at each sample;
  - `k_uneven`, `k_long`: R5 per phase, for the gun's centre and axes and the right palm and arm directions (floors 1 mm, 0.5°);
  - `k_handover` (reported, never in A3): the distance between `sidearmHarnessPose(.., settled right arm, 0).gun`'s centre and `heldWeaponPose`'s, and the angle between their forwards, when either tops 5 mm or 5°;
  - `k_gun_tube` (reported, never in A3, like the tube model's tube clearance): a side-arm or strap sample within its own radius of a tube piece (`tubeCurves`).
- `sidearmViolations(table, harness, suit)` → sorted vector, pure, deterministic. `sidearmViolationAsserted(v)` is false exactly for `k_handover` and `k_gun_tube`. Consistency: the model's poses equal `weaponBoxPoses` and `humanArmPoses` at `t = k/10` within 1e-6 mm.
- Known limit, shared with issue 26-10-18-12 (a): clearance is measured against `buildCoreBody`, not the drawn body. The coder adds this model to that issue's text (one line); no new issue.
- Deps: `:human_arm`, `:hand`, `:weapon`, `:tube_switch`, `:held_arm_model`, `:arm_layout` (pitches, R5), `:arm_ready` (ease), `:body_overlap`, `:joint_limits`, `//unbound/modelling:sidearm_harness`, `//unbound/modelling:suit`.

### 7. Search (`tools/arm_layout`, new `sidearm_search.hpp/.cpp`, target `:sidearm_search`; mode `--sidearm` in `search_main.cpp`)

- Descent on `(pivot_forward, pivot_up, rest_angle)`. Moves: ±5, ±10, ±20 mm on each length, ±5, ±15 degrees on the angle, minus first.
- Objective: (asserted `sidearmViolations` count, `|rest_angle − 180| + |pivot_forward + 20| + |pivot_up − start.pivot_up|`). Start: the starting row (§1). Admissible within the §1 ranges. Ties go to the earliest move; a move applies only if strictly better.
- Binary: `bazel run //tools/arm_layout:search -- --sidearm [--suit light|medium|heavy] [--verbose]` (every suit without `--suit`). It prints `{.pivot_forward = .., .pivot_up = .., .rest_angle = ..}` per suit, the asserted count and, with `--verbose`, every violation as `case partner sidearm pitch t kind depth`.
- `SidearmSearchResult { SidearmHarness harness; std::size_t violations; }`.

### 8. Scene shot (art critic; 1280×720)

`tools/scene_viewer/scenes/sidearm_a_snap.sh`, output `generated/sv/sidearm-snap/<model>/<suit>/<camera>/`, `--suit-model body` and `mesh`, cameras `side` and `front`, every suit:
- the draw from the melee slot: `--weapons melee,pistol`, `--do "switch:0@0,switch:1@300"`, `--at 300,302,304,306,308,310,312,314,316,318,320` (the 20 ms draw at 2 ms steps);
- the draw from the small gun: `--weapons melee,pistol,chaingun_s`, `--do "switch:2@0,switch:1@300"`, the same `--at`;
- the put-away to the melee slot: `--weapons melee,pistol`, `--do "switch:1@0,switch:0@300"`, `--at 300,305,310,315,320,330,340,350,375,400,450`;
- the rest with a small gun held: `--weapons melee,pistol,chaingun_s`, `--do "switch:2@0"`, `--at 300`.
- The header comment states correct and wrong, as the tube script does.

### Public API sketch

```cpp
// unbound/modelling/suit/sidearm_harness.hpp  (new target //unbound/modelling:sidearm_harness)
/// \brief The side arm's wrist harness: a hinge `pivot_forward` along the right hand's
///   `hand_forward` from the wrist and `pivot_up` along its thumb side (`cross(hand_up,
///   hand_forward)`), its axis the hand's `hand_up` (the back-of-hand normal); `rest_angle` the
///   turn about that axis from the in-hand pose to the rest on top of the forearm. Every row:
///   `pivot_forward` a multiple of 5 in [-80, 40], `pivot_up` a multiple of 5 in [0, 80],
///   `rest_angle` a multiple of 5 in [120, 230] (static_asserted).
struct SidearmHarness { MilliMeterI32 pivot_forward; MilliMeterI32 pivot_up; DegreeI32 rest_angle;
    constexpr bool operator==(SidearmHarness const&) const = default; };
/// \brief `suit`'s harness row (`k_sidearm_harness_rows[suit]`). \pre `suit` valid.
[[nodiscard]] constexpr SidearmHarness sidearmHarness(suit::SuitType suit);
/// \brief A flat strap's section: `width` across, `thickness` along its flat normal.
struct StrapSection { MilliMeterI32 width; MilliMeterI32 thickness; };
/// \brief The harness strap's section, 8 x 3 mm.
inline constexpr StrapSection k_sidearm_strap_section{8 * mm, 3 * mm};
/// \brief The drawn hinge sphere's radius, 4 mm.
inline constexpr MilliMeterI32 k_sidearm_hinge_radius = 4 * mm;

// src/unbound/animation/human_arm_pose.hpp
/// \brief (changed) ... `open_share` in [0, 1]: how far the hand is opened from its `grip`'s curl
///   toward `k_open`'s; 0 for every arm except the right arm during a side-arm draw or put-away
///   (`humanArmPoses`).
struct HumanArmPose { /* as before */ double open_share = 0.0; };

/// \brief The side arm `w` on `suit`'s harness on the right arm `arm` at harness angle `phi`
///   (radians). `gun`: the in-hand box (axes `forward = arm.hand_forward`, `right = arm.hand_up`,
///   `up = cross(right, forward)`, half extents `weaponFoldedHalfExtents(w)`, placed so
///   `gripPalmPoint(gun, w, suit, k_right) == palmCenter(suit, arm)`) rotated by `phi` about the
///   line through `hinge` along `arm.hand_up`, `hinge = arm.wrist + hand_forward * pivot_forward
///   + cross(hand_up, hand_forward) * pivot_up` (`sidearmHarness(suit)`). `strap`: from `hinge`
///   to the attach point (the in-hand box's top face rear edge centre, rotated with the gun):
///   `forward = unit(attach - hinge)`, `up = arm.hand_up`, `right = cross(forward, up)`, half
///   extents (`k_sidearm_strap_section.width / 2`, `.thickness / 2`, `|attach - hinge| / 2`),
///   centre the midpoint. The hinge-to-attach distance is the same at every `phi`; a point on the
///   hinge line is fixed under `phi`; `phi = 0` gives the in-hand box itself. Pure.
/// \pre `arm`'s hand axes unit and orthogonal; `weapon::describe(w).category == k_side_arm`;
///   `suit` valid; the attach point not on the hinge line (true for every shipped row).
struct SidearmHarnessPose { WeaponBoxPose gun; WeaponBoxPose strap; Vec3<Length> hinge; };
[[nodiscard]] SidearmHarnessPose sidearmHarnessPose(suit::SuitType suit, weapon::WeaponType w,
                                                    HumanArmPose const& arm, double phi);

/// \brief The harness angle of the side-arm draw at progress `t`: `rest` for `t <= 1/2`,
///   `rest * (1 - armReadyEase((t - 1/2) / (7/20)))` up to `t = 17/20`, 0 after. Continuous,
///   non-increasing, zero slope at 1/2 and 17/20. Pure.
[[nodiscard]] double sidearmDrawAngle(double rest, double t);
/// \brief The harness angle of the side-arm put-away at progress `t`: 0 for `t <= 1/10`, `rest *
///   armReadyEase((t - 1/10) / (7/30))` up to `t = 1/3`, `rest` after. Continuous,
///   non-decreasing, zero slope at 1/10 and 1/3. Pure.
[[nodiscard]] double sidearmPutAwayAngle(double rest, double t);

// humanArmPoses: (changed) \detail gains the side-arm rules of the plan's Design §3, stated in full:
//   the draw's right target, R0, open_share and hint; the put-away's right target, r = 1/10, e
//   (k_tube_in_end for an incoming tube gun, else 1), the ease, open_share; the outgoing-tube rule's
//   right-hand part skipped when the current slot is on the side-arm carrier (left part unchanged);
//   at slotSwitchProgress == 1 the right arm is settledHoldArms' right arm with open_share 0. The
//   sentence "This applies whatever the incoming slot (the side arm ... included)" is narrowed to
//   the left hand.

// src/unbound/animation/hand_pose.hpp
/// \brief The curl of `digit` for `grip` opened by `open_share` (`s`, clamped to [0, 1]): per
///   angle `(1 - s) * digitCurl(grip, digit) + s * digitCurl(k_open, digit)`; exactly
///   `digitCurl(grip, digit)` when `s == 0`, exactly `digitCurl(k_open, digit)` when `s == 1`.
///   Pure.
[[nodiscard]] constexpr DigitCurl blendedDigitCurl(HandGrip grip, double open_share, Digit digit);
// handPose: (changed) gains `double open_share = 0.0` and curls by blendedDigitCurl;
//   bit-identical to before at 0. humanHandPoses: passes each arm's open_share.

// src/unbound/animation/weapon_motion.hpp
/// \brief The current harness angle (radians) of `state`'s side arm: nullopt when no occupied
///   slot is carried by the side-arm carrier; for that slot, current with `slotSwitchProgress < 1`
///   -> `sidearmDrawAngle(rest, t)`; current and settled -> 0; the just-left previous slot with
///   `slotStowProgress < 1` -> `sidearmPutAwayAngle(rest, t_out)`; otherwise `rest`. `rest` is
///   `sidearmHarness(suit).rest_angle` in radians. Pure.
/// \pre as `weaponBoxPoses`.
[[nodiscard]] std::optional<double> sidearmHarnessAngle(PlayerState const& state,
    AgentPresentation const& presentation, TickPoint now);
// idleWeaponPose (k_side_arm carrier): (changed) sidearmHarnessPose(.., humanArmPoses(..).right,
//   rest).gun; the forearm rule and its clearance contract keep only the melee weapon.
// weaponBoxPoses: (changed) the side-arm carrier's slot: current with t < 1 ->
//   sidearmHarnessPose(.., right arm, sidearmDrawAngle(rest, t)).gun; current settled ->
//   heldWeaponPose; previous with t_out < 1 -> sidearmHarnessPose(.., right arm,
//   sidearmPutAwayAngle(rest, t_out)).gun; else the rest.

// src/unbound/render/entity_effects.hpp
/// \brief The side arm's harness: when `sidearmHarnessAngle(state, presentation, now)` is engaged
///   (`phi`), the `strap` of `sidearmHarnessPose(suit, w, humanArmPoses(state, aim, now, motion,
///   presentation).right, phi)` as one oriented box and a sphere of `k_sidearm_hinge_radius` at
///   its `hinge`, both in `body_color` darkened by `k_arm_darken_scale`; nothing otherwise. From
///   state alone, so a joined client draws the same. The 2D renderer draws no harness.
/// \pre `aim.frame` unit; as `humanArmPoses`.
void addSidearmHarness(unbound::render3d::EntityRenderer& entity_renderer,
                       unbound::PlayerState const& state,
                       unbound::AgentPresentation const& presentation,
                       unbound::WeaponAim const& aim, unbound::TickPoint now,
                       unbound::BodyMotion const& motion, SDL_FColor body_color);
// addCarrierArms: (changed) calls addSidearmHarness first.

// src/unbound/animation/sidearm_model.hpp  (new target :sidearm_model)
enum class SidearmViolationKind : U8 { k_gun_body, k_gun_arm, k_gun_hand, k_gun_gun, k_strap,
    k_limits, k_limb, k_reach, k_uneven, k_long, k_handover, k_gun_tube };
/// \brief Which case a violation belongs to.
enum class SidearmCaseKind : U8 { k_rest, k_draw, k_put_away };
/// \brief One violation: the case, its partner (the other slot's weapon: the held or tube gun at
///   rest, the slot drawn from or put away to; `k_none` for the ready rest), the side arm, pitch
///   (degrees), progress (0 for rest), kind, worst depth (mm; degrees for an angle). Ordered by
///   the fields in this order, depth excluded.
struct SidearmViolation { SidearmCaseKind case_kind; weapon::WeaponType partner;
    weapon::WeaponType sidearm; I32 pitch_deg; double progress; SidearmViolationKind kind;
    double depth; };
/// \brief Every violation of `harness` on `suit` over the rest, draw and put-away cases: every
///   side-arm weapon on the side-arm carrier, standing, zero motion, every pitch of
///   `k_arm_ready_pitches`; rest with the right hand ready, holding the largest small (and medium,
///   when the suit has that carrier) gun settled, and on that gun's tube switches at `k/40`; draw
///   from and put-away to the melee slot, the largest small gun and the arm slot's railgun at
///   `k/40` (evenness at `k/100` per phase). Kinds: `k_gun_body` (inside a core trunk, head or leg
///   part), `k_gun_arm` (inside the right upper arm, elbow or forearm or any left-arm part; within
///   10 mm of the hinge exempt), `k_gun_hand` (a non-trigger part inside a right-hand box while
///   `phi > 0`), `k_gun_gun` (inside another posed gun), `k_strap` (within half its thickness of a
///   core part other than the right hand and forearm, or inside a gun), `k_limits`, `k_limb`,
///   `k_reach` (as held_arm_model's, right arm), `k_uneven`, `k_long` (arm_layout's R5 per phase:
///   gun centre and axes, right palm and arm directions; floors 1 mm, 0.5 degrees), `k_handover`
///   (harness gun at `phi = 0` on the settled arm vs `heldWeaponPose`: over 5 mm or 5 degrees),
///   `k_gun_tube` (within its radius of a tube piece). Sorted; one entry per (case, partner,
///   sidearm, pitch, kind), the worst. Pure, deterministic.
/// \pre `table.suit == suit`; `suit` valid.
[[nodiscard]] std::vector<SidearmViolation> sidearmViolations(JointLimitTable const& table,
    SidearmHarness const& harness, suit::SuitType suit);
/// \brief Whether `v` counts toward the promise: false for `k_handover` and `k_gun_tube`
///   (measured, reported), true otherwise. Pure.
[[nodiscard]] constexpr bool sidearmViolationAsserted(SidearmViolation const& v);

// tools/arm_layout/sidearm_search.hpp  (new target :sidearm_search)
struct SidearmSearchResult { SidearmHarness harness; std::size_t violations; };
/// \brief Coordinate descent from the starting row `{-20, round5(forearm_radius.end + 10), 180}`
///   over moves +-5, +-10, +-20 mm per length and +-5, +-15 degrees, minus first, ties to the
///   earliest move, a move only when strictly better on (asserted `sidearmViolations` count,
///   `|rest_angle - 180| + |pivot_forward + 20| + |pivot_up - start.pivot_up|`), every row
///   within the harness ranges; `violations` the asserted count of the result. Deterministic.
/// \pre `type` valid; `table.suit == type`.
[[nodiscard]] SidearmSearchResult searchSidearmHarness(suit::SuitType type,
                                                       JointLimitTable const& table);
```

## Acceptance criteria

For every suit, every side-arm weapon on the side-arm carrier, every pitch of `k_arm_ready_pitches`:

- A1 The `k_sidearm_harness_rows` are the tool's output (or a logged hand edit), ranges static_asserted.
- A2 The schedules are N4's:
  - draw: at `t_d = 0` the gun is the rest and the right hand at `R0`, closed; at 1/2 the gun is still the rest, the hand at `grip(B)`, `open_share` 1; at 17/20 the gun is the harness pose at `φ = 0`; at 1 the right arm is `settledHoldArms`' right arm exactly with `open_share` 0, and the box is `heldWeaponPose`;
  - put-away: at 0 the gun is the harness pose at `φ = 0` with the hand closed at `grip(B')`; at 1/10 the hand is open and still at `grip(B')`; from 1/3 the gun is at `Θ` on the hand; at `e` the hand is at `T_in`, closed.
- A3 Every asserted `sidearmViolations(table, sidearmHarness(suit), suit)` entry is absent: asserted. `k_handover` and `k_gun_tube` entries are logged one line each.
- A4 The hinge-to-attach distance is constant over `φ` (1e-6 mm).
- A5 No sim value or kernel hash changes: the 20 ms and 150 ms durations stay, the snapshot format is unchanged.
- A6 With `open_share` 0, every hand pose is bit-identical to before (every existing hand test passes unedited).
- A7 On a side-arm draw from a tube gun, the left hand and both tube guns' boxes equal today's at every `t_out`. `held_arm_model`'s asserted cases and `tube_layout`'s promised gun clearances still pass unedited.
- A8 Issue items 26-10-13-02 (f), 26-09-16-02 (f) and nit-26-09-15-09 (b)'s side-arm clause are deleted; the files keep their other items; no code link names a deleted item; 26-10-18-12 (a) names this model.
- A9 `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass. The scene script runs at 1280×720.

## Test contract

Never pin the harness values. Pin the phase fractions (N4, documented), the strap section, the hinge radius and the curl blend.

- `sidearmHarness`: one row per suit; within the documented ranges; multiples of 5.
- `sidearmHarnessPose`:
  - at `φ = 0` the gun's grip palm point equals `palmCenter(suit, arm)` (1e-9 mm);
  - at any `φ`, the hinge-to-attach distance is constant;
  - the gun's and strap's axes are orthonormal and right-handed;
  - a point on the hinge line stays fixed under `φ`; the rotation is about `hand_up`;
  - moving `arm` rigidly moves the result rigidly;
  - deterministic.
- `sidearmDrawAngle`, `sidearmPutAwayAngle`: the values at and outside the phase bounds; monotone within; zero slope at the phase ends (finite difference).
- `blendedDigitCurl`: the ends equal `digitCurl(grip)` and `digitCurl(k_open)`; linear per angle; clamped below 0 and above 1.
- `handPose`: default `open_share` equals the old call; `open_share` 1 equals `handPose(.., k_open)`.
- `sidearmHarnessAngle`: nullopt without a side-arm-carrier slot; rest when another slot is settled; the draw and put-away angles at sample progresses; 0 when the side arm is settled.
- `idleWeaponPose` (`k_side_arm` carrier): equals the harness gun at `rest_angle` on the right arm of `humanArmPoses`; follows the hand when another gun is drawn. The melee rest's existing tests stay.
- `weaponBoxPoses`, `humanArmPoses`:
  - A2's values at the phase bounds;
  - the right palm is continuous over `t_d` and `t_s` (no step above 1e-3 mm per 1e-6 of progress), and continuous at the switch start of a draw from a tube gun (A7);
  - `open_share` as N4, in [0, 1];
  - A7's equalities for the left hand and the tube boxes.
- `sidearmViolations`:
  - A3;
  - hand-made breaks:
    - `rest_angle` 120 with `pivot_up` 0 leaves the gun inside the forearm: `k_gun_arm`;
    - `pivot_forward` 40 with `rest_angle` 230 puts it into the chest at the ready pose: `k_gun_body` or `k_gun_arm`;
  - sorted, deterministic; `sidearmViolationAsserted` false exactly for the two reported kinds.
- `searchSidearmHarness`: determinism, the count equals a recount of the result, the result admissible.
- Render: `addSidearmHarness` emits one oriented box with the strap's documented extents and one sphere of `k_sidearm_hinge_radius` when the side-arm carrier's slot is occupied, nothing otherwise; `addCarrierArms` includes them.
- Smoke (`stepWorld`, per suit): the side arm drawn and put away from and to the melee slot, a small gun and the arm slot at pitches −45, 0, 45, standing and walking. Every frame is finite; the side arm is always on its harness or held (hinge distance constant while `t_d < 1` or `t_s < 1`); `open_share` stays in [0, 1].
- Must not be tested: harness values, exact paths beyond the formulas, the sim timing, the reported kinds' depths.

## Playtest steps

Each suit, 1280×720, third person (side, front) and first person, `./play` local. Slow the session to 5 % with the development time scale (Keypad −, `bind_time_slower`, 5 % steps; Keypad * resets, Keypad / pauses), then watch at full speed. Loadout with the pistol and a small gun.

1. With the small gun drawn, look at the right forearm.
   - Correct: the pistol lies along the top of the forearm, muzzle toward the elbow, on a slim dark strap hinged at the thumb side of the wrist; it does not cross the held gun or the tubes.
2. From the melee slot, draw the pistol (slowed).
   - Correct: the arm comes forward; the hand opens; the gun flips over the wrist into the palm; the hand closes.
   - At full speed: an instant snap, no visible pop of the arm.
   - Wrong: the gun through the forearm or the fingers; the strap stretching (it must not); the hand closed before the gun arrives.
3. From the small gun, draw the pistol (slowed).
   - Correct: the right hand leaves the small gun at once and runs step 2's sequence; the left hand takes the small gun at shoulder height and the left tube stows it, as before.
   - Wrong: the right hand jumping; the small gun dropping away from both hands for more than an instant.
4. Put the pistol away to the small gun (slowed).
   - Correct: the hand opens, the gun flips back onto the forearm, and the hand goes on to take the incoming gun beside the right hip.
   - Over-corrected: the hand waiting for the flip so long that it reaches the hand-over late (the gun hanging on the tube).
5. Fire the pistol right after drawing it (full speed, then F5 debug spectate freelook from the side, slowed).
   - Correct: the first shot leaves the drawn pistol's muzzle.

## Sequencing

1. **Hands (green, no behaviour change).** `open_share`, `blendedDigitCurl`, `handPose`'s parameter, `humanHandPoses` passing it; A6.
2. **Harness data and pose (green; presentation).** `//unbound/modelling:sidearm_harness` with the starting rows; `sidearmHarnessPose`; the new rest in `idleWeaponPose` (side-arm half of its Doxygen rewritten); tests.
3. **Schedules (green).** `sidearmDrawAngle`, `sidearmPutAwayAngle`, `sidearmHarnessAngle`; Design §3 in `weaponBoxPoses` and `humanArmPoses`, N7 included; the Doxygen of both; tests (A2, A7).
4. **Render (green).** `addSidearmHarness`, the call in `addCarrierArms`; its test.
5. **Model (green).** `:sidearm_model`; consistency; breaks; a `[measured]` log of every entry.
6. **Search, rows, assertions (green).** `:sidearm_search`, `--sidearm`; run every suit with `--verbose` and keep the output in the run log; paste the rows; A3 asserted; re-run `held_arm_model` and `tube_layout` tests (A7).
7. **Issues and picture.** Trim the three issue items and add the line to 26-10-18-12 (A8); `sidearm_a_snap.sh`.

Each step builds and passes on its own.

Not parallel with any plan touching `src/unbound/animation/{human_arm_pose,hand_pose,weapon_motion,tube_switch}`, `render/entity_effects.*`, `unbound/modelling/suit/` or `tools/arm_layout`.

Stop conditions:
- (1) Asserted violations remain for some suit or side-arm weapon. Paste the best anyway, mark A3 as measured for it, and report grouped by (case kind, partner, kind). If they are all one side-arm weapon resting while a medium gun is held (`k_gun_gun`), the developer decides between a per-weapon harness and an exemption.
- (2) `k_handover` exceeds 20 mm or 20° on some suit: the harness gun at `φ = 0` and the hold table's pose disagree visibly at the end of the draw. Report the values; the developer decides between blending the box over the close phase and accepting it.
- (3) A `held_arm_model` or `tube_layout` test fails after the right hand's new rules (A7). Report the case.
- (4) Any other test outside this plan's families fails.

## Out of scope / follow-ups

- Side arms in the utility arm's end effector (S4, later).
- A sound cue for the snap (sound design pass).
- A high-detail strap and hinge mesh.
- Measuring against the drawn body instead of the core body (issue 26-10-18-12).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: the sequence, the sim durations (20 ms draw as `slotSwitchDuration` gives it, 150 ms put-away), the top-of-forearm flip, the right hand letting go of a tube gun;
  - engineering: the phase fractions, the strap section 8 × 3 and hinge 4 mm, the ranges, the start row, the moves, the 10 mm hinge exemption, the 5 mm / 5° handover report threshold and the 20 mm / 20° stop;
  - inherited: `armReadyEase`, R5's factors, the 13 pitches of `k_arm_ready_pitches`, `k_take_over_end` and `k_tube_in_end`.
- [x] No new dependency edge violates MAP.md: `//unbound/modelling:sidearm_harness` is a leaf; `:human_arm` → it (animation → modelling); `:sidearm_model` → animation targets and modelling; `tools/arm_layout:sidearm_search` → `:sidearm_model`; render → animation as today.
- [x] Simulation invariants hold: presentation only; no sim reader of any new symbol.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: whether the starting rows already clear the tube guns (§6 `k_gun_tube` is reported for that reason); the size of `k_handover` on the shipped hold table (stop condition 2).
