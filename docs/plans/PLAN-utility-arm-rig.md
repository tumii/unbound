# PLAN-utility-arm-rig: keyframed utility arm, hanging arm weapons, 5-segment carrier pairs with a hand-over

Status: ready
High pair: yes (a keyframe rig replaces the FABRIK arm, a sim-visible throw point, a wire bump, every carrier pose; the last two plans on this code hit geometric contracts in review)
Backlog source: docs/backlog/fix-arms.md, every item except the impaler and melee notes (those are PLAN-folding-weapons)
Concept sources: csvs/unbound - armors - public summary.csv rows ",main arm,\"has approximately the same size as a normal arm. hand actuator interchangable (arm-slot) but by default a multifunctional 'hand' that can toss grendes/grab the flag. when used as weapon slot, is aimed with targeting laser\"", ",arm array,\"in pairs of two, orthogonal to spine. from bottom to top growing in size. the upper pairs work as weapon slots. when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it and pull the trigger.\""; csvs/unbound - loadout.csv row ",general,\"the default arm is very multifunctional since it can not only toss grenades/deploy deployables but also carry the flag or return it. ...\""; csvs/unbound - weapons - public summary.csv row ",deployables,\"alternative to grenades, one takes all greande slots\""; artwork docs/art/core/core_medium_suit_draft.png (arm thickness)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Make the back of every suit physically plausible, readable, and the same across suits:
- **Utility arm.** One short-short-long arm (250/250/500 mm) on every suit, posed from named keyframes instead of a FABRIK solve. It pulls back, throws over the right shoulder and follows through like a human arm, and the grenade leaves from the tip the player sees.
- **Weapons on arms.** The arm-slot railgun and the heavy's large weapon hang from a two-segment arm.
- **Carrier pairs.** Five short segments hold the carried guns centrally behind the pack. They hand each gun to the human hand at the flank and catch it there on the way back.
- **Flags and deployables.** Flags are reached for, pulled in and carried out of sight. Deployables are held into view instead of thrown.

This closes the "knot on the heavy's back" and "A across the back" findings (ISSUES "Weapon-carrier-arms leftovers" (a), (b), (g), "Suit-body-model leftovers" (e)).

## Scope

- In:
  1. **Utility-arm geometry.** Segments 250, 250, 500 mm and radius 35 mm on every suit. The root is unchanged (backpack top centre; right of centre on a suit with a large carrier). Joint 1 (between the two short segments) is the hinge.
  2. **Keyframe rig.** Every utility-arm pose is forward kinematics from per-segment unit directions in the heading frame, interpolated per segment. The FABRIK chain, its phase pacing, z-band clamps, keyframe scaling and the idle-railgun drop are deleted.
  3. **Throw.**
     - Windup: idle → fling-ready over the charge.
     - Release: the tip is on the sim's throw point on the launch tick.
     - The draft's fling-end pose defines the throw point. At level aim segments 1–2 lean 20° right and segment 3 points straight ahead. The sim throw offset is re-derived from it, so the spawn point moves.
     - Swing (`k_throw`): release → follow-through (segment 3 turned 30° down).
     - Return: follow-through → idle.
  4. **Idle.** Segment 1 up, segment 2 straight back, segment 3 hangs down and back. The hang angle per suit is the smallest 5° step from vertical that clears every rest box by 20 mm (developer 2026-09-28).
  5. **Two-segment weapon arm** (the arm-slot railgun, the grapple launcher, and the heavy's large carrier, which becomes the utility arm's first two segments mirrored on the pack's top left; developer 2026-09-28):
     - Idle: up, then back; the weapon hangs from the effector at the suit's hang angle, gripped at the rear end of its bottom face.
     - Firing: the weapon sits where the sim puts it (`firingWeaponPose`, unchanged mounts: railgun and grapple right shoulder, large left shoulder). The arm grips the point of the weapon's bottom centre line nearest its firing keyframe; the grip slides along the weapon.
     - Switch: the grip slides between the two and the arm stays on it.
  6. **Flag.**
     - Reach (presentation): an arm that can handle flags extends toward the nearest grabbable/returnable flag within grab radius + 1 m, as far as it reaches.
     - Grab: a new `FlagState::grabbed_at` / `grabbed_from` (wire bump) lets every client animate a 300 ms pull-in from the reach pose to the carry pose.
     - Carry: segments 1–2 straight up, segment 3 straight back. The flag is upright, gripped 100 mm below its cloth, pole hanging down. It is out of the first-person view.
     - Throw: like a grenade.
  7. **Deployables.** Every item the sim *places* (`armPlaces`: protector, ground mine, marker turret) is held into view during the charge (up, tilted forward, straight forward), hanging from the hand as a box of the deployable's size. It is placed on release as today; no throw swing.
  8. **Carrier pairs.**
     - Every pair member has 5 segments. Lengths are the smallest multiple of 10 mm ≥ 120 mm that lets the pair hold its guns at rest and hand them over (rule in Design; per suit, small pair < medium pair).
     - Rests are central behind the pack: the light's one gun on the mirror plane; the two guns of medium and heavy with their top faces 10 mm from it (20 mm apart).
     - Hand-over: a pair-carried gun switching in goes rest → hand-over pose H beside the right flank (first half of the switch, carried by the pair) → held (second half, carried by the right hand, which catches it at H). Switching away runs the reverse; the pair catches at H.
  9. Both renderers (3D, 2D slice) and the scene viewer (new `--flag-ahead`, new and updated scenes).
- Out (non-goals and follow-ups):
  - Impaler folding and reload, melee folding: PLAN-folding-weapons.
  - The drop-and-catch *animation* around the torso (run log O3): the box still moves on straight blends between rest, H and held.
  - Boxes of two pair-carried guns overlapping at H in a direct swap between them.
  - Firing-position changes of any mount. The heavy keeps its old sides (developer 2026-09-28): utility arm right of centre, large arm top left.
  - The sim grab rule (unchanged: 1.5 m horizontal, ±3 m vertical).
  - Hover mines (the sim throws them, so they keep the throw).
  - Flag-pole clipping (draft: "accepted for now").
  - First-person carrier arms.

## Current state

- `src/unbound/pose/arm_pose.hpp` (target `:pose`), 820 lines: `armMotion` (keep), `ArmPose {root, joint_1, joint_2, hand, segment_radius}`, `utilityArmSpec`, `armPhaseSpec`, `k_arm_windup_pace_margin`, `k_arm_keyframe_reference_segment`, `armKeyframeScale`, `ArmKeyframes`/`armKeyframes`, `idleArmWeaponTopZ`, and in `detail::` `armBodyPoint`, `rescaleChainExact`, `armRoot`, `idlePostureFor`, `IdleWeaponBoxAxes`, `idleArmGripInset`, `idleWeaponBoxOrientation`, `idleArmWeaponDrop`, `reanchorJoint`, `clampJointIntoZBand`, `clampPostureIntoZBand`; then `armPose(state, aim, now)` and `armWeaponBoxPose(state, aim, now)`.
- `src/unbound/pose/arm_chain.hpp` (`:arm_chain`): 3-segment constrained FABRIK (`ArmChainSpec`, `ArmPosture`, `postureViolation`, `solvePosture`, `advancePosture`, `posturePath`), used only by `arm_pose.hpp`, and `solveTwoBone` (used by carrier and human arms; keep).
- `src/unbound/pose/weapon_parts.hpp`: `k_arm_grip_inset_mm`, `k_arm_idle_grip_fraction`, `k_arm_pose_z_margin_mm`, `k_arm_body_clip_tolerance_mm` (0), arm joint radius scales.
- `src/unbound/pose/flag_pose.hpp`: `heldFlagPose(holder, aim_dir, now)` (lean weights, charge pull-back, framing bands), `projectedPatchFraction` (keep).
- `src/unbound/pose/carrier_arm_pose.hpp/.cpp` (`:carrier_arm`): `CarrierArmPose {carrier, side, joint[4], segment_count, segment_radius}`, `carrierArmPoses`. Pairs are 3 segments and hand over while firing; the large arm is 2×450 mm with radius 105.
- `src/unbound/pose/weapon_motion.hpp` (`:weapon`): `idleWeaponPose` (small/medium upright rests at `maxRestHalfWidth + 20` off the mirror plane; large lying back over the left shoulder), `blendWeaponPose`, `weaponBoxPoses`.
- `src/unbound/pose/human_arm_pose.hpp` (`:human_arm`): `humanArmPoses`. During a switch, hand targets lerp ready → the held box's grip by `t`.
- `unbound/modelling/suit/suit_geometry.hpp`:
  - `ArmGeometry {root, segment_length, segment_radius}`, `CarrierArmGeometry`, `CarrierArms`, `CarrierRests {small, medium, large}`.
  - `k_carrier_pair_segment_count = 3`, `k_carrier_large_segment_count = 2`, `k_large_rest_elevation`, `k_carrier_rest_gap`.
  - `maxRestHalfWidth`, `derivedCarrierArms`, `derivedCarrierRests`, `derivedArmRoot`, `derivedThrowOffset(p, eye, radius)`, `derivedArmSegmentLength`, `makeSuitGeometry`, `k_suit_geometry_inputs`, the static_asserted invariants.
  - Today: utility segments 190/240/270 mm; pairs light 340, medium 390/410, heavy 450/460/450.
- Sim: `throwOrigin(state, aim_dir)` = `firingPoint(k_throw)`, rigid in the aim frame about the eye (`physics/weapon_pose.hpp`). `physics/flag.hpp`: `FlagState`, `flagTouches`. `physics/flag_step.hpp`: `resolveFlagTouches` (GRAB / RETURN / CAPTURE rules quoted in Design). `world_step.cpp` ~276 picks the placed `DeployableKind` inline.
- Wire: `sync/serialization.cpp` `putFlag`/`getFlag` (~920); `k_snapshot_format_version` (`serialization.hpp`, 49 on main today).
- Render: `render/entity_effects.hpp/.cpp` `addArm`, `addArmWeaponBox`, `addCarrierArms`; `render/renderer3d_impl.cpp` ~1208–1266 (agents and ego, every view mode); `render/renderer.cpp` ~1235–1310 (2D arm and arm box), ~1042 (2D held flag); `renderer3d_impl.cpp` ~461, ~1127 (3D held flag).
- Scene viewer: `tools/scene_viewer/scene_script.{hpp,cpp}` (`--arm-item`, `--weapons`, `--flags`, `--do throw_hold:<ms>@<ms>`, `switch:<slot>@<ms>`, `look:<yaw>,<pitch>@<ms>`), `scenes/arm_*.sh`, `carriers_*.sh`, `flag_*.sh`.
- STATUS "Carrier arms, back and forearm rests, a human-sized utility arm" (line ~164). ISSUES "Weapon-carrier-arms leftovers", "Suit-body-model leftovers" (d), (e), "Held-weapon-poses leftovers".
- Order: PLAN-ego-view-polish and PLAN-arm-aim-aids are ready and touch the same renderer lines, `ArmItem` switches and the wire version. **This plan starts after PLAN-arm-aim-aids and PLAN-folding-weapons have merged.** The first gives `ArmItem::k_marker_turret` and `DeployableKind::k_marker_turret`. The second (developer 2026-09-28: folding first) gives `weaponFoldedHalfExtents` (impaler limbs folded along the spine, melee 200 mm), `weaponGripHalfExtents`, `weaponOpenFraction` and the `fold` argument of `weaponPartPoses`. Every rest box this plan reasons about is `idleWeaponPose`'s, which already uses the folded envelope.

## Design

### Frames and notation

- `h = detail::headingBasis(aim.frame)`: `h.right`, `h.horizontal` (forward), world up `(0,0,1)`.
- A *heading-frame direction* `(r, f, u)` means `h.right*r + h.horizontal*f + up*u`. Every keyframe is a triple of unit heading-frame directions `d1, d2, d3`, one per segment.
- `FK(root, lengths, d)`: `joint[0] = root`, `joint[i+1] = joint[i] + d_i * length_i`.
- `slerpUnit(a, b, t)` is the spherical interpolation of unit vectors. When `a` and `b` are antiparallel (`dot < -1 + 1e-9`) it rotates about `h.right`.
- `blendPose(A, B, t)` slerps each segment direction from A's to B's by `t` and rebuilds by FK from the same root. Segment lengths are therefore exact at every `t`.

### Modelling (`unbound/modelling/suit/suit_geometry.hpp`)

- `ArmGeometry {root, segment_lengths (std::array<MilliMeterI32,3>), segment_radius, idle_hang_back (DegreeI32)}`.
  - `k_utility_arm_segment_lengths = {250, 250, 500} mm` (draft).
  - `k_utility_arm_segment_radius = 35 mm`. Source: the artwork's ~100 mm-thick arm, capped by the light's head clearance. The light's root is 170 mm behind the head centre and the head radius is 130, which leaves 40; minus a 5 mm margin gives 35.
  - `idle_hang_back` is per suit, literal in `SuitGeometryInputs`, by the rule in Numbers.
  - `derivedArmSegmentLength` is deleted.
- `k_arm_release_offset = {.right = 171, .forward = 500, .up = 470} mm`: the fling-end tip relative to the root at level aim. 171 = round(500 sin 20°), 470 = round(500 cos 20°), forward = segment 3's 500 straight ahead.
- `derivedThrowOffset(root, eye_height)` = `(root.right + 171, root.forward + 500, root.up + 470 - eye_height)` in the aim frame. It replaces the `(radius + 100, backpack_forward, backpack_top + 200 - eye)` rule.
  - Resulting throw offsets: light (171, 330, 340), medium (171, 240, 290), heavy (291, 140, 250).
  - Sim-visible: grenades, placements' basis and flag throws start there. The trajectory preview follows by construction.
- Carriers:
  - `k_carrier_pair_segment_count = 5`.
  - Pair segment lengths come from `carrier_segment_lengths[0..1]` by the rule in Numbers.
  - The large arm is `segment_count 2`, `segment_length 250`, `segment_radius = k_utility_arm_segment_radius`, root unchanged (`(-backpack_half.right/2, backpack_forward, backpack_top)`, the utility root mirrored on the heavy). `carrier_segment_lengths[2]` is ignored and must be 0 (static_assert).
  - Pair radii unchanged (`arm_radius/3`, `arm_radius*2/5`).
  - New static_assert per present pair: `segment_length > backpack_half.forward + 2*segment_radius`, so the pair's first segment ends behind the pack.
- `CarrierRests {small, medium}` (`large` deleted with `k_large_rest_elevation`): both are `(0, backpack_forward - backpack_half.forward - k_carrier_rest_gap, backpack_bottom)`, i.e. on the mirror plane, 20 mm behind the pack, at the pack's bottom. `maxRestHalfWidth` is deleted. `k_carrier_rest_top_gap = 10 mm` (draft "almost touch").
- `SuitGeometry::handover` = `derivedHandover(p)` = `(shoulder_half_width + 2*hand_radius, backpack_forward, abdomen_center_up)` with `hand_radius = arm_radius*6/5` (the body's hand sphere). That is the inner face of the hand-over box: beside the right flank, level with the pack's depth centre, at waist height.

### Pose: new target `//src/unbound/pose:arm_rig` (`arm_rig.hpp`, header-only)

Deps: `:arm_chain`, `:body_frame`, `physics:types` (`weapon_pose.hpp` for `WeaponBoxPose`), `//unbound/modelling`, `//unbound/common`. `:pose`, `:weapon`, `:carrier_arm` depend on it; it depends on none of them. It holds the keyframes, FK and blending, and the two-segment weapon arm shared by the utility arm (side +1) and the large arm (side −1).

Keyframes (`ArmKeyframe`), heading-frame directions for the utility arm; `s` is the side sign, and the large arm is the side −1 mirror (negate `r`):

| Keyframe | d1 | d2 | d3 | Source |
|---|---|---|---|---|
| `k_idle` | (0,0,1) | (0,−1,0) | (0, −sin θ, −cos θ), θ = `idle_hang_back` | draft; hang angle developer 2026-09-28 |
| `k_fling_ready` | unit(1,−1,1) | (0,−1,0) | unit(1,−1,1) | draft "45° back and 45° right" (projected angles in side and front view) |
| `k_release_level` | (sin20°, 0, cos20°) | = d1 | (0,1,0) | draft fling end; developer 2026-09-28 20° tilt, exactly 90° |
| `k_follow_through_level` | = release d1 | = d1 | (0, cos30°, −sin30°) | developer 2026-09-28 "animation goes until" the 30°-down pose |
| `k_flag_carry` | (0,0,1) | (0,0,1) | (0,−1,0) | draft |
| `k_hold_in_view` | (0,0,1) | (0, sin55°, cos55°) | (0,1,0) | draft "tilted up – tilted forward – straight forward"; 55° engineering (Numbers) |
| `k_weapon_idle` | (0,0,1) | (0,−1,0) | weapon axis (0, −sin θ, −cos θ) | draft |
| `k_weapon_fire` | unit(s·tan20°, −1, 1) | unit(s·tan20°, 1, 1) | (unused) | draft "upward, tilted to the right, 45° back; second 45° forward"; side tilt 20° = the throw tilt |

Two-segment weapon arm (segments 250, 250 of the utility arm; root `R` = utility root for side +1, large root for side −1):
- **Weapon grip line** of a box `B` with half extents `(x, y, z)`: `armGripPoint(B, g) = B.center + B.forward*clamp(g, -z, z) - B.up*y` (the bottom face's centre line; `g = -z` is its rear end).
- **Idle:** `J = FK(R, {250,250}, k_weapon_idle d1,d2)`, effector `E = J[2]`. The hanging box has `forward = heading(0, −sin θ, −cos θ)`, `up = heading(0, −cos θ, sin θ)` (top face away from the pack), `right = cross(forward, up)`, `center = E + forward*z + up*y`. So `armGripPoint(box, -z) == E` bit-exactly (algebraic).
- **Firing and blend:** with box `B` and grip parameter `g`, the target is `G = armGripPoint(B, g)` and the arm is `solveTwoBone(R, G, 250, 250, hint = k_weapon_fire d1)`, where `joint[1]` is the two-bone joint and `joint[2]` the effector.
  - The preferred firing grip is `g* = clamp(dot(K - B.center, B.forward), -z, z)`, where `K = FK(R, …, k_weapon_fire).effector`: the grip-line point nearest the keyframe effector.
  - During a switch with progress `t` into the slot: `B = blendWeaponPose(idle box, held box, t)`, `g = -z + (g*_held + z)*t`. The reverse applies while switching away.

### Utility arm (`arm_pose.hpp`, rewritten)

`armPose(state, aim, now, flags)` builds its pose by item and phase (`armMotion`, unchanged):
- **`k_weapon` / `k_grapple`:** the two-segment weapon arm, `segment_count 2`.
  - The railgun box is `armWeaponBoxPose`: the idle hanging box, the blend, or `firingWeaponPose(state, aim, k_arm)` when held.
  - The grapple launcher is always at its firing box (today's `grappleMuzzlePoint` placement, unchanged) with `g = g*`.
- **Every other item, `segment_count 3`:**
  - `k_idle` phase:
    - `k_flag` without pull-in: `k_flag_carry`. `k_flag` during a pull-in (below): the pull-in blend.
    - `armCanHandleFlag(item)` with a reach weight `w > 0` (below): `blendPose(idle, reach, w)`.
    - Otherwise `k_idle`.
  - `k_windup`: `blendPose(start, target, p)`. `start` is `k_flag_carry` for `k_flag`, else `k_idle`. `target` is `k_hold_in_view` when `armPlaces(item, state.arm.weapon)`, else `k_fling_ready`.
  - `k_throw` (placing item): `k_hold_in_view`.
  - `k_throw` (throwing item): `blendPose(release, follow, p)`.
    - `release`: `solveTwoBone(R, throwOrigin(state, aim.frame), 500, 500, hint = release d1)`, with joint 2 = the two-bone joint and joint 1 = the midpoint of root and joint 2 (segments 1 and 2 in line).
    - `follow`: release's d1, d2; d3 turned 30° further down at the same horizontal direction (elevation − 30°; horizontal direction `h.horizontal` if release d3 is vertical).
    - At level aim `release` equals `FK(k_release_level)` (1e-6 mm), because `throwOrigin` is the derived offset.
  - `k_return`: from `k_hold_in_view` (placing) or `follow` (throwing) back to `k_idle`, `blendPose(…, p)`.
- **Flag reach.** Only in the `k_idle` phase, for `armCanHandleFlag(state.arm.item)`:
  - Candidates: every `f` in `flags` with `flagHandleable(f, state.team_id)`, `|Δz| <= k_flag_grab_half_height_mm`, and horizontal distance `d` from the capsule centre to `f.position` `< k_flag_grab_radius_mm + k_flag_reach_lead_mm`.
  - Pick the smallest `d`; ties go to the lower index.
  - `w = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm - d) / k_flag_reach_lead_mm, 0, 1)`.
  - `reach` = `solveTwoBone(R, flagGripPoint(flagPoseAt(f.position)), 500, 500, hint = world up)`, joints as for release.
- **Pull-in.** While the holder carries flag `f` (`flagIndexHeldBy`) with `f.grabbed_at` set and `0 <= now - grabbed_at < k_flag_pull_in_ns`: `blendPose(reach toward flagGripPoint(flagPoseAt(f.grabbed_from)), k_flag_carry, (now - grabbed_at)/k_flag_pull_in_ns)`.
- **Held placeable.** `heldPlaceablePose(state, aim, now)`, engaged iff `armPlaces(item, arm.weapon)` and the phase is `k_windup`:
  - A box of `deployableHalfExtents(armPlacedKind(item))`, `forward = h.horizontal`, `right = h.right`, `up` world up.
  - `center = effector - up*half_extents.z`: the top face's centre on the hand ("grabbed at top, hanging there").

### Flag (`flag_pose.hpp`)

- `flagGripPoint(pose) = pole_top + unit(pole_bottom - pole_top) * (k_flag_patch_mm + k_flag_grip_below_patch_mm)`.
- `heldFlagPose(holder, flag, aim_dir, now)`:
  - `grip = armPose(holder, aim, now, {&flag,1})` effector.
  - `pole_top = grip + up*(k_flag_patch_mm + k_flag_grip_below_patch_mm)`, `pole_bottom = pole_top - up*k_flag_pole_height_mm`.
  - `tbar_axis = h.right`, `patch_center = pole_top - up*k_flag_patch_mm/2`, `patch_normal = cross(up, tbar_axis)`.
- Deleted: `k_flag_charge_pullback_mm`, the three lean weights and the framing-band contract.

### Sim (`physics:types` / `:sim`, `unbound/game`)

- `FlagState` gains `std::optional<TickPoint> grabbed_at` and `Vec3Point<ExactLength> grabbed_from`.
  - `resolveFlagTouches` GRAB sets `grabbed_at = next->tick` and `grabbed_from` = the flag's `position` before the grab. RETURN and CAPTURE leave both untouched. `initialFlags` leaves `nullopt` and origin.
  - Presentation only; no sim rule reads them.
- `flagHandleable(flag, agent_team)` (`physics/flag.hpp`) = `(phase ∈ {k_home, k_dropped} && flag.team_id != agent_team) || (phase == k_dropped && flag.team_id == agent_team)`, i.e. exactly the GRAB-or-RETURN target rule. `resolveFlagTouches` uses it to pick GRAB/RETURN candidates (behaviour-preserving).
- `armPlacedKind(item)` (`unbound/game/arm.hpp`): protector → `k_protector_turret`, marker turret → `k_marker_turret`, else `k_mine`. `world_step.cpp`'s placement branch uses it.
- Wire: `putFlag`/`getFlag` append `grabbed_at` (u8 presence, then i64 ns) and `grabbed_from` (3 × i64 mm) after `launches`. `k_snapshot_format_version` + 1 relative to main at merge, with a doc line in `serialization.hpp`.

### Carrier pairs (`carrier_arm_pose.hpp/.cpp`) and the hand-over

New target `//src/unbound/pose:handover` (`handover_pose.hpp`; deps `:body_frame`, `physics:types`, modelling, `//unbound/game:loadout`). `:weapon`, `:human_arm`, `:carrier_arm` depend on it.

- `handoverWeaponPose(state, aim, slot)`: `forward` world up, `up = h.right`, `right = h.horizontal`, `center = P(handover) + h.right*y + up*z`, with `(x, y, z) = weaponFoldedHalfExtents` of the slot's weapon (the gun is still folded at H). The inner (bottom) face is on the anchor, the bottom on waist height, the top faces outward.
- **Open fraction** (`weaponOpenFraction`, PLAN-folding-weapons) for a pair-carried slot follows the two stages:
  - current slot: 0 for `t < ½`, then `(2t - 1) * reloadOpen`;
  - previous slot: `1 - 2t` for `t < ½`, then 0.
  - Other classes are unchanged.
- **Box path** (`weaponBoxPoses`, for a slot whose `carrierClass` is `k_small`/`k_medium`, with `t = slotSwitchProgress`):
  - Current slot: `t < ½` → `blendWeaponPose(idle, H, 2t)`; `t >= ½` → `blendWeaponPose(H, held, 2t-1)`.
  - Previous slot: `t < ½` → `blendWeaponPose(held_as_if_current, H, 2t)`; `t >= ½` → `blendWeaponPose(H, idle, 2t-1)`.
  - Other classes keep today's single blend.
- **Human arms** (`humanArmPoses`, current slot pair-carried, `t < 1`):
  - Right target: `ready + (rightGripPoint(H_h) - ready)*2t` for `t < ½`; `rightGripPoint(B_h)` of `B = blendWeaponPose(H, held, 2t-1)` for `t >= ½`.
  - Left target: `ready` for `t < ½`; `ready + (steady - ready)*(2t-1)` for `t >= ½`.
  - `X_h` is `X` lowered by one hand radius along `-X.up`, as today.
- **Rests** (`idleWeaponPose`, small/medium): orientation unchanged. `center = P(rest) + h.right*(σ*(y + k_carrier_rest_top_gap)) - h.horizontal*x + up*z`, with `σ = +1` for small and `−1` for medium; `σ = 0` when the suit has no medium carrier (the light's one gun is centred).
- **Large rest** (`idleWeaponPose`, `k_large`): the idle hanging box of the two-segment arm on side −1.
- **Pair member** (side `c`, segment `L`, radius `r`, root `R`):
  - `joint[1] = R + c*h.right*r - h.horizontal*sqrt(L² - r²)` (the waypoint: straight back along the pack side, ending behind the pack).
  - Fold hint / folded pose: with `q = backpack_half.up*2/3` and `v = -q` for small, `+q` for medium, `joint[k+1] = joint[k] + h.horizontal*σ_k*sqrt(L² - (v/4)²) + up*v/4`, `σ = (+1, −1, +1, −1)` for `k = 1..4`.
  - **Targets** (box `B` = the slot's `weaponBoxPoses` entry):
    - At rest, the left member takes the rear-face centre `B.center - B.forward*z` and the right member the muzzle-end centre `B.center + B.forward*z`.
    - During the pair's half of a switch (current `t < ½`, previous `t >= ½`), the same attach points on the moving box.
    - Otherwise (drawn, the human half of the switch, empty carrier) the member has no target.
  - **Pose with target `T`:** if `|T - joint[1]| <= 4L`, `joint[1..5] = solveChain(joint[1], T, {L,L,L,L}, hint = the fold's joint[1..5])`; else the member folds.
- **Large arm:** the two-segment weapon arm (side −1) on the large slot's `weaponBoxPoses` box with `g` as in the weapon-arm section. It never hands over. Without a large weapon (never on a legal heavy loadout) it takes the `k_weapon_idle` joints.
- `CarrierArmPose::joint` grows to `std::array<Vec3<Length>, 6>`.

### `arm_chain.hpp`

- Add `slerpUnit` and `solveChain`: unconstrained N-segment FABRIK, N ≤ 5, at most `k_chain_max_iterations = 64` passes, stopping within `k_arm_chain_target_tolerance_mm` (0.5 mm, kept).
- Delete `ArmChainSpec`, `ArmPosture`, `ArmPostureViolation`, `postureViolation`, `solvePosture`, `advancePosture`, `posturePath`, `k_arm_chain_length_tolerance`, `k_arm_chain_max_iterations`, `k_arm_chain_step_s` and their tests.
- Keep `solveTwoBone`.

### Render

- `addArm(entity_renderer, state, aim, now, flags, body_color, effect_color)` draws `segment_count` cylinders and joint spheres per `ArmPose::joint` (hand-sphere rule unchanged; `k_flag` and the placeables count as "something hangs off it").
- `addHeldPlaceable(entity_renderer, state, aim, now)` draws `heldPlaceablePose` as one box in `deployableColor(1.0)`.
- `addCarrierArms` iterates `segment_count` (5 or 2).
- 3D call sites (agents and ego) pass `s.flags`.
- 2D: the arm projection uses `joint[0..segment_count]`, draws the held placeable like the arm box, and uses the new `heldFlagPose` signature. The 3D held-flag sites use the new signature too.

### Numbers

| Number | Value | Source |
|---|---|---|
| utility segments | 250, 250, 500 mm | draft |
| utility / large-arm radius | 35 mm | artwork thickness capped by the light's head clearance (170 − 130 − 5) |
| fling-ready | 45° back, 45° right | draft |
| throw tilt | 20° | developer 2026-09-28 |
| follow-through | segment 3 30° below release | developer 2026-09-28 |
| release offset | (171, 500, 470) mm | derived from the two rows above |
| weapon fire keyframe | 45° back / 45° forward, 20° side tilt | draft; tilt = throw tilt |
| hold-in-view | d2 55° from up toward forward | engineering. Puts the hand inside the first-person view at level aim on every suit (estimates 26°, 26°, 27° above the eye line against the 29.4° vertical half-FOV of 90°×16:9) and keeps segment 2 ≥ 20 mm off the head (estimates light 31, medium 21 mm). |
| idle hang angle θ | per suit, smallest multiple of 5° in [0°, 90°] that passes criterion 6 | developer 2026-09-28. Planner estimates with today's unfolded impaler envelope: light 45°, medium 70°, heavy 70°. PLAN-folding-weapons' folded envelope (impaler M ~164 mm deep instead of 468) should bring medium and heavy near the light's value. |
| `k_flag_reach_lead_mm` | 1000 mm | draft "1 meter before" |
| `k_flag_pull_in_ns` | 300 ms | engineering: shorter than the 500 ms spin-up, so a pull-in always ends before a throw can start |
| `k_flag_grip_below_patch_mm` | 100 mm | draft "shortly below the cloths" |
| pair segments | 5 | draft |
| pair lengths | smallest multiple of 10 mm, ≥ 120, s.t. for every weapon of the pair's reach set (small pair: side arm and small; medium pair: small and medium): both members' rest targets and the right member's H target (`t = ½`) are within 9/10 of `4L` of the member's `joint[1]`; medium pair > small pair (raised if needed) | developer 2026-09-28 "must be able to hand over and catch, may scale per suit size"; 120 is the draft's light figure. Planner estimates with unfolded impalers: light 140; medium 160, 170; heavy 190, 200. With folded impalers the chaingun S/M decide instead (lower: light near 120). |
| `k_carrier_rest_top_gap` | 10 mm | draft "almost touch" |
| hand-over anchor | (shoulder_half_width + 2·hand_radius, backpack_forward, abdomen_center_up) | engineering: human reach at H ≤ ~90 % on the heavy (estimate 623 of 690 mm) |

Every tuned literal carries its source in its Doxygen; the coder records computed values (θ, pair lengths) with "computed by the rule, date".

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp
/// \brief The utility arm: `root` in the body frame; segments `segment_lengths` (joint 1 between
///   the two short ones is a hinge) drawn with `segment_radius`; `idle_hang_back` the idle
///   segment 3's (and a hanging weapon's) angle from straight down toward the back.
struct ArmGeometry {
    FrameOffsetMm root;
    std::array<MilliMeterI32, 3> segment_lengths;
    MilliMeterI32 segment_radius;
    DegreeI32 idle_hang_back;
};
/// \brief {250, 250, 500} mm on every suit (backlog fix-arms "short-short-long").
inline constexpr std::array<MilliMeterI32, 3> k_utility_arm_segment_lengths{250 * mm, 250 * mm, 500 * mm};
/// \brief 35 mm on every suit, and for the heavy's large arm (source in the Numbers table).
inline constexpr MilliMeterI32 k_utility_arm_segment_radius = 35 * mm;
/// \brief The fling-end tip relative to the arm root at level aim, body frame:
///   (round(500 sin 20°), 500, round(500 cos 20°)) = (171, 500, 470) mm.
inline constexpr FrameOffsetMm k_arm_release_offset{.right = 171 * mm, .forward = 500 * mm, .up = 470 * mm};
/// \brief The throw release point in the aim frame: `(root.right + 171, root.forward + 500,
///   root.up + 470 - eye_height)`. Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(FrameOffsetMm root, MilliMeterI32 eye_height);
/// \brief The hand-over anchor of `p`: `(shoulder_half_width + 2 * (arm_radius * 6 / 5),
///   bodyLandmarks(p).backpack_forward, bodyLandmarks(p).abdomen_center_up)` -- the inner face
///   of a gun handed from its carrier pair to the right hand, beside the right flank. Pure integer
///   arithmetic (`/` truncates).
[[nodiscard]] constexpr FrameOffsetMm derivedHandover(BodyProportions const& p);
/// \brief Rests on the mirror plane: `small == medium == (0, backpack_forward -
///   backpack_half.forward - k_carrier_rest_gap, backpack_bottom)`.
[[nodiscard]] constexpr CarrierRests derivedCarrierRests(BodyProportions const& p);
/// \brief The gap between each small/medium rest box's top face and the mirror plane when a suit
///   carries both (20 mm between the two tops).
inline constexpr MilliMeterI32 k_carrier_rest_top_gap = 10 * mm;
/// \brief Segments of each member of a carrier pair.
inline constexpr U8 k_carrier_pair_segment_count = 5;
// SuitGeometry gains `FrameOffsetMm handover` (= derivedHandover(body_proportions)).
// The large arm: segment_count 2, segment_length 250, segment_radius k_utility_arm_segment_radius.
// Static_asserted per row (in addition to the kept ones): arm.segment_lengths ==
// k_utility_arm_segment_lengths, arm.segment_radius == k_utility_arm_segment_radius,
// 0 <= idle_hang_back <= 90 and a multiple of 5, firing[k_throw] == derivedThrowOffset(arm.root,
// eye_height), handover == derivedHandover(p), every present pair's segment_length is a
// multiple of 10, >= 120 and > backpack_half.forward + 2 * segment_radius, small < medium when
// both are present, rests == derivedCarrierRests(p).
```

```cpp
// src/unbound/pose/arm_chain.hpp
/// \brief Spherical interpolation from unit `a` (t = 0) to unit `b` (t = 1), `t` clamped to
///   [0, 1]; the result is unit. Antiparallel ends (`dot(a, b) < -1 + 1e-9`) rotate about
///   `antiparallel_axis` (unit, orthogonal to `a`). `a == b` returns `a`. Pure.
/// \pre `a`, `b`, `antiparallel_axis` unit.
[[nodiscard]] Vec3<double> slerpUnit(Vec3<double> const& a, Vec3<double> const& b, double t,
                                     Vec3<double> const& antiparallel_axis);

inline constexpr std::size_t k_chain_max_segments = 5;
inline constexpr int k_chain_max_iterations = 64;

/// \brief A chain of `segment_count` segments: `joint[0]` the base .. `joint[segment_count]` the
///   effector; later entries zero.
struct ChainPosture {
    std::array<Vec3<Length>, k_chain_max_segments + 1> joint{};
    std::uint8_t segment_count = 0;
};

/// \brief Unconstrained FABRIK: the chain from `base` with `lengths` reaching for `target`,
///   seeded by `hint`.
/// \pre `1 <= lengths.size() <= k_chain_max_segments`; every length > 0; `hint.size() ==
///   lengths.size() + 1`; `hint[0] == base`.
/// \detail `joint[0] == base` exactly and `|joint[i+1] - joint[i]| == lengths[i]` (relative 1e-9)
///   always. `|target - base| > sum(lengths)`: the chain is straight toward `target`. Otherwise at
///   most `k_chain_max_iterations` forward/backward passes, stopping once the effector is within
///   `k_arm_chain_target_tolerance_mm` of `target`; for `|target - base| <= 0.9 * sum(lengths)`
///   the effector is within that tolerance. A `target` within 1e-6 mm of `base` keeps `hint`'s
///   directions (re-lengthened). Deterministic, pure.
[[nodiscard]] ChainPosture solveChain(Vec3<Length> const& base, Vec3<Length> const& target,
                                      std::span<Length const> lengths,
                                      std::span<Vec3<Length> const> hint);
```

```cpp
// src/unbound/pose/arm_rig.hpp  (new target :arm_rig)
/// \brief The named utility-arm keyframes (Design table).
enum class ArmKeyframe : std::uint8_t {
    k_idle, k_fling_ready, k_release_level, k_follow_through_level,
    k_flag_carry, k_hold_in_view, k_weapon_idle, k_weapon_fire,
};
/// \brief Three unit segment directions in the heading frame, components (right, forward, up).
struct ArmDirections { std::array<Vec3<double>, 3> segment; };
/// \brief `keyframe`'s directions for `suit` (the Design table; `k_idle`/`k_weapon_idle` read
///   `suitGeometry(suit).arm.idle_hang_back`), for the arm on side `side` (+1 the utility arm, -1
///   the heavy's large arm: every direction's right component negated). `k_weapon_idle` and
///   `k_weapon_fire` fill `segment[2]` with the hanging weapon's axis and with d2 respectively.
/// \pre `suit` valid; `side` is +1 or -1.
[[nodiscard]] ArmDirections armKeyframeDirections(ArmKeyframe keyframe, suit::SuitType suit, double side);
/// \brief Forward kinematics: `joint[0] = root`, `joint[i+1] = joint[i] + world(d_i) * lengths[i]`
///   for `i < count`, `world(r, f, u) = h.right*r + h.horizontal*f + up*u`, `h =
///   detail::headingBasis(aim_frame)`.
/// \pre `count` is 2 or 3; `aim_frame` unit; directions unit.
[[nodiscard]] std::array<Vec3<Length>, 4> armForward(Vec3<Length> const& root, Vec3<double> const& aim_frame,
                                                     ArmDirections const& directions,
                                                     std::span<Length const> lengths, std::uint8_t count);
/// \brief `from` and `to` (same root, same `lengths`) blended: segment `i`'s direction is
///   `slerpUnit(dir_from_i, dir_to_i, t, h.right)` and the joints are rebuilt from the root. At t
///   = 0 / 1 the result equals `from` / `to` within 1e-9 mm per joint; segment lengths exact
///   (relative 1e-9) at every `t`.
/// \pre `from[0] == to[0]`; `count` 2 or 3; consecutive joints of each input exactly `lengths`
///   apart (relative 1e-9); `t` in [0, 1].
[[nodiscard]] std::array<Vec3<Length>, 4> blendArmJoints(std::array<Vec3<Length>, 4> const& from,
                                                         std::array<Vec3<Length>, 4> const& to,
                                                         std::span<Length const> lengths,
                                                         std::uint8_t count, double t,
                                                         Vec3<double> const& aim_frame);
/// \brief The root of the two-segment weapon arm on `side`: the utility root (`+1`) or the
///   large carrier's root (`-1`), `detail::bodyPoint` at `detail::headingBasis(aim_frame)`.
/// \pre `side` +1, or -1 on a suit with a large carrier.
[[nodiscard]] Vec3<Length> weaponArmRoot(PlayerState const& state, Vec3<double> const& aim_frame, double side);
/// \brief `B.center + B.forward * clamp(g, -z, z) - B.up * y` ((x, y, z) = `B.half_extents`): the
///   point of `B`'s bottom-face centre line at parameter `g`; `g = -z` is its rear end.
/// \pre `B`'s axes unit and orthogonal.
[[nodiscard]] Vec3<Length> armGripPoint(WeaponBoxPose const& box, Length g);
/// \brief The grip parameter on `box` nearest `point`: `clamp(dot(point - box.center,
///   box.forward), -z, z)`.
[[nodiscard]] Length nearestGripParameter(WeaponBoxPose const& box, Vec3<Length> const& point);
/// \brief The weapon hanging idle from the two-segment arm on `side`, half extents `half_extents`:
///   effector `E = armForward(root, k_weapon_idle, {250, 250}, 2)[2]`, `forward =
///   world(0, -sin θ, -cos θ)`, `up = world(0, -cos θ, sin θ)`, `right = cross(forward, up)`,
///   `center = E + forward*z + up*y`. Hence `armGripPoint(result, -z) == E` bit-exactly.
/// \pre as `weaponArmRoot`; `half_extents` all > 0.
[[nodiscard]] WeaponBoxPose hangingWeaponPose(PlayerState const& state, Vec3<double> const& aim_frame,
                                             double side, Vec3<Length> const& half_extents);
/// \brief The two-segment arm on `side` gripping `box` at `g`: `solveTwoBone(root,
///   armGripPoint(box, g), 250, 250, world(k_weapon_fire d1))`; `joint[1]` its joint, `joint[2]`
///   its effector (on the grip within 1e-6 mm whenever `|grip - root| <= 500 mm`, else straight
///   toward it), `segment_count` 2.
/// \pre as `weaponArmRoot`; `box` axes unit.
[[nodiscard]] ChainPosture weaponArmPose(PlayerState const& state, Vec3<double> const& aim_frame,
                                         double side, WeaponBoxPose const& box, Length g);
/// \brief The firing grip parameter on `held`: `nearestGripParameter(held, K)`, `K` the effector
///   of `armForward(root, k_weapon_fire, {250, 250}, 2)`.
[[nodiscard]] Length firingGripParameter(PlayerState const& state, Vec3<double> const& aim_frame,
                                         double side, WeaponBoxPose const& held);
```

```cpp
// src/unbound/pose/arm_pose.hpp  (rewritten)
/// \brief The utility arm's drawn chain: `joint[0]` the root .. `joint[segment_count]` the
///   effector (the hand, or the weapon grip); later entries zero.
struct ArmPose {
    std::array<Vec3<Length>, 4> joint{};
    std::uint8_t segment_count = 3;
    Length segment_radius{};
};
/// \brief How far past the grab radius (horizontal) the arm starts reaching for a flag.
inline constexpr MilliMeterF64 k_flag_reach_lead_mm = 1000.0 * mm;
/// \brief How long the arm takes to pull a just-grabbed flag into the carry pose.
inline constexpr NanosecondI64 k_flag_pull_in_ns = 300'000'000 * ns;

/// \brief The utility arm of `state` for `aim` at `now`; `flags` is the world's flags (reach and
///   pull-in; may be empty).
/// \pre `aim.frame` unit; `state.suit_type` valid.
/// \detail Root `R = detail::bodyPoint(state, h, suitGeometry(suit).arm.root)`; `segment_radius`
///   from the suit row. Lengths `(250, 250, 500)` mm; every segment exactly its length (relative
///   1e-9) in every case.
///   `state.arm.item == k_weapon`: `segment_count 2`, `weaponArmPose(state, aim.frame, +1, B, g)`
///   with `B = armWeaponBoxPose(state, aim, now)` and `g` = `-z` while the arm slot is neither
///   current nor the just-left previous slot, `firingGripParameter` of the held box when current
///   with `slotSwitchProgress == 1`, and in a switch `-z + (g* + z) * t` (`t` the progress into the
///   arm slot; the reverse out of it). `k_grapple`: `segment_count 2` on the launcher box of
///   `armWeaponBoxPose` at its `firingGripParameter`, every phase.
///   Every other item, `segment_count 3`, by `armMotion(state)` phase `p`:
///   - `k_idle`: `k_flag` -> the pull-in blend while `0 <= now - grabbed_at < k_flag_pull_in_ns`
///     for the flag this agent holds (`flagIndexHeldBy`, its `grabbed_at` set), else
///     `FK(k_flag_carry)`; `armCanHandleFlag(item)` with reach weight `w > 0` ->
///     `blendArmJoints(FK(k_idle), reach, w)`; otherwise `FK(k_idle)` exactly.
///   - `k_windup`: `blendArmJoints(start, target, p)`; `start` = `FK(k_flag_carry)` for `k_flag`,
///     `FK(k_idle)` otherwise; `target` = `FK(k_hold_in_view)` if `armPlaces(item,
///     state.arm.weapon)`, else `FK(k_fling_ready)`.
///   - `k_throw`: placing -> `FK(k_hold_in_view)`; throwing -> `blendArmJoints(release, follow,
///     p)`. `release`: `solveTwoBone(R, throwOrigin(state, aim.frame), 500, 500,
///     world(k_release_level d1))`, joint 2 its joint, joint 1 the midpoint of `R` and joint 2,
///     the hand its effector (on `throwOrigin` within 1e-6 mm: `|throwOrigin - R|` is within
///     [0, 1000] mm for every suit and aim). `follow`: release's first two segments, the third
///     with the same horizontal direction as release's (`h.horizontal` if release's is vertical)
///     and 30 degrees lower elevation.
///   - `k_return`: `blendArmJoints(from, FK(k_idle), p)`, `from` = `FK(k_hold_in_view)` when
///     placing, `follow` otherwise.
///   Reach weight: over `flags` with `flagHandleable(f, state.team_id)`, `|f.position.z -
///   capsule centre z| <= k_flag_grab_half_height_mm` and horizontal distance `d` to the capsule
///   centre below `k_flag_grab_radius_mm + k_flag_reach_lead_mm`, the smallest `d` (lower index
///   on ties); `w = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm - d) /
///   k_flag_reach_lead_mm, 0, 1)`; `w = 0` without a candidate. `reach` = `solveTwoBone(R,
///   flagGripPoint(flagPoseAt(f.position)), 500, 500, world up)`, joints as for release. The
///   pull-in blends from the same reach toward `f.grabbed_from` to `FK(k_flag_carry)` by `(now -
///   grabbed_at) / k_flag_pull_in_ns`. Pure, deterministic.
[[nodiscard]] ArmPose armPose(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                              std::span<FlagState const> flags);

/// \brief The arm-held weapon box. `k_weapon`: `firingWeaponPose(state, aim, k_arm)` when the arm
///   slot is current and `slotSwitchProgress == 1`; `hangingWeaponPose(state, aim.frame, +1,
///   railgun half extents)` when neither current nor the just-left previous slot; in a switch
///   `blendWeaponPose(hanging, held, t)` (reverse out of the slot). `k_grapple`: today's launcher
///   box (muzzle end exactly on `grappleMuzzlePoint`).
/// \pre `aim.frame` unit; `state.arm.item` is `k_weapon` (arm slot occupied) or `k_grapple`.
[[nodiscard]] WeaponBoxPose armWeaponBoxPose(PlayerState const& state, WeaponAim const& aim, TickPoint now);

/// \brief The deployable hanging from the hand while it is charged for placing: engaged iff
///   `armPlaces(state.arm.item, state.arm.weapon)` and `armMotion(state).phase == k_windup`;
///   half extents `deployableHalfExtents(armPlacedKind(state.arm.item))` (mm), `forward =
///   h.horizontal`, `right = h.right`, `up` world up, `center = armPose(...).joint[3] - up *
///   half_extents.z` (the top face's centre on the hand).
/// \pre `aim.frame` unit.
[[nodiscard]] std::optional<WeaponBoxPose> heldPlaceablePose(PlayerState const& state, WeaponAim const& aim,
                                                             TickPoint now);
```

```cpp
// src/unbound/pose/flag_pose.hpp
/// \brief How far below the cloth's bottom edge the carrying hand grips the pole.
inline constexpr MilliMeterF64 k_flag_grip_below_patch_mm = 100.0 * mm;
/// \brief The grip point on `pose`'s pole: `pole_top + unit(pole_bottom - pole_top) *
///   (k_flag_patch_mm + k_flag_grip_below_patch_mm)` (mm).
[[nodiscard]] Vec3<double> flagGripPoint(FlagPose const& pose);
/// \brief The flag `holder` carries. `grip` = `armPose(holder, {aim_dir, eyePoint(holder) +
///   aim_dir * k_view_aim_distance_mm}, now, {&flag, 1})`'s effector; the pole is vertical:
///   `pole_top = grip + up * (k_flag_patch_mm + k_flag_grip_below_patch_mm)`, `pole_bottom =
///   pole_top - up * k_flag_pole_height_mm`; `tbar_axis = h.right`; `patch_center = pole_top - up
///   * k_flag_patch_mm / 2`; `patch_normal = cross(up, tbar_axis)`. So `flagGripPoint(result) ==
///   grip` (1e-9 mm).
/// \pre `aim_dir` unit; `flag.phase == k_carried && flag.holder == holder.agent_id` for the
///   carried pose (any other pair still gives a finite pose of the holder's current arm).
[[nodiscard]] FlagPose heldFlagPose(PlayerState const& holder, FlagState const& flag,
                                    Vec3<double> const& aim_dir, TickPoint now);
```

```cpp
// src/unbound/physics/flag.hpp
// FlagState gains (after `launches`):
    /// The tick of this flag's last grab (`resolveFlagTouches` GRAB); `nullopt` until the first.
    /// Presentation only (the arm's pull-in). Rides the wire.
    std::optional<TickPoint> grabbed_at;
    /// Where the flag stood or lay (`position`) the tick it was last grabbed; meaningful only
    /// while `grabbed_at` is set. Rides the wire.
    Vec3Point<ExactLength> grabbed_from;
/// \brief Whether an agent on `agent_team` may grab or return `flag` by touch: `k_home` or
///   `k_dropped` of another team (team 0 is another team to every flag), or `k_dropped` of its
///   own team. False for `k_carried` and `k_flying`. Pure.
[[nodiscard]] constexpr bool flagHandleable(FlagState const& flag, std::uint8_t agent_team);
// resolveFlagTouches \detail gains: GRAB also sets `grabbed_at = next->tick` and `grabbed_from`
// to the flag's `position` before the grab; RETURN and CAPTURE leave both unchanged.

// unbound/game/arm.hpp
/// \brief The deployable a placing arm puts down: `k_protector_turret` -> protector turret,
///   `k_marker_turret` -> marker turret, every other item -> `k_mine`.
/// \pre `armPlaces(item, arm_weapon)` for the loadout's arm weapon (meaningless otherwise).
[[nodiscard]] constexpr DeployableKind armPlacedKind(ArmItem item);
```

```cpp
// src/unbound/pose/handover_pose.hpp  (new target :handover)
/// \brief The gun of `slot` at the hand-over pose beside the right flank: `forward` world up,
///   `up = h.right`, `right = h.horizontal`, `center = P(suitGeometry(suit).handover) + h.right *
///   y + up * z` ((x, y, z) its `weaponFoldedHalfExtents`, `half_extents` the same), so its bottom
///   (inner) face lies on the anchor's plane and its rear face at the anchor's height.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4` and occupied.
[[nodiscard]] WeaponBoxPose handoverWeaponPose(PlayerState const& state, WeaponAim const& aim, InventorySlot slot);
```

Changed contracts (Doxygen rewritten in place, no new functions):
- **`weaponBoxPoses`:** the two-stage path for pair-carried slots (Design, Box path).
- **`idleWeaponPose`:**
  - Central rests with `k_carrier_rest_top_gap`: small `σ = +1`, medium `σ = −1`, `σ = 0` without a medium carrier.
  - `k_large` = `hangingWeaponPose(state, aim.frame, -1, half_extents)`.
  - The forearm rests are unchanged.
- **`humanArmPoses`:** the two-stage switch targets for pair-carried current slots (Design, Human arms).
- **`carrierArmPoses`:** 5-segment members (waypoint, fold, `solveChain`); targets only in the pair's half of a switch or at rest; the large arm is `weaponArmPose(…, -1, …)` on the large slot's box with `g` as for the railgun; `CarrierArmPose::joint` has 6 entries.
- **Render:** `addArm` gains `flags`; new `addHeldPlaceable`; `addCarrierArms` loops over `segment_count`.

## Acceptance criteria

1. `suitGeometry(t).arm` has segment lengths 250/250/500 and radius 35 for every suit. `firing[k_throw] == derivedThrowOffset(arm.root, eye_height)` for every suit. `k_arm_release_offset` equals (round(500 sin 20°), 500, round(500 cos 20°)).
2. Every `armPose` segment has exactly its length (relative 1e-9): 3 segments for grenade, protector, marker, flag and ground-mine arms; 2 for `k_weapon` and `k_grapple`. Checked for every suit, every phase (progress 0, ½, 1), yaws 0/90/180/270°, pitches −45/0/+45°.
3. **Keyframes.**
   - Idle (`k_grenade`, `k_idle`, no flags) equals `armForward(k_idle)` within 1e-9 mm.
   - Windup at progress 1 equals `k_fling_ready` (throwing items) or `k_hold_in_view` (placing items).
   - `k_flag` without a pull-in equals `k_flag_carry`.
4. **Throw.**
   - At `k_throw` progress 0 the hand is on `throwOrigin(state, aim.frame)` within 1e-6 mm, for every suit, yaws 0/90/180/270°, pitches −45/0/+45°.
   - At pitch 0 that pose equals `armForward(k_release_level)` within 1e-6 mm.
   - At progress 1, segment 3's elevation is 30° below the release's (1e-9 rad) with the same horizontal direction.
5. For grenade, protector and flag arms (flags empty), every point of every segment axis stays outside every `suitBody` part except the backpack, each grown by `segment_radius`. This holds for every suit, every phase at progress 0, ¼, ½, ¾, 1, yaws 0/90/180/270°, pitch 0.
6. **Hang angle.** For every suit:
   - The idle segment 3 (axis grown by radius + 20 mm) does not enter any rest box.
   - The hanging railgun (`hangingWeaponPose(+1)`, and on the heavy every large weapon `hangingWeaponPose(−1)`), grown by 10 mm, does not intersect any rest box grown by 10 mm.
   - Rest boxes range over every weapon that `carrierClass` can put on that rest (small rest: side arm and small weapons; medium rest: side arm, small and medium weapons).
   - Hanging boxes have no point strictly inside any `suitBody` part.
   - Level aim, yaw 0.
7. **Weapon arm.** Checked for every suit with the railgun in the arm slot, and on the heavy for every large weapon in its large slot, at pitches −45..+45° in 15° steps, yaw 0:
   - Held (switch complete): the two-segment effector is on `armGripPoint(held, firingGripParameter(...))` within 1e-6 mm.
   - Idle: `armGripPoint(hanging, -z)` equals the effector bit-exactly.
8. **Flag reach.** With one grabbable flag at horizontal distance `d` and `armCanHandleFlag(item)`:
   - `d >= 2500 mm`: the pose equals the plain idle bit-exactly.
   - `d <= 1500 mm`: the pose equals the reach pose (1e-9 mm).
   - Flags failing `flagHandleable`, a vertical offset over 3 m, `armCanHandleFlag == false`, and a non-idle phase all give the plain phase pose.
9. **Pull-in.**
   - At `now == grabbed_at` the carrier's arm equals the reach pose toward `grabbed_from`'s grip.
   - At `now >= grabbed_at + 300 ms` it equals `k_flag_carry`.
   - `heldFlagPose`'s grip equals the arm effector and its pole is vertical with length `k_flag_pole_height_mm`.
10. The carried idle flag covers 0 of a 90°-horizontal 16:9 first-person frame (`projectedPatchFraction`) at pitches −45, −30, …, +45° for every suit.
11. `heldPlaceablePose` is engaged exactly when the arm places and winds up. Its top face's centre is the hand. At windup progress 1 and level aim the hand projects inside the 90°×16:9 first-person frame for every suit (protector and marker on the suits that may carry them, ground mine on every suit).
12. **Sim.**
    - `flagHandleable` matches the GRAB/RETURN rule.
    - A grab sets `grabbed_at = next->tick` and `grabbed_from` to the flag's pre-grab `position`; return and capture leave them unchanged.
    - The flag codec round-trips both fields; `k_snapshot_format_version` is one above main's.
    - `armPlacedKind` covers the three placing items, and `world_step` places exactly the kind it returns.
13. **Pair modelling.** Pair segment counts are 5, lengths satisfy the Numbers rule (multiple of 10, ≥ 120, reach at rest and at H, small < medium), and the large arm is 250/250 with radius 35. The reach part is checked in pose tests over every suit and reach-set weapon at pitch 0.
14. **Rests.**
    - Light: the small rest box's centre lies on the mirror plane.
    - Medium and heavy: each rest box's top face lies exactly `k_carrier_rest_top_gap` from the mirror plane, on its own side (small right, medium left).
    - Both: the rear face is on the plane 20 mm behind the pack.
15. **Hand-over.** For every suit and every pair-carried weapon (reach set):
    - At switch progress ½ into the slot the box equals `handoverWeaponPose`.
    - The right wrist is on `rightGripPoint(H_h)` within 1e-6 mm.
    - The carrying pair's right member effector is on H's muzzle-end centre within 0.5 mm.
    - At progress 1 the pair is folded.
    - Switching away, the pair is folded for progress < ½ and holds the box for progress ≥ ½.
    - `weaponOpenFraction` of the switching-in slot is 0 up to progress ½ and 1 at progress 1.
16. **Pair clearance.** For every suit, reach-set weapon and pitch −45..+45° (15° steps):
    - At rest, folded, at H (progress ½) and fired, no point of a pair member's segment axes lies strictly inside the `k_chest`, `k_abdomen` or `k_backpack` part of `bodyPartPoses`.
    - At rest and folded every pair joint has body-frame `|right| <= backpack_half.right + 2*segment_radius`.
    - At rest, for each suit's `defaultLoadout`, no pair segment axis point lies strictly inside the other carrier's rest box.
17. Both renderers draw the new arm (2 or 3 segments), carriers (5 or 2) and the held placeable; the ego draws them in every view mode as today; the 2D slice draws the arm and the held placeable.
18. **Deleted** (no references remain):
    - `derivedArmSegmentLength`, `maxRestHalfWidth`, `CarrierRests::large`, `k_large_rest_elevation`.
    - The constrained FABRIK API (`ArmChainSpec` .. `posturePath` and their constants).
    - `utilityArmSpec`, `armPhaseSpec`, `armKeyframes`/`ArmKeyframes`, `armKeyframeScale`, `k_arm_keyframe_reference_segment`, `k_arm_windup_pace_margin`, `idleArmWeaponTopZ` and the `detail::` helpers listed in Current state.
    - `k_arm_grip_inset_mm`, `k_arm_idle_grip_fraction`, `k_arm_pose_z_margin_mm`.
    - `k_flag_charge_pullback_mm`, the lean weights.
19. `scripts/check_structural_deps.sh` and the MAP dependency rules hold: `:arm_rig` and `:handover` depend on no other pose target except `:arm_chain` and `:body_frame`; physics does not depend on pose.
20. **Scene viewer.** `--flag-ahead <mm>` seeds one team-2 home flag on a stand that many mm straight ahead, with the agent not carrying. The scenes listed in Sequencing step 7 exist and run.

## Test contract

Relations only; no tuned literal is asserted except where the contract states it: 250/250/500, 35, the (171, 500, 470) derivation, 1000 mm lead, 300 ms pull-in, 100 mm grip gap, 10 mm top gap, 5 pair segments, 20°/30°/45° keyframe angles as documented directions. **Do not test** θ values, pair lengths, the 55° hold angle or the minimality of any "smallest multiple" rule. Test the relations each must satisfy (criteria 6, 13, 15, 16).

- **`slerpUnit`:**
  - `t = 0` gives `a` and `t = 1` gives `b` (1e-12), and the result is unit for `t` in {0, 0.25, 0.5, 1}.
  - The angle to `a` is `t` × the total angle.
  - `t` is clamped outside [0, 1].
  - Antiparallel ends rotate about the given axis (the midpoint is ⟂ to both and lies in the plane ⟂ the axis).
  - `a == b` gives `a`.
- **`solveChain`:**
  - Classes: reachable (≤ 0.9 Σ) → effector within 0.5 mm; unreachable → straight line toward the target with exact lengths; target at the base → hint directions kept.
  - Lengths exact, base exact, deterministic (two calls give identical bits).
  - N = 1..5.
  - Boundary: exactly Σ.
  - Preconditions (sizes, zero length) are UB; do not test them.
- **`armForward` / `blendArmJoints`:**
  - FK equals the manual sum.
  - Blend endpoints equal the inputs; lengths exact at intermediate `t`.
  - Each segment's direction at `t` is `slerpUnit` of the endpoints.
- **`armKeyframeDirections`:**
  - Every direction is unit.
  - `k_release_level` and `k_follow_through_level` share d1 = d2; release d3 ⟂ d1 (the 90° relation), and follow-through d3 is 30° below release d3.
  - Side −1 is the right-negated mirror of side +1.
  - `k_idle` d3 makes `idle_hang_back` with straight down.
- **Weapon-arm helpers:**
  - `armGripPoint` clamps `g` at both ends and lies on the bottom face.
  - `nearestGripParameter` is the projection, clamped.
  - `hangingWeaponPose`: grip identity bit-exact; orthonormal axes; `forward` makes `idle_hang_back` with straight down, tilted backward (`dot(forward, h.horizontal) <= 0`); top face away from the pack (`dot(up, h.horizontal) < 0` for θ < 90°).
  - `weaponArmPose`: effector on a reachable grip; straight toward an unreachable one; lengths exact.
- **`armPose`:** criteria 2–5 and 7–9 as stated, over their listed suits, aims and phases. Also the placing vs throwing split by `armPlaces` (protector, ground mine, marker vs grenade and hover mine).
- **`armWeaponBoxPose`:** held equals `firingWeaponPose`; idle equals `hangingWeaponPose`; mid-switch equals the blend; grapple muzzle exactly on `grappleMuzzlePoint`.
- **`heldPlaceablePose`:** engaged/disengaged classes (phase, placing vs throwing item); top-face identity; criterion 11.
- **`flagGripPoint`, `heldFlagPose`:** the grip identity, vertical pole, pole length, patch below the top; criteria 9–10.
- **Modelling:** criteria 1, 13 (static shape), 14 (rest anchor relation); `derivedHandover` and `derivedThrowOffset` against their formulas for every suit.
- **`handoverWeaponPose`, `weaponBoxPoses`, `humanArmPoses`, `carrierArmPoses`:** criteria 14–16, plus:
  - determinism;
  - order and count of carrier arms per suit (light 2, medium 4, heavy 5);
  - a member whose target is beyond `4L` of its waypoint is folded;
  - the large arm's effector on its grip (criterion 7);
  - non-pair classes (side arm, melee, large) keep the single blend.
- **Sim:**
  - `flagHandleable` over phase × same/other team × team 0.
  - The `resolveFlagTouches` grab fields (grab, return, capture, no touch).
  - Codec round-trip of a flag with and without `grabbed_at`; decoding rejects a presence byte > 1.
  - `armPlacedKind` per item.
  - The existing throw/placement tests compare against `throwOrigin`, not literals. Tests that pinned the old throw point move to the relation (e.g. `scene_trace_test`'s kinetic flag conc: "within the documented bound of the new release point").
- **Smoke** (through the app's entry points): `stepWorld` a medium agent with the default loadout that charges and releases a grenade.
  - The spawned projectile starts at `throwOrigin`.
  - During the charge, `armPose` moves from idle toward fling-ready.
  - On the launch tick the hand is on the spawn point.
  - It then switches to the small slot, and at switch progress ½ `weaponBoxPoses` puts the chaingun at `handoverWeaponPose` with the right wrist on its grip.

## Playtest steps

Build `bazel build //tools/scene_viewer //:play`. Scenes write to `/tmp/unbound_sv/<scene>/`.

1. **`rig_a_idle_{light,medium,heavy}`** (`--camera back` and `--camera side`, `--at 100`, default loadouts).
   - Correct: the arm rises from the pack top, runs back and hangs its long segment down and back behind the guns. The guns stand upright and central behind the pack (light one centred; medium and heavy two, tops almost touching). Short 5-segment pairs hug the pack's sides. On the heavy, the mortar hangs down-back from a short two-segment arm on the pack's top left.
   - Wrong: any arm or gun through another gun or the body; pair joints wider than the pack by more than a joint.
   - Over-corrected: the arm's tail sticks out a metre behind the medium or heavy (θ too large).
2. **`rig_b_throw_light`** (`--suit light --camera side --do throw_hold:600@0 --at 100,300,590,610,640,700,900`), and the same with `--camera first --at 590,610,640`.
   - Correct: it pulls back up-and-behind the right shoulder; at 610 the arm is straight up-right with the forearm pointing ahead above the head, and the grenade leaves from its tip; by 660 the forearm has swung 30° down; by 900 it is back at idle.
   - In first person, the forearm shows at the top right during the follow-through.
   - Wrong: the grenade appearing away from the tip; the arm through the head.
3. **`rig_c_railgun_medium`** (`--suit medium --arm-item weapon --weapons melee,pistol,chaingun_s,none,none,railgun --camera side --do switch:5@100 --at 50,140,175,250,400`, repeat with `look:0,-45@0` and `look:0,45@0`).
   - Correct: at 50 the railgun hangs down-back from a two-segment arm; it swings up over the right shoulder with the arm always gripping it; at 250+ the arm grips it somewhere along its underside.
   - Wrong: a gap between the grip and the gun at any frame; the gun through the head.
4. **`rig_d_large_heavy`** (`--suit heavy --camera side --do switch:4@100 --at 50,175,250`). Same as step 3 for the mortar on the left arm.
5. **`rig_e_handover_{light,medium}`**
   - Commands: light `--do "switch:1@100,switch:2@400"`; medium `--do "switch:1@100,switch:3@400"`; both `--camera side` and `--camera front`, `--at 350,440,475,510,550`.
   - Correct: the gun leaves its rest carried by the pair, reaches the right flank at 475 where the right hand takes it, then rises to the firing position while the pair folds against the pack.
   - Wrong: the hand closing on air at 475; the pair still attached at 550; a pair through the torso.
6. **`rig_f_flag_reach`**
   - Commands: `--suit medium --flag-ahead 2000 --camera side --at 50` (reaching halfway); `--flag-ahead 1400 --at 0,100,200,300,400` (grab on the first tick, pull-in); `--camera first --at 400`.
   - Correct: the arm leans toward the flag's pole below the cloth; after the grab the flag rides behind the head, upright, pole down, and nothing of it shows in first person.
   - Wrong: the flag in view; the pole horizontal; a pop longer than one frame after 300 ms.
7. **`rig_g_place`** (`--suit heavy --arm-item protector --camera first --do throw_hold:600@0 --at 100,300,550,700`, and `--suit light --grenade ground_mine:explosive` the same).
   - Correct: the arm lifts the item into the top of the view, hanging from the hand; on release it is placed on the ground ahead and the arm drops back.
   - Wrong: a throw swing; the item behind the camera.
   - The protector's 1 m body may fill the lower half of the view on the heavy; that is accepted (see hand-over note).
8. In a live match: throw, place, grab and return flags, and switch weapons on every suit. Watch other players from third person for pops.

## Sequencing

Starts after PLAN-arm-aim-aids and PLAN-folding-weapons have merged. Not parallel with PLAN-ego-view-polish or PLAN-arm-aim-aids (same renderer lines, `ArmItem` switches, wire version). Each step builds and passes `bazel test //...` on its own unless stated otherwise.

1. **`arm_chain`:** add `slerpUnit`, `ChainPosture`, `solveChain`, and tests. The old FABRIK stays for now.
2. **Sim and wire:** `FlagState` fields, `flagHandleable`, `resolveFlagTouches` (uses the predicate, sets the fields), codec + version bump, `armPlacedKind` and `world_step` using it, tests.
3. **Modelling, additive:**
   - Add `ArmGeometry::segment_lengths`, `idle_hang_back` (placeholder 45° on every suit until step 5 computes them), `k_utility_arm_segment_lengths`, `k_utility_arm_segment_radius`, `k_arm_release_offset`, `derivedHandover`/`SuitGeometry::handover`, `k_carrier_rest_top_gap`.
   - Keep `ArmGeometry::segment_length`, the old `segment_radius` value and the old `derivedThrowOffset` so the old `arm_pose.hpp` and its tests stay green.
4. **Utility arm (one commit, builds only as a whole):**
   - Switch `segment_radius` to 35 and `firing[k_throw]` to the new `derivedThrowOffset(root, eye)`. The throw point moves here (sim-visible); fix throw tests to the relation.
   - New `:arm_rig`; rewrite `arm_pose.hpp` (`armPose` with flags, `armWeaponBoxPose`, `heldPlaceablePose`) and `flag_pose.hpp` (`flagGripPoint`, `heldFlagPose`).
   - Update every caller: `entity_effects` `addArm` + `addHeldPlaceable`, `renderer3d_impl.cpp` agents/ego/flags, the 2D `renderer.cpp`, the scene viewer.
   - Delete the old arm API, the FABRIK API and the listed `weapon_parts.hpp` constants, and `ArmGeometry::segment_length`/`derivedArmSegmentLength`.
   - Rewrite `arm_pose_test`, `flag_pose_test`, `grapple_pose_test` as needed.
5. **Carriers and hand-over (one commit, builds only as a whole):**
   - Modelling carriers (5 segments, large arm 250/35, rests on the mirror plane, `CarrierRests::large` and `maxRestHalfWidth` deleted, static_asserts).
   - New `:handover`; `idleWeaponPose` (central rests, hanging large weapon); `weaponBoxPoses` (two-stage); `humanArmPoses` (two-stage); `carrierArmPoses` (5 segments, waypoint, fold, `solveChain`, large arm via `:arm_rig`); `addCarrierArms`.
   - Compute the pair lengths and θ by their rules with a throwaway probe (not committed) and record them with sources.
6. **Tests:** carrier, human-arm, weapon-motion and clearance tests for criteria 6, 13–16 (tester, from headers).
7. **Scene viewer:**
   - `--flag-ahead <mm>` in `scene_script.{hpp,cpp}` and `scene_viewer.cpp`, with a `scene_script_test` case.
   - Scenes `rig_a_idle_light.sh`, `rig_a_idle_medium.sh`, `rig_a_idle_heavy.sh`, `rig_b_throw_light.sh`, `rig_c_railgun_medium.sh`, `rig_d_large_heavy.sh`, `rig_e_handover_light.sh`, `rig_e_handover_medium.sh`, `rig_f_flag_reach.sh`, `rig_g_place.sh` with the Playtest arguments and "correct/wrong" headers.
   - Update the comments of `arm_*.sh`, `carriers_*.sh`, `flag_b_carried_first_person.sh` to the new pictures.
8. **Write-back** (orchestrator): STATUS entry; ISSUES closes "Weapon-carrier-arms leftovers" (a), (b), (g), (h) and "Suit-body-model leftovers" (d), (e) if the art critic agrees; PLAYTEST from the steps above; MAP `pose` (`:arm_rig`, `:handover`, the `arm_chain` API) and `modelling:suit`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`:arm_rig`, `:handover` sit below `:pose`, `:weapon`, `:human_arm`, `:carrier_arm`; `pose → physics:types` as today).
- [x] Simulation invariants in GUIDELINES.md hold (the sim change is an integer-mm offset and two presentation fields set deterministically from `next->tick`; nothing in the sim reads pose).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
