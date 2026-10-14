# PLAN-sidearm-snap: the side arm rests on a thin harness on top of the right forearm and flips about the wrist into the open hand (and back); the arm moves, the hand opens and closes, all within the existing 15 ms draw

Status: parked (developer 2026-10-14: re-checked after PLAN-hold-aim-fire, which decides the drawn side arm's hold; do not start before then)
High pair: no (presentation only; one new rigid mechanism, a hand open share, and the side-arm schedule in two animation headers; a small search)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 5" ("the correct animation of the real arms ..."), and the developer's design of 2026-10-05 (below). This is plan 5e, the last of step 5.
Concept sources: `csvs/unbound - armors - public summary.csv` row ",side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (2026-10-05)

- S1 The design, quoted: "there is a mechanism in the arm that holds the sidearm and snaps it into the open hand/snaps it back (which is why it is so fast), the arm animation is simply moving the arm forward, open the hand, weapon snaps in, close hand, done. Mechanism could be so thin harness, anchored at the upper side of the wrist that swings the sidearm around so that it's handle lands in the hand."
- S2 "Keep 15 ms, slow-mo only." The side-arm draw keeps its sim duration (`slot_switch_duration / k_sidearm_switch_divisor`). At full speed it reads as an instant snap; the sequence is seen in slow motion and replays. No sim change.
- S3 "Top of forearm, flip about wrist." The rest moves from the outside to the top of the right forearm, muzzle toward the elbow and upside down. The hinge sits on the thumb side of the wrist, its axis the back-of-hand normal.
- S4 Side arms in the utility arm's end effector come later (edge case); not here.
- Inherited: D-5-2 (relative speed rule), D-5-3 (test-time promises only, joint-limit table with greenlight, no runtime check).

## Planner decisions for this plan

- N1 **The harness is one rigid hinge on the hand.**
  - Pivot `Π` = `wrist + f·pivot_forward + t·pivot_up`, where `f` = `hand_forward` and `t` = the thumb-side direction (`cross(hand_up, hand_forward)` for the right hand, the gun's `up` when gripping).
  - Hinge axis `a` = `hand_up` (the back-of-hand normal, the gun's `right` when gripping).
  - The gun at harness angle `φ` is the in-hand pose `B_hand` (the box whose `gripPalmPoint` is the palm, axes `f`, `hand_up`, `cross(hand_up, f)`) rotated about the line `(Π, a)` by `φ`. `φ = 0` is in the hand; `φ = Θ` is the rest.
  - The rest is therefore the in-hand pose flipped back over the wrist, and the harness length is exact at every `φ` by construction.
  - Searched per suit: `pivot_forward`, `pivot_up`, `Θ`. Fixed: the axis.
- N2 **The harness rides the hand frame.** The rest follows the hand in every hold, so the held gun of another slot, the forearm and the open hand are obstacles the search must clear.
- N3 **The hand opens and closes continuously.** `HumanArmPose` gains `open_share` in [0, 1]. The digit curls are `lerp(digitCurl(grip, d), digitCurl(k_open, d), open_share)` per angle, and `humanHandPoses` draws them.
- N4 **Schedules** (fractions of the side arm's own progress; each phase eased with `armReadyEase`):
  - Draw (`t` = `slotSwitchProgress`, 15 ms):
    - "reach" `[0, 1/2]`: the right hand target blends from its start target to `grip(B)` (B the side arm's firing pose), and `open_share` goes 0 → 1;
    - "snap" `[1/2, 17/20]`: `φ` from `Θ` to 0, the hand still at `grip(B)` and open;
    - "close" `[17/20, 1]`: `open_share` 1 → 0;
    - at `t = 1` the settled hold (5a) exactly.
  - Put-away (`t_out` = `slotStowProgress`, the suit's 150 ms):
    - "open" `[0, 1/10]`: `open_share` 0 → 1;
    - "snap back" `[1/10, 2/5]`: `φ` from 0 to `Θ`;
    - the hand leaves from `t_out = 1/10` toward its incoming target with the incoming rule's arrival (5c's `blendedHand(..., ease((t − r)/(e − r)))` with `r = 1/10`), still open, and closes (`open_share` → 0) over the last fifth of its blend.
  - The engineering fractions follow the developer's order "move, open, snap, close". The snap gets the largest share, because it is the mechanism's motion.
- N5 **The harness draw.** A flat strap from `Π` to the gun's attach point `A` (the centre of the gun's top face's rear edge in the in-hand pose, carried rigidly with the gun). Section 8 × 3 mm (engineering: "thin"). It is drawn as an oriented box in the suit's dark arm colour (`k_arm_darken_scale`) in body and mesh mode, with a sphere of radius 4 mm at `Π` (the hinge).
- N6 **Promises (test-time).** Model `animation:sidearm_model`; predicates from 5a plus the gun's own clearance. Speed: R5 per phase.

## Goal

The side arm visibly lives on the right forearm, on a slim strap hinged at the back of the wrist. Drawing it is the developer's sequence: the arm comes forward, the hand opens, the gun flips over the wrist into the palm, and the hand closes. Putting it away is the reverse. At full speed it stays the instant 15 ms snap the concept asks for; in slow motion it reads as a mechanism. The rested gun never clips the forearm, the hand or another held gun.

## Scope

- In:
  - `SidearmHarness` per suit (pivot, `Θ`) in the suit table; `sidearmHarnessPose` (gun and strap at an angle on a hand); the new side-arm rest (`idleWeaponPose` for `k_side_arm`).
  - The draw and put-away schedules (N4) in `weaponBoxPoses` and `humanArmPoses`.
  - `HumanArmPose::open_share` and the curl blend in `handPose`.
  - The strap and hinge draw (`render/entity_effects`).
  - The model `:sidearm_model`, the search `--sidearm`, the rows, the assertions.
  - One scene script at 720p, slowed by the scene viewer's own time steps (`--at` 1 ms apart).
- Out:
  - Any sim value (S2): the 15 ms draw and the 150 ms put-away stay.
  - Side arms in the utility arm (S4) or in a pair-carried slot (a pistol in a small slot stays pair-carried).
  - The melee forearm rest (left arm).
  - The 2D view's drawing of the strap (2D draws weapon boxes only; the box moves, the strap is 3D only).
  - The hand's grip geometry.

## Current state (after 5a to 5d)

- `src/unbound/animation/weapon_motion.hpp`:
  - `idleWeaponPose` `k_side_arm`: along the outside of the right forearm (`n` outward rule, `k_forearm_rest_gap_mm`), muzzle toward the hand;
  - `weaponBoxPoses`: the side-arm slot as current blends from idle to held over `t`; as previous over `t_out`.
- `src/unbound/animation/human_arm_pose.hpp`:
  - side-arm holds: the right hand `k_grip` on `grip(B)` blending in over `t`; the side-arm draw rule (no hand holds the outgoing gun; its pair does, 5c);
  - `gripPalmPoint`, `HandGrip`, `digitCurl`, `HumanArmPose`, `settledHoldArms` (5a), `leftArmHint` (5d).
- `src/unbound/animation/hand_pose.hpp`: `handPose(suit, side, hand bone, arm)` curls by `digitCurl(arm.grip, d)`; `humanHandPoses`.
- `unbound/game/loadout.hpp`: `slotSwitchDuration` side arm = suit duration / `k_sidearm_switch_divisor` (10) → 15 ms; `slotStowProgress` over the suit duration for a side-arm previous slot.
- The side-arm weapons: every weapon whose category is `k_side_arm` (the pistol, the shotgun, and any other the table lists), each on the suit's side-arm carrier (`carrierClass` `k_side_arm`).
- 5a's `held_arm_model` (cases, predicates), 5c's switch schedule for the incoming and outgoing pair guns.

## Design

### 1. Data (modelling, `suit_geometry.hpp`)

```
struct SidearmHarness { MilliMeterI32 pivot_forward; MilliMeterI32 pivot_up; DegreeI32 rest_angle; };
```

- `SuitGeometryInputs::sidearm_harness`, `SuitGeometry::sidearm_harness`.
- Static_asserted: `pivot_forward` a multiple of 5 in [−80, 40] (behind or ahead of the wrist along the hand); `pivot_up` a multiple of 5 in [0, 80]; `rest_angle` a multiple of 5 in [120, 230].
- The starting row is `{−20, round5(forearm_radius.end + 10), 180}` (engineering: just behind the wrist, on the thumb side, a full flip).
- `k_sidearm_strap_section = {8, 3}` mm; `k_sidearm_hinge_radius = 4` mm.

### 2. Harness pose (animation, `human_arm_pose.hpp`, beside `gripPalmPoint`)

- `sidearmHarnessPose(suit, w, arm, φ)` → `{gun box, strap box, hinge centre}`:
  - `B_hand`: the box of `w` with axes `forward = arm.hand_forward`, `right = arm.hand_up`, `up = cross(right, forward)`, placed so that `gripPalmPoint(B_hand, w, suit, k_right) == palmCenter(suit, arm)`;
  - `Π` and `a` as N1;
  - the gun is `B_hand` rotated about `(Π, a)` by `φ` (Rodrigues; centre and axes);
  - the strap runs from `Π` to `A(φ)`, `A` the attach point (N5) rotated likewise; its flat normal is `a`.
- The rest: `idleWeaponPose` for `k_side_arm` is `sidearmHarnessPose(suit, w, right arm of humanArmPoses, Θ).gun`. The outward-rule paragraph for the side arm is deleted (it stays for the melee weapon).

### 3. Schedules (animation, `weapon_motion.hpp`, `human_arm_pose.hpp`)

- With `t_d` the draw progress, `t_s` the put-away progress, `ease` = `armReadyEase` and N4's phase bounds:
  - `φ_draw(t_d)` = `Θ` before 1/2, `Θ · (1 − ease((t_d − 1/2)/(7/20)))` within the snap, 0 after.
  - `φ_put(t_s)` = 0 before 1/10, `Θ · ease((t_s − 1/10)/(3/10))` within, `Θ` after.
- `weaponBoxPoses`: the side-arm slot as current is `sidearmHarnessPose(.., right arm at t_d, φ_draw).gun` while `t_d < 1`, then `heldWeaponPose`; as previous, `sidearmHarnessPose(.., right arm at t_s, φ_put).gun`.
- `humanArmPoses`, right arm:
  - Draw: `blendedHand(R0, grip(B), ease(2 t_d))` for `t_d < 1/2`, then `grip(B)`. `R0` is the right target at the switch's start: the ready target, or the outgoing pair gun's grip at `t_out = 0` (the hand lets it go at once, 5c). `open_share` follows N4.
  - Put-away: `grip(B)` until 1/10, then the incoming rule from `r = 1/10`; `open_share` follows N4.
  - A settled hold has `open_share` 0; every other arm 0 (the left arm's grips unchanged).
- The 15 ms and 150 ms durations, `slotSwitchProgress` and `slotStowProgress` are untouched.

### 4. Hands (animation, `hand_pose.hpp`)

- `HumanArmPose::open_share` (default 0).
- `handPose` curls each digit by `blendedDigitCurl(arm.grip, arm.open_share, d)` = per angle `(1 − s)·digitCurl(grip, d) + s·digitCurl(k_open, d)`.
- At `open_share == 0` the result is bit-identical to today.

### 5. Render (`render/entity_effects.cpp`)

- When the side-arm carrier's slot is occupied, draw its strap (an oriented box of `k_sidearm_strap_section` along `Π → A`, flat normal `a`) and the hinge sphere, through `sidearmHarnessPose` at the current `φ`. The `φ` is the side arm's rest, draw or put-away angle; at a settled hold `φ = 0` (strap from the wrist to the gun in the hand).
- First person draws it too. Body and mesh modes; colour `k_arm_darken_scale` of the body colour.

### 6. Model (animation, new `src/unbound/animation/sidearm_model.hpp/.cpp`, target `:sidearm_model`)

- Cases per suit, at the pitches of `k_arm_ready_pitches`, standing:
  - Rest: every side-arm weapon `w` resting while the right hand is (a) ready, (b) holding each of the largest small and medium guns (settled), or (c) in a 5c switch of the largest small gun at `t = k/40`. (A side arm is never at rest while its own slot is current.)
  - Draw: `w` drawn from (a) the melee slot (hand ready), (b) the largest small gun (5c's side-arm draw), (c) the arm slot with a railgun; at `t_d = k/40`, evenness at `k/100` per phase.
  - Put-away: `w` to (a) the melee slot, (b) the largest small gun (5c's equip from the side arm), (c) the arm slot; at `t_s = k/40`.
- Violations `SidearmViolationKind`, one per `(case, pitch, kind)` with the worst depth:
  - `k_gun_body`: a side-arm sample inside a core-layer trunk or leg part;
  - `k_gun_arm`: a side-arm sample inside the right upper arm, elbow or forearm capsule, or the left arm's parts; samples within 10 mm of `Π` are exempt (the hinge);
  - `k_gun_hand`: a side-arm part other than its trigger box inside a right-hand box (the open hand while `φ > 0`); at `φ = 0` 5a's grip contract governs instead;
  - `k_gun_gun`: a side-arm sample inside another posed gun (the held gun at rest, the moving pair guns of 5c);
  - `k_strap`: a strap sample within 1.5 mm (half its thickness) of a core-layer part other than the right hand and forearm, or inside a posed gun;
  - `k_limits`, `k_limb`, `k_reach`: 5a's for the right arm at each sample;
  - `k_uneven`, `k_long`: R5 per phase, for the gun's centre and axes and the right palm and arm directions (floors 1 mm, 0.5°).
- `sidearmViolations(table, harness, suit)` → sorted vector, pure, deterministic. Consistency with `weaponBoxPoses` and `humanArmPoses` at `t = k/10` within 1e-6 mm.

### 7. Search (`tools/arm_layout --sidearm`)

- Descent on `(pivot_forward, pivot_up, rest_angle)`. Moves ±5, ±10, ±20 mm, ±5, ±15 degrees, minus first.
- Objective: (`sidearmViolations` count, `|rest_angle − 180| + |pivot_forward + 20| + |pivot_up − start|`). Start: the starting row. Admissible within the §1 ranges. Ties go to the earliest move; apply only if strictly better.
- Binary: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy --sidearm [--verbose]`. It prints `.sidearm_harness = {...}`, the count and, with `--verbose`, the violations as `case pitch t kind depth`.
- `SidearmSearchResult { SidearmHarness harness; std::size_t violations; }`.

### 8. Scene shot (art critic; 1280×720)

`sidearm_a_snap.sh`, output `generated/sv/sidearm-snap/<suit>/`, `--suit-model body` and once `mesh`, cameras `side` and `front`, pitch 0:
- the draw from the melee slot: `--weapons melee,pistol`, `--do "switch:0@0,switch:1@300"`, `--at 300,302,304,306,308,310,312,314,316` (the 15 ms draw at 2 ms steps);
- the put-away to the melee slot: `--do "switch:0@0,switch:1@300,switch:0@600"`, `--at 600,605,610,615,620,630,645,660,690,750`;
- the rest with a small gun held: `--weapons melee,pistol,<largest small>`, `--do "switch:2@0" --at 300`.

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp
/// \brief The side arm's wrist harness (PLAN-sidearm-snap N1): the hinge `pivot_forward` along
///   the right hand's `hand_forward` from the wrist and `pivot_up` toward the thumb side, its
///   axis the back-of-hand normal; `rest_angle` the flip from the in-hand pose to the rest on top
///   of the forearm. Searched; ranges static_asserted (Design §1).
struct SidearmHarness { MilliMeterI32 pivot_forward; MilliMeterI32 pivot_up; DegreeI32 rest_angle;
    constexpr bool operator==(SidearmHarness const&) const = default; };
/// \brief The strap's flat section (width, thickness), engineering "thin harness".
inline constexpr LinkSection k_sidearm_strap_section{8 * mm, 3 * mm};

// src/unbound/animation/human_arm_pose.hpp
/// \brief (changed) ... `open_share` in [0, 1]: how far the hand is opened from its `grip`'s
///   curl toward `k_open`'s (0 for every hold but the side-arm snap, PLAN-sidearm-snap N4).
struct HumanArmPose { /* as before */ double open_share = 0.0; };

/// \brief The side arm `w` on its harness on the right arm `arm` at harness angle `phi` (radians):
///   `gun` = the in-hand box (axes `hand_forward`, `hand_up`, their cross product; placed so
///   `gripPalmPoint(gun, w, suit, k_right) == palmCenter(suit, arm)`) rotated by `phi` about the
///   line through the hinge `hinge = wrist + hand_forward * pivot_forward + thumb * pivot_up`
///   (`thumb = cross(hand_up, hand_forward)`) along `hand_up`; `strap` the box of
///   `k_sidearm_strap_section` from `hinge` to the rotated attach point (the in-hand box's top
///   face rear edge centre), flat normal `hand_up`. At `phi = 0` the gun is gripped exactly as a
///   settled hold grips it; the hinge-to-attach distance is the same at every `phi`. Pure.
/// \pre `arm`'s hand axes unit and orthogonal; `w`'s category `k_side_arm`; `suit` valid.
struct SidearmHarnessPose { WeaponBoxPose gun; WeaponBoxPose strap; Vec3<Length> hinge; };
[[nodiscard]] SidearmHarnessPose sidearmHarnessPose(suit::SuitType suit, weapon::WeaponType w,
                                                    HumanArmPose const& arm, double phi);

/// \brief The harness angle of the side-arm draw at progress `t` (Design §3): `rest` before 1/2,
///   `rest * (1 - armReadyEase((t - 1/2) / (7/20)))` up to 17/20, 0 after. Pure.
[[nodiscard]] double sidearmDrawAngle(double rest, double t);
/// \brief The harness angle of the side-arm put-away at progress `t`: 0 before 1/10, `rest *
///   armReadyEase((t - 1/10) / (3/10))` up to 2/5, `rest` after. Pure.
[[nodiscard]] double sidearmPutAwayAngle(double rest, double t);

// src/unbound/animation/hand_pose.hpp
/// \brief The curl of `digit` for `grip` opened by `open_share` (clamped to [0, 1]): per angle
///   `(1 - s) * digitCurl(grip, digit) + s * digitCurl(k_open, digit)`. Pure.
[[nodiscard]] constexpr DigitCurl blendedDigitCurl(HandGrip grip, double open_share, Digit digit);

// src/unbound/animation/weapon_motion.hpp
// idleWeaponPose (k_side_arm): (changed) sidearmHarnessPose(.., right arm, rest_angle).gun.
// weaponBoxPoses: (changed) the side-arm slot as current/previous per Design §3.

// src/unbound/animation/sidearm_model.hpp  (new target :sidearm_model)
enum class SidearmViolationKind : U8 { k_gun_body, k_gun_arm, k_gun_hand, k_gun_gun, k_strap,
    k_limits, k_limb, k_reach, k_uneven, k_long };
/// \brief One violation: case kind (rest, draw, put-away) and its partner slot content, the side
///   arm, pitch, progress (0 for rest), kind, worst depth. Ordered by the fields but depth.
struct SidearmViolation { U8 case_kind; weapon::WeaponType partner; weapon::WeaponType sidearm;
    I32 pitch_deg; double progress; SidearmViolationKind kind; double depth_mm; };
/// \brief Every violation of `harness` over PLAN-sidearm-snap Design §6's cases, sorted. Empty
///   means the side arm rests, snaps in and snaps back without clipping the body, the arms, the
///   hand or another gun, the strap is clear, the right arm stays within reach and the joint
///   limits (or greenlit), and every phase is even (A3). Pure, deterministic.
/// \pre `table.suit == suit`.
[[nodiscard]] std::vector<SidearmViolation> sidearmViolations(JointLimitTable const& table,
    SidearmHarness const& harness, suit::SuitType suit);

// tools/arm_layout/layout_search.hpp
struct SidearmSearchResult { SidearmHarness harness; std::size_t violations; };
/// \brief Design §7; deterministic. \pre `type` valid; `table.suit == type`.
[[nodiscard]] SidearmSearchResult searchSidearmHarness(suit::SuitType type, JointLimitTable const& table);
```

## Acceptance criteria

For every suit, every side-arm weapon, every pitch of `k_arm_ready_pitches`:

- A1 The `sidearm_harness` rows are the tool's output (or a logged hand edit), ranges static_asserted.
- A2 The schedules are N4's:
  - at `t_d = 0` the gun is the rest, at `1/2` still the rest with the hand at `grip(B)` and open, at `17/20` in the hand, and at 1 the settled hold (5a) exactly with `open_share` 0;
  - the put-away mirrors it: in the hand and closed at 0, open at 1/10, at rest from 2/5.
- A3 `sidearmViolations(table, row, suit)` is empty: asserted.
- A4 The hinge-to-attach distance is constant over `φ` (1e-6 mm).
- A5 No sim value or hash changes (the 15 ms and 150 ms durations stay).
- A6 With `open_share` 0, every hand pose is bit-identical to before (every existing hand test passes unedited).
- A7 5a's A4 and A5 and 5c's A3 still hold (the right hand's new draw path is inside 5c's side-arm cases; 5c's model is re-run).
- A8 `tools/run_tests.sh`, the dependency check and `unused_deps` pass. The scene script runs at 1280×720.

## Test contract

Never pin the harness values. Pin the phase fractions (N4, documented), the strap section and the curl blend.

- `sidearmHarnessPose`: at `φ = 0` the gun equals the settled grip pose of 5a (within 1e-9 mm on the same arm); at any `φ` the hinge-to-attach distance is constant; the gun's axes are orthonormal and right-handed; the rotation is about `hand_up` (a point on the hinge line stays fixed); deterministic.
- `sidearmDrawAngle`, `sidearmPutAwayAngle`: the phase values at the bounds, monotone within the phases, zero slope at the phase ends.
- `blendedDigitCurl`: the ends equal `digitCurl(grip)` and `digitCurl(k_open)`; linear per angle; clamped.
- `idleWeaponPose` (`k_side_arm`): equals the harness at `rest_angle` on the right arm; follows the hand under motion.
- `weaponBoxPoses`, `humanArmPoses`: A2's values at the phase bounds; the right palm continuous over `t_d` and `t_s` (no jump beyond 1e-3 mm per 1e-6 of progress); `open_share` as N4.
- `sidearmViolations`:
  - A3;
  - hand-made breaks:
    - `rest_angle` 120 with `pivot_up` 0 leaves the gun inside the forearm: `k_gun_arm`;
    - `pivot_forward` 40 with `rest_angle` 230 puts it into the chest at the ready pose: `k_gun_body` or `k_gun_arm`;
    - resting while holding the largest medium gun with `pivot_up` 80 and `rest_angle` 180: `k_gun_gun` on the heavy (or any suit where it holds);
  - sorted, deterministic.
- `searchSidearmHarness`: determinism, recount, admissibility.
- Render: `addSidearmHarness` (or the extended carrier draw) emits one strap box and one hinge sphere with the documented extents when the side-arm slot is occupied, none otherwise.
- Smoke: `stepWorld` per suit; the side arm drawn and put away from and to the melee slot, a small gun and the arm slot at pitches −45, 0, 45, standing and walking. Every frame finite; the side arm always on its harness or in the hand (the hinge distance constant); `open_share` in [0, 1].
- Must not be tested: harness values, exact paths beyond the formulas, the sim timing.

## Playtest steps

Each suit, 1280×720, third person (side, front) and first person. Slow the local session to 10 % or 5 % with the development time scale (Keypad −, KEYS.md `bind_time_slower`; Keypad * resets), then watch at full speed.

1. With a small gun drawn, look at the right forearm.
   - Correct: the side arm lies along the top of the forearm, muzzle toward the elbow, on a slim strap hinged at the wrist; it does not cross the held gun.
2. Draw the side arm (slowed).
   - Correct: the arm comes forward; the hand opens; the gun flips over the wrist into the palm; the hand closes.
   - At full speed: an instant snap, no visible pop of the arm.
   - Wrong: the gun through the forearm or the fingers; the strap stretching (it must not); the hand closed before the gun arrives.
3. Put the side arm away to another gun (slowed).
   - Correct: the hand opens, the gun flips back onto the forearm, and the hand goes on to take the next gun.
   - Over-corrected: the arm waiting for the flip so long that the next gun's hand-over is late.

## Sequencing

1. **Hands (green, no behaviour change).** `open_share`, `blendedDigitCurl`, `handPose` reading it; A6.
2. **Harness data and pose (green; presentation).** `SidearmHarness` starting rows, `sidearmHarnessPose`, the new rest in `idleWeaponPose`; tests.
3. **Schedules (green).** Design §3 in `weaponBoxPoses` and `humanArmPoses`, `sidearmDrawAngle`, `sidearmPutAwayAngle`; tests.
4. **Render (green).** The strap and hinge draw; its test.
5. **Model (green).** `:sidearm_model` (deps `:held_arm_model`, `:handover_layout`, `:human_arm`, `:hand`, `:weapon`, `:body_overlap`, `:joint_limits`, modelling); consistency; breaks; a `[measured]` log.
6. **Search, rows, assertions (green).** `--sidearm`; all suits with `--verbose` in the run log; paste; A3 asserted; re-run 5c's assertion (A7).
7. **Picture.** `sidearm_a_snap.sh`.

Not parallel with any plan touching `src/unbound/animation/{human_arm_pose,hand_pose,weapon_motion}`, `render/entity_effects.*`, `unbound/modelling/suit/` or `tools/arm_layout`.

Stop conditions:
- (1) Violations remain for some suit or side-arm weapon. Paste the best anyway, mark A3 as measured for it, and report grouped by (case kind, partner, kind). If they are all the shotgun resting while a big gun is held (`k_gun_gun`), the developer decides between a per-weapon harness and an exemption.
- (2) 5c's assertion fails after the new right-hand draw path (A7). Report the case; 5c's vias may need a re-search.
- (3) Any other test outside this plan's families fails.

## Out of scope / follow-ups

- Side arms in the utility arm's end effector (S4, later).
- A sound cue for the snap (sound design pass).
- A high-detail strap and hinge mesh.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: the sequence, 15 ms, the top-of-forearm flip;
  - engineering: the phase fractions, the strap section 8 × 3 and hinge 4 mm, the ranges, the start row, the moves, the 10 mm hinge exemption;
  - inherited: the ease, R5's factors, 13 pitches.
- [x] No new dependency edge violates MAP.md: `:sidearm_model` → animation targets and modelling; `:weapon` and `:hand` already read `:human_arm`; `tools/arm_layout` → `:sidearm_model`.
- [x] Simulation invariants hold: presentation only.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
