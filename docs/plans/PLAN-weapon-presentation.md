# PLAN-weapon-presentation: barrels, muzzles, the railgun and grapple in the arm's hand, heavy stow, flag framing

Status: ready
Backlog source: docs/backlog/misc-fixes-pre-twoplayer-test.md ("graphics: weapons")
Concept sources: csvs/unbound - armors - public summary.csv rows "main arm: ... hand actuator interchangable (arm-slot) ... when used as weapon slot, is aimed with targeting laser", "arm array: ... when weapon is inactive they hold it on the armors back ... when active the gun is held such that the human arms can aim it"; csvs/unbound - gunplay.csv rows "(vff) i have the flag: when you are grabbing the flag, you loose the ability to throw something other than the flag", "(vft) take the flag from me"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sequence position: plan 6 of 7, after PLAN-arm-kinematics (needs `ArmKeyframes`/`posturePath`) and after PLAN-grapple-rope (moves its cast origin/rope start).

## Goal

The weapon presentation gets the fixes a viewer notices first: thinner chaingun barrels with rounds that leave the top barrel, a railgun that is visibly held by the arm (stowed behind the shoulder, swung into the right-shoulder firing position when selected), a grapple launcher held in the firing position so the cord starts where it is fired, the heavy weapon stowed behind the left shoulder instead of standing on the back, and a carried flag that takes about 5 % of the first-person frame when looking level — more looking up, less looking down.

## Scope

- In:
  - Chaingun: barrel draw radius decoupled from the physics radius (`k_chaingun_barrel_draw_radius_mm`), part tables regenerated; rounds spawn at the topmost barrel's muzzle (`muzzlePoint` for chaingun types) — a sim change (deterministic, wire unchanged).
  - Railgun: envelope enlarged; held by the arm — `armKeyframes(k_weapon)` idle = behind the right shoulder tilted up, held = the right-shoulder firing pose; the arm follows `slotSwitchProgress`; the box is attached to the hand in both states.
  - Grapple: `armKeyframes(k_grapple)` idle == held (always in the firing position); cast origin and rope start = the arm-slot muzzle (`muzzlePoint` for the arm slot) — sim change in `world_step.cpp`'s cast site.
  - Heavy (large-category) weapon idle mount `k_left_shoulder_stowed`: behind the left shoulder, tilted 20° back from vertical.
  - Flag: `armKeyframes(k_flag)` carry posture + retuned `heldFlagPose` lean so the patch covers 5 % (±1) of the frame on the medium suit, level view, 90° FOV, 16:9; `projectedPatchFraction` pure helper pins it.
- Out (non-goals and follow-ups):
  - Hook head / cord colour (ISSUES "Grapple leftovers" (b)/(d)); railgun colour vs team cyan ((b) of "Arm-alternatives leftovers"); the ego beam cone (a2).
  - Physics radius of the chaingun round (unchanged; if the developer wants smaller hit radii after the playtest it is one constant in `projectile_properties.hpp` — ISSUES note).
  - The 2D backend's weapon silhouettes beyond what the shared pose functions give it.

## Current state

- `physics/weapon_shape.hpp`: `WeaponMount {k_hand, k_left_side, k_right_side, k_back, k_shoulder, k_right_shoulder}`, `k_chaingun_barrel_wall_mm = 10`, `k_chaingun_barrel_radius_mm = round radius + wall` (`:38–48`), `weaponBoxHalfExtents` (railgun cylinder envelope `:98`), `heldMount`/`idleMount`/`heldMountForSlot`/`idleMountForSlot` (`:110–152`; arm slot held → `k_right_shoulder`, idle → `k_back`), chaingun part tables `k_chaingun_{s,m,l}_parts` (`:273–366`), `k_railgun_parts` (`:262`), arm constants (`:435–550`; PLAN-arm-kinematics replaces the keyframes).
- `physics/weapon_pose.hpp`: `weaponPose(state, aim_dir, type, slot, mount)` (`:145`; shoulder muzzle formulas `:151–167`, back stack `:186–192`), `weaponPartPoses`, `chaingunSpinAngle`, `heldWeaponPose`/`idleWeaponPose`, `muzzlePoint` (`:297`: `held.center + forward*half_extents.z`), `beamMuzzlePoint`, `throwOrigin` (`:338`), `slotSwitchProgress` (`:347`, from `PlayerState::slot_switch_ticks`), `blendWeaponPose`, `weaponPartPoses` per slot (`:432`).
- `physics/arm_pose.hpp` after plan 1: `ArmPose{root, joint_1, joint_2, hand}`, `armKeyframes(ArmItem)`, `posturePath`.
- `physics/flag_pose.hpp`: `heldFlagPose(holder, aim_dir)` — foot at the hand, yaw-only lean (`k_flag_held_lean_*` weights, `flag.hpp:128–132`), pullback `k_flag_charge_pullback_mm` 600; `k_flag_pole_height_mm` 3000, `k_flag_patch_mm` 1000. Art critic: patch covers ~11 % (light) to ~16 % (heavy) today (ISSUES "Flag-physics leftovers" (d)).
- `physics/world_step.cpp:289`: grapple cast origin (`origin` = the arm's throw origin today; coder confirms).
- Renderers: `render/entity_effects.cpp` (`addWeaponBoxes`), `render/entity_renderer` (oriented boxes/cylinders), 2D `renderer.cpp` silhouettes; both read the pose functions only.
- STATUS "Findings pass 2026-09-07/08" (barrels sized from the round), "Arm alternatives" (railgun mount), "Flag physics"; ISSUES "Models v3 leftovers" (d)(e), "Arm-alternatives leftovers", "Flag-physics leftovers", "Flag leftovers (2)".

## Design

### Chaingun

- `k_chaingun_barrel_draw_radius_mm = 12` replaces `k_chaingun_barrel_radius_mm` in the part tables (physics `radius_mm` of `k_chaingun_round` untouched); the envelope (`weaponBoxHalfExtents`) shrinks accordingly (regrown from the parts: half width/height = ring radius + barrel radius). Round rendering: the drawn sphere radius for `k_chaingun_round` = `k_chaingun_round_draw_radius_mm = 8` in `render/visuals.hpp` (trail unchanged, so the trace stays visible).
- `muzzlePoint(state, aim_dir)` for `k_chaingun_s/m/l`: `held.center + forward * half_extents.z + up * ring_radius(type)` where `ring_radius(type)` = the largest `up` offset among that type's barrel parts (a `constexpr` derived from the part table, `chaingunRingRadiusMm(type)`) — the topmost point of the barrel ring, independent of the spin angle (deterministic, no per-shot barrel selection). This moves the spawn point of every chaingun round by the ring radius (`replay_test` reference updates are expected; document in the commit).

### Railgun held by the arm

- Envelope: `weaponBoxHalfExtents(k_railgun)` = (60, 60, 550) mm (1.1 m long, 12 cm thick — "larger than its beam"; the beam width in `render/visuals.hpp` unchanged); `k_railgun_parts` regrown to fill it.
- `armKeyframes(ArmItem::k_weapon)`: `idle_offsets` place the hand behind the right shoulder: hand = root + (220, −120, 380) (right, back, up); joint_1/joint_2 solved from the plan-1 triangle as hint; the box's pose in idle: centre = hand + `box_forward * half_extents.z`, `box_forward = normalize(−forward * sin20° + up * cos20°)` rotated 15° outward (right) — "slightly tilted up and behind the shoulder, out of sight in first person". Held (selected): the arm's hand = the rear grip point of today's `k_right_shoulder` held box: `held.center − forward * (half_extents.z − k_arm_grip_inset_mm 150)`; the box is exactly today's held pose (muzzle unchanged, so the beam and `beamMuzzlePoint` are untouched).
- Transition: `slotSwitchProgress(state)` drives `posturePath(spec, from_posture, to_target, progress * k_slot_switch_s)` (idle→held when `current_slot == k_arm`, held→idle when switching away, mirroring `blendWeaponPose`'s rule at `weapon_pose.hpp:425–427`); the box follows the hand at every instant (`armWeaponBoxPose(state, aim_dir)` = the box whose grip point is the hand and whose forward slerps between the idle tilt and `aim_dir`). `idleMountForSlot(k_arm, ...)` no longer returns `k_back`: the arm-slot weapon is never in the back stack (remove index 5 from the stack; PLAN-arm-alternatives' "back stack at index 5" is superseded).

### Grapple from the firing position

- `armKeyframes(ArmItem::k_grapple)`: idle == held == the right-shoulder firing posture (same hand point as the railgun's held grip); windup (F held) = the same posture (no windup motion; the charge only shows in the HUD); throw phase not drawn as a swing (the arm stays put).
- `world_step.cpp` cast origin = `muzzlePoint(state, aim_dir)` evaluated for the arm slot's launcher: define `grappleMuzzlePoint(state, aim_dir)` in `weapon_pose.hpp` = today's `k_right_shoulder` muzzle formula (`eye + f * (forward * k_shoulder_muzzle_forward_mm + right * k_shoulder_muzzle_left_mm + up * k_shoulder_muzzle_up_mm)`); the rope's player end in both renderers = the same point (via `grappleRopeGeometry(state, hand = grappleMuzzlePoint)`). This changes the cast start by well under a metre — deterministic; `replay_test` references that cast a grapple update.

### Heavy weapon stow

- New `WeaponMount::k_left_shoulder_stowed`; `idleMount(k_large)` returns it (small/medium/sidearm unchanged). Pose: `forward = normalize(up * cos20° − heading.horizontal * sin20°)` (tilted 20° back from vertical, "slightly tilted up"), `right = heading.right`, `up = cross(forward, right)`; centre = `capsule_center − heading.horizontal * (radius + half_extents.y + k_stow_gap_mm 60) − heading.right * (radius * 0.55) + world_up * (shoulder_z + half_extents.z * cos20° − k_stow_drop_mm 150)` with `shoulder_z` the shoulder thrusters' height (`shoulder_mid_fraction.z * half_segment`, as the arm root uses). Clearance rule pinned: no box corner inside the capsule.
- The back stack keeps sidearm/small/medium as today with the large slot's lane removed (`slot_index − 3` spacing formula unchanged; the large box simply is not there).

### Flag framing

- `armKeyframes(ArmItem::k_flag)`: carry posture — hand above and behind the right shoulder: hand = root + (200, −150, 450), so a pole leaning up-forward-right reaches the top-right of the frame.
- `heldFlagPose`: lean weights retuned (`k_flag_held_lean_forward_weight/right/up`) plus a new `k_flag_held_pole_fraction_visible` is NOT introduced — the metric is pinned instead: `projectedPatchFraction(pose, eye_mm, yaw_rad, pitch_rad, fov_h_deg, aspect)` (pinhole projection of the four patch corners, clipped to the frame, area / frame area) equals 0.05 ± 0.01 for the medium suit, pitch 0, FOV 90°, 16:9; ≥ 0.06 at pitch +30°; ≤ 0.03 at pitch −30° (the pose never depends on pitch, so this is the camera moving over a fixed patch); light and heavy within 0.03–0.08 at pitch 0. During windup the patch may leave the frame (no assertion).
- `k_flag_charge_pullback_mm` unchanged.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_chaingun_barrel_draw_radius_mm` | 12 | draft "barrels too thick"; engineering |
| `k_chaingun_round_draw_radius_mm` | 8 | draft "bullet may be smaller but still visible trace"; engineering |
| railgun envelope | 60 × 60 × 550 half-extents | draft "larger than its beam"; engineering |
| `k_arm_grip_inset_mm` | 150 | engineering |
| railgun idle hand offset | (220, −120, 380) | draft "slightly tilted up and behind the shoulder"; initial tuning |
| stow tilt | 20° back from vertical | draft "slightly tilted up"; engineering |
| `k_stow_gap_mm` / `k_stow_drop_mm` | 60 / 150 | engineering |
| flag carry hand offset | (200, −150, 450) | initial tuning to the 5 % metric |
| patch fraction | 0.05 ± 0.01 (medium, level, FOV 90, 16:9) | draft "5% when looking straight" |

### Public API sketch

```cpp
// physics/weapon_shape.hpp
inline constexpr MilliMeterF64 k_chaingun_barrel_draw_radius_mm = 12.0 * mm;
/// \brief The largest `up` offset of `type`'s barrel parts (0 for a non-chaingun) — the ring's
///   top, where `muzzlePoint` spawns chaingun rounds. Pure, constexpr.
[[nodiscard]] constexpr MilliMeterF64 chaingunRingRadiusMm(WeaponType type);
enum class WeaponMount : std::uint8_t { ..., k_left_shoulder_stowed };

// physics/weapon_pose.hpp
/// \brief (changed) For `k_chaingun_s/m/l`: `held.center + forward * half_len + up *
///   chaingunRingRadiusMm(type)`; every other type as before.
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state, Vec3<double> const& aim_dir);
/// \brief The arm-slot launcher's muzzle: the `k_right_shoulder` muzzle formula. The grapple's
///   cast origin and the rope's player end. \pre `aim_dir` unit.
[[nodiscard]] inline Vec3<Length> grappleMuzzlePoint(PlayerState const& state, Vec3<double> const& aim_dir);
/// \brief The arm-slot weapon's box for `state`: grip point (`center − forward * (half_len −
///   k_arm_grip_inset_mm)`) == `armPose(state, aim_dir).hand`; forward slerps from the idle tilt
///   to `aim_dir` by `slotSwitchProgress` toward the held state (and back). At full held it equals
///   `heldWeaponPose(state, aim_dir, k_arm)` exactly. \pre `aim_dir` unit; the arm slot holds a
///   weapon.
[[nodiscard]] inline WeaponBoxPose armWeaponBoxPose(PlayerState const& state, Vec3<double> const& aim_dir);
/// \brief (changed doc) `k_left_shoulder_stowed`: see Design "Heavy weapon stow"; no corner of
///   the box lies inside the capsule for any suit.
[[nodiscard]] inline WeaponBoxPose weaponPose(...);

// physics/arm_pose.hpp
/// \brief (changed) Per item: k_grenade/k_protector → triangle idle + windup; k_flag → carry
///   posture; k_weapon → stowed-behind-shoulder idle, held grip when selected (drives
///   `armWeaponBoxPose`); k_grapple → firing posture always.
[[nodiscard]] constexpr ArmKeyframes armKeyframes(ArmItem item);

// physics/flag_pose.hpp
/// \brief The fraction of a `fov_h_deg`, `aspect` frame the flag's patch quad covers from `eye_mm`
///   looking (`yaw_rad`, `pitch_rad`): pinhole projection of the four corners, clipped to the
///   frame, polygon area / frame area, in [0, 1]. Pure. \pre `fov_h_deg` in (0, 180), `aspect > 0`.
[[nodiscard]] double projectedPatchFraction(FlagPose const& pose, Vec3<double> const& eye_mm,
                                            double yaw_rad, double pitch_rad, double fov_h_deg,
                                            double aspect);
```

## Acceptance criteria

- Chaingun barrels drawn at 12 mm radius; rounds at 8 mm; `muzzlePoint` for chainguns is the ring's top; the physics radius unchanged; `weapon_shape_test`/`weapon_pose_test` updated.
- Railgun: envelope 1.1 m; in third person with the arm slot unselected the railgun sits behind the right shoulder tilted up, held by the arm; selecting F/`bind_weapon_slot_arm` swings it into the firing position over `k_slot_switch_ticks`; the beam still starts at the unchanged muzzle. No railgun in the back stack.
- Grapple: the arm holds the launcher in the firing position at all times; the cast starts at `grappleMuzzlePoint`; the rope's player end is the same point while attached, retracting and flying off.
- Large weapon idle: behind the left shoulder, tilted 20°, clear of the capsule; the back stack no longer shows it.
- `projectedPatchFraction` pinned per Design; both renderers draw the flag from the updated `heldFlagPose`.
- `replay_test` references updated only where a chaingun or grapple fires (commit message lists the affected scenarios); everything else byte-identical.
- Scene-viewer shots: `weapons_c_chaingun_l.sh`, `arm_e_railgun_*`, `arm_*_grapple*`, a heavy idle shot, `flag_b_first_medium` re-shot.

## Test contract

- `chaingunRingRadiusMm`: S/M/L > 0 and equal to the max `up` offset in the table; non-chaingun → 0.
- `muzzlePoint`: chaingun = old value + `up * ring`; disc/pistol/mortar unchanged (compare to `heldWeaponPose` front).
- `grappleMuzzlePoint`: equals the `k_right_shoulder` muzzle for all suits/aims.
- `armWeaponBoxPose`: at `slot_switch_ticks == 0` and `current_slot == k_arm` → equals `heldWeaponPose` within 1e-6; unselected → grip point == `armPose().hand`, forward tilted ≥ 15° above horizontal, centre behind the eye plane (`dot(center − eye, forward_heading) < 0`); mid-switch → forward between the two (angle monotone in progress).
- `weaponPose(k_left_shoulder_stowed)`: every corner outside the capsule (distance from axis ≥ radius) for light/medium/heavy; forward 20° ± 1e-6 from vertical; centre on the left (`dot(center − capsule_center, right) < 0`).
- `armKeyframes`: k_grapple idle == windup target; k_flag hand above root; all keyframes pass `postureViolation == k_none` after solving (via `armPose` on a default state).
- `projectedPatchFraction`: a patch straight ahead filling half the frame width/height → 0.25; behind the camera → 0; medium/level/90°/16:9 → 0.05 ± 0.01; pitch +30° → ≥ 0.06; pitch −30° → ≤ 0.03.
- Smoke: a light suit with a railgun arm fires (rail slug spawns at the unchanged muzzle); a grapple arm casts (origin == `grappleMuzzlePoint`).
- Must not be tested: exact tilt/offset constants beyond the stated bounds, colours, the drawn radii's pixel size.

## Playtest steps

1. Third person, chaingun M: barrels thin, rounds leave from the top barrel; the trace is still visible at 50 m. Wrong: rounds from the box centre; barrels as thick as before.
2. Railgun arm: idle — the railgun points up-back behind the right shoulder held by the arm, invisible in first person; press F — it swings to the right shoulder within ~0.2 s and the beam leaves its muzzle. Wrong: a railgun on the back stack, or the box detached from the hand mid-swing.
3. Grapple arm: the launcher sits at the right shoulder; the cord starts at its muzzle in first and third person, also while attached and while retracting. 
4. Heavy suit with a mortar (large): the mortar hangs behind the left shoulder tilted slightly, not standing on the back; draw it — it moves to the hand as before.
5. Carry the flag (medium, FOV 90, 1080p): level view — the patch peeks into the top-right, roughly a twentieth of the screen; look up — more of it; look down — it leaves. Charging a throw may push it out of view (acceptable). Wrong: the patch over the crosshair or covering more than a tenth of the frame when level.

## Sequencing

1. Chaingun draw radius + `chaingunRingRadiusMm` + `muzzlePoint` change; tests; `replay_test` reference refresh. Green.
2. `k_left_shoulder_stowed` mount + pose + tests; back stack lane removal. Green.
3. Railgun envelope + `armKeyframes(k_weapon)` + `armWeaponBoxPose` + renderer call sites; tests. Green.
4. `armKeyframes(k_grapple)` + `grappleMuzzlePoint` + `world_step.cpp` cast origin + renderers' rope start; `replay_test` refresh. Green.
5. `armKeyframes(k_flag)` + `projectedPatchFraction` + lean retune + tests. Green.
6. Scene-viewer shots for the art critic.

Runs after plans 1 and 2; disjoint from 3, 4, 5.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge (all in `physics:types` / `render`).
- [x] Simulation invariants hold: the two sim changes (chaingun spawn point, grapple origin) are pure functions of state; wire unchanged.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
