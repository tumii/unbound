# PLAN-high-base-short-arm: the utility-arm base on the yoke behind the neck, and the shortest arm that fires and readies clip-free within ±60°

Status: ready (developer approved 2026-10-06)
High pair: yes (a look-posed rewrite of the layout model, a new outer search loop whose output is pasted into the suit table, a sim value change with a kernel-hash re-pin, and edits in three animation targets and one tool)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 3: model the utility arm and weapons". This is re-plan segment 4 of 4 of the developer's order of 2026-10-06 (run log `docs/reports/2026-10-05-player-model-redesign.md` D28 (4), O9, O10, O11). It re-plans the arm part of the merged PLAN-utility-arm-layout (`git show 26420d7^2:docs/plans/PLAN-utility-arm-layout.md`) and PLAN-arm-weapon-ready (`git show 697ffa3^2:docs/plans/PLAN-arm-weapon-ready.md`).
Concept sources:
- `csvs/unbound - armors - public summary.csv` row ",general,""... along the 'spine' of the armors there is an array of small robotic arms. in addition to those, there is one major (main-) arm at the top of the array (between upper shoulders).""". The base moves up to between the upper shoulders.
- The same file, row ",main arm,""has approximately the same size as a normal arm. ... when used as weapon slot, is aimed with targeting laser""". The developer's "shortest arm" (D28 (4)) overrides the old length preference L5. The whole arm (`2 l` plus the 400 mm hand segment) stays in the range of a human arm.
- The same file, row ",arm array,""... when weapon is inactive they hold it on the armors back ...""". The hang stays behind the back.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Amendment (PLAN-thruster-relocation, developer 2026-10-10)

PLAN-thruster-relocation runs before this plan. It replaces the compact-pods mounts with plain stalks, which are never obstacles, deletes `tools/thruster_layout` and the fired-flame check, and places every orb by rule. Where this block and the text below disagree, this block wins:
- Precondition: PLAN-thruster-relocation is merged too (step 0). Step 0's query reads `deps(//src/unbound/animation:thruster_mount)` and must not contain `:arm_layout`. Unchanged.
- E4 is withdrawn. The kinds `k_arm_mount` and `k_gun_mount` are not added: neither the ArmViolationKind list, nor the Design §2 table rows, nor the A-criteria, the test contract or the Playtest wording. Orbs stay obstacles (`k_arm_orb`, `k_gun_orb` as merged), now at their rule-placed centres with radius `k_thruster_pod_radius`. Stalks are never obstacles.
- S3 and Design §3 are replaced. `armSocketFlameHits(suit, root)` is the count of `(orb i, allowed jet direction k)` pairs at rest whose exhaust column meets the socket solid of `root`. The column is PLAN-thruster-relocation's: samples `a_m = min(10 m, k_thruster_flame_length)`, points `c_i + d (k_pod_outlet_depth_share r + a_m)`, `d = thrusterJetDirection(k, side_i)`. A pair counts when some sample has `armSocketOutsideMm(ArmSocket{root, j}, ·) < k_pod_outlet_radius_share r + k_thruster_clearance_margin_mm`. Mirror the heavy's second socket. The sentence "equals the socket part of `mount_hits`" is dropped (`mount_hits` no longer exists). Its test becomes: 0 for the row's root, and positive for a root moved onto a firing shoulder orb's straight-down axis.
- E1's "chest-borne orbs and mounts" reads "chest-borne orbs". The foot orbs ride their shins (`k_foot_rear`, `k_foot_outer`, formerly the ankle roles).
- Stop condition 3's "compact-pods' other criteria" and "thruster fields or coverage" read "PLAN-thruster-relocation's A1-A9".
- The mains now sit at belt height, so the stow floor moves: on the light about +50 mm, on the medium about +235 mm; on the heavy it drops about 250 mm, because its old raised mains are gone. The small stows and the small carrier root move with it. The medium's small-under-medium stow fit is measured, not asserted (`stowFitDeferred`). Hangs and readies are checked against the stows as they are on `main`.

Runs after PLAN-body-proportions, PLAN-look-pitch and PLAN-compact-pods are merged. The coder checks all three are on `main` before step 1. Names below follow those plans' API sketches; where the merged code differs in a name, use the merged name and say so in the report.

The developer's words (run log D28 (4), O10): "we want the shortest arm, but first change two other parameters: a) the base can go further up (directly behind the neck / visible at or above shoulders) -- the hanging over the stowed weapons required reach can then be spent by tilting the first segment back; b) [the look-pitch animation, segment 2]. ===> allows also normal arm poses to hopefully work defect free and without blocking the full view when aiming down." The objective is the shortest arm that gives clip-free firing within a pitch band, accepting clips at extreme aims.

## Developer decisions (planning session 2026-10-06)

- G1 **Root on the yoke.** The utility arm's root (the centre of its base joint ball) sits on the drawn yoke (trapezius), behind the neck, at or above shoulder height. Its `forward` and `up` are searched; `right` is 0 on the light and medium and searched on the heavy (twin roots, mirrored, PLAN-utility-arm-layout D2). The root is no longer derived from the pack. The compact-pods arm socket follows the root.
- G2 **Band ±60°.** Inside the band `|pitch| <= 60°` every firing and ready violation kind is asserted. At every pitch, inside the band or not, two rules also hold:
  - the view ray is clear of the drawn arm and its gun ("without blocking the full view when aiming down");
  - no gun sample lies inside the helmet or the jaw (the medium railgun-through-crown finding, run log D21);
  - no arm segment passes through the helmet or the jaw (developer, approval round: "enforce not through helm"; the light's arm through its helmet at +70/+80, O10).
  Every other firing and ready kind outside the band is measured, not asserted: other clips (yoke, neck, chest, orbs, stows), claws off the rail, the elbow snap.
- G3 **Shortest `l`.** The search tries `l` = 150, 160, … 450 mm in order. It takes the first `l` at which the in-band firing, the hang, the idle tilt and the in-band ready (the stow and the heavy lockstep included) are all clean.
- G5 **Segment lengths stay decoupled** (developer, approval round). The first two segments have one length `l` (searched; the gun's rail gripper replaces the third). The third, the grabbing segment `k_utility_arm_hand_segment_length` (400 mm), is an independent constant that this plan neither searches nor shortens. In the artwork it is longer, which gives the flag reach. The grenade/throw position is "still totally not fixed": no throw promise constrains `l`, the root or the search, and a failing throw promise is measured, not a stop (Design §6).
- G4 **Art rules.** The resting arm (the idle three-segment arm and the hanging weapon arm, segment radius included) never rises above the helmet top. Hanging guns may, but the hang score still prefers low guns. A gun drawn at +89° that looks stowed is accepted, because it is outside the band. It is logged, not fixed.
- Inherited and unchanged:
  - PLAN-utility-arm-layout D2 (the heavy's left arm is the mirror twin, two segments, the gun replaces the third), D5 (railgun 80 cm), D6 (flames may pass through arms and hanging guns);
  - PLAN-arm-weapon-ready D9 (400 ms robot draws), R1 to R7, and the orchestrator amendments D19 (the elbow hint runs h0 → `via_hint` → fire hint over two legs) and D20 (the gun turns forward over the top, θ in (−90°, 270°], with the remainder as a roll about the barrel).

## Planner decisions (engineering)

- E1 **The model poses the body by the look.** Since PLAN-look-pitch the drawn body bends at the waist and pitches the head with every look. The layout model evaluates pitch `p` on the body posed by `applyLookPose(BodyMotion{}, p)`, not at rest:
  - the root, the hang, the idle arm, the hint frame, the stows, the chest-borne orbs and mounts and the ready via ride the posed chest;
  - the head parts ride the pitched head;
  - the held gun stays world-referenced, as the sim places it.
  The rest poses (hang, idle) are held at any look, so their checks run at every pitch of `k_arm_layout_pitches`, not just at 0.
  Reason, from the planner's estimate on the light row: a joint ball of radius 35 directly behind the neck on the yoke top, at about (forward −105, up 1550), ends up inside the helmet from a head pitch of about +30°. At the neck limit (+63°) the helmet's rear reaches down to about 1515 mm and back to about −195 mm. The search will therefore likely settle the root low on the yoke's back face, near shoulder height. That still meets G1 ("at or above shoulders").
- E2 **Root region.** A root `ρ` (body frame, every component a multiple of 5 mm) is admissible iff:
  - (constexpr, static_asserted) `ρ.right == 0` without a large carrier and `> 0` with one; `ρ.up >= shoulder_up`; `ρ.up <= Y_top + r`; `ρ.forward <= -(neck_radius + inflation / 2) - r`. Here `Y_top = yoke_bottom_up + 2 * yoke_half.up + inflation / 2` is the drawn yoke's top and `r = k_utility_arm_segment_radius`.
  - (test-asserted) `0 <= bodyPartOutsideMm(drawn k_yoke, ρ) <= r`: the base ball rests on the yoke.
  - (test-asserted) `bodyPartOutsideMm(drawn k_head or k_jaw, ρ) >= r + 20 mm` (today's head margin) and `bodyPartOutsideMm(drawn k_neck, ρ) >= r`, at rest.
  - (tool) `armSocketFlameHits(suit, ρ) == 0`: no flame of compact-pods' fired-flame check meets the socket under the root.
  On the heavy the same holds for the mirror. The arm checks at every pitch then keep the arm clear of the pitched head.
- E3 **O9 decided: the mount-region exemption.** A segment sample within `2 r` of the root does not count against `k_yoke` or `k_chest`, and only against those of the two that the root lies within `r` of. It counts against every other part, including `k_neck`, `k_head` and `k_jaw`, and against every orb, mount, stow and gun. `k_backpack` is never an arm obstacle, as before. This replaces the open-ended "parts the root lies within r of" rule (orchestrator D16) by a whitelist of the base's host parts.
- E4 **Mounts are arm obstacles.** Compact-pods' pans, connectors and the yoked orbs' fork bounds become obstacles for arm segments and guns (`k_arm_mount`, `k_gun_mount`). This restores compact-pods' demotion family (a) for mounts. Sockets are not obstacles: the own socket is the host, and the heavy's other socket is buried in the yoke.
- E5 **O11 decided.**
  - (a) The hang keeps zero margin to the stows (draft). The in-band ready promise catches a graze on the way out, and the search tries up to `k_hang_ready_tries` = 4 valid hangs per `l` before moving on.
  - (b) is answered by the art critic: the rear vias read as a back-sheath arc.
  - (c) D19's hint rule and D20's turn rule stay as merged; this plan does not change `armReadySolve`.
- E6 **No candidate body.** No body field is searched any more; the heavy's pack width served the old pack-edge root. `ArmLayout` loses its `body` field, and every check reads the row's body. The heavy's `backpack_top_half_right` (250) stays as data (developer: least effort; the pack will not read as its own part once meshed).
- E7 **Hand mounts are not touched.** PLAN-held-arm-reach owns `firing[k_hand]` and `firing[k_sidearm]`. The tool's hand stage stays verbatim. `k_arm_layout_pitches` keeps its name and values (held-arm-reach reads it).
- E8 **Growth bound from the table.** The right-shoulder growth relation (each component's magnitude at least the previous suit's) reads the previous suit's pasted row, not a recursive re-search. The rows are pasted in the order light, medium, heavy, each after a rebuild. That makes reproduction a per-suit fixed point and cuts the run time.
- E9 **Idle tilt range [0, 90].** The developer's "tilting the first segment back" supersedes the old "45 deg should be enough" bound for a root behind the neck.

## Goal

The utility arm's base moves up onto the yoke, between the upper shoulders as the concept row says. The arm becomes the shortest one that can still hang every arm gun clear, fire every arm gun clip-free from −60° to +60°, and ready and stow clip-free over the same band. At no aim may the arm or its gun block the view ray or pass a gun through the helmet. The resting arm stops standing above the head (the A-frame and antennae finding). This fixes the arm layout that PLAN-armor-refit and step 5 (PLAN-held-arm-reach, paused on its branch) build on, and it replaces the merged layout whose central promises were measured on every suit, not met (185 / 195 / 326 firing and 122 / 176 / 215 ready violations).

## Scope

- In:
  - S1. Data: `SuitGeometryInputs::arm_root` (searched) replaces `arm_root_right`. `derivedArmRoot` is deleted. The root relations of E2 are static_asserted. The idle tilt range becomes [0, 90].
  - S2. The look-posed layout model (E1) in `animation:arm_layout`: posed body, root, hang, idle, stows, orbs, mounts and via, for every predicate and pitch. Also the new kinds `k_gun_head`, `k_arm_head`, `k_view`, `k_arm_mount`, `k_gun_mount`, `k_silhouette` and `k_root`, the O9 exemption (E3), `armRootViolations`, the band (`k_arm_fire_band_deg`, `armViolationAsserted`), and consistency with the runtime under the look motion.
  - S3. `armSocketFlameHits` in `animation:thruster_layout_check`. Compact-pods' socket-burial criterion is rewritten to "inside the drawn yoke or the integrated pack".
  - S4. The search: `searchArmLayoutAt(type, l)` (the stages at one `l`), `searchArmLayout(type)` (the first `l` that passes) and `searchArmReady(type, base)`. Root moves, the hang tries, and a single `search` invocation that prints every arm field.
  - S5. The pasted rows (the sim change and hash re-pin), the utility-keyframe promises re-run, the assertions, the restored demotions, and the measured groups in Doxygen.
  - S6. Scene scripts at 720p for the art critic.
- Out (do not add):
  - Changing `armReadySolve`, `railArmSolve`, the hang or drawn construction rules, the firing-point formula (`detail::mountPoint`), the stow keys, orbs, mounts other than the socket's position, any `BodyProportions` field, or the hand mounts (E7).
  - A "reads drawn" rule at steep upward aims (G4); a new arm-gun mount rule.
  - Carrier pairs, human arms, side arms in the arm slot (step 5; L8).
  - Mesh changes: `render:arm_mesh` follows `l` and the sockets follow `arm.root` by themselves. If a mesh test pins the old root, rewrite it to the relation.
  - Shrinking the heavy's pack top width (E6).

## Current state (after segments 1 to 3)

- `unbound/modelling/suit/suit_geometry.hpp`:
  - `ArmHang`, `ArmFireHint`, `ArmReadyPath` (with `via_hint`, `large_via_hint`), `ArmGeometry {root, segment_lengths, segment_radius, idle_tilt_back, hang, fire_hint, ready}`;
  - `derivedArmRoot(p, root_right) = (root_right, L.backpack_rear, L.backpack_top)`, which is 40 mm below `shoulder_up` on every suit (pack top = `yoke_bottom_up`);
  - `SuitGeometryInputs {…, idle_tilt_back, arm_root_right, weapon_arm_segment_length, arm_hang, arm_fire_hint, arm_ready}`;
  - `derivedThrowOffset(root, derivedArmReleaseOffset(l), eye)` → `firing[k_throw]`; `derivedCarrierArms(…, arm_root, l, stow_floor_up)` (the large arm is the mirror of `arm.root`);
  - the static checks near l.1947 (`fiveDegreeStepIn(arm.idle_tilt_back, 0, 45)`).
  - Rows today: `l` 310 / 450 / 450, roots at the pack's top rear edge, the heavy at right 215 with pack top half width 250.
- Yoke and neck (body-frame heights and depths, unchanged by body-proportions; light / medium / heavy):
  - `yoke_bottom_up` 1420 / 1570 / 1720, `yoke_half.up` 50 / 50 / 52, `yoke_forward` −40 / −50 / −60, `yoke_half.forward` 60 / 75 / 95;
  - `neck_radius` 55 / 65 / 85, `shoulder_up` 1460 / 1610 / 1760, `inflation` 20 / 40 / 60.
  - Bones (`bodyPartBones`): `k_yoke`, `k_backpack`, `k_chest` on `k_chest`; `k_neck` from `k_neck` to `k_head`; `k_head`, `k_jaw` on `k_head`.
- `src/unbound/animation/arm_layout.hpp/.cpp` (`:arm_layout`): `ArmLayout {body, root, segment_length, fire_hint, hang, idle_tilt_back, right_shoulder, ready}`, `suitArmLayout`, `k_arm_layout_pitches` (37), `k_arm_ready_pitches` (13), `k_arm_hint_chord_min_deg`, `armLayoutState`, `armLayoutAim`, `armGunSet`, `ArmViolationKind` (up to `k_long`), `ArmViolation`, `armLayoutStows` / `armLayoutStowsAt` (compact-pods), `armLayoutDrawn`, `armLayoutHang`, `armLayoutReady`, `armFiringViolations`, `armHangViolations`, `armReadyViolations`, `armReadyViolationCount`, `idleTiltViolations`, `handMountViolations`. Everything is evaluated with the body at rest (identity chest), which since PLAN-look-pitch is not what the player sees.
- `src/unbound/animation/arm_ready_pose.hpp` (`:arm_ready`): `armReadySolve` (D19, D20), `armReadyVia`, `armReadyPose`; runtime `armPose`, `carrierArmPoses`, `armWeaponBoxPose`, `idleWeaponPose` and `weaponBoxPoses` take a `BodyMotion` and pose the chest with it (the renderer passes `bodyMotionTarget`, which applies `applyLookPose`).
- `src/unbound/physics/look_rig.hpp` (look-pitch): `lookPose`, `lookPointOffset`, `lookEyeOffset`; `weapon_pose.hpp` `eyePointForLook`. `src/unbound/animation/body_motion_drive.hpp` `applyLookPose(motion, view_pitch)`. `src/unbound/animation/body_pose.hpp` `posedBodyPartOutsideMm(state, layer, part_pose, p)`, `posedBodyPartPoses`.
- Compact-pods: `unbound/modelling/suit/thruster_mount.hpp` (constants `k_mount_orb_gap_mm`, `k_mount_fork_tube_mm`, the mount rows), `animation:thruster_mount` (`thrusterMounts(suit)`, `mountOutsideMm`, `ArmSocket`, `armSockets(suit)` (cup under `arm.root` and the large root), `armSocketOutsideMm`), `animation:thruster_layout_check` (`thrusterLayoutKeys`, the 9 poses of `thrusterCheckPoses()`, the fired-flame check; depends on `:arm_layout`), and its criterion "every connector start and socket bottom lies inside the integrated pack" (its A7).
- `tools/arm_layout/`: `layout_search.hpp/.cpp` (`k_right_shoulder_anchors`, `k_reference_backpack_top_half_right`, `k_firing_window_mm` 400, `firingScore`, `hangScore`, `searchArmLayout` with the heavy root candidates and pack widening, `readyScore`, `searchArmReady(type)`), `search_main.cpp` (`--suit`, `--ready`, `--verbose`), `layout_search_test.cc` (size large; the reproduction tests were deleted by PLAN-body-proportions).
- Tests: `src/unbound/animation/{arm_layout_test,arm_layout_smoke_test,arm_ready_layout_test,arm_ready_pose_test,arm_ready_smoke_test,arm_pose_test,arm_rig_test,rail_arm_test,carrier_arm_pose_test}.cc`.
- STATUS "Utility-arm layout", "Arm weapon ready", "Utility-arm mesh". ISSUES entries this plan closes or touches:
  - "Utility-arm-layout leftovers" (a) (O10), (b) (O9), (c) (art), (d) (re-measured);
  - "Arm-weapon-ready leftovers" (a), (c) (O11 a), (d) (dropped large-draw promise; now `k_gun_head` at every pitch);
  - "Body-proportions demotions" (the D29 heavy arm into the right upper arm, and family (a) for firing and ready);
  - "Compact-pods demotions" (a) (arm, gun, hang and ready against orbs, mounts and the moved small stow).

## Design

### 1. Data (modelling, `suit_geometry.hpp`)

- `SuitGeometryInputs::arm_root` (`FrameOffsetMm`, body frame, side +1) replaces `arm_root_right`. `makeSuitGeometry` writes `arm.root = in.arm_root`. `derivedArmRoot` is deleted. Its readers are `makeSuitGeometry`, the tool and tests, which read `arm.root` instead.
- New `constexpr bool armRootRelationsHold(BodyProportions const& p, suit::WeaponCapacity const& capacity, FrameOffsetMm root)` encodes the constexpr part of E2. It is static_asserted per row through the existing row check.
- Unchanged: `derivedThrowOffset(arm.root, derivedArmReleaseOffset(l), eye)`, `derivedCarrierArms` (the large arm is the mirror of `arm.root`), and the relations on `l` ([150, 450], multiple of 10), hang, hint and ready, and the heavy left-shoulder mirror.
- Changed static check: `idle_tilt_back` is a multiple of 5 in [0, 90] (E9).
- `ArmGeometry`'s Doxygen is rewritten:
  - `root` is the base joint ball's centre on the drawn yoke, behind the neck, at or above shoulder height (G1), searched.
  - The `idle_tilt_back` rule's clauses (a), (b'), (c) now hold at every pitch of the look schedule (animation's `idleTiltViolations`), and a clause (d) is added: the silhouette cap (G4).
  - The stow paragraph stays. The Sources paragraph names this plan and `searchArmLayout`.

### 2. Look-posed layout model (animation, `arm_layout.hpp/.cpp`)

Model state and pose at pitch `p` (degrees), model frame as today (`x` right, `y` forward, `z` up, yaw 90°):
- `armLayoutState(suit, p)`: unchanged.
- `armLayoutMotion(p) = applyLookPose(BodyMotion{}, p · π/180)`.
- `armLayoutTorso(suit, p) = torsoSkeletonPose(armLayoutState(suit, p), view, armLayoutMotion(p))`, with `view = (0, cos p, sin p)`. `Q_p` is its chest bone.
- `armLayoutAim(suit, p) = {view, E_p + view · k_arm_layout_target_mm}` with `E_p = eyePointForLook(armLayoutState(suit, p), π/2, p · π/180)` (the moved eye). Its `frame` is `view` exactly.
- Chest-borne body-frame points `x` (the root, its mirror, the via, stow boxes, chest-borne orbs and mounts) become `restPointOn(suit, armLayoutTorso(suit, p), bone, x)` with their own bone (`k_chest` for all but the ankle orbs and ankle pans, which are on their shins). Box axes turn with the bone. The hint and hang directions are given in `Q_p`.
- Body samples: a model-frame sample `s` is tested against part `j` of `suitBody(suit)` exactly as `posedBodyPartOutsideMm(armLayoutState(suit, p), BodyLayer::k_drawn, P_j, s)` does, with `P_j` the part's pose on `armLayoutTorso(suit, p)` (`bodyPartPosesOn`). A test ties the two.
- At `p = 0`, `lookPose(0) == LookPose{}`, so every pose equals today's rest pose and the hang at 0 is bit-identical to the old model's.

Changes per predicate (everything not listed is as today, but on the posed body):
- `armLayoutDrawn(layout, suit, w, side, p)`: root `R_p`; hint `railArmFireHint(Q_p, fire_hint, side)`; held gun as today (world: `detail::mountPoint` and `detail::weaponPoseAt` with `armLayoutAim`).
- `armLayoutHang(layout, suit, w, side, p = 0)`: the FK from `R_p` with the hang directions in `Q_p`, and `hangingWeaponBox(E, Q_p, …)`.
- `armLayoutReady(…, p, tau)`: `armReadySolve(Q_p, R_p, l, H.joint, H.gun, g0, D.held, g1, rail, V_p, hv, h1, tau)`, with `H = armLayoutHang(…, p)`, `V_p` the via on the posed chest and the hints in `Q_p`.
- Solids:
  - body `B_p` (drawn, without the human arm kinds);
  - orbs at their posed centres;
  - stows `armLayoutStows(suit)` carried by the chest;
  - mounts: for each mount `m` of `thrusterMounts(suit)`, its static solids `mountOutsideMm(m, ·)` evaluated with the sample mapped back into its bone's rest frame, and for each yoked orb a ball of radius `orb radius + k_mount_orb_gap_mm + 2.5 · k_mount_fork_tube_mm` (compact-pods' yoke bound `R_f + 1.5 w_f`) about its posed centre.
- Kinds (appended to `ArmViolationKind` in this order; `obstacle` per the table below):

| Kind | Rule | `obstacle` |
|---|---|---|
| `k_gun_head` | a gun sample strictly inside drawn `k_head` or `k_jaw` (these two no longer count for `k_gun_body`) | the part's body index |
| `k_arm_head` | an arm segment sample within `r` of drawn `k_head` or `k_jaw` (these two no longer count for `k_arm_body`; the hang and idle keep their `r + 20 mm` head margin under this kind; never exempt by E3) | the part's body index |
| `k_view` | a sample of the view ray from `E_p` along `view` at 5 mm steps over (0, 3000 mm] lies within `r` of a segment axis of the evaluated arm (0) or strictly inside a part of its gun (1) | 0 or 1 |
| `k_arm_mount` | a segment sample with `mountOutsideMm < r`, or within `r` of a yoke bound ball | the mount's index in `thrusterMounts` |
| `k_gun_mount` | a gun sample with `mountOutsideMm < 0`, or strictly inside a yoke bound ball | as above |
| `k_silhouette` | a resting-arm segment sample at pitch 0 whose `up + r` exceeds `L.head_center.up + L.head_reach` (the drawn helmet's top; `L = bodyLandmarks`) | 0 |
| `k_root` | the root breaks a test-asserted clause of E2 (at rest, pitch 0) | 0 attachment, 1 head or jaw, 2 neck |

- `k_arm_body`'s mount-region exemption is E3.
- `armFiringViolations`: every (side, gun, pitch of `k_arm_layout_pitches`) on the posed body. It adds `k_gun_head`, `k_arm_head`, `k_view` (the drawn arm and held gun), `k_arm_mount` and `k_gun_mount`. One entry per `(side, gun, pitch, kind)` with the first obstacle, as today.
- `armHangViolations`:
  - Every kind of today, plus `k_gun_head`, `k_arm_head`, `k_arm_mount`, `k_gun_mount`, `k_view` (the hanging arm and gun), and `k_silhouette` (pitch 0 only), evaluated at every pitch of `k_arm_layout_pitches`.
  - One entry per `(side, gun, kind, obstacle)`, carrying the smallest pitch (in set order) at which it occurs.
  - The head margin rule (`r + 20 mm` of `k_head`, `k_jaw`) applies on the pitched head and is reported as `k_arm_head`.
- `idleTiltViolations`:
  - Clauses (a) and (b') as today on the posed chest, clause (c) against the posed head centre, each at every pitch.
  - Clause (d) `k_silhouette` on segments 1 and 2 at pitch 0.
  - Clause (e) `k_view` of the idle three-segment arm at every pitch.
  - Every entry has kind `k_idle` except (d) `k_silhouette` and (e) `k_view`. The range is [0, 90].
- `armReadyViolations`: as today on the posed body per pitch of `k_arm_ready_pitches`, adding `k_gun_head`, `k_arm_head`, `k_view` (the moving arm and gun at the clip samples), `k_arm_mount` and `k_gun_mount`. The lockstep (`k_gun_gun_moving`) stays at −89, 0 and 89.
- New `armRootViolations(layout, suit)`: the `k_root` entries for `layout.root` (and its mirror, recorded on side −1).
- Band:
  - `k_arm_fire_band_deg = 60` (developer, G2).
  - `armViolationAsserted(v)` is `|v.pitch_deg| <= k_arm_fire_band_deg || v.kind == k_view || v.kind == k_gun_head || v.kind == k_arm_head`. It applies to firing and ready entries. Hang, idle and root entries are asserted whole.
- Drawn continuity (PLAN-utility-arm-layout A6): asserted for whole-degree pitches within the band, measured outside.

### 3. Socket check (animation, `thruster_layout_check.hpp`)

- New `armSocketFlameHits(suit, root)`: the count of `(pose, exhaust, firing pod)` triples of the table candidate's fired-flame check (`thrusterLayoutKeys`'s 9 poses and 26 exhausts, its flame sampling) whose flame meets the socket solid `armSocketOutsideMm(ArmSocket{root, j}, ·) < 0` posed by the chest. Here `j` is `armSockets`' joint radius. On a suit with a large carrier the mirrored root's socket is also tested.
- For `root == suitGeometry(suit).arm.root` it equals the socket part of `thrusterLayoutKeys(suit, suitThrusterCandidate(suit), L).mount_hits`.
- `tools/arm_layout` depends on it. There is no cycle, because `:thruster_layout_check` depends on `:arm_layout` and not the reverse.
- Compact-pods' socket-burial criterion becomes "every socket bottom lies inside the drawn `k_yoke` or the integrated pack". Rewrite that test to it.

### 4. Search (`tools/arm_layout`)

Removed: `k_reference_backpack_top_half_right`, the heavy root candidate loop, the pack widening, the `--ready` flag, the L5 length term, and the recursive earlier-suit search (E8).
Kept: `k_right_shoulder_anchors`, `k_firing_window_mm`, the hand stage verbatim (E7), and the ready descent's moves, starts and objective shape.

`searchArmLayoutAt(type, l)` runs four stages at a fixed `l`:
1. **Root and firing descent.**
   - State `x = (root.forward, root.up, [heavy: root.right], right_shoulder.right, .forward, .up, fire_hint.polar, .azimuth)`.
   - Objective (lexicographic): (the number of entries of `armFiringViolations` with `armViolationAsserted`, `firingScore`), where `firingScore = 2 · |right_shoulder − anchor|_1 + |root − armRootStart(type)|_1` (mm).
   - Moves in order: root components ±5, ±10, ±20; right-shoulder components ±5, ±10, ±20, ±40; polar then azimuth ±5, ±15; minus first.
   - A move is admissible iff the root is admissible (`armRootRelationsHold`, `armRootViolations` empty, `armSocketFlameHits == 0`) and the right-shoulder rules of today hold: `up > 0`, `forward > 0`, `|right| < radius`, within `k_firing_window_mm` of the anchor, and each component's magnitude at least the previous suit's pasted row (E8). The hint must stay in range.
   - Best move, earliest on ties, applied only if strictly better, until none improves.
   - Starts: hints (45, 90), (0, 0), (90, 90), (45, 0), each with root `armRootStart(type)` and the anchor offset (raised to the growth bound). The best final by (count, score, start order) wins.
2. **Hang.**
   - Every `(a1, a2)` in {0, 5, …, 180}² whose arm alone is clear: no `k_arm_body`, `k_arm_orb`, `k_arm_stow`, `k_arm_mount`, `k_silhouette` or arm `k_view` on either side, at any pitch.
   - Crossed with every `rear_drop` in {−200, −190, …, 1000}, ordered by `hangScore` then `(a1, a2, rear_drop)`, scanned up to the 200 000 cap.
   - Collect the first `k_hang_ready_tries` = 4 candidates with empty `armHangViolations`.
3. **Idle tilt.** The smallest multiple of 5 in [0, 90] with empty `idleTiltViolations`.
4. **Ready.** For each collected hang in order: `searchArmReady(type, layout with that hang)`. The objective's count is the number of `armViolationAsserted` entries. The first with count 0 wins.

`found` is true iff stage 1 ends at 0, stage 2 found a hang, stage 3 found a tilt and stage 4 reached 0. A failing stage ends the call (later stages are not run), and its result carries the counts so far.

`searchArmLayout(type)` returns `searchArmLayoutAt(type, l)` for the first `l` in 150, 160, … 450 whose result is `found`. With none, it returns the evaluated result with the fewest asserted violations in total, ties to the shorter `l`, with `found == false`.

`armRootStart(type)`:
- On the light and medium: the admissible root (static and test-asserted clauses of E2; not the flame check) with the largest `up`, then the largest `forward`.
- On the heavy: the same at the first `right` in 215, 210, 220, 205, 225, … that has an admissible point.
- 215 is the merged heavy row's root `right`, the engineering start.

`hangScore`: as today on the row's body.

`readyScore`: as today.

`searchArmReady(type, base)`: today's ready descent (moves, eight starts, objective `(count, readyScore)`), with `base` instead of the table's own layout and the count restricted to `armViolationAsserted` entries.

Binary: `bazel run //tools/arm_layout:search -- --suit light|medium|heavy [--l <mm>] [--verbose]`.
- Without `--l` it runs `searchArmLayout`; with it, `searchArmLayoutAt`.
- It prints C++ ready to paste: `.arm_root`, `.weapon_arm_segment_length`, `.arm_hang`, `.arm_fire_hint`, `.idle_tilt_back`, `.arm_ready` and the five `.firing` entries (hand and side arm unchanged, `k_throw` `{}`).
- Then `found`, the asserted and total counts per predicate, and the scores.
- `--verbose` prints every violation as `side weapon pitch kind obstacle asserted|measured`.
- Progress per `l` and per start goes to stderr. Runtime is unconstrained.

### 5. Simulation

- Values that change: `firing[k_throw]` (root and `l`), `firing[k_right_shoulder]`, and on the heavy `firing[k_left_shoulder]` (its mirror; the grapple's cast origin follows `k_right_shoulder`).
- `k_kernel_identity_hash` is re-pinned in one commit, "sim change: arm root on the yoke, shortest arm and arm-gun mounts (PLAN-high-base-short-arm)". Replays recorded before it break (accepted, as in earlier mount changes).
- Step 1 (the data refactor with the old roots as literals) leaves the hash unchanged.

### 6. Utility keyframes

The three-segment keyframes keep `k_utility_arm_hand_segment_length` (400 mm, independent of `l`, G5); the search never reads them.

- **Throw (G5: "grenade firing position is still totally not fixed"):** the throw keyframe and `firing[k_throw]` follow the new root and `l` by their existing formulas. Their promises are re-run: throw-swing body clearance, the release outside the capsule, and the throw spawn clear of the own capsule for pitch >= −60° before the owner grace (D11). A failing throw promise is turned into a logged measurement (HEAD value and value before, in the report, for ISSUES). It is never re-derived, never a stop, and never a reason to move `l` or the root. `k_arm_throw_tilt_deg` and `k_arm_release_lean_deg` stay.
- **Hold-in-view, flag carry and placing:** re-run. A failing promise whose constant documents its derivation (`k_arm_hold_in_view_*`) is re-derived by that rule with a throwaway probe, logged in the report. If no value in its documented range satisfies it, turn it into a logged measurement as for the throw. The hand segment stays 400 mm; lengthening it for flag reach is a follow-up, not this plan's.

### 7. Restored demotions and Doxygen

- Back to asserted, or superseded by A3 to A7:
  - "Body-proportions demotions": the D29 heavy arm into part 20 and family (a) for firing and ready;
  - "Compact-pods demotions" (a), except the small carrier pair (step 5).
  `handMountViolations` stays as held-arm-reach leaves it (E7).
- `armFiringViolations`' and `armReadyViolations`' Doxygen replace today's measured lists. They state the asserted band rule and list the measured outside-band entries of the pasted rows, grouped as `(side, kind, obstacle): guns, pitches`. Do the same for the outside-band continuity figures.

### 8. Scene shots (art critic; 720p only, developer rule; output `/tmp/unbound_sv/high-base-short-arm/<script>/`)

Loadouts as PLAN-utility-arm-layout Design §10.

| Script | What | Settings |
|---|---|---|
| `arm_layout_a_hang.sh` (existing) | Rest, every suit, arm gun and grapple | as merged |
| `arm_base_a_rest_look.sh` (new) | The resting arm with the head pitched, base behind the neck | `--arm-item weapon` and `grapple`, `--do "look:0,<p>@0"`, `<p>` in −89, 0, 60, 89, `--at 600`, cameras `side`, `back` |
| `arm_layout_b_fire.sh` (pitch list changed) | Settled firing | pitches −89, −60, −30, 0, 30, 60, 89 |
| `arm_ready_a_sweep.sh` (pitch list changed) | The ready sweep | pitches −89, −60, 0, 60, 89 |
| `arm_base_b_first_person.sh` (new) | The view while aiming the arm gun | `--camera first`, `--do "switch:5@0,look:0,<p>@600"`, `<p>` in −89, −60, 0, 60, 89, `--at 1400`; heavy also `switch:4@0` |

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp
/// \brief (changed) The utility arm ... `root` the centre of the base joint ball, resting on the
///   drawn yoke behind the neck at or above shoulder height (developer 2026-10-06,
///   PLAN-high-base-short-arm G1), searched (side +1; the heavy's large arm is its mirror twin) ...
///   `idle_tilt_back` the smallest multiple of 5 degrees in [0, 90] for which clauses (a), (b'),
///   (c) hold at every pitch of the look schedule and (d) no point of the idle arm's segments 1
///   and 2, grown by `segment_radius`, rises above the drawn helmet's top (animation's
///   `idleTiltViolations`) ...
struct ArmGeometry { /* fields unchanged */ };

/// \brief The constexpr root rules (PLAN-high-base-short-arm E2) for `root` of a suit with body
///   `p` and capacity `capacity`: every component a multiple of 5 mm; `root.right == 0` when
///   `capacity.large == 0`, `> 0` otherwise; `p.shoulder_up <= root.up <= Y_top + r`;
///   `root.forward <= -(p.neck_radius + p.inflation / 2) - r`, with `Y_top = p.yoke_bottom_up + 2
///   * p.yoke_half.up + p.inflation / 2` and `r = k_utility_arm_segment_radius`. Pure.
[[nodiscard]] constexpr bool armRootRelationsHold(BodyProportions const& p,
    suit::WeaponCapacity const& capacity, FrameOffsetMm root);

// SuitGeometryInputs: `MilliMeterI32 arm_root_right` replaced by `FrameOffsetMm arm_root`.
// derivedArmRoot: deleted.

// src/unbound/animation/arm_layout.hpp
/// \brief (changed) One candidate arm layout of `suit`: `root` (side +1; side -1 its mirror),
///   `segment_length`, `fire_hint`, `hang`, `idle_tilt_back`, `right_shoulder`, `ready`. The body
///   is always the row's (`suitBody(suit)`); no body field is a candidate.
struct ArmLayout { FrameOffsetMm root; MilliMeterI32 segment_length; ArmFireHint fire_hint;
                   ArmHang hang; DegreeI32 idle_tilt_back; FrameOffsetMm right_shoulder;
                   ArmReadyPath ready; };

/// \brief The half width (degrees) of the pitch band in which every firing and ready violation
///   is asserted (developer 2026-10-06, PLAN-high-base-short-arm G2).
inline constexpr I32 k_arm_fire_band_deg = 60;

/// \brief The body motion the model poses at view pitch `pitch_deg`: `applyLookPose(BodyMotion{},
///   pitch_deg * pi / 180)`. At 0 it is `BodyMotion{}` exactly. Pure.
/// \pre `pitch_deg` finite.
[[nodiscard]] BodyMotion armLayoutMotion(double pitch_deg);

/// \brief The model's posed skeleton at view pitch `pitch_deg`: `torsoSkeletonPose(
///   armLayoutState(suit, pitch_deg), (0, cos p, sin p), armLayoutMotion(pitch_deg))`. Its chest
///   carries the root, hang, idle arm, stows, chest-borne orbs and mounts and the via; its head
///   carries `k_head` and `k_jaw`. At pitch 0 its chest axes are the unit axes. Pure.
/// \pre `suit` valid; `pitch_deg` finite.
[[nodiscard]] SkeletonPose armLayoutTorso(suit::SuitType suit, double pitch_deg);

/// \brief (changed) The model aim at `pitch_deg`: `{view, E + view * k_arm_layout_target_mm}`,
///   `view = (0, cos p, sin p)`, `E = eyePointForLook(armLayoutState(suit, pitch_deg), pi / 2, p)`
///   (the eye moved by the look); `frame == view` exactly. Pure. \pre `suit` valid.
[[nodiscard]] WeaponAim armLayoutAim(suit::SuitType suit, double pitch_deg);

/// \brief (ArmViolationKind gains, appended in this order) `k_gun_head`, `k_arm_head`, `k_view`, `k_arm_mount`,
///   `k_gun_mount`, `k_silhouette`, `k_root`; each as PLAN-high-base-short-arm Design §2's table,
///   with its `obstacle`. `k_gun_body` no longer counts `k_head` or `k_jaw`.

/// \brief (changed) The drawn arm and held gun at `pitch_deg` on the look-posed body: root
///   `restPointOn(suit, T, k_chest, root)` (`T = armLayoutTorso(suit, pitch_deg)`, root mirrored
///   for side -1), hint `railArmFireHint(T's chest, fire_hint, side)`, held gun as before with
///   `armLayoutAim`. For the table's layout equal to `armPose` / the large arm of
///   `carrierArmPoses` and `armWeaponBoxPose` / `firingWeaponPose` of a settled draw on
///   `armLayoutState(suit, pitch_deg)` with `armLayoutAim` and motion `armLayoutMotion(pitch_deg)`,
///   within 1e-6 mm. \pre as before.
[[nodiscard]] ArmLayoutDrawn armLayoutDrawn(ArmLayout const& layout, suit::SuitType suit,
    weapon::WeaponType w, double side, double pitch_deg);

/// \brief (changed) The hanging arm and gun at `pitch_deg` (default 0, the rest): the FK from the
///   posed root along the hang directions in the posed chest, the gun `hangingWeaponBox(E, chest,
///   ...)`. Equal to the resting arm of `armPose` / `carrierArmPoses` and `armWeaponBoxPose` /
///   `idleWeaponPose` on `armLayoutState(suit, pitch_deg)` with motion `armLayoutMotion(pitch_deg)`
///   within 1e-6 mm. At 0 identical to the rest pose of before. \pre as before.
[[nodiscard]] ArmLayoutHang armLayoutHang(ArmLayout const& layout, suit::SuitType suit,
    weapon::WeaponType w, double side, double pitch_deg = 0.0);

/// \brief (changed) The ready pose on the look-posed body: `armReadySolve` with the posed chest,
///   root, hang of `armLayoutHang(..., pitch_deg)`, via and hints. Equal to `armReadyPose(
///   armLayoutState, armLayoutAim, side, w, tau, armLayoutMotion(pitch_deg))` within 1e-6 mm.
[[nodiscard]] ArmReadyPose armLayoutReady(ArmLayout const& layout, suit::SuitType suit,
    weapon::WeaponType w, double side, double pitch_deg, double tau);

/// \brief Whether violation `v` of `armFiringViolations` or `armReadyViolations` is asserted:
///   `|v.pitch_deg| <= k_arm_fire_band_deg`, or `v.kind` is `k_view`, `k_gun_head` or `k_arm_head` (asserted at
///   every pitch). Other entries are measured, not promised. Pure, constexpr.
[[nodiscard]] constexpr bool armViolationAsserted(ArmViolation const& v);

/// \brief (changed) Every firing violation over both sides' gun sets and `k_arm_layout_pitches` on
///   the look-posed body (Design §2): today's kinds plus `k_gun_head`, `k_arm_head`, `k_view` (the view ray from
///   the moved eye against the drawn arm and held gun), `k_arm_mount`, `k_gun_mount`; the
///   mount-region exemption only against `k_yoke` and `k_chest` (the ones the root lies within `r`
///   of) for samples within `2 r` of the root. One per `(side, gun, pitch, kind)` with the first
///   obstacle, sorted. No entry with `armViolationAsserted` on the table's layout (A3). Pure,
///   deterministic. \pre `suit` valid; `layout.segment_length > 0`.
[[nodiscard]] std::vector<ArmViolation> armFiringViolations(ArmLayout const& layout, suit::SuitType suit);

/// \brief (changed) Every hang violation at every pitch of `k_arm_layout_pitches` on the
///   look-posed body (the head pitched): today's kinds plus `k_gun_head`, `k_arm_head`, `k_arm_mount`,
///   `k_gun_mount`, `k_view` (the hanging arm and gun) and, at pitch 0, `k_silhouette`. One per
///   `(side, gun, kind, obstacle)` carrying the first pitch in set order at which it occurs,
///   sorted. Empty on the table's layout (A4). Pure, deterministic. \pre as above.
[[nodiscard]] std::vector<ArmViolation> armHangViolations(ArmLayout const& layout, suit::SuitType suit);

/// \brief (changed) The idle three-segment arm's violations at `layout.idle_tilt_back`: clauses
///   (a), (b'), (c) (kind `k_idle`) at every pitch on the posed chest and head, (d) `k_silhouette`
///   at pitch 0, (e) `k_view` at every pitch. Sorted. Pure. \pre as above.
[[nodiscard]] std::vector<ArmViolation> idleTiltViolations(ArmLayout const& layout, suit::SuitType suit);

/// \brief (changed) Every ready violation on the look-posed body per pitch of
///   `k_arm_ready_pitches`: today's kinds plus `k_gun_head`, `k_arm_head`, `k_view`, `k_arm_mount`,
///   `k_gun_mount`. No entry with `armViolationAsserted` on the table's layout (A6). Pure,
///   deterministic. \pre as above.
[[nodiscard]] std::vector<ArmViolation> armReadyViolations(ArmLayout const& layout, suit::SuitType suit);

/// \brief The `k_root` violations of `layout.root` at rest (side +1; on a suit with a large
///   carrier also its mirror, recorded on side -1, `weapon` `k_none`, pitch 0): obstacle 0 when
///   `bodyPartOutsideMm(drawn k_yoke, root)` is outside [0, r]; 1 when the drawn `k_head` or
///   `k_jaw` is nearer than `r + 20 mm`; 2 when the drawn `k_neck` is nearer than `r` (`r =
///   k_utility_arm_segment_radius`). Sorted. Pure. \pre `suit` valid.
[[nodiscard]] std::vector<ArmViolation> armRootViolations(ArmLayout const& layout, suit::SuitType suit);

// src/unbound/animation/thruster_layout_check.hpp
/// \brief How many fired flames meet the arm socket under `root` (and, on a suit with a large
///   carrier, under its mirror): the `(pose, exhaust, firing pod)` triples of the table
///   candidate's fired-flame check (`thrusterLayoutKeys`' 9 poses and 26 exhausts, same flame
///   samples) with a sample at which `armSocketOutsideMm(ArmSocket{root, j}, ...) < 0`, the socket
///   carried by the chest, `j` as `armSockets`. For the table's root equal to the socket part of
///   `mount_hits`. Pure, deterministic. \pre `suit` valid.
[[nodiscard]] std::size_t armSocketFlameHits(suit::SuitType suit, FrameOffsetMm root);

// tools/arm_layout/layout_search.hpp
/// \brief How many hang candidates the ready stage tries per `l` (engineering, E5).
inline constexpr std::size_t k_hang_ready_tries = 4;
/// \brief The root the descent starts from (Design §4). \pre `type` valid.
[[nodiscard]] FrameOffsetMm armRootStart(suit::SuitType type);
/// \brief (changed) `2 * |right_shoulder - anchor|_1 + |root - armRootStart(type)|_1` (mm). Pure.
[[nodiscard]] I64 firingScore(suit::SuitType type, ArmLayout const& layout);
/// \brief The result of the stages at one `l` or of the whole search.
struct ArmSearchResult { ArmLayout layout; std::array<FrameOffsetMm, 5> firing; bool found;
    std::size_t firing_asserted, firing_total, hang_violations, idle_violations,
                ready_asserted, ready_total, hand_violations; I64 score_f, score_h, score_r; };
/// \brief The four stages of Design §4 at segment length `l`. Counts are the recounts of the
///   predicates on the result; every visited state admissible; `firing[k_hand]`,
///   `firing[k_sidearm]` the row's, `firing[k_left_shoulder]` the mirror of the right on the
///   heavy, `k_throw` `{}`. Deterministic. \pre `type` valid; `l` a multiple of 10 in [150, 450];
///   the previous suit's row pasted (growth bound, E8).
[[nodiscard]] ArmSearchResult searchArmLayoutAt(suit::SuitType type, MilliMeterI32 l);
/// \brief `searchArmLayoutAt(type, l)` for the first `l` in 150, 160, ..., 450 whose result is
///   `found`; with none, the evaluated result with the fewest asserted violations (ties to the
///   shorter `l`), `found == false`. Reproducibility: for each suit the row's arm fields and
///   right-shoulder offset equal this result. Deterministic. \pre as above.
[[nodiscard]] ArmSearchResult searchArmLayout(suit::SuitType type);
/// \brief (changed signature) The ready descent of PLAN-arm-weapon-ready Design §4 on `base`,
///   counting only `armViolationAsserted` entries. Deterministic. \pre `type` valid;
///   `base.segment_length > 0`.
[[nodiscard]] ArmReadySearchResult searchArmReady(suit::SuitType type, ArmLayout const& base);
```

## Acceptance criteria

Each holds for every suit, and on the heavy for both sides.

- A1 Rows are the tool's output: `.arm_root`, `.weapon_arm_segment_length`, `.arm_hang`, `.arm_fire_hint`, `.idle_tilt_back`, `.arm_ready`, `firing[k_right_shoulder]` and on the heavy `firing[k_left_shoulder]` equal `searchArmLayout(suit)` with `found == true`, with no hand edit. `armRootRelationsHold` is static_asserted. `armRootViolations` is empty and `armSocketFlameHits(suit, arm.root) == 0`, both asserted.
- A2 Shortest: for every `l'` from 150 to `l − 10`, `searchArmLayoutAt(suit, l').found == false`. This is checked by a `manual`-tagged reproduction test that the coder runs and reports, and the orchestrator re-runs before the merge.
- A3 No `armFiringViolations` entry is `armViolationAsserted` (asserted). The measured rest is grouped in the Doxygen.
- A4 `armHangViolations` is empty at every pitch (asserted). This includes the silhouette cap and the view ray.
- A5 `idleTiltViolations` is empty, and `idle_tilt_back` is the smallest such multiple of 5 in [0, 90] (asserted).
- A6 No `armReadyViolations` entry is `armViolationAsserted` (asserted): the ready, the stow and the heavy lockstep. The measured rest is grouped in the Doxygen.
- A7 Drawn continuity holds at every whole-degree pitch in [−60, 59] (asserted); outside the band it is logged.
- A8 Consistency: for the table's layout, `armLayoutDrawn`, `armLayoutHang` and `armLayoutReady` (τ = k/10) equal the runtime calls of their Doxygen under `armLayoutMotion(p)`, within 1e-6 mm, at every pitch of their sets. The model's body distances equal `posedBodyPartOutsideMm` on the same pose.
- A9 Compact-pods: `mount_hits == 0` still holds, and its other criteria are unchanged except the socket burial, now "inside the drawn yoke or the integrated pack", which holds.
- A10 The hash changes exactly once, in the commit named in Design §5. Step 1 leaves it unchanged. No other physics test is edited except tests whose subject is a moved mount or the throw origin (rewritten to relations).
- A11 The utility-keyframe promises of Design §6 hold, or are logged measurements as Design §6 allows. Every re-derived constant and every such measurement is in the report. `k_utility_arm_hand_segment_length` is unchanged and the arm's `segment_lengths` are `{l, l, k_utility_arm_hand_segment_length}`.
- A12 The demotions of Design §7 are back to asserted or superseded and listed in the report. No new demotion appears outside the outside-band measurement this plan defines.
- A13 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The five scripts of Design §8 run at 1280×720.
- A14 Art (critic, 720p, the scripts of Design §8):
  - At rest on every suit, the base ball sits on the yoke behind the neck at or above shoulder height, and no part of the resting arm rises above the helmet.
  - Looking up to +89°, the helmet never enters the resting arm; at no aim does the drawn arm or its gun pass through the helmet.
  - From −60° to +60° the drawn arm holds its rail with nothing through head, body, pack, orbs, mounts or stows.
  - In first person at −89°, the crosshair is not covered by the arm or its gun.

## Test contract

Never pin a searched value: root, `l`, hang, hint, idle tilt, via, the firing offsets. Never pin step sizes or start order beyond determinism. Pin the band (60°, the developer's number), the 5 mm view-ray step and the 3000 mm ray length (look-pitch A4's), `k_hang_ready_tries`, the [0, 90] tilt range, and the formulas of Design §2 and §4.

- `armRootRelationsHold`:
  - true on every row;
  - false for a root 5 mm below `shoulder_up`, one above `Y_top + r`, one at the neck's back, a light root with `right != 0`, a heavy root with `right == 0`, and a component not a multiple of 5.
- `armLayoutMotion`: `BodyMotion{}` at 0; equal to `applyLookPose(BodyMotion{}, ·)` at −89, −60, 60 and 89.
- `armLayoutTorso`: unit chest axes at 0; at −89 the chest is bent forward and the head pitched relative to it as `lookPose` says (relation, not angles).
- `armLayoutAim`: frame equals view; the target lies on the ray from `eyePointForLook` (1e-9 mm).
- Consistency (A8) at every pitch of the sets, for the drawn pose, the hang (pitch 0 and two others) and the ready at τ = k/10. The model's body distance equals `posedBodyPartOutsideMm` on 200 sampled points per suit and pitch.
- Each new kind has one hand-made break that yields it, and no false positive on the row:
  - `k_gun_head`: a firing offset that drives the gun into the helmet at a band pitch;
  - `k_arm_head`: a fire hint that turns the elbow into the helmet at +80 (outside the band, still asserted), and a hang with segment 1 straight up through the helmet at pitch +60;
  - `k_view`: a fire hint or offset that puts the arm on the view ray at −89;
  - `k_arm_mount`: a hang that drives segment 2 through a strut;
  - `k_gun_mount`: a `rear_drop` that sinks the gun into a pan;
  - `k_silhouette`: a hang with both segments straight up;
  - `k_root`: a root 2r behind the yoke (obstacle 0), one in the helmet (1).
  - E3 exemption: a segment within `2 r` of the root that touches `k_chest` counts nothing, and the same point against `k_neck` counts `k_arm_body`.
- `armViolationAsserted`: the truth table over pitch (−89, −61, −60, 0, 60, 61, 89) × kind (`k_arm_body`, `k_view`, `k_gun_head`, `k_arm_head`).
- `armFiringViolations`, `armHangViolations`, `idleTiltViolations`, `armReadyViolations`, `armRootViolations`: sorted, deterministic. A3 to A6 on the rows. The hang entries carry the first pitch.
- `armSocketFlameHits`: equals the socket part of `mount_hits` for the row's root. A root moved onto a firing shoulder orb's flame axis gives a positive count.
- `firingScore`, `hangScore`, `readyScore`: formulas on hand-made layouts.
- `armRootStart`: admissible per the static and test-asserted clauses; no admissible point has a larger `up` (then `forward`) at its `right`.
- `searchArmLayoutAt`:
  - deterministic (two calls equal);
  - the documented recounts;
  - every visited state admissible;
  - on the light at the row's `l` it reproduces the row (size large).
- `searchArmLayout` and A2: the `manual` reproduction test for all three suits.
- Smoke (extends `arm_layout_smoke_test` / `arm_ready_smoke_test`): a `stepWorld` scenario, one agent per suit, with `bodyMotionTarget` motion. Each agent draws the arm gun, looks −60 → +60 over 2 s, stows, then looks to −89 and +89; the heavy also draws the large slot.
  - Every frame's `armPose`, `carrierArmPoses` and `weaponBoxPoses` are finite and the segment lengths exact.
  - On every settled in-band frame, no gun sample lies inside the posed drawn body and no arm sample within `r` of it (exemption E3).
  - At every frame, no gun sample is inside `k_head` or `k_jaw`, and the view ray clears arm and gun.
- Must not be tested: searched values; outside-band counts beyond "logged"; the via shapes; human arms, carrier pairs, side arms in the arm slot.

## Playtest steps

Settings: `./play --host`, map `testbed`, `body_motion` on, `suit_model` body and then mesh, 1280×720, the loadouts of Design §8, each suit.

1. Third person, standing, arm gun stowed. Orbit the camera, then look up to +89° and down to −89°.
   - Correct: the base sits on the trapezius behind the neck, level with or above the shoulders. The resting arm stays below the top of the helmet. Looking up, the helmet never passes into the arm.
   - Wrong: the arm standing above the head (A-frame, antennae), the helmet clipping the arm when looking up, the base floating off the back.
2. Draw the arm gun; sweep the look slowly from −60° to +60°. Heavy: also the large slot.
   - Correct: the claws stay on the rail, nothing passes through the helmet, neck, shoulders, pack, orbs, struts or stowed guns, and the elbow never flips.
3. Continue to −89° and +89°.
   - Accepted (logged): arm segments touching the yoke, neck or chest, a short slip of the claws, and the +89° gun looking stowed.
   - Wrong: a gun or an arm segment inside the helmet at any aim.
4. First person, arm gun drawn, look straight down, then straight up.
   - Correct: the crosshair is never covered by the arm or its gun.
5. Draw and stow at −60°, 0° and +60° (heavy: a direct large↔arm switch).
   - Correct: one smooth 0.4 s motion, no clip, no snap.
6. Throw a grenade at level and at −60°.
   - Correct: it leaves from the arm's hand in front of the body, not from inside it.

## Sequencing

0. **Preconditions.** PLAN-body-proportions, PLAN-look-pitch and PLAN-compact-pods are on `main`. `bazel query 'deps(//src/unbound/animation:thruster_mount)'` does not contain `:arm_layout` (otherwise stop condition 4).
1. **Data refactor (green, no sim change).** `arm_root` replaces `arm_root_right` with today's derived roots written as literals. `derivedArmRoot` is deleted. Add `armRootRelationsHold` with its static check left out until step 5 (today's roots break it by design); its tests use hand-made bodies. Widen the idle range to [0, 90]. `ArmLayout` loses `body`. Adapt the readers and tests. The hash is unchanged.
2. **Look-posed model (green).**
   - `armLayoutMotion`, `armLayoutTorso`, the new `armLayoutAim`, the posed predicates, the new kinds, E3, `armRootViolations`, `k_arm_fire_band_deg` and `armViolationAsserted`. Add `:thruster_mount` and `:body_motion_drive` to `:arm_layout`'s deps.
   - Consistency tests (A8).
   - The old rows now fail A4 and A5 under the new kinds and the look poses. Turn those assertions into logged measurements until step 6; this is the only demotion allowed here.
3. **Socket check (green).** `armSocketFlameHits` and its tests; compact-pods' socket-burial test rewritten (Design §3).
4. **Search (green).** Rewrite `layout_search` and `search` (Design §4); BUILD deps (`//src/unbound/animation:thruster_layout_check`; drop `:thruster_firing` if unused). Library tests except the row reproduction.
5. **Rows (sim change).**
   - Run `search --suit light --verbose` and paste. Rebuild, then run medium and paste; rebuild, then run heavy and paste.
   - Re-run Design §6 and re-derive if needed.
   - Static_assert `armRootRelationsHold` per row.
   - Re-pin the hash in its own commit (Design §5).
   - Save the three outputs (rows, counts, `--verbose` measured lists) in the report.
6. **Assertions (green).** A3 to A7 and A9 as assertions; the light reproduction test (size large); the `manual` all-suit reproduction and shortest test (A2), run once and reported; the Doxygen measured groups; the restored demotions (Design §7).
7. **Pictures.** The five scripts into `/tmp/unbound_sv/high-base-short-arm/` for the art critic.

Steps 1 to 4 do not change the sim and each builds on its own. Step 5 depends on all of them. The plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/{arm_*,rail_arm,thruster_layout_check*,thruster_mount*,body_motion*}`, `src/unbound/physics/weapon_pose.hpp` or `tools/arm_layout/`. PLAN-held-arm-reach resumes after it and must rebase its tool stage onto the new `layout_search`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator, who forwards to the developer):
1. `searchArmLayout(suit).found == false` for some suit. Do not paste. Report, per `l` evaluated, the stage that failed and its asserted count. For the best `l`, report the `--verbose` asserted list grouped by (side, kind, obstacle, pitch range), with pictures from `arm_layout_b_fire.sh` and `arm_base_a_rest_look.sh` on a hand-pasted WIP row.
2. No admissible root exists on some suit (`armRootStart` finds none, or every admissible root has `armSocketFlameHits > 0`). Report the per-clause failures over the grid.
3. A test outside this plan's families (Design §6 and §7, and the step 2 measurements) fails: sim other than the named values and hash, net, replay, look-pitch's A2 to A7, compact-pods' other criteria, body-motion promises, thruster fields or coverage.
4. `:thruster_mount` depends on `:arm_layout` (the dependency edge of step 2 would form a cycle).

## Out of scope / follow-ups

- A "reads drawn" mount rule for steep upward aims (G4).
- The throw position and its promises (G5, developer: not fixed yet); a longer grabbing segment for flag reach (the artwork's proportions).
- PLAN-held-arm-reach (paused branch `worktree-agent-aafe7bf045ed5da98`): it resumes on this result.
- PLAN-armor-refit: plates around the new base.
- The light's mortar/upper-arm contact at −89 and the hanging railgun above the helmet (taste) are re-judged by the art critic on the new rows.

## Open questions

None. Answered 2026-10-06 in the approval round: arm segments never through the helmet at any pitch (`k_arm_head`, G2); idle tilt widened to [0, 90] (E9); the heavy pack width left as is (E6, least effort); segment lengths decoupled and the throw not binding (G5).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: band 60, the root on the yoke at or above shoulder height, the silhouette cap;
  - inherited: 35 mm radius, the 20 mm head margin, the 400 mm hand segment, `l` range [150, 450] and its 10 mm grid, the hang grid and cap, the ready descent, the 400 mm firing window, the anchors, the 5 mm / 3000 mm view ray (look-pitch A4), compact-pods' yoke bound;
  - engineering: the 5 mm root grid, the root moves, the heavy start 215 (merged row), the 4 hang tries, the [0, 90] tilt range (E9).
- [x] No new dependency edge violates MAP.md: `animation:arm_layout` → `:thruster_mount`, `:body_motion_drive` (animation-internal; no cycle if step 0 holds); `tools/arm_layout` → `animation:thruster_layout_check` (tools sit above every module).
- [x] Simulation invariants hold: `stepWorld` changes only in the named mount values and the throw origin; one hash commit; step 1 is hash-neutral.
- [x] Acceptance criteria and test contract cover every "In" scope line (S1: A1, A10; S2: A3-A8; S3: A9; S4: A1, A2; S5: A10-A12; S6: A13, A14).
- [x] Open questions empty.
