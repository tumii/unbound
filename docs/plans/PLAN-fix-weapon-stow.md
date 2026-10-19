# PLAN-fix-weapon-stow: stowed guns lie across the pack, barrel left, grip back; the utility arm hangs down again

Status: ready (re-planned 2026-10-19 after the idle-tilt stop). Steps 1-2 are done on branch `worktree-agent-a0713169b59e02d9b` (worktree `.claude/worktrees/agent-a0713169b59e02d9b`, commit 42270b1, green). Commit 9f77e7b is red WIP for steps 3-4; keep what still fits the Design below. Merge main in first.
High pair: no
Backlog source: none; the developer's correction of PLAN-core-tube-arms (2026-10-19), quoted under Decisions.
Concept sources: `guidance/unbound - loadout.csv` (stow slots per suit). Deviations touching these rows: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

PLAN-core-tube-arms read the developer's "weapon lies grip back on the stow" as "the gun points backwards, grip to the right", so today every small and medium gun sticks straight out behind the pack. The developer meant the gun lying sideways across the pack: barrel to the left, grip pointing backwards (away from the pack), as the stows were before the tubes. This plan puts the stows back across the pack and rebuilds the rest of the tube switch around that stow:
- The right tube holds the right end and the left tube the left end.
- The incoming gun's first move is a swing about its right end (barrel from left to back) plus a roll (grip up), which is the move the draft described.
- With nothing sticking out behind the pack, the idle utility arm hangs its hand segment down on every suit again. During a tube switch it lifts only to horizontal.

## Scope

- In:
  - Stow orientation for every small and medium tube stow on every suit: barrel to the left (`forward = (-1000, 0, 0)`), grip backwards (`up = (0, 1000, 0)`, the gun's top face against the pack). The gun's folded envelope is centred on the mid-plane, shifted by the row's `stow_right` when that is non-zero (see Design).
  - Stow placement by rule, not by literal rows: depth from the pack's rear face, small height from the stow floor, medium height from the pack's top and the utility arm's root (Design). This replaces the literal stow keys, so the stows and the layout checks follow one rule.
  - The switch keys rebuilt around that stow:
    - Incoming `stow -> swing -> hand_over`: a swing about the right end, then a tilt.
    - Outgoing `hand_back -> swing_back -> stow`: its mirror about the left end.
    - `hand_over`, `take_over` and `hand_back` keep their orientations; their anchors are re-refined.
  - The left tube holds the gun's muzzle face (the mirror of the right tube on the rear face). The left hand keeps holding the barrel-top front attach.
  - The outgoing tube leg is driven by the end the left tube holds: its spline runs through the keys' muzzle face centres.
  - Tube bases, base tangents and rest ends are re-set by hand, so the tubes leave the pack's sides and curl onto the gun's ends.
  - Idle utility arm: the hand segment hangs straight down on every suit (`k_idle` segment 3 `(0, 0, -1)`); `detail::idleHandDirection` is removed.
  - `k_switch_lift`: segments 1 and 2 as at idle, segment 3 horizontal and straight back. The arm only lifts its hand segment and does not swing out to the right.
  - Gun clearance on the switch paths (body, main orbs, waist orbs) becomes measured and reported, no longer asserted.
  - `tools/arm_layout --tubes` rerun on the new rows within its existing budget; rows and report pasted.
  - Scene-viewer pictures of the stow, the switch and the idle arm for the art critic.
- Out (non-goals and follow-ups):
  - The switch timeline, its fractions, its 150 ms and the hold table: unchanged.
  - The heavy's large shoulder carrier, the side arm, arm-slot guns and melee: unchanged. The heavy's large gun only moves if the stow rule cannot clear it (Design, `stow_right`).
  - Thruster placement: unchanged (if a thruster check fails on the new stows, see Design).
  - Leg pacing: each leg still moves its driven point at uniform arc-length speed. The free end (the muzzle on the incoming tube leg, the rear on the outgoing one) can sweep most of its 90 deg turn in a few ms on a short sub-leg. It is not measured and not bounded here; the art critic judges it. Follow-up if it pops: pace the tube legs by the faster end.
  - Tube look (the rest of issue 26-10-19-03 beyond its item (a)), the tube search's scope (26-10-19-05), the interrupted-switch restart (26-10-19-00): untouched.
  - Any sim change: presentation only; nothing is serialized.

## Decisions (developer, 2026-10-19)

- Quoted: "weapons lie sidewards on the stow, barrel pointing left, handle pointing backwards." Both stow slots, every suit.
- Quoted: "this should allow for the utility arm to hang down in idle again; it is fine to lift it as part of the handover animations so no (or only in edge cases) clipping occurs; but horizontal should suffice (guess)". The idle hand segment hangs down on every suit; the switch lift raises it to horizontal. Edge-case clipping of the lifted arm is measured and reported, not asserted.
- These decisions of PLAN-core-tube-arms stand:
  - The right tube takes the gun at its rear.
  - The right hand takes it at `hand_over` beside the right hip (barrel down, grip back).
  - The outgoing gun goes right hand -> left hand in front of the chest -> left tube at `hand_back` (the mirror, barrel up) -> stow.
  - The 50/100 ms splits stay.
  - Tube clearance is measured.
- Re-plan, after the first coder run stopped:
  - Medium idle arm. The medium's arm root (up 1615, on the mid-plane, at the pack's rear plane) sits 45 mm above the pack top (1570). With the medium stow's upper face 5 mm under the pack top, the root ball itself is within the idle rule's `r + 20 mm` of every medium stow, at every tilt. Developer: "Lower medium stow if that does not introduce stows clipping, else, raise the medium utility arm's base." Design, "Medium stow and arm root", gives the gate and both branches.
  - Speed bound: "held end only". On each leg the gun is driven by, and the 20 mm per ms bound is asserted on, the point its holder holds: the rear-face centre on every leg except the outgoing tube leg, where the left tube holds the muzzle face centre. Pacing is unchanged. The free end is not bounded.
  - Gun clearance: "all measured". The gun box's clearance against the core body, the main orbs and the heavy's waist orbs on both switch paths is reported and listed on `k_tube_rows`' header, not asserted. This replaces PLAN-core-tube-arms' "gun clearance against the body and main thrusters is promised". Static checks are not path clearance and stay asserted: the thruster/stow layout, `k_gun_stow` and the idle tilt rule.

## Current state

- On the branch (commit 42270b1, green), Sequencing steps 1-2:
  - `TubeSlotRow { swing, stow_right, right_tube }`.
  - `tubeStowKey` / `tubeStowKeyAt`, by the old rule (medium upper face at `backpack_top - k_stow_gap`). The helper lives in `unbound::detail`, because a nested detail namespace is ambiguous.
  - Per-weapon `tubeSwitchKeysOf` / `tubeSwitchKeys`, the `swing_back` rule, `tubeMuzzleAttach`, the left tube on the muzzle face, and `armLayoutStows(At)` built from the rule.
- Commit 9f77e7b (red WIP) has:
  - hand-set seeds;
  - the idle hand segment down;
  - `k_switch_lift` horizontal;
  - `idleHandDirection` removed.
- What the first run measured:
  - Medium: clause (a) fails on all 15 medium-slot stows at every `idle_tilt_back` from 0 to 90 deg.
  - Light: clears from 65 deg (today's value). Heavy: clears from 55 deg; 25 deg fails on `chaingun_m` and `grenade_launcher_m`.
  - The outgoing rear anchor moves 23-38 mm per ms.
  - Gun clearance: body -14.6, main orbs -52.5 (heavy small, 2 ms in), waist orbs -44.5; tube vs other stowed gun -48.6 mm.
  - The heavy's medium stow (`chaingun_m`) meets every hanging large gun (`k_gun_stow` side -1); `stow_right` has not been tried yet.
  - `suitThrusterStowViolations` is empty; the thruster suites, the render_sim tests and `tube_arms_test` pass.
- Rows and keys: `unbound/modelling/suit/tube_arms.hpp` (`GunKey` anchored at the rear attach `tubeRearAttach`; `k_tube_rows`; `tubeSwitchKeysOf` / `tubeSwitchKeys`; `tubeFrontAttach`, used by the left hand).
- Poses: `src/unbound/animation/tube_switch.hpp` / `.cpp`.
  - `legPose` paces a leg by the arc length of a Catmull-Rom spline through the path's key anchors, and slerps the frame by the segment parameter.
  - `boxOn`: centre `anchor + forward * half_extents.z`.
  - `tubeIncomingPoseOn` / `tubeOutgoingPoseOn` / `tubeSwitchPosesAt`; `tubeAttachPoint`; `tubeCurves`; `tubeLiftWeight`.
  - Timeline: `k_take_over_end` 2/15, `k_tube_in_end` 1/3, `k_hand_back_end` 2/3.
- Measurement:
  - `src/unbound/animation/tube_layout.hpp`: `measureTubeClearance` and `TubePathMeasure`, whose `anchor_step_mm` is the rear-face centre's largest 1 ms step.
  - `tools/arm_layout --tubes [--report]` (`tube_search.cpp`).
  - Tests: `tube_switch_test.cc`. `k_max_jump` 20 mm is asserted on the anchor in `IncomingRuns…`, `OutgoingRuns…` and `TubeEndsAreContinuous…`; `WithinALegTheAnchorMovesAtUniformSpeed`; `TubeLayoutTest.EverySlotGunsSwitchPathsClear…` asserts `body_mm`, `main_mm` and `waist_mm >= 0`, reach, and `anchor_step_mm <= 20`.
- Utility arm: `src/unbound/animation/arm_rig.hpp` (`armKeyframeDirections`, `k_idle`, `k_switch_lift`).
  - `idle_tilt_back` is 65 / 50 / 25 deg (`suit_geometry.hpp` ~l.465/543/621).
  - Arm roots: light `(0, -140, 1465)`, medium `(0, -175, 1615)`, heavy `(230, -150, 1850)`, against pack tops (`yoke_bottom_up`) 1420 / 1570 / 1720.
  - `k_utility_arm_segment_radius` is 35 mm; segments are 200 / 200 / 400 mm.
  - `idleTiltViolations` (`arm_layout.hpp` ~l.485) is the idle rule; its clause (a) covers the stows (`r + 20 mm`).
- Landmarks: `bodyLandmarks(p).backpack_rear`, `.backpack_top`; `suitGeometry(suit).stow_floor_up`; `suitGeometry(suit).arm.root`, `.arm.segment_radius`; `k_stow_gap` 5 mm.
- Thruster/stow checks: `armLayoutStows`, `armLayoutStowsAt`, `suitThrusterStowViolations` (`thruster_layout_check`), `stowFitDeferred`.
- Issues this plan touches. The coder deletes a closed file and every link to it; a partly fixed issue is trimmed to what is left.
  - 26-09-15-06 (idle arm vs stows): item (b) closes. Item (d) is re-measured: close it if `k_gun_stow` and the ready via no longer hit a stow on any suit, else rewrite it with the new numbers.
  - 26-10-10-01 (stow heights vs stow floor): the rule part closes. Close the file if the ball-vs-stow check can be asserted on every suit on the new stows, else trim it to that part.
  - 26-10-19-02 (tube clearance residuals): re-measure and rewrite every item. Item (a) closes if the heavy's small-slot left tube clears the large gun. Add one item listing the gun's least clearance per suit and slot against body, main orbs and waist orbs on each path, measured and no longer promised.
  - 26-10-19-04 (switch motion reads): this plan addresses items (b) and (d). Add item (f): the free end sweeps most of its turn in a few ms on the tube legs (see Out of scope). Leave the file for the art critic and orchestrator to trim.
  - 26-10-19-03 (tubes read as rails): the muzzle-face attach addresses item (a). The orchestrator trims it after the art critic.
  - 26-10-19-01 (outgoing left tube end speed): closes when criterion 10 holds. The left tube end is on the muzzle, which now is the driven point.

## Design

### Stow rule (`unbound/modelling/suit/tube_arms.hpp`)

- `tube_arms` depends on the `suit_geometry` target (same package; done on the branch).
- `TubeSlotRow { swing, stow_right, right_tube }`. `stow_right` is the stowed envelope centre's `right`: hand-set, 0 on every row unless the large-gun case below forces it.
- `tubeStowKey(suit, slot, weapon)` uses `h = weaponFoldedHalfExtents(weapon)`, `G = suitGeometry(suit)` and `L = bodyLandmarks(G.body_proportions)`:
  - Axes: `forward = (-1000, 0, 0)` (barrel left) and `up = (0, 1000, 0)` (top face toward the pack, grip back). The gun's own right, `cross(forward, up)`, is world down, so `h.right` is its vertical half height and `h.up` its depth.
  - Envelope centre `c = (stow_right, L.backpack_rear - k_stow_gap - h.up, z)`, so the top face sits `k_stow_gap` behind the pack's rear face.
  - Small slot: `z = G.stow_floor_up + k_stow_gap + h.right`, the lower side `k_stow_gap` above the stow floor.
  - Medium slot: `z = medium_top - h.right`, with `medium_top = min(L.backpack_top - k_stow_gap, G.arm.root.up - G.arm.segment_radius - k_stow_arm_root_gap)` (the "Medium stow and arm root" section below covers the gate).
  - `anchor` is the rear attach, `c + (h.forward, 0, 0)`, since the rear face is the right end.
- New `inline constexpr MilliMeterI32 k_stow_arm_root_gap = 25 * mm;` is the idle rule's 20 mm margin (clause (a), `r + 20 mm` from a stow) plus `k_stow_gap`. Its doc says so.
- `tubeSwitchKeysOf(row, suit, slot, weapon)` and `tubeSwitchKeys(suit, slot, weapon)`:
  - `stow = tubeStowKey(...)`;
  - `swing`, `hand_over` and `take_over` come from the row;
  - `hand_back` is derived as today;
  - `swing_back` is defined in the next section.
- When the small and medium stows of a suit overlap for some gun pair (a short pack), it is accepted and listed with its depth on `k_tube_rows`' header. The medium-stow gate below may forbid it on the medium.
- Large-gun case (heavy only). If a stow solid meets the hanging large gun (`armHangViolations` `k_gun_stow` side -1, or `idleTiltViolations` (b')), set the heavy's `stow_right` for that slot to the smallest multiple of 10 mm (positive, to the right) that clears it, and log the value on the row. The hanging large gun's stand-in in the tube model is the widest large gun, now the boom blaster (half width 180 mm, `tubeStandInLargeGun`). If 150 mm does not clear it, stop and show pictures.

### Medium stow and arm root (developer gate)

- With the root term, the medium's `medium_top` is `1615 - 35 - 25 = 1555` instead of 1565 (10 mm lower). The heavy keeps `1715` (its root term is 1790). The light has no medium slot.
- Gate: the lowered medium stow is kept if it adds no stow clipping. That means, on the medium, for every pair of a small-slot gun and a medium-slot gun from `tubeSlotGuns`:
  - their stow boxes, grown by `k_stow_gap`, do not overlap (`gunInsideGun`-style box test), where they did not overlap with `medium_top = backpack_top - k_stow_gap`;
  - `suitThrusterStowViolations(k_medium)` stays empty.
  - Expected to pass: the small stows' tops lie at least about 35 mm below the lowered medium stows' bottoms on the first run's numbers.
- If the gate fails, the coder applies all of the following:
  - Drop the root term from the rule (`medium_top = L.backpack_top - k_stow_gap` on every suit; `k_stow_arm_root_gap` is not added).
  - Raise the medium row's `arm_root.up` in 5 mm steps from 1615 to the smallest value at which `idleTiltViolations(k_medium)` has no clause (a) entry and `armRootViolations`, `armHangViolations`, `armReadyViolations` and `armFiringViolations` gain nothing asserted.
  - Expected value: 1625. If 1645 does not clear it, stop and show pictures (`--suit medium --camera side`).
  - Log the chosen branch and value in the medium row's comment.

### Switch keys

- `swing` (row; hand-set, then refined): barrel back `(0, -1000, 0)`, grip up `up = (0, 0, -1000)`.
  - The anchor (rear attach) sits just behind and right of the stows' right ends. Seed: `(stow rear attach right of the slot's longest gun + 40 mm, L.backpack_rear - 60 mm, the slot's stow axis height)`.
  - From the stow, the slerp turns the gun about its right end (barrel left -> back) and rolls it (grip back -> up).
- `hand_over`, `take_over`: orientations unchanged, anchors re-refined.
- `hand_back`: `mirroredKey(hand_over)` with `forward` reversed (barrel up, grip back).
- `swing_back` (derived, per weapon): barrel forward `(0, 1000, 0)`, grip up `up = (0, 0, -1000)`. Its muzzle face centre (`anchor + forward * 2 h.forward`) lies at `mirroredAcrossRight(swing.anchor)`, so the anchor is that point `- (0, 2 h.forward, 0)`.

### Driven point per leg (`animation/tube_switch`)

- Every leg except the outgoing tube leg keeps today's rule: the spline runs through the path keys' anchors (rear-face centres), and the box centre is `anchor + forward * half_extents.z`.
- The outgoing tube leg (`[k_hand_back_end, 1)`, `hand_back -> swing_back -> stow`) runs its spline through each path key's muzzle face centre: `key box centre + key forward * key box half_extents.z`, where the aim key uses its held box. The point moves at uniform arc-length speed, as `legPose` does today. The box centre is `point - forward * half_extents.z` (folded envelope).
  - At `p_out = k_hand_back_end` both rules give the `hand_back` box, so the pose stays continuous.
  - `tubeAttachPoint(box, type, k_left)` is that driven point, so the left tube's end moves with it.
- Implementation: `legPose` takes the per-key points to spline through (or a flag choosing anchor vs muzzle). That is a private helper in `tube_switch.cpp`, not public API.
- Bound, asserted at pitches -60, 0 and 60: the driven point (the rear-face centre, or the muzzle face centre on the outgoing tube leg) moves at most 20 mm per 1 ms on every leg. First-run estimate on the medium: about 550 mm of muzzle travel in 50 ms. The free end is not bounded.
- `TubePathMeasure::anchor_step_mm` is renamed `held_step_mm`: the largest 1 ms step of the driven point. Every user is renamed: `tube_layout.cpp`, `tube_search.cpp/.hpp` and the tests.

### Tube attach and draw (`tube_arms.hpp`, `animation/tube_switch`)

- `tubeMuzzleAttach(type)`: the muzzle face centre `(0, h.forward, 0)` (done on the branch). `tubeAttachPoint(box, type, k_left)` returns it. `tubeFrontAttach` and `k_tube_front_attach_setback` stay, for the left hand only.
- `tubeCurves`: an attached tube's end tangent points into the face it holds. The right tube arrives along `B.forward` into the rear face; the left one along `-B.forward` into the muzzle face. The left-tube speed exception in its doc goes once criterion 10 holds.
- Tube rows are hand-set, not searched:
  - `base` sits on the pack's side edge at the slot's stow height: `right = ±(pack half width at that height - radius)`, `forward = L.backpack_rear + radius`.
  - `base_tangent` points out and back, `unit(1, -1, 0)` (mirrored for the left).
  - `rest_end` is 80 mm out, 100 mm back and 90 mm below the base (the U around the pack side).
  - Radii and `base_flatten` are unchanged.
  - With the lowered medium stow, the medium slot's base and rest end follow its new stow height.

### Utility arm (`src/unbound/animation/arm_rig.hpp`)

- `k_idle`: `{(0, -sin φ, cos φ), (0, -1, 0), (0, 0, -1)}` on every suit. Remove `detail::idleHandDirection` and its uses (`armKeyframeDirections`, and `idleTiltViolations`' doc and code).
- `k_switch_lift`: `{(0, -sin φ, cos φ), (0, -1, 0), (0, -1, 0)}`. Blend and timing (`k_switch_lift_blend`, `tubeLiftWeight`) are unchanged.
- If `idleTiltViolations` reports any violation on a suit, raise that suit's `idle_tilt_back` in 5 deg steps to the smallest value with no violation of any clause. Expected: light stays 65, medium stays 50 (after the medium stow gate), heavy goes 25 -> 55. If 80 deg still violates, stop and show pictures (side view, `--suit <s> --camera side`).
- `tools/arm_layout --tubes --report` gains a line: the least distance between the utility arm's segments at `k_switch_lift` and the gun box over both paths, per suit and slot. Measured, not asserted.

### Search and report

- Rerun `tools/arm_layout --tubes` from the hand-set rows, within the existing budget (30 s per suit and slot, 5 minutes in all, coordinate descent on the `swing`, `hand_over` and `take_over` anchors).
  - The score keeps its clearance terms, so it still prefers clear rows. The held-point step replaces the anchor step.
- Paste the rows. Rewrite the measured list on `k_tube_rows`' header, per suit and slot:
  - least gun clearance to the body, main orbs and (heavy) waist orbs, with the time of the worst;
  - held-point speed;
  - tube stretch;
  - ball-launcher residuals;
  - small/medium stow overlap;
  - the lift-arm clearance.
- The header says these are measured, not promised (developer decision), and drops "so no waist-thruster crossing is accepted".

### Thruster and layout checks

- `armLayoutStows` builds the stows from `tubeStowKey`. `armLayoutStowsAt(suit, floor)` builds them from `tubeStowKeyAt` (done on the branch).
- `suitThrusterStowViolations` must stay empty on every suit. If a stow now blocks an exhaust or touches an orb, stop and show pictures: thruster placement is out of scope.
- Try asserting the ball-vs-stow check on the medium and heavy (`stowFitDeferred`). If it holds, drop the deferral; else keep it measured.

### Numbers

- Barrel left, grip back; idle hand down; lift to horizontal: developer decisions (2026-10-19).
- Lower medium stow, else raise the medium root: developer (re-plan, 2026-10-19).
- `k_stow_arm_root_gap` 25 mm: the idle rule's 20 mm stow margin plus `k_stow_gap` 5 mm.
- 5 mm root steps, 1645 mm cap (30 mm above today): engineering. The yoke seating (`armRootViolations`) limits it anyway.
- Held end only, 20 mm per ms: developer (re-plan); 20 mm per ms is the existing continuity bound.
- Gun clearance measured: developer (re-plan).
- `k_stow_gap` 5 mm for the pack face, the floor and the pack top: the existing stow gap.
- 40 mm / 60 mm swing seed, 80/100/90 mm rest-end offsets: engineering seeds, refined or measured.
- 10 mm `stow_right` steps and the 150 mm cap: engineering (half the heavy's pack width is past that).
- 5 deg `idle_tilt_back` steps and the 80 deg cap: engineering (beyond 80 deg segment 1 lies almost flat and reads as a tail).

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

/// \brief How far a medium stow's upper face stays below the utility arm's root ball: 25 mm (the
///   idle tilt rule's 20 mm stow margin plus `k_stow_gap`).
inline constexpr MilliMeterI32 k_stow_arm_root_gap = 25 * mm;

/// \brief The stow key of `weapon` in `suit`'s `slot`: lying across the pack, barrel left
///   (`forward (-1000, 0, 0)`), grip back (`up (0, 1000, 0)`, the top face against the pack).
/// \detail With `h = weaponFoldedHalfExtents(weapon)`, `G = suitGeometry(suit)`, `L =
///   bodyLandmarks(G.body_proportions)`: envelope centre `(row stow_right, L.backpack_rear -
///   k_stow_gap - h.up, z)` with `z = G.stow_floor_up + k_stow_gap + h.right` for `k_small` and
///   `z = min(L.backpack_top - k_stow_gap, G.arm.root.up - G.arm.segment_radius -
///   k_stow_arm_root_gap) - h.right` for `k_medium` (the upper face below both the pack's top and
///   the arm's root ball); `anchor` (the rear attach) is that centre plus `(h.forward, 0, 0)`.
///   nullopt when the suit has no such slot (the light's medium).
/// \pre `suit` valid.
[[nodiscard]] constexpr std::optional<GunKey> tubeStowKey(suit::SuitType suit, StowSlot slot,
                                                          weapon::WeaponType weapon);
// If the medium gate fails (Design), the `k_medium` term is `L.backpack_top - k_stow_gap -
// h.right` and `k_stow_arm_root_gap` does not exist; the coder states which in the doc.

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
```

```cpp
// src/unbound/animation/tube_switch.hpp: tubeSwitchPosesAt \detail, the sentences that change

///   Each key is a box (as before). On every leg but the outgoing tube leg the leg's driven point
///   is the box's rear-face centre (`center - forward * half_extents.z`, the key's anchor); on the
///   outgoing tube leg (`p_out` in `[k_hand_back_end, 1)`) it is the box's muzzle face centre
///   (`center + forward * half_extents.z`, where the left tube holds). Along the path the driven
///   point follows the centripetal Catmull-Rom spline through the path keys' corresponding points
///   (anchors, or muzzle face centres on the outgoing tube leg; same knots and end rule as
///   before), and between two keys the axes follow the shortest-arc slerp by the segment's spline
///   parameter. Within each leg the driven point moves at uniform speed along the leg's arc length.
///   The box's centre is `driven point + forward * half_extents.z` where the driven point is the
///   rear-face centre, and `driven point - forward * half_extents.z` where it is the muzzle face
///   centre, so at every key the box is the key's box and the pose is continuous in `p_in` and
///   `p_out`. At `p_out = k_hand_back_end` the box is the `hand_back` key's box.

/// \brief The point of `box` (a box of `type`) a tube on `side` holds: `k_right` the rear attach
///   (`tubeRearAttach`), `k_left` the muzzle face (`tubeMuzzleAttach`), offsets in the box's frame
///   about its centre, measured with the folded envelope's extents. Pure.
[[nodiscard]] Vec3<Length> tubeAttachPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                           TubeSide side);
// tubeCurves: doc only. An attached left tube arrives along -B.forward into the muzzle face; the
// left-tube speed exception is removed.
```

```cpp
// src/unbound/animation/tube_layout.hpp: TubePathMeasure

///   `held_step_mm`: the largest move of the gun's driven point (its rear-face centre, on the
///   outgoing tube leg its muzzle face centre; see `tubeSwitchPosesAt`) between consecutive 1 ms
///   samples of either path (the suit's switch duration), at view pitches -60, 0 and 60 degrees.
///   `body_mm`, `main_mm`, `waist_mm` (and their parts and times) are measurements: negative
///   values are reported residuals, not contract violations.
double held_step_mm;   // was anchor_step_mm
```

```cpp
// src/unbound/animation/arm_rig.hpp: doc of armKeyframeDirections
///   - `k_idle`: (0, -sin φ, cos φ), (0, -1, 0), (0, 0, -1): segment 1 up, tilted back by φ;
///     segment 2 straight back; segment 3 straight down on every suit.
///   - `k_switch_lift`: (0, -sin φ, cos φ), (0, -1, 0), (0, -1, 0): the idle arm with its hand
///     segment lifted to horizontal, straight back (its clearance from the guns is measured, not
///     promised).
```

## Acceptance criteria

1. Every small and medium tube stow on every suit, for every gun of `tubeSlotGuns`, is barrel left and grip back.
   - Its envelope centre is at the rule's point (Design) within 1 mm, and its top face is `k_stow_gap` behind `backpack_rear`.
   - Every medium stow's upper face is at most `backpack_top - k_stow_gap`. On the root-term branch it is also at least `segment_radius + k_stow_arm_root_gap` below the arm root.
   - `k_tube_rows` holds no stow key.
2. `tubeSwitchKeys(suit, slot, weapon)` gives the documented `stow`, `hand_back` and `swing_back`. `hand_over` is equal for both slots of a suit, and all key directions are unit within 1/1000.
3. On the incoming legs (stow -> swing -> hand_over), the right tube holds the rear face. On the outgoing tube leg, the left tube holds the muzzle face (`tubeAttachPoint`, within 1 mm). Attached tube ends arrive into those faces.
4. On every leg, the driven point (the rear-face centre; the muzzle face centre on the outgoing tube leg) moves at most 20 mm per 1 ms at pitches -60, 0 and 60, for every suit, slot and gun of `tubeSlotGuns`. Within each leg it moves at uniform speed.
5. The switch timeline, the holders and the end poses are unchanged: PLAN-core-tube-arms criteria 1-5 and 8 still pass, with "anchor" read as "driven point" on the outgoing tube leg.
6. The idle utility arm's hand segment points straight down on every suit. `idleTiltViolations` is empty on every suit; the medium gets there through the medium-stow gate (lowered stow or raised root), the others with a raised `idle_tilt_back` where Design allows it. `idleHandDirection` no longer exists.
7. `k_switch_lift` is the idle arm with segment 3 `(0, -1, 0)`. The utility arm is in it whenever a tube leg is active and the arm is not throwing or readying (unchanged rule). Its clearance against the guns is in the report.
8. `armLayoutStows` and `armLayoutStowsAt` use `tubeStowKey` / `tubeStowKeyAt`. `suitThrusterStowViolations` is empty on every suit, and every existing arm-layout and thruster suite passes.
9. The heavy's stows clear the hanging large gun (`k_gun_stow` side -1 is empty), with `stow_right` as Design allows.
10. Every attached tube end moves at most 20 mm per 1 ms at pitch 0, and issue 26-10-19-01 is closed with its links.
11. Gun clearance against the core body, the main orbs and the heavy's waist orbs on both paths is measured and no longer asserted. It is logged by `tube_switch_test` and listed per suit and slot on `k_tube_rows`' header and in issue 26-10-19-02.
12. `tools/arm_layout --tubes --report` reruns within budget, and its numbers are on `k_tube_rows`' header.
13. The issue files listed under Current state are closed or trimmed as stated there, with their links.
14. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass. The kernel hash is unchanged.

## Test contract

- `tubeStowKey` / `tubeStowKeyAt`:
  - nullopt exactly for the light's medium slot;
  - axes `(-1000,0,0)` / `(0,1000,0)` on every engaged case;
  - for every gun of `tubeSlotGuns`, the envelope centre is `(stow_right, backpack_rear - k_stow_gap - h.up, z)` with the slot's documented `z`, and the anchor is the centre plus `(h.forward, 0, 0)`;
  - every medium stow's upper face is at most `backpack_top - k_stow_gap`, and on the root-term branch at least `arm.segment_radius + k_stow_arm_root_gap` below `arm.root.up`;
  - `tubeStowKeyAt` with the suit's floor equals `tubeStowKey`, and a floor raised by `d` moves only small stows, by `d` in `up`.
- `tubeSwitchKeys(suit, slot, weapon)`:
  - `stow == tubeStowKey`;
  - `hand_over` is shared per suit;
  - `hand_back` is the documented mirror;
  - `swing_back` has its muzzle face (anchor `+ forward * 2 h.forward`) at `mirroredAcrossRight(swing.anchor)`, with the documented axes;
  - directions are unit.
- `tubeMuzzleAttach`: `(0, h.forward, 0)` for every weapon. `tubeAttachPoint(k_left)` lies on the box's muzzle face centre.
- `tubeSwitchPosesAt`, for every suit, slot and slot gun:
  - the driven point is continuous (at most 20 mm per 1 ms step) at pitches -60, 0 and 60;
  - it moves at uniform speed within each leg (the existing 5 % band; retarget `WithinALegTheAnchorMovesAtUniformSpeed` to the driven point);
  - at `p_out = k_hand_back_end` the box is the `hand_back` key's box;
  - as `p_out -> 1` it tends to the stow box.
  - Do not assert the free end's speed.
- `tubeCurves`:
  - a stowed gun's tubes end on its rear face (right) and muzzle face (left);
  - the end tangent of an attached left tube is `-B.forward`;
  - attached tube ends move at most 20 mm per 1 ms at pitch 0 on both paths, for every gun.
- `measureTubeClearance` / `TubePathMeasure`:
  - `held_step_mm <= 20` and the reach assertions stay asserted;
  - `body_mm`, `main_mm` and `waist_mm` are logged per case and not asserted (the developer decision). Remove the `>= 0` expectations and the "no accepted waist residual" comment.
- `armKeyframeDirections`: `k_idle` segment 3 is `(0, 0, -1)` on every suit; `k_switch_lift` segment 3 is `(0, -1, 0)`, and its segments 1-2 equal `k_idle`'s.
- `idleTiltViolations` is empty on every suit. `armHangViolations` has no `k_gun_stow` on the heavy's side -1.
- The existing matrix suites (`tube_switch_test`, `tube_hold_test`, `weapon_clearance_test`, `arm_layout_test`, `arm_ready_layout_test`, the thruster layout checks) pass on the new rows. The coder retargets every assertion that pinned the old orientation (the "pointing back, grip right" stows, the per-suit idle hand direction, the anchor on the outgoing tube leg) to the relation the new design needs, and lists those suites for the tester.
- Smoke: the existing tube scene-runner smoke (`switch:1@0`, `switch:2@500`, `switch:1@1000` on a medium) still passes, plus an idle frame asserting that the utility arm's hand end is below its root.
- Do not test:
  - the hand-set seed values, rest-end offsets, `stow_right`, `idle_tilt_back` or `arm_root` exact values;
  - the value of `k_stow_arm_root_gap`;
  - the measured clearance numbers;
  - the search's internals.

## Playtest steps

- P-ARM (replaces the stow line of the tube steps): `./play`, medium with two stowed guns, F5 debug spectate, freelook behind yourself.
  - Correct: both stowed guns lie across the pack, one above the other, barrels to the left and grips sticking out backwards, each held by a tube at either end.
  - Wrong: a barrel pointing backwards or to the right, a grip toward the pack, a gun sunk into the pack.
  - Over-corrected: guns far behind the pack with a visible gap.
- P-ARM: same setup; switch back and forth, also at 25 % via a recorded replay.
  - Correct: the incoming gun swings about its right end until it points back, rolls grip up, tilts down beside the right hip, and the right hand takes it. The outgoing gun goes to the left hand in front of the chest, then to the left tube beside the left hip; it swings back about its left end (that end stays with the tube) and lies down across the pack again.
  - Wrong: a jump of the held end, a gun deep through the body or a thruster, a long arc far out to the right.
  - Note for the tester: the free end turning quickly is expected (Out of scope); report it only if it reads as a pop at full speed.
- P-ARM: any suit, idle, side view, holding melee.
  - Correct: the utility arm's last segment hangs straight down behind the pack, clear of the stowed guns, and on the medium the arm's base sits above the upper stowed gun without touching it. During a switch the hand segment lifts to horizontal (pointing back) and drops again.
  - Wrong: the hand segment pointing up at rest, the arm swinging out to the right during a switch, the arm or its base visibly through a gun.
  - Over-corrected: the arm raised high over the shoulder during a switch.

## Sequencing

1. Done on the branch (42270b1): `tube_arms` (dep, `TubeSlotRow`, `tubeStowKey(At)`, per-weapon `tubeSwitchKeys`, `swing_back`, `tubeMuzzleAttach`) and the callers.
2. Done on the branch (42270b1): `tube_switch` (`tubeAttachPoint` left = muzzle face, `tubeCurves` left tangent).
3. Merge main in. Add `k_stow_arm_root_gap` and the medium root term to `tubeStowKey(At)`, and update its doc and `tube_arms_test`. Builds green on its own.
4. Check the medium gate (Design) on step 3's stows. If it fails, revert step 3's root term and raise the medium `arm_root.up` instead. Builds green on its own.
5. `tube_switch`: the outgoing tube leg is driven by the muzzle face centres (private `legPose` change). Rename `anchor_step_mm` to `held_step_mm` with every user. Retarget the continuity and uniform-speed tests to the driven point. Turn the body/main/waist expectations into log lines. Builds green on its own.
6. Hand-set the `swing` anchors and the tube bases and rest ends (keep 9f77e7b's where they fit). Take scene-viewer pictures of the stow and the switch on every suit (free camera, behind and side).
7. `arm_rig`: idle hand down, `k_switch_lift` horizontal, `idleHandDirection` removed (from 9f77e7b). Raise `idle_tilt_back` where needed (heavy expected 55). Set the large-gun `stow_right` if needed. Tests green after this step.
8. Run the arm-layout and thruster suites; assert ball-vs-stow where it holds.
9. Rerun `tools/arm_layout --tubes --report`. Paste the rows and the header's measured list, and add the lift-arm line.
10. Re-shoot the idle pictures holding melee, so both stows show: `--suit <s> --do switch:0@0 --camera side` and `--camera back`, `--at 300` (the 150 ms switch is over by then; slot 0 is melee). Retarget the remaining old-orientation tests, then close or trim the issues and their links.

Steps are in order. Not parallel with any plan touching `tube_arms.hpp`, `tube_switch.*`, `tube_layout.*`, `arm_rig.hpp`, `arm_layout.*`, `suit_geometry.hpp` rows or the thruster layout checks.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`tube_arms` -> `suit_geometry`, same package, no reverse include).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
