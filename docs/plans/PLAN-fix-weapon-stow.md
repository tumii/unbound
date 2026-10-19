# PLAN-fix-weapon-stow: stowed guns lie across the pack, barrel left, grip back; the utility arm hangs down again

Status: parked (developer: re-plan before it continues). Steps 1-2 and a red WIP of 3-4 sit on branch `worktree-agent-a0713169b59e02d9b` (worktree `.claude/worktrees/agent-a0713169b59e02d9b`). Why parked: with the hand segment down, the medium idle arm violates `idleTiltViolations` clause (a) at every `idle_tilt_back` 0-90 deg (all 15 medium-slot stows at pitch -89); the outgoing tube leg moves the rear-face anchor 1 211-1 823 mm in 50 ms (23-38 mm/ms against the 20 mm/ms bound); the in-budget search leaves gun clearance at body -14.6, main orbs -52.5 (heavy small), waist orbs -44.5, tube vs other stowed gun -48.6 mm; the heavy's medium stow meets every hanging large gun (`k_gun_stow` side -1), `stow_right` not yet tried. Light clears from 65 deg, heavy from 55 deg.
High pair: no
Backlog source: none; the developer's correction of PLAN-core-tube-arms (2026-10-19), quoted under Decisions.
Concept sources: `guidance/unbound - loadout.csv` (stow slots per suit). Deviations touching these rows: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

PLAN-core-tube-arms read the developer's "weapon lies grip back on the stow" as "the gun points backwards, grip to the right", so today every small and medium gun sticks straight out behind the pack. The developer meant the gun lying sideways across the pack: barrel to the left, grip pointing backwards (away from the pack), as the stows were before the tubes. This plan puts the stows back across the pack and rebuilds the rest of the tube switch around that stow: the right tube holds the right end, the left tube the left end, and the incoming gun's first move is a swing about its right end (barrel from left to back) plus a roll (grip up), which is the move the draft described. With nothing sticking out behind the pack, the idle utility arm hangs its hand segment down on every suit again. During a tube switch it lifts only to horizontal.

## Scope

- In:
  - Stow orientation for every small and medium tube stow on every suit: barrel to the left (`forward = (-1000, 0, 0)`), grip backwards (`up = (0, 1000, 0)`, the gun's top face against the pack), the gun's folded envelope centred on the mid-plane (shifted by the row's `stow_right` when that is non-zero, see Design).
  - Stow placement by rule, not by literal rows: depth from the pack's rear face, small height from the stow floor, medium height from the pack's top (Design). This replaces the literal stow keys, so the stows and the layout checks follow one rule.
  - The switch keys rebuilt around that stow: incoming `stow -> swing -> hand_over`: a swing about the right end, then a tilt. Outgoing `hand_back -> swing_back -> stow` is its mirror about the left end. `hand_over`, `take_over` and `hand_back` keep their orientations; their anchors are re-refined.
  - The left tube holds the gun's muzzle face (the mirror of the right tube on the rear face). The left hand keeps holding the barrel-top front attach.
  - Tube bases, base tangents and rest ends re-set by hand so the tubes leave the pack's sides and curl onto the gun's ends.
  - Idle utility arm: the hand segment hangs straight down on every suit (`k_idle` segment 3 `(0, 0, -1)`); `detail::idleHandDirection` is removed.
  - `k_switch_lift`: segments 1 and 2 as at idle and segment 3 horizontal, straight back. The arm only lifts its hand segment and does not swing out to the right.
  - `tools/arm_layout --tubes` rerun on the new rows within its existing budget; rows and report pasted.
  - Scene-viewer pictures of the stow, the switch and the idle arm for the art critic.
- Out (non-goals and follow-ups):
  - The switch timeline, its fractions, its 150 ms and the hold table: unchanged.
  - The heavy's large shoulder carrier, the side arm, arm-slot guns and melee: unchanged. The heavy's large gun only moves if the stow rule cannot clear it (Design, `stow_right`).
  - Thruster placement: unchanged (if a thruster check fails on the new stows, see Design).
  - Tube look (the rest of issue 26-10-19-03 beyond its item (a)), the tube search's scope (26-10-19-05), the interrupted-switch restart (26-10-19-00): untouched.
  - Any sim change: presentation only; nothing is serialized.

## Decisions (developer, 2026-10-19)

- Quoted: "weapons lie sidewards on the stow, barrel pointing left, handle pointing backwards." Both stow slots, every suit.
- Quoted: "this should allow for the utility arm to hang down in idle again; it is fine to lift it as part of the handover animations so no (or only in edge cases) clipping occurs; but horizontal should suffice (guess)". The idle hand segment hangs down on every suit; the switch lift raises it to horizontal. Edge-case clipping of the lifted arm is measured and reported, not asserted.
- The rest of PLAN-core-tube-arms' decisions stand: the right tube takes the gun at its rear, the right hand at `hand_over` beside the right hip (barrel down, grip back), the outgoing gun goes right hand -> left hand in front of the chest -> left tube at `hand_back` (the mirror, barrel up) -> stow. The 50/100 ms splits stay. Gun clearance against the body and main thrusters is promised; tube clearance is measured.

## Current state

- Rows and keys: `unbound/modelling/suit/tube_arms.hpp`. `GunKey` has its anchor at the gun's rear attach (`tubeRearAttach`, the rear face centre). `TubeSlotRow { stow, swing, right_tube }` and `TubeSuitRow { slots, hand_over, take_over }` live in `k_tube_rows` (literal stow keys: `forward (0,-1000,0)`, `up (-1000,0,0)`, i.e. pointing back, grip right). `tubeSwitchKeysOf` / `tubeSwitchKeys(suit, slot)` derive `hand_back` (the mirror of `hand_over` with the barrel up) and `swing_back` (the mirror of `swing` with the grip down). `tubeFrontAttach` (barrel top, `k_tube_front_attach_setback` 30 mm behind the muzzle face) is used by the left tube and the left hand.
- Poses: `src/unbound/animation/tube_switch.hpp` / `.cpp` (`tubeKeyPoseOn`: box centre `anchor + forward * h.forward`; `tubeStowPose`; the incoming path `stow, swing, hand_over, aim`; the outgoing path `aim, take_over, hand_back, swing_back, stow`; `tubeAttachPoint`, whose `k_left` is `tubeFrontAttach`; `tubeCurves`, where an attached tube arrives along `B.forward`; `tubeLiftWeight`).
- Callers of `tubeSwitchKeys`: `src/unbound/animation/arm_layout.cpp` (`armLayoutStows`), `tube_switch.cpp`, `weapon_motion.hpp` (~l.572), `tools/arm_layout/tube_search.cpp`, and the tests `tube_arms_test.cc`, `tube_switch_test.cc`, `human_arm_pose_test.cc` and `motion_relations_test.cc`.
- Measurement: `src/unbound/animation/tube_layout.hpp` (`measureTubeClearance`, 5 mm inflation = `k_stow_gap`), `tools/arm_layout --tubes [--report]` (`tube_search.cpp`: refines the `hand_over`, `take_over` and `swing` anchors only, 30 s per slot).
- Utility arm: `src/unbound/animation/arm_rig.hpp`. `detail::idleHandDirection` (~l.129) points up on the light and medium and down on the heavy. `armKeyframeDirections` `k_idle` is `{leaning, back, idleHandDirection}` and `k_switch_lift` is `{leaning, unit(1,-1,2), unit(0,-1,2)}`. `idle_tilt_back` is 65 / 50 / 25 deg (`suit_geometry.hpp` rows ~l.465/543/621). The idle tilt rule is `idleTiltViolations` (`arm_layout.hpp`; clause (a) is the stows). `arm_pose.hpp` blends `k_idle` to `k_switch_lift` by `tubeLiftWeight`.
- Landmarks: `bodyLandmarks(p).backpack_rear` (the pack's rear face plane), `.backpack_top`; `suitGeometry(suit).stow_floor_up` (`derivedStowFloor`); `k_stow_gap` 5 mm (`suit_geometry.hpp:199`). `tube_arms.hpp` does not include `suit_geometry.hpp` today, and `suit_geometry.hpp` does not include `tube_arms.hpp` (it only names it in comments), so the new include adds no cycle.
- Thruster/stow checks: `armLayoutStows`, `armLayoutStowsAt` (moves small stows with a candidate floor), `suitThrusterStowViolations` (`thruster_layout_check`), `stowFitDeferred` (ball-vs-stow logged on medium and heavy, asserted on light).
- Issues this plan touches (the coder deletes a closed file and every link; a partly fixed one is trimmed to what is left):
  - 26-09-15-06 (idle arm vs stows): item (b) closes. Item (d) is re-measured: close it if `k_gun_stow` and the ready via no longer hit a stow on any suit, else rewrite it with the new numbers.
  - 26-10-10-01 (stow heights vs stow floor): the rule part closes. Close the file if the ball-vs-stow check can be asserted on every suit on the new stows, else trim it to that part.
  - 26-10-19-02 (tube clearance residuals): re-measure every item and rewrite the numbers. Item (a) closes if the heavy's small-slot left tube clears the large gun.
  - 26-10-19-04 (switch motion reads): items (b) and (d) are addressed here. Leave the file for the art critic and orchestrator to trim.
  - 26-10-19-03 (tubes read as rails): item (a) (the left tube lying along the barrel top) is addressed by the muzzle-face attach. The orchestrator trims it after the art critic.
  - 26-10-19-01 (outgoing left tube end speed): re-measure. Close it if the bound below holds, else update the numbers.

## Design

### Stow rule (`unbound/modelling/suit/tube_arms.hpp`)

- `tube_arms` gains a dependency on the `suit_geometry` target (same package, `unbound/modelling/BUILD.bazel`); there is no reverse edge.
- `TubeSlotRow` loses `stow` and gains `MilliMeterI32 stow_right` (the stowed envelope centre's `right`, hand-set, 0 on every row unless the large-gun case below forces it).
- New `tubeStowKey(suit, slot, weapon)`. With `h = weaponFoldedHalfExtents(weapon)`, `L = bodyLandmarks(suitGeometry(suit).body_proportions)`, `G = suitGeometry(suit)`:
  - axes `forward = (-1000, 0, 0)` (barrel left), `up = (0, 1000, 0)` (top face toward the pack, grip back); the gun's own right, `cross(forward, up)`, is world down, so the gun's `right` extent `h.right` is its vertical half height and `h.up` its depth;
  - envelope centre `c = (stow_right, L.backpack_rear - k_stow_gap - h.up, z)`: the top face `k_stow_gap` behind the pack's rear face;
  - small slot `z = G.stow_floor_up + k_stow_gap + h.right` (lower side `k_stow_gap` above the stow floor); medium slot `z = L.backpack_top - k_stow_gap - h.right` (upper side `k_stow_gap` below the pack's top);
  - `anchor` = the rear attach = `c + (h.forward, 0, 0)`, since the rear face is the right end.
- `TubeSwitchKeys` becomes per weapon: `tubeSwitchKeysOf(row, suit, slot, weapon)` and `tubeSwitchKeys(suit, slot, weapon)`. `stow = tubeStowKey(...)`. `swing`, `hand_over` and `take_over` come from the row as today. `hand_back` is derived as today. `swing_back` is redefined (next section). Every caller passes the gun.
- When the small and medium stows of a suit overlap for some gun pair (a short pack), that is accepted and listed on `k_tube_rows`' header with its depth, as before the tubes.
- Large-gun case (heavy only): if a stow solid meets the hanging large gun (`armHangViolations` `k_gun_stow`, side -1, or `idleTiltViolations` (b')), set the heavy's `stow_right` for that slot to the smallest multiple of 10 mm (positive, to the right) that clears it, and log the value on the row. If 150 mm does not clear it, stop and show pictures.

### Switch keys

- `swing` (row, hand-set then refined): barrel back `(0, -1000, 0)`, grip up `up = (0, 0, -1000)` (orientation unchanged). The anchor (rear attach) sits just behind and right of the stows' right ends; start from `(stow rear attach right of the slot's longest gun + 40 mm, L.backpack_rear - 60 mm, the slot's stow axis height)`. From the stow, the slerp turns the gun about its right end (barrel left -> back) and rolls it (grip back -> up), so the attach point makes the small outward circle the draft asked for and no 0.5 m arc (issue 26-10-19-04 (b)).
- `hand_over`, `take_over`: orientations unchanged, anchors re-refined.
- `hand_back`: unchanged rule (`mirroredKey(hand_over)`, then barrel reversed: barrel up, grip back, rear attach at the mirrored hand-over point).
- `swing_back` (derived, per weapon): barrel forward `(0, 1000, 0)`, grip up `up = (0, 0, -1000)`, placed so the gun's muzzle face centre (`tubeMuzzleAttach`) lies at `mirroredAcrossRight(swing.anchor)`. The rear attach anchor is that point minus `(0, 2 h.forward, 0)`. This is the mirror of `swing` about the held end. From `hand_back` it is a pure tilt about the right axis (as `swing -> hand_over` on the right). From it to the stow the gun turns about its left end (rear swings from behind to the right) and rolls (grip up -> back).
- The outgoing left-tube leg's ends now move less (the held end is the pivot). Bound to check: every tube end at most 20 mm per 1 ms on every leg at pitch 0. If it holds, `tubeCurves` drops its exception and issue 26-10-19-01 closes; else the measured worst replaces the numbers on `tubeCurves` and in the issue.

### Tube attach and draw (`tube_arms.hpp`, `animation/tube_switch`)

- New `tubeMuzzleAttach(type)`: the muzzle face centre `(0, h.forward, 0)` in the weapon frame about the envelope centre. `tubeAttachPoint(box, type, k_left)` returns it. `tubeFrontAttach` and `k_tube_front_attach_setback` stay for the left hand only (their doc says so).
- `tubeCurves`: an attached tube's end tangent points into the face it holds: the right tube arrives along `B.forward` into the rear face (unchanged), the left one along `-B.forward` into the muzzle face. Everything else in `tubeCurves` is unchanged.
- Tube rows (hand-set, not searched): `base` on the pack's side edge at the slot's stow height (`right = ±(pack half width at that height - radius)`, `forward = L.backpack_rear + radius`), `base_tangent` out and back `unit(1, -1, 0)` (mirrored for the left), `rest_end` 80 mm out and 100 mm back of the base, 90 mm below it (the U around the pack side). Radii and `base_flatten` unchanged. The stowed tubes curl from the pack side onto the gun's end faces.

### Utility arm (`src/unbound/animation/arm_rig.hpp`)

- `k_idle`: `{(0, -sin φ, cos φ), (0, -1, 0), (0, 0, -1)}` on every suit; remove `detail::idleHandDirection` and its uses (`armKeyframeDirections`, `idleTiltViolations`' doc and code).
- `k_switch_lift`: `{(0, -sin φ, cos φ), (0, -1, 0), (0, -1, 0)}`: the idle arm with its hand segment swung up to horizontal, straight back. Blend and timing (`k_switch_lift_blend`, `tubeLiftWeight`) unchanged.
- If `idleTiltViolations` reports a clause (a) stow violation with the hand down on a suit, raise that suit's `idle_tilt_back` in 5 deg steps to the smallest value with no violation of any clause. If 80 deg still violates, stop and show pictures (side view, `--suit <s> --camera side`).
- The lifted arm's clearance against both guns' paths is measured by `tools/arm_layout --tubes --report` (a new line: the least distance between the utility arm's segments at `k_switch_lift` and the gun box over both paths, per suit and slot) and not asserted.

### Search and report

- Rerun `tools/arm_layout --tubes` from the hand-set rows above with the existing budget (30 s per suit and slot, 5 minutes in all, coordinate descent on the `swing`, `hand_over` and `take_over` anchors). Paste the rows and rewrite the measured list on `k_tube_rows`' header: least gun clearance to body, main orbs and (heavy) waist orbs; anchor speed; tube stretch; ball-launcher residuals; small/medium stow overlap; the lift-arm clearance.
- The heavy's incoming path still passes between its waist and main thrusters. A waist crossing is accepted and asserted at its depth, as today.

### Thruster and layout checks

- `armLayoutStows` builds the stows from `tubeStowKey`. `armLayoutStowsAt(suit, floor)` builds the small stows with `floor` in place of `G.stow_floor_up` in the rule (instead of translating literal solids), so the runtime and the check share one rule.
- `suitThrusterStowViolations` must stay empty on every suit. If a stow now blocks an exhaust or touches an orb, stop and show pictures: thruster placement is out of scope.
- Try asserting the ball-vs-stow check on the medium and heavy (`stowFitDeferred`). If it holds, drop the deferral; else keep it measured.

### Numbers

- Barrel left, grip back; idle hand down; lift to horizontal: developer decisions (2026-10-19).
- `k_stow_gap` 5 mm for the pack face, the floor and the pack top: the existing stow gap.
- 40 mm / 60 mm swing seed, 80/100/90 mm rest-end offsets: engineering seeds, refined or measured.
- 10 mm `stow_right` steps and the 150 mm cap: engineering (half the heavy's pack width is past that).
- 5 deg `idle_tilt_back` steps and the 80 deg cap: engineering (beyond 80 deg segment 1 lies almost flat and reads as a tail).
- 20 mm per ms tube-end bound: the existing continuity bound.

### Public API sketch

```cpp
// unbound/modelling/suit/tube_arms.hpp

/// \brief One slot's own rows: its swing key, the stowed envelope centre's `right` and its right
///   tube (the left tube is its mirror image).
struct TubeSlotRow {
    GunKey swing;
    MilliMeterI32 stow_right;
    TubeArmGeometry right_tube;
};

/// \brief The stow key of `weapon` in `suit`'s `slot`: lying across the pack, barrel left
///   (`forward (-1000, 0, 0)`), grip back (`up (0, 1000, 0)`, the top face against the pack).
/// \detail With `h = weaponFoldedHalfExtents(weapon)`, `L = bodyLandmarks(suitGeometry(suit)
///   .body_proportions)`: envelope centre `(row stow_right, L.backpack_rear - k_stow_gap - h.up, z)`
///   with `z = suitGeometry(suit).stow_floor_up + k_stow_gap + h.right` for `k_small` and
///   `L.backpack_top - k_stow_gap - h.right` for `k_medium`; `anchor` (the rear attach) is that
///   centre plus `(h.forward, 0, 0)`. nullopt when the suit has no such slot (the light's medium).
/// \pre `suit` valid.
[[nodiscard]] constexpr std::optional<GunKey> tubeStowKey(suit::SuitType suit, StowSlot slot,
                                                          weapon::WeaponType weapon);

/// \brief `tubeStowKey` with the stow floor `stow_floor_up` in place of the suit's (only the small
///   slot depends on it), for the layout checks that move the floor. So
///   `tubeStowKeyAt(s, k, w, suitGeometry(s).stow_floor_up) == tubeStowKey(s, k, w)`.
/// \pre `suit` valid.
[[nodiscard]] constexpr std::optional<GunKey> tubeStowKeyAt(suit::SuitType suit, StowSlot slot,
                                                            weapon::WeaponType weapon,
                                                            MilliMeterI32 stow_floor_up);

/// \brief The keys of `weapon` in `suit`'s `slot`; nullopt when the suit has no such stow slot.
/// \detail `stow = tubeStowKey(suit, slot, weapon)`; `swing` the slot's row (barrel back, grip up);
///   `hand_over`, `take_over` the suit's (shared by both slots); `hand_back = mirroredKey(hand_over)`
///   with `forward` reversed (barrel up, grip back); `swing_back` barrel forward `(0, 1000, 0)`, grip
///   up `(0, 0, -1000)`, its muzzle face centre at `mirroredAcrossRight(swing.anchor)` (anchor =
///   that point `- (0, 2 h.forward, 0)`).
/// \pre `suit` valid.
[[nodiscard]] constexpr std::optional<TubeSwitchKeys> tubeSwitchKeys(suit::SuitType suit,
                                                                     StowSlot slot,
                                                                     weapon::WeaponType weapon);

/// \brief Where the left tube holds `type`: the centre of its muzzle face, `(0, h.forward, 0)` in
///   the weapon frame about the folded envelope's centre (the mirror of `tubeRearAttach`). Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeMuzzleAttach(weapon::WeaponType type);

/// \brief Where the human left hand holds `type` at the take-over and on the hand leg: on the top
///   face, `min(k_tube_front_attach_setback, h.forward)` behind the muzzle face. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeFrontAttach(weapon::WeaponType type);  // doc only
```

```cpp
// src/unbound/animation/tube_switch.hpp

/// \brief The point of `box` (a box of `type`) a tube on `side` holds: `k_right` the rear attach
///   (`tubeRearAttach`), `k_left` the muzzle face (`tubeMuzzleAttach`), offsets in the box's frame
///   about its centre, measured with the folded envelope's extents. Pure.
[[nodiscard]] Vec3<Length> tubeAttachPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                           TubeSide side);
// tubeCurves: doc change only. An attached left tube arrives along -B.forward into the muzzle
// face, and the left-tube speed exception goes if the bound holds (Design).
```

```cpp
// src/unbound/animation/arm_rig.hpp: doc of armKeyframeDirections
///   - `k_idle`: (0, -sin φ, cos φ), (0, -1, 0), (0, 0, -1): segment 1 up, tilted back by φ;
///     segment 2 straight back; segment 3 straight down on every suit.
///   - `k_switch_lift`: (0, -sin φ, cos φ), (0, -1, 0), (0, -1, 0): the idle arm with its hand
///     segment lifted to horizontal, straight back, clear of the stowed guns' swing (measured,
///     not promised).
```

## Acceptance criteria

1. Every small and medium tube stow on every suit, for every gun of `tubeSlotGuns`, is barrel left and grip back. Its envelope centre is at the rule's point (Design) within 1 mm, and its top face is `k_stow_gap` behind `backpack_rear`. `k_tube_rows` holds no stow key.
2. `tubeSwitchKeys(suit, slot, weapon)` gives the documented `stow`, `hand_back` and `swing_back`. `hand_over` is equal for both slots of a suit, and all key directions are unit within 1/1000.
3. Incoming at the stow -> swing -> hand_over legs, the right tube holds the rear face. Outgoing on the tube leg, the left tube holds the muzzle face (`tubeAttachPoint`, within 1 mm). Attached tube ends arrive into those faces.
4. The gun-clearance promises of PLAN-core-tube-arms hold on the new rows: the gun box grown by 5 mm meets neither `buildCoreBody` nor a main orb on either path, every 2 ms at pitch 0. The heavy's waist crossing is absent, or asserted at its listed depth. Gun anchors move under 20 mm per 1 ms at pitches -60, 0 and 60.
5. The switch timeline, holders and end poses are unchanged (PLAN-core-tube-arms criteria 1-5, 8 still pass).
6. The idle utility arm's hand segment points straight down on every suit, and `idleTiltViolations` is empty on every suit (with a raised `idle_tilt_back` where Design allowed it). `idleHandDirection` no longer exists.
7. `k_switch_lift` is the idle arm with segment 3 `(0, -1, 0)`. The utility arm is in it whenever a tube leg is active and the arm is not throwing or readying (unchanged rule). Its clearance against the guns is in the report.
8. `armLayoutStows` and `armLayoutStowsAt` use `tubeStowKey` / `tubeStowKeyAt`. `suitThrusterStowViolations` is empty on every suit, and every existing arm-layout and thruster suite passes.
9. The heavy's stows clear the hanging large gun (`k_gun_stow` side -1 empty), with `stow_right` as Design allows.
10. Every tube end moves at most 20 mm per 1 ms at pitch 0, or the measured worst is stated on `tubeCurves` and in issue 26-10-19-01.
11. `tools/arm_layout --tubes --report` reruns within budget, and its numbers are on `k_tube_rows`' header.
12. The issue files listed under Current state are closed or trimmed as stated there, with their links.
13. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass. The kernel hash is unchanged.

## Test contract

- `tubeStowKey` / `tubeStowKeyAt`: nullopt exactly for the light's medium slot. Axes `(-1000,0,0)` / `(0,1000,0)` on every engaged case. For every gun of `tubeSlotGuns` the envelope centre is `(stow_right, backpack_rear - k_stow_gap - h.up, z)` with the slot's `z`, and the anchor is the centre plus `(h.forward, 0, 0)`. `tubeStowKeyAt` with the suit's floor equals `tubeStowKey`. A floor raised by `d` moves only small stows, by `d` in `up`.
- `tubeSwitchKeys(suit, slot, weapon)`: `stow == tubeStowKey`; `hand_over` shared per suit; `hand_back` the documented mirror; `swing_back` has its muzzle face (anchor `+ forward * 2 h.forward`) at `mirroredAcrossRight(swing.anchor)` with the documented axes; directions unit.
- `tubeMuzzleAttach`: `(0, h.forward, 0)` for every weapon. `tubeAttachPoint(k_left)` lies on the box's muzzle face centre.
- `tubeCurves`: a stowed gun's tubes end on its rear face (right) and muzzle face (left). The end tangent of an attached left tube is `-B.forward`. The tube-end speed bound (criterion 10) over 1 ms samples, both paths, pitch 0, every gun.
- `armKeyframeDirections`: `k_idle` segment 3 is `(0, 0, -1)` on every suit; `k_switch_lift` segment 3 is `(0, -1, 0)` and segments 1-2 equal `k_idle`'s.
- `idleTiltViolations` empty on every suit; `armHangViolations` has no `k_gun_stow` on the heavy's side -1.
- The existing matrix suites (`tube_switch_test`, `tube_hold_test`, `weapon_clearance_test`, `arm_layout_test`, `arm_ready_layout_test`, thruster layout checks) pass on the new rows. The coder retargets every assertion that pinned the old orientation (the "pointing back, grip right" stows, the per-suit idle hand direction) to the relation the new design needs, and lists those suites for the tester.
- Smoke: the existing tube scene-runner smoke (`switch:1@0`, `switch:2@500`, `switch:1@1000` on a medium) still passes, plus an idle frame asserting the utility arm's hand end is below its root.
- Do not test: the hand-set seed values, rest-end offsets, `stow_right` or `idle_tilt_back` exact values, or the search's internals.

## Playtest steps

- P-ARM (replaces the stow line of the tube steps): `./play`, medium with two stowed guns, F5 debug spectate, freelook behind yourself. Correct: both stowed guns lie across the pack, one above the other, barrels to the left and grips sticking out backwards, each held by a tube at either end. Wrong: a barrel pointing backwards or to the right, a grip toward the pack, a gun sunk into the pack. Over-corrected: guns far behind the pack with a visible gap.
- P-ARM: same setup, switch back and forth (and at 25 % via a recorded replay). Correct: the incoming gun swings about its right end until it points back, rolls grip up, tilts down beside the right hip, and the right hand takes it. The outgoing gun goes to the left hand in front of the chest, then to the left tube beside the left hip, swings back about its left end and lies down across the pack again. Wrong: a jump, a gun through the body or a thruster, a long arc far out to the right.
- P-ARM: any suit, idle, side view. Correct: the utility arm's last segment hangs straight down behind the pack, clear of the stowed guns. During a switch it lifts to horizontal (pointing back) and drops again. Wrong: the hand segment pointing up at rest, the arm swinging out to the right during a switch, the arm visibly through a gun. Over-corrected: the arm raised high over the shoulder during a switch.

## Sequencing

1. `tube_arms`: the `suit_geometry` dep, `TubeSlotRow` change, `tubeStowKey(At)`, per-weapon `tubeSwitchKeys`, `swing_back` rule, `tubeMuzzleAttach`. Update every caller to compile (`arm_layout.cpp`, `tube_switch.cpp`, `weapon_motion.hpp`, `tube_search.cpp`, tests).
2. `tube_switch`: `tubeAttachPoint` left = muzzle face, `tubeCurves` left tangent.
3. Hand-set the `swing` anchors and tube bases/rest ends; take scene-viewer pictures of stow and switch on every suit (free camera, behind and side).
4. `arm_rig`: idle hand down, `k_switch_lift` horizontal, `idleHandDirection` removed. Tilt fix if needed (Design). Large-gun `stow_right` if needed.
5. `armLayoutStows(At)` on the rule. Run the arm-layout and thruster suites, assert ball-vs-stow where it holds.
6. Rerun `tools/arm_layout --tubes --report`, paste rows and the header's measured list, add the lift-arm line.
7. Retarget the old-orientation tests, then close or trim issues and links.
Steps are in order. Not parallel with any plan touching `tube_arms.hpp`, `tube_switch.*`, `arm_rig.hpp`, `arm_layout.*` or the thruster layout checks (no ready plan does today).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`tube_arms` -> `suit_geometry`, same package, no reverse include).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
