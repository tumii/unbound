# PLAN-modelling-firing-positions: a `//unbound/modelling` package for suit and weapon geometry, new firing positions, and a weapon-switch fire gate

Status: ready
High pair: yes (cross-cutting refactor through common, physics, pose and render, plus one gameplay rule in `step`; the arm-pose test relaxations need judgement)
Backlog source: docs/backlog/NEXT--3--major-rendering-pass.md (the "adapt fireing position" bullets; the body model is the next plan). Developer's target statement in the planning session, 2026-09-27 (quoted under Goal).
Concept sources:
- csvs/unbound - gunplay.csv rows ",time-to-switch-weapons,really short" and ",what for?,"weapon-switching will be really fast, so a skilled player can utilize more than one weapon at the same time""
- csvs/unbound - numbers - weapons.csv row 6: "Weapon switching will be almost instantaneously."
- csvs/unbound - armors - public summary.csv rows ",side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time", ",main arm,"has approximately the same size as a normal arm. ...when used as weapon slot, is aimed with targeting laser"", ",utility arm ... one major (main-) arm at the top of the array (between upper shoulders)", ",thrusters, general,"...main parts in legs and left/right back of the upper body...""
- csvs/unbound - numbers - armors.csv rows ",heigth [m],1.8,2,2.2" and ",#thrusters,2,4,8"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The simulation needs to know, and should only know, *when* a weapon fires, *from where*, and *toward what*. Today the "from where" is spread over constants in `physics/weapon_shape.hpp` scaled by a suit-radius ratio. This puts a heavy's hand muzzle 1.87 m ahead of its eye and its shoulder muzzle 0.8 m to the side, so shots visibly miss what the crosshair covers at short range (draft: "a user expects to hit in the close vicinity if the crosshair is on target").

This plan creates `//unbound/modelling`, a data-only package that depends only on `//unbound/common`. It holds the geometric facts of suits and weapons as fixed-size integers. It moves the firing points to new per-suit positions close to the head, makes weapon switching take time in the sim, and converts the suit's height and radius to integer millimetres.

Developer's target statement (2026-09-27, verbatim excerpts): "`modelling:weapons` holds the geometric facts (right now that is primarily its primitive built-up from basic boxes...)"; "`modelling:suits` holds the geometric facts about the suit: where are the thrusters, arms, firing positions and idle positions of all weapons"; "animations may for now live where they are ... because the gameplay only needs to know: if I press switch weapon, when is my weapon ready where, and from where do I shoot what"; "use fixed size integers (mm, mm/s, ns (for durations))"; "Firing positions shall describe the position where the projectile leaves, weapon model is then to be aligned to that. Any clipping with the capsule is accepted since the suits model will be replaced in a direct follow up."

## Scope

In:
1. `//unbound/common`: aliases `MilliMeterI32` and `DegreeI32`. `suit::SuitDescription::height`/`radius` become `MilliMeterI32`. New field `suit::SuitDescription::slot_switch_duration` (`NanosecondI64`).
2. `//unbound/game:arm`: gains `k_arm_throw_swing_ns`, `k_arm_throw_return_ns` and their static_assert, moved from `physics/weapon_shape.hpp` (gameplay timing, read by `armThrowGate`).
3. New package `//unbound/modelling` with targets `:frame_offset`, `:weapon`, `:suit`, all integer data plus constexpr lookups:
   - `:weapon`: every weapon's box envelope and part build-up, the chaingun barrel and crossbow limb counts, each weapon's muzzle offset, and the grapple launcher's envelope.
   - `:suit`: per suit, the eye height, the thrusters, the utility arm's root and segment size, the four firing positions, and the idle positions. Also the category-to-firing-mount and category-to-idle-mount maps.
4. The simulation reads firing positions from `modelling:suit`. The projectile, grapple cast and throw leave from `firingPoint(state, aim, mount)`, and the held weapon box is aligned so its own muzzle is exactly that point.
5. New firing positions (table below) replace the suit-scaled eye-frame constants. The sidearm shares the right-hand position with small and medium weapons.
6. Weapon switch gate: switching to a slot makes it unable to fire until `slot_switch_duration` has passed. The swap animation lasts exactly as long.
7. Presentation (pose, render) reads thrusters, arm geometry, idle positions and weapon parts from `modelling`. Idle weapon poses and `slotSwitchProgress` move from physics to pose.
8. Delete `physics/weapon_shape.hpp`, `physics/thruster_layout.hpp`, `WeaponMount`, `weaponPose`, `suitOffsetScale`, `k_first_eye_offset_mm`, and the drawn-size duplicates in `pose/weapon_parts.hpp` that move to `modelling`.
9. Dependency rules and a structural assertion for the new package.

Out (do not add; listed so a coder is not tempted):
- **The suit body model** (limbs, joints, torso and head as primitives; drawing it instead of the capsule; re-placing thrusters and the utility arm on it). This is the *next* plan, to be drafted directly after this one. Thruster and arm-root positions here are today's values converted to integer millimetres, not redesigned.
- The collision and hit volume stays the single capsule (`physics/suit.hpp` `suitCapsule`). The `Capsule`/`Sphere` volume types stay `MilliMeterF64`.
- Configurable handedness or firing positions (left-handed players). The data allows mirroring (`mirroredAcrossRight`), but no config key and no wire change.
- Other floating-point fields in `//unbound/common` (`SuitDescription::mass`, `air_drag`, weapon and projectile radii). They go to ISSUES as a follow-up.
- The throw origin and the throwing arm's return trajectory (draft's "final minor point"). The throw origin keeps today's positions.
- ISSUES "Fired projectile does not start at the muzzle while moving" (netcode). It is not addressed.
- Gating *late* authored fires on the switch. Late fires already bypass the cooldown gate (lag-compensated trust), and the switch gate inherits that. Revisit with NEXT--2.
- Any wire-format, config or key change: none is needed.

## Current state

- `src/unbound/physics/weapon_shape.hpp` holds:
  - `WeaponMount` (7 values)
  - `weaponBoxHalfExtents`
  - `heldMount`/`heldMountForSlot`
  - `k_slot_switch_ticks = 15`
  - the eye-frame muzzle constants (`k_hand_muzzle_*`, `k_shoulder_muzzle_*`, `k_throw_origin_*`)
  - the side, back and stow constants
  - `WeaponPartShape`/`WeaponPart`/`weaponParts` and the part tables in `detail::` (float mm with trig-derived decimals, `roll_rad` doubles)
  - `chaingunBarrelCount`, `chaingunRingRadiusMm`
  - `k_arm_throw_swing_ns`/`k_arm_throw_return_ns`
- `src/unbound/physics/weapon_pose.hpp` holds `WeaponBoxPose`, `detail::aimBasis`/`headingBasis`, `aimDirFromYawPitch`/`aimDirFromViewAngles`, `meleeSwingDirection`/`Normal`, `eyePoint`, `suitOffsetScale` (radius ratio 1, 5/3, 7/3), `weaponPose` (every mount), `heldWeaponPose`, `muzzlePoint`, `throwOrigin`, `grappleMuzzlePoint` and `slotSwitchProgress`. Hand and shoulder muzzles are `eye + suitOffsetScale * offset` in the aim frame.
- `src/unbound/physics/thruster_layout.hpp`: `ThrusterSide`, `ThrusterSpec` (fractions of radius and half-segment), `thrusterLayout`, `thrusterFires`. The only runtime reader outside physics is `render/entity_effects.cpp`.
- `src/unbound/physics/suit.hpp`: `k_first_eye_offset_mm = 150`, `eyeHeightMm(t) = height - 150`, read by `render/view_cameras.cpp` and `eyePoint`.
- `src/unbound/pose/weapon_parts.hpp`: `idleMount`/`idleMountForSlot`, `k_weapon_part_max`, `crossbowLimbCount`, `k_grapple_launcher_half_extents_mm`, `k_arm_segment_length_mm = 300`, `k_arm_segment_radius_mm = 40` (both times `suitOffsetScale`), plus drawn-only constants that stay (`k_melee_pivot_below_eye_mm`, `k_arm_grip_inset_mm`, `discRenderRadiusMm`, `isDiscLikeProjectile`, `k_disc_half_thickness_fraction`, `k_arm_hand_radius_scale`, `k_arm_root_joint_radius_scale`, `k_arm_elbow_joint_radius_scale`, `k_arm_pose_z_margin_mm`, `k_arm_capsule_clip_tolerance_mm`).
- `src/unbound/pose/weapon_motion.hpp`: `weaponPartPoses`, `chaingunSpinAngle`, `crossbowSpinAngle` (its `progress` is not clamped), `idleWeaponPose` (via `weaponPose`), `blendWeaponPose`, `meleeSwingProgress`, `meleeBladePose`, `weaponBoxPoses`.
- `src/unbound/pose/arm_pose.hpp`: `armRoot` (derived from the shoulder thrusters and `suitOffsetScale`), `utilityArmSpec(f)`, keyframes in Light-suit mm times `f`, `armWeaponBoxPose`, `idleArmWeaponTopZ`, `idleArmWeaponDrop`.
- Sim readers:
  - `physics/projectile.cpp` `fireLaunchBasis`/`throwLaunchBasis` (`muzzlePoint`, `throwOrigin`)
  - `physics/action_gate.cpp` `flagThrowLaunchBasis` (`throwOrigin`), `grappleLaunchBasis` (`grappleMuzzlePoint`), `armThrowGate` (`k_arm_throw_swing_ns`)
  - `physics/world_step.cpp` (grapple cast origin)
  - `physics/physics_world.cpp` (throw timing)
- The server already rejects an authored origin farther than `k_action_origin_tolerance_mm = 2000 mm` from its own (`action_gate.hpp`), and `LaunchBasis::origin` already carries the origin on the wire. Nothing changes there; every new firing position is well inside that tolerance.
- Weapon switching in `step` (`physics_world.cpp` around line 1674) is instant. `switched_at` is "presentation only". Slot cooldowns decay after the switch (around line 1782: the equipped slot at full speed, the others at half). `fireGate` (`action_gate.hpp`) refuses while `slot_cooldown > 0`. Late authored fires skip the cooldown check.
- HUD pips clamp `1 - cooldown_remaining / fire_cooldown` to [0, 1] (`render/weapon_pips.hpp`, `hud_bar_values.hpp`), so a cooldown above `fire_cooldown` is safe there.
- STATUS: "Models v2" (line ~233), "Modelled thrusters" (~273), "Arm kinematics" (~1355), "The arm slot" (~1408). ISSUES: "A Heavy's held weapon floats ~1 m in front of its body in third person" (Rendering & visual effects, ~line 746) is **closed by this plan**. "Weapon-box follow-ups (b)" is unchanged.
- MAP: `common` and `game` are leaves checked by `scripts/check_structural_deps.sh` assertions 6 and 7. `pose` depends on physics:types, core, common and game.

## Design

### Package layout and dependency direction

New Bazel package `unbound/modelling/BUILD.bazel`, with the same `package(default_visibility = ...)` list as `unbound/common/BUILD.bazel`. Namespace `unbound`, `inline namespace modelling`. **Do not** open nested namespaces named `weapon` or `suit` inside it: they would make `unbound::weapon`/`unbound::suit` ambiguous with common's.

| target | headers | deps |
|---|---|---|
| `:frame_offset` | `frame_offset.hpp` | `//unbound/common:units` |
| `:weapon` | `weapon/weapon_part.hpp` (data: `WeaponPartShape`, `WeaponPart`), `weapon/weapon_geometry.hpp` (tables and lookups) | `:frame_offset`, `//unbound/common:weapon`, `//unbound/common:units` |
| `:suit` | `suit/thruster.hpp` (data: `ThrusterSide`, `ThrusterGeometry`), `suit/suit_geometry.hpp` (data structs, table, lookups) | `:frame_offset`, `//unbound/common:suit`, `//unbound/common:weapon` (for `WeaponCategoryType` only), `//unbound/common:units` |
| `:weapon_geometry_test`, `:suit_geometry_test` | gtest | the library under test + gtest |

The modelling package depends on `//unbound/common` only: no `//src`, no `//unbound/game`. `InventorySlot` lives in game, so every slot-aware mapping (`k_arm` special case, back-stack index) stays in physics or pose.

New dependency edges. Add exactly these to `scripts/dependency_rules.txt`, with a comment `# PLAN-modelling-firing-positions`:
```
modelling -> common
physics -> modelling
pose -> modelling
render:entity_effects -> modelling
render:backend_2d -> modelling
render:backend_3d -> modelling
```
If the build shows that one of the three render edges is not needed, omit it. If it needs a render target not listed, add it and name it in the handover. Add **assertion 8** to `scripts/check_structural_deps.sh`, modelled on 6 and 7: `//unbound/modelling/...` matches at least one target, and `deps(//unbound/modelling/...) intersect (//src/... + //unbound/game/...)` is empty. `scripts/dependency-graph.sh --check` must pass. MAP.md is the orchestrator's; the handover says what changed.

### Units

- `unbound/common/units.hpp` gains two aliases:
  - `MilliMeterI32 = quantity<si::milli<si::metre>, I32>`
  - `DegreeI32 = quantity<si::degree, I32>`
  
  Construct them as `85 * mm` and `20 * deg` (`deg` is in `si::unit_symbols`, already imported).
- Every length in `modelling` is `MilliMeterI32`, every angle is `DegreeI32`, and every count is `U8`. No `double` anywhere in `unbound/modelling`.
- Converting to render or sim math happens in physics and pose (`weaponFrameVec`, `bodyPoint` below): `quantity<mm, int>` converts implicitly to `MilliMeterF64`.

### `FrameOffsetMm` (`:frame_offset`)

`struct FrameOffsetMm { MilliMeterI32 right; MilliMeterI32 forward; MilliMeterI32 up; }` with defaulted `operator==`, and `constexpr FrameOffsetMm mirroredAcrossRight(FrameOffsetMm)` (negates `right`). Which frame an offset lives in is stated at every field that holds one. Three frames are used:
- **Weapon frame**: origin at the envelope centre or front face as stated; axes are the box's own right/forward/up.
- **Aim frame**: origin at the eye; `forward` = the aim direction, and `right`/`up` from `detail::aimBasis`.
- **Body frame**: origin at the feet (`PlayerState::body.position`); `forward` = the horizontal heading, `right` = `detail::headingBasis(aim).right`, `up` = world up. It is independent of pitch.

### `modelling:weapon` (moved from physics/pose, values converted)

- `inline constexpr MilliMeterI32 k_chaingun_barrel_draw_radius = 30 * mm;`
- `enum class WeaponPartShape : U8 { k_box, k_cylinder };`
- `struct WeaponPart { WeaponPartShape shape; FrameOffsetMm offset; FrameOffsetMm half_extents; bool spins; FrameOffsetMm spin_axis_offset; DegreeI32 roll; };`: the same meaning as today's physics `WeaponPart`, in the weapon frame around the envelope centre.
- `weaponBoxHalfExtents(WeaponType) -> FrameOffsetMm`: today's table, same integers. Today's `{x, y, z}` becomes `{.right = x, .forward = z, .up = y}`.
- `weaponParts(WeaponType) -> std::span<WeaponPart const>`: today's tables. Trig-derived offsets are rounded to the nearest mm, halves away from zero (`std::lround` semantics; e.g. `73.612 -> 74`, `-42.5 -> -43`, `118.882 -> 119`, `74.246 -> 74`). Limb rolls are whole degrees: impaler s `0, 180`; m `0, 90, 180, 270`; l `0, 60, 120, 180, 240, 300`.
- `k_weapon_part_max = 9`, `chaingunBarrelCount` (s 3, m 5, l 4), `crossbowLimbCount` (s 2, m 4, l 6): unchanged values.
- `weaponMuzzleOffset(WeaponType) -> FrameOffsetMm`: the new name for what `chaingunRingRadiusMm` fed into `muzzlePoint`. It is the offset from the envelope's front-face centre to where a round leaves, in the weapon frame. For `k_chaingun_s/m/l` it is `{.right = 0, .forward = 0, .up = <largest up offset among that weapon's spinning parts>}` (85 / 125 / 74 after rounding); for every other weapon it is all zero. Compute it with a constexpr over `weaponParts`, as `chaingunRingRadiusMm` does today; do not add a literal.
- `k_grapple_launcher_half_extents = FrameOffsetMm{.right = 40 * mm, .forward = 250 * mm, .up = 40 * mm}` (moved from pose).

### `modelling:suit`

```cpp
enum class ThrusterSide : U8 { k_none, k_left, k_right, k_down };           // moved unchanged
struct ThrusterGeometry { FrameOffsetMm center; MilliMeterI32 radius; U8 flames; ThrusterSide side; };
enum class FiringMount : U8 { k_hand, k_left_shoulder, k_right_shoulder, k_throw, k_count };
enum class IdleMount : U8 { k_left_side, k_right_side, k_back, k_left_shoulder_stowed };
struct IdlePosition { FrameOffsetMm rear_face; DegreeI32 back_tilt; };
inline constexpr std::size_t k_back_stack_positions = 4;
struct IdlePositions { IdlePosition left_side; IdlePosition right_side;
                       std::array<IdlePosition, k_back_stack_positions> back;
                       IdlePosition left_shoulder_stowed; };
struct ArmGeometry { FrameOffsetMm root; MilliMeterI32 segment_length; MilliMeterI32 segment_radius; };
inline constexpr std::size_t k_max_thrusters = 5;
struct SuitGeometry {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    std::array<ThrusterGeometry, k_max_thrusters> thrusters;
    U8 thruster_entries;
    ArmGeometry arm;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    IdlePositions idle;
};
inline constexpr std::array k_suit_geometries = std::to_array<SuitGeometry>({...});
```
Lookups: `suitGeometry(SuitType)`, `suitThrusters(SuitType) -> std::span<ThrusterGeometry const>` (the first `thruster_entries`), `firingOffset(SuitType, FiringMount)`, `firingMount(WeaponCategoryType)`, `idleMount(WeaponCategoryType)`. The invariants are `static_assert`s next to the table (listed in the API sketch).

#### The numbers (all integer mm; body frame from the feet unless stated)

Eye height, value-preserving (today `height - 150`): light 1650, medium 1850, heavy 2050.

**Firing positions.** These are the point a round leaves from, in the aim frame from the eye, as `(right, up, forward)`. The developer approved the values on 2026-09-27. Rule: lateral offsets stay inside the suit radius, and every magnitude is equal or larger for a larger suit.

| suit | `k_hand` | `k_left_shoulder` | `k_right_shoulder` | `k_throw` (unchanged, today's value times 5/3 and 7/3, rounded) |
|---|---|---|---|---|
| light | (150, -150, 550) | (-250, 100, 400) | (250, 100, 400) | (600, 250, -200) |
| medium | (170, -170, 600) | (-300, 110, 450) | (300, 110, 450) | (1000, 417, -333) |
| heavy | (200, -200, 650) | (-350, 120, 500) | (350, 120, 500) | (1400, 583, -467) |

**Mount per weapon category** (`firingMount`):
- `k_side_arm`, `k_small`, `k_medium` → `k_hand` (the CSV has the side arm snap into the right hand; developer decision: the sidearm shares the right-hand position).
- `k_large` → `k_left_shoulder`.
- `k_arm` → `k_right_shoulder`.
- `k_melee`, `k_none`, `k_count` → `k_hand`. This is a documented placeholder: a melee weapon is never fired, and the entry only keeps the map total.

`k_throw` is never returned by `firingMount`; it is read only by `throwOrigin`.

**Thrusters.** Today's fractions evaluated with today's radius and height, rounded. Order: back first, then shoulders, then boots.

| suit | back (center; radius; flames) | shoulder L / R | boot L / R |
|---|---|---|---|
| light | (0, -240, 780); 120; 2 | (∓285, -90, 1410); 66; 1 | none |
| medium | (0, -400, 900); 225; 4 | (∓475, -150, 1425); 110; 1 | (∓250, 0, 200); 110; 1 |
| heavy | (0, -560, 1020); 350; 4 | (∓665, -210, 1440); 182; 2 | (∓350, 0, 280); 196; 4 |

Centres are written `(right, forward, up)`. Sides: back `k_none`, shoulder L `k_left`, shoulder R `k_right`, boots `k_down`. `thruster_entries`: 3, 5, 5.

**Utility arm.** Value-preserving: today's `armRoot` formula and `300/40 mm * suitOffsetScale`, rounded.

| suit | root `(right, forward, up)` | segment_length | segment_radius |
|---|---|---|---|
| light | (0, -344, 1410) | 300 | 40 |
| medium | (0, -573, 1425) | 500 | 67 |
| heavy | (0, -803, 1440) | 700 | 93 |

**Idle positions.** `rear_face` is the centre of the box's `-forward` face. A standing box's `forward` is world up tilted back by `back_tilt`. These are an engineering choice replacing today's weapon-dependent formulas; each position clears the widest weapon of its mount by roughly today's gaps.

| suit | left_side / right_side | back[0..3] | left_shoulder_stowed |
|---|---|---|---|
| light | (∓400, 0, 700), 0° | (-200 / -100 / 0 / 100, -360, 940), 0° | (-165, -520, 1260), 20° |
| medium | (∓600, 0, 800), 0° | (same rights, -560, 1165), 0° | (-275, -720, 1275), 20° |
| heavy | (∓800, 0, 900), 0° | (same rights, -760, 1410), 0° | (-385, -920, 1290), 20° |

Where they come from:
- Sides: right = ±(radius + 100); up = height/2 − 200.
- Back: right = (slot index − 3) × 100, as today; forward = −(radius + 60); up = the back thruster's top + 40, as today.
- Stowed: right = −0.55 × radius; forward = −(radius + 220); up = the shoulder thrusters' height − 150; tilt 20°, as today.

**Idle mount per weapon category** (`idleMount`): `k_melee` → `k_left_side`, `k_side_arm` → `k_right_side`, `k_small`/`k_medium` → `k_back`, `k_large` → `k_left_shoulder_stowed`, and `k_arm`/`k_none`/`k_count` → `k_back` (fallback; pose never asks for the arm slot).

### `common:suit` changes

- In `SuitDescription`, `height` and `radius` become `MilliMeterI32`, with the table literals `1800 * mm` etc. The `static_assert` block is unchanged apart from the types.
- New field `NanosecondI64 slot_switch_duration` = `150'000'000 * ns` for all three suits. Source: CSV "time-to-switch-weapons, really short" / "almost instantaneously"; the value is today's `k_slot_switch_ticks` (15 ticks of 10 ms), kept. Add `slot_switch_duration > 0` to the invariant `static_assert`.
- The implicit I32 → F64 widening compiles most of the roughly 250 readers unchanged. **Hazard:** every `describe(t).radius.numerical_value_in(mm)` or `.height.numerical_value_in(mm)` now yields an `int`. The coder greps every such site and makes sure none feeds an integer division or an integer-truncating product; cast to `double` where the arithmetic is real-valued. `suitOffsetScale` and `bootZFraction`, the two known divisions, are deleted in this plan.

### Physics after this plan (`physics/weapon_pose.hpp`, sim-read)

- Stays unchanged: `WeaponBoxPose`, `k_weapon_pose_near_vertical_dot`, `detail::AimBasis`/`aimBasis`, `detail::HeadingBasis`/`headingBasis`, `detail::meleeSwingLeft`, `aimDirFromYawPitch`, `aimDirFromViewAngles`, `meleeSwingDirection`, `meleeSwingNormal`, `eyePoint` (reads `eyeHeightMm`).
- New: `weaponFrameVec`, `firingMountForSlot`, `firingPoint`, `firingWeaponPose`.
- Redefined on top of those: `heldWeaponPose`, `muzzlePoint`, `throwOrigin`, `grappleMuzzlePoint`.
- Deleted: `WeaponMount`, `weaponPose`, `suitOffsetScale`, `slotSwitchProgress` (moves to pose).
- `physics/suit.hpp`: `eyeHeightMm(t)` returns `suitGeometry(t).eye_height` as `MilliMeterF64`; `k_first_eye_offset_mm` is deleted.
- The includes and `BUILD` deps of `physics:types` gain `//unbound/modelling:suit` and `:weapon`.

**The weapon follows the muzzle.** `firingWeaponPose` places the box so that `front-face centre + R·weaponMuzzleOffset == firingPoint`, where `R` maps the weapon frame onto `aimBasis`. The muzzle point therefore depends only on suit, aim and mount, never on which weapon is held.

**Switch gate.** This is the one gameplay change, in `physics_world.cpp`. Directly after the passive-reload decay loop:

```
if (slot_switch_triggered):
    elapsed   = now - *new_switched_at
    remaining = max(0, suit::describe(prev.suit_type).slot_switch_duration - elapsed)
    new_cooldowns[new_current_slot] = max(new_cooldowns[new_current_slot], remaining)
```

The existing `fireGate` (`slot_cooldown <= 0`) then refuses in-time authored and local fires until the switch has elapsed. With 150 ms and 10 ms ticks, a switch applied on tick T refuses T..T+14 and first admits T+15. A late switch (lag L) leaves `duration - L`. The melee swing (its own gate) and arm throws are not affected. Late authored fires stay ungated, as they already are for the cooldown (see Out). Record this in the Doxygen of `step` (`physics_world.hpp`), `AgentSlots::cooldown_remaining` and `AgentSlots::switched_at` (`state.hpp`). `switched_at` is no longer "presentation only": the gate reads it via `slot_switch_triggered`.

**Side effect on presentation.** `crossbowSpinAngle`'s `progress` is now clamped to [0, 1], because the cooldown may exceed `spec.cooldown` during a switch. `chaingunSpinAngle` keeps spinning while the cooldown is above 0, so the barrels spin during a switch. That is cosmetic and accepted.

### Pose after this plan

- `pose/weapon_parts.hpp` loses `idleMount`, `idleMountForSlot`, `k_weapon_part_max`, `crossbowLimbCount`, `k_grapple_launcher_half_extents_mm`, `k_arm_segment_length_mm` and `k_arm_segment_radius_mm` (now in modelling). Everything else in it stays.
- `pose/weapon_motion.hpp`:
  - `idleWeaponPose` is reimplemented from `modelling` idle positions.
  - `slotSwitchProgress` moves here and reads `slot_switch_duration`.
  - `weaponPartPoses` reads modelling parts and converts `roll` to radians (`roll.numerical_value_in(deg) * pi / 180`).
  - `weaponBoxPoses`' "previous slot held as if current" uses `firingWeaponPose(state, aim, slot)`.
  - `crossbowSpinAngle` clamps `progress`.
- `pose/arm_pose.hpp`:
  - `armRoot = bodyPoint(state, heading, suitGeometry(suit).arm.root)`.
  - The keyframe scale `f` becomes `armKeyframeScale(suit) = double(arm.segment_length) / double(light arm.segment_length)` (1, 5/3, 7/3), so the animation is unchanged.
  - `utilityArmSpec` takes the segment length and radius from `ArmGeometry`.
  - The `k_weapon`/`k_grapple` held targets read `firingWeaponPose` for the arm slot and `firingPoint(k_right_shoulder)`.
- New `pose/thruster_firing.hpp` in target `:pose`: `thrusterFires`, moved verbatim from physics, now taking `modelling::ThrusterSide`.
- Pose `BUILD` gains `//unbound/modelling:suit` and `:weapon`.

### Render after this plan

- `render/entity_effects.cpp` draws thrusters from `suitThrusters(suit)`: centre = `bodyPoint`, radius from data (the fractions are gone), and `thrusterFires` from pose. Weapon parts come from modelling via pose.
- `render/renderer.cpp`, `renderer3d_impl.cpp` and `visuals.hpp` (a doc path) switch their includes.
- `render/view_cameras.cpp` is unchanged; it keeps calling `eyeHeightMm`.

### Threads, wire, config, keys

No thread change, no wire-format change (`SuitDescription` is not serialized, cooldowns already are), and no config, key or map-format change.

### Public API sketch

`unbound/common/units.hpp`
```cpp
/// @brief Integer millimetres for authored geometry (suit dimensions, modelling tables); exact,
///        and widens implicitly to MilliMeterF64 where real-valued math needs it.
using MilliMeterI32 = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, I32>;
/// @brief Whole degrees for authored angles (a stowed box's tilt, a crossbow limb's roll).
using DegreeI32 = mp_units::quantity<mp_units::si::degree, I32>;
```

`unbound/common/suit/suit_description.hpp` (changed fields only)
```cpp
    MilliMeterI32 height;  ///< capsule height, feet to head top
    MilliMeterI32 radius;  ///< capsule radius
    /// Time from a weapon-slot switch until the new slot may fire; also the swap animation's
    /// length (pose/weapon_motion.hpp `slotSwitchProgress`). > 0 for every row.
    NanosecondI64 slot_switch_duration;
```

`unbound/modelling/frame_offset.hpp`
```cpp
/// \brief An integer-mm offset along three named axes. Which frame (weapon, aim or body; see each
///   field that holds one) is the holder's contract; the struct itself is frame-free.
struct FrameOffsetMm {
    MilliMeterI32 right;
    MilliMeterI32 forward;
    MilliMeterI32 up;
    constexpr bool operator==(FrameOffsetMm const&) const = default;
};

/// \brief `offset` with `right` negated, `forward` and `up` unchanged: the same point on the other
///   side of the forward/up plane. Applying it twice returns `offset`.
[[nodiscard]] constexpr FrameOffsetMm mirroredAcrossRight(FrameOffsetMm offset);
```

`unbound/modelling/weapon/weapon_geometry.hpp`
```cpp
/// \brief A chaingun barrel's drawn radius, the same for s/m/l. Every chaingun part table and
///   envelope is built from it.
inline constexpr MilliMeterI32 k_chaingun_barrel_draw_radius = 30 * mm;

/// \brief The weapon's box envelope as half extents in the weapon frame (`right` = half width,
///   `up` = half height, `forward` = half length).
/// \detail Zero on every axis for `k_none` and every `k_arm`-category weapon except `k_railgun`
///   (throwables, grapple, protector never occupy a drawn slot box); strictly positive on every
///   axis for every other weapon, including `k_railgun`. Within each s/m/l family (chaingun, disc
///   launcher, shuriken launcher, grenade launcher, impaler) every axis strictly increases with
///   size. The impaler and ex-tip impaler of one size share one envelope. The pistol is longer
///   (`forward`) and narrower (`right`) than the shotgun.
[[nodiscard]] constexpr FrameOffsetMm weaponBoxHalfExtents(weapon::WeaponType type);

/// \brief The solids `type` is built from, around the envelope centre in the weapon frame;
///   empty means "one box equal to the envelope".
/// \detail Non-empty for the shotgun (2 boxes), chaingun s/m/l (1 block + `chaingunBarrelCount`
///   spinning cylinders), railgun (1 cylinder filling the envelope), impaler / ex-tip impaler
///   s/m/l (1 stock + `crossbowLimbCount` spinning limbs, shared by both families of one size).
///   Every part lies inside `weaponBoxHalfExtents(type)`: a part with `spins == false` and
///   `roll == 0 deg` satisfies `|offset| + half_extents <= envelope` per axis; a chaingun barrel
///   satisfies `|spin_axis_offset.right| + ring radius + barrel radius <= envelope.right` and
///   `ring radius + barrel radius <= envelope.up` (ring radius = the barrel's distance from its
///   spin axis) with its front end at `+envelope.forward`; a crossbow limb (half span `s` along
///   its `right`, half thickness `t` along its `up`, radius `r` = its `offset.up`) satisfies
///   `sqrt(s^2 + (r + t)^2) <= envelope.right` and `<= envelope.up`. Every size is at most
///   `k_weapon_part_max`.
[[nodiscard]] constexpr std::span<WeaponPart const> weaponParts(weapon::WeaponType type);

/// \brief Upper bound of `weaponParts(t).size()` over every weapon.
inline constexpr std::size_t k_weapon_part_max = 9;

/// \brief Barrels per cluster: chaingun s 3, m 5, l 4 (design data); 0 for every other weapon.
///   Equals the number of `spins` parts of a chaingun's `weaponParts`.
[[nodiscard]] constexpr U8 chaingunBarrelCount(weapon::WeaponType type);

/// \brief Crossbow limbs: impaler / ex-tip impaler s 2, m 4, l 6 (design data); 0 otherwise.
///   Equals `weaponParts(type).size() - 1` for those six weapons.
[[nodiscard]] constexpr U8 crossbowLimbCount(weapon::WeaponType type);

/// \brief Where a round leaves the weapon, relative to the envelope's front-face centre, in the
///   weapon frame.
/// \detail For `k_chaingun_s/m/l`: `right == 0`, `forward == 0`, `up` = the largest `offset.up`
///   among that weapon's `spins` parts (the top of the barrel ring, > 0). All zero for every
///   other weapon.
[[nodiscard]] constexpr FrameOffsetMm weaponMuzzleOffset(weapon::WeaponType type);

/// \brief The grapple launcher's own envelope (half extents, weapon frame); it has no slot row.
inline constexpr FrameOffsetMm k_grapple_launcher_half_extents{
    .right = 40 * mm, .forward = 250 * mm, .up = 40 * mm};
```

`unbound/modelling/suit/suit_geometry.hpp`
```cpp
/// \brief Where a round, grapple cast or thrown item leaves the suit. `k_hand`: right-hand
///   position (sidearm, small and medium weapons); `k_left_shoulder`: over the left shoulder
///   (large weapons); `k_right_shoulder`: over the right shoulder (arm-slot weapons and the
///   grapple cast); `k_throw`: the utility arm's release point (thrown arm items, flag throw).
enum class FiringMount : U8 { k_hand, k_left_shoulder, k_right_shoulder, k_throw, k_count };

/// \brief Where an unequipped weapon rests: beside the left or right hip, in the back stack, or
///   stowed behind the left shoulder.
enum class IdleMount : U8 { k_left_side, k_right_side, k_back, k_left_shoulder_stowed };

/// \brief A resting weapon: `rear_face` is the centre of the box's `-forward` face in the body
///   frame (origin at the feet; `right`/`forward` along the horizontal heading, `up` world up);
///   the box's `forward` is world up tilted backward (away from the heading) by `back_tilt`.
struct IdlePosition { FrameOffsetMm rear_face; DegreeI32 back_tilt; };

/// \brief One thruster: `center` in the body frame, sphere `radius`, `flames` drawn while it
///   fires, `side` for `thrusterFires` (pose/thruster_firing.hpp).
struct ThrusterGeometry { FrameOffsetMm center; MilliMeterI32 radius; U8 flames; ThrusterSide side; };

/// \brief The utility arm: `root` joint in the body frame; three segments of `segment_length`
///   and drawn `segment_radius`.
struct ArmGeometry { FrameOffsetMm root; MilliMeterI32 segment_length; MilliMeterI32 segment_radius; };

/// \brief Every geometric fact of one suit (fields as in Design). `firing[m]` is the point the
///   round leaves from for mount `m`, in the aim frame (origin at the eye, `forward` the aim
///   direction). `eye_height` is the eye's height above the feet on the capsule axis.
struct SuitGeometry { /* as in Design */ };

/// \brief One row per suit, indexed by `SuitType`.
/// \detail static_asserted invariants, per row:
///   - `type` equals the row's index.
///   - `describe(type).height / 2 < eye_height < describe(type).height`.
///   - The first thruster has `side == k_none` and `center.forward < 0`; shoulder thrusters come
///     in a `k_left`/`k_right` pair whose centres are `mirroredAcrossRight` of each other; boot
///     thrusters (`k_down`) likewise.
///   - The sum of `flames` over `suitThrusters(type)` is `2 * describe(type).thruster_count`.
///   - Every thruster radius, `arm.segment_length` and `arm.segment_radius` is > 0, and
///     `arm.segment_radius < arm.segment_length`.
///   - `arm.root.forward < 0` and `describe(type).height / 2 < arm.root.up < eye_height`.
///   - `firing[k_right_shoulder] == mirroredAcrossRight(firing[k_left_shoulder])`.
///   - `firing[k_hand]`: `right > 0`, `up < 0`, `forward > 0`. Both shoulders: `up > 0`,
///     `forward > 0`. For the hand and both shoulders, `|right| < describe(type).radius`.
///   - `firing[k_throw].right > 0`.
///   - `idle.left_side == ` its mirror of `idle.right_side` (rear faces mirrored, same tilt), and
///     `idle.right_side.rear_face.right > describe(type).radius`.
///   - The four `idle.back` entries share `forward`, `up` and a 0° tilt, have strictly increasing
///     `right`, and `forward < -describe(type).radius`.
///   - `idle.left_shoulder_stowed`: `back_tilt > 0`, `right < 0`, `forward < -radius`.
///
///   Across rows, light to medium to heavy: for the hand and both shoulders every component's
///   magnitude is non-decreasing.
inline constexpr std::array k_suit_geometries = /* ... */;

/// \brief `k_suit_geometries[t]`.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy` (as `suit::describe`).
[[nodiscard]] constexpr SuitGeometry const& suitGeometry(suit::SuitType t);

/// \brief The first `suitGeometry(t).thruster_entries` thrusters: back, shoulder left/right, then
///   (medium and heavy) boot left/right. Sizes 3, 5, 5.
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t);

/// \brief `suitGeometry(t).firing[m]`.
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
[[nodiscard]] constexpr FrameOffsetMm firingOffset(suit::SuitType t, FiringMount m);

/// \brief The firing mount of a weapon of `category`: side arm, small, medium -> `k_hand`;
///   large -> `k_left_shoulder`; arm -> `k_right_shoulder`; melee, none, count -> `k_hand` (a
///   placeholder that keeps the map total; a melee weapon is never fired). Never `k_throw`.
[[nodiscard]] constexpr FiringMount firingMount(weapon::WeaponCategoryType category);

/// \brief The idle mount of a weapon of `category`: melee -> `k_left_side`; side arm ->
///   `k_right_side`; small, medium -> `k_back`; large -> `k_left_shoulder_stowed`; arm, none,
///   count -> `k_back` (fallback; the arm-slot weapon rests in the utility arm, see
///   pose/arm_pose.hpp).
[[nodiscard]] constexpr IdleMount idleMount(weapon::WeaponCategoryType category);
```

`src/unbound/physics/weapon_pose.hpp` (new or changed)
```cpp
/// \brief `offset` as a sim vector in the weapon-box convention of `WeaponBoxPose`:
///   `x = right`, `y = up`, `z = forward`, in mm.
[[nodiscard]] Vec3<Length> weaponFrameVec(FrameOffsetMm offset);

/// \brief The firing mount of the weapon in `slot`: `FiringMount::k_right_shoulder` for
///   `InventorySlot::k_arm` whatever it holds, otherwise
///   `firingMount(weapon::describe(weapons[slot]).category)`.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] constexpr FiringMount firingMountForSlot(InventorySlot slot, SlotWeapons const& weapons);

/// \brief The world point a round, cast or throw of `state`'s suit leaves from at `mount`:
///   `eyePoint(state) + b.right * o.right + b.up * o.up + b.forward * o.forward`, with
///   `b = detail::aimBasis(aim_dir)` and `o = firingOffset(state.suit_type, mount)`.
/// \pre `aim_dir` is a unit vector; `mount != FiringMount::k_count`; `state.suit_type` valid.
/// \detail Rigid in the aim frame: `|firingPoint - eyePoint| == |o|` for every aim; translating
///   `state.body.position` translates the result by the same vector; for a level aim along
///   world +x the result is `eye + (o.forward, -o.right, o.up)`. Near-vertical aims use
///   `aimBasis`' world +x fallback for `right`.
[[nodiscard]] Vec3<Length> firingPoint(PlayerState const& state, Vec3<double> const& aim_dir,
                                       FiringMount mount);

/// \brief The box of the weapon in `slot` held at its firing mount, aligned to the firing
///   point: `forward = aim_dir`, `right`/`up` from `detail::aimBasis(aim_dir)`,
///   `half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon))`, and `center` such that
///   `center + forward * half_extents.z + right * m.right + up * m.up + forward * m.forward ==
///   firingPoint(state, aim_dir, firingMountForSlot(slot, state.loadout.weapons))` with
///   `m = weaponMuzzleOffset(weapon)`.
/// \pre `aim_dir` unit; `slot < k_inventory_slot_count`; `state.loadout.weapons[slot]` is not
///   `k_none` (for `k_none` the result is finite with zero half extents).
[[nodiscard]] WeaponBoxPose firingWeaponPose(PlayerState const& state, Vec3<double> const& aim_dir,
                                             InventorySlot slot);

/// \brief `firingWeaponPose(state, aim_dir, state.slots.current)`.
/// \pre as `firingWeaponPose` with `slot = state.slots.current`.
[[nodiscard]] WeaponBoxPose heldWeaponPose(PlayerState const& state, Vec3<double> const& aim_dir);

/// \brief Where a fired round spawns: exactly
///   `firingPoint(state, aim_dir, firingMountForSlot(current slot, state.loadout.weapons))`.
///   Independent of which weapon is held: two projectile weapons sharing a mount give the same
///   point for the same state and aim.
/// \pre as `heldWeaponPose`; the current weapon fires rounds (not melee category, not `k_none`).
[[nodiscard]] Vec3<Length> muzzlePoint(PlayerState const& state, Vec3<double> const& aim_dir);

/// \brief Where a thrown item or flag spawns: `firingPoint(state, aim_dir, FiringMount::k_throw)`.
/// \pre `aim_dir` unit.
[[nodiscard]] Vec3<Length> throwOrigin(PlayerState const& state, Vec3<double> const& aim_dir);

/// \brief The grapple's cast origin and the rope's player end:
///   `firingPoint(state, aim_dir, FiringMount::k_right_shoulder)`, whatever the arm slot holds.
/// \pre `aim_dir` unit.
[[nodiscard]] Vec3<Length> grappleMuzzlePoint(PlayerState const& state, Vec3<double> const& aim_dir);
```
(Keep them `inline` in the header as today; the sketch omits `inline` for brevity.)

`src/unbound/physics/suit.hpp`
```cpp
/// \brief The eye's height above `t`'s feet: `suitGeometry(t).eye_height`. The one source for the
///   first-person camera (`render/view_cameras.hpp`) and `eyePoint`.
/// \pre `t` valid.
[[nodiscard]] constexpr MilliMeterF64 eyeHeightMm(suit::SuitType t);
```

`src/unbound/physics/state.hpp` (`AgentSlots`, Doxygen only)
```cpp
    /// The tick `current` last changed; empty until the first change of a life. Starts both the
    /// switch gate (see `cooldown_remaining`) and the swap animation (pose `slotSwitchProgress`).
    std::optional<TickPoint> switched_at;
    /// Each slot's fire cooldown. The equipped slot's entry recovers at full speed each tick, the
    /// others at half speed. On a tick whose `step` changes `current` to slot s, after that tick's
    /// recovery, s's entry is raised to at least
    /// `max(0, suit::describe(suit_type).slot_switch_duration - (now - switched_at))`, so s cannot
    /// fire before `switched_at + slot_switch_duration` (a larger remaining fire cooldown keeps
    /// governing).
    std::array<NanosecondI64, k_inventory_slot_count> cooldown_remaining{};
```

`src/unbound/physics/physics_world.hpp` `step` (add to its `\detail`)
```cpp
///   Weapon switch gate: a slot change applied on this tick (local `select_slot`, in-time or late
///   authored `k_slot_switch`) raises the new slot's cooldown as documented on
///   `AgentSlots::cooldown_remaining`. With the equipped slot recovering one tick per tick, a
///   switch stamped at tick T admits no local or in-time authored fire of that slot before the
///   first tick at or after `T + slot_switch_duration`, and does not block from that tick on.
///   A melee swing (E, or fire with the melee slot equipped) and arm throws are not delayed by a
///   switch. No switch (e.g. right after spawn) means no delay. Late authored `k_fire` actions
///   are admitted without the cooldown check, as before, so they are not switch-gated either.
```

`src/unbound/pose/weapon_motion.hpp` (new or changed)
```cpp
/// \brief The resting box of the weapon in `slot`: `half_extents` from `weaponBoxHalfExtents`;
///   `right = detail::headingBasis(aim_dir).right`;
///   `forward = world_up * cos(tilt) - heading.horizontal * sin(tilt)`;
///   `up = cross(forward, right)`; `center = rear_face_world + forward * half_extents.z`, where
///   `rear_face_world = bodyPoint(state, heading, p.rear_face)`, `tilt = p.back_tilt`, and `p` is
///   the idle position of `idleMount(category of the weapon)`. For `k_back`, `p` is
///   `idle.back[slot index - 1]` (`k_weapon_1` → 0 .. `k_weapon_4` → 3).
/// \pre `aim_dir` unit; `slot` is `k_melee` or `k_weapon_1..4` and occupied (the arm-slot weapon
///   rests in the utility arm, `armWeaponBoxPose`).
/// \detail Depends on `aim_dir` only through its horizontal heading (pitch-invariant). A melee or
///   sidearm box stands upright at the hip, a small or medium one in the back stack, a large one
///   tilted behind the left shoulder.
[[nodiscard]] WeaponBoxPose idleWeaponPose(PlayerState const& state, Vec3<double> const& aim_dir,
                                           InventorySlot slot);

/// \brief `feet + heading.right * o.right + heading.horizontal * o.forward + world_up * o.up`
///   for `o` in the body frame. (In `unbound::detail`, shared with arm_pose.hpp.)
[[nodiscard]] Vec3<Length> bodyPoint(PlayerState const& state, HeadingBasis const& heading,
                                     FrameOffsetMm o);

/// \brief Fraction of the swap elapsed at `now`: 1 when `state.slots.switched_at` is empty;
///   otherwise `clamp((now - switched_at) / suit::describe(state.suit_type).slot_switch_duration,
///   0, 1)`. It reaches 1 on the first tick the switch gate admits a fire of the new slot, so the
///   weapon arrives at its firing position exactly when it is ready.
/// \pre `now >= *state.slots.switched_at` when set.
[[nodiscard]] double slotSwitchProgress(PlayerState const& state, TickPoint now);

/// \brief (changed) ... `progress` is clamped to [0, 1] (a switch may leave the slot's cooldown
///   above `spec.cooldown`), so the angle never runs backward.
[[nodiscard]] double crossbowSpinAngle(PlayerState const& state, InventorySlot slot);
```

`src/unbound/pose/thruster_firing.hpp`
```cpp
/// \brief (moved verbatim from physics/thruster_layout.hpp) Whether a thruster mounted on `side`
///   fires for world thrust direction `t` (unit), given the agent's world `right` (unit).
/// \detail `k_none` always fires. `k_left` is off exactly when `dot(-right, t) > 0`; `k_right` is
///   off exactly when `dot(right, t) > 0`; `k_down` is off exactly when `t.z < 0`.
[[nodiscard]] constexpr bool thrusterFires(ThrusterSide side, Vec3<double> const& t,
                                           Vec3<double> const& right);
```

`src/unbound/pose/arm_pose.hpp` (changed contracts)
```cpp
/// \brief ... `armPose(...).segment_radius == suitGeometry(suit).arm.segment_radius` and every
///   segment of every phase is exactly `suitGeometry(suit).arm.segment_length` long; `root` is
///   `bodyPoint(state, heading, suitGeometry(suit).arm.root)`. The keyframes (Light-suit mm) are
///   multiplied by `armKeyframeScale(suit) = arm.segment_length / light arm.segment_length`.
///   For `ArmItem::k_weapon` held and `ArmItem::k_grapple`, the launcher box is placed by the
///   firing point (`firingWeaponPose(state, aim, k_arm)` / `firingPoint(k_right_shoulder)`), not
///   by the hand; clipping with the capsule is accepted (developer 2026-09-27, the body model
///   replaces the capsule in the next plan).
```

`unbound/game/arm.hpp`: `k_arm_throw_swing_ns`, `k_arm_throw_return_ns` and their static_assert, moved with their existing Doxygen.

## Acceptance criteria

1. `//unbound/modelling` exists with `:frame_offset`, `:weapon`, `:suit` and the two tests. `bazel query 'deps(//unbound/modelling/...)'` contains no `//src/...` and no `//unbound/game/...` label, and `scripts/check_structural_deps.sh` (with the new assertion 8) and `scripts/dependency-graph.sh --check` pass.
2. No `double`, `float`, `F64` or `MilliMeterF64` appears in `unbound/modelling/**/*.hpp`.
3. `suit::SuitDescription::height`/`radius` are `MilliMeterI32`. `slot_switch_duration` exists, equals 150 ms for every suit, and is covered by the invariant `static_assert`.
4. `src/unbound/physics/weapon_shape.hpp` and `src/unbound/physics/thruster_layout.hpp` no longer exist. `WeaponMount`, `weaponPose`, `suitOffsetScale`, `k_first_eye_offset_mm`, `k_slot_switch_ticks`, `chaingunRingRadiusMm`, `heldMount`, `heldMountForSlot`, `idleMountForSlot`, `k_arm_segment_length_mm` and `k_arm_segment_radius_mm` have no definition anywhere (`grep -rn` over `src unbound tools tests` finds none).
5. For every suit and every projectile weapon it can carry in each slot, `muzzlePoint(state, aim) == firingPoint(state, aim, firingMountForSlot(current, weapons))`. The recorded `k_fire` action's `basis.origin` from `step` equals that point rounded to mm.
6. For every suit and every weapon in a slot, `heldWeaponPose`'s front-face centre plus the rotated `weaponMuzzleOffset` equals the muzzle point (the weapon is aligned to the firing position).
7. `throwOrigin` and `grappleMuzzlePoint` equal `firingPoint(k_throw)` and `firingPoint(k_right_shoulder)` for every suit. The throw origin values equal today's (light (600, 250, -200); medium and heavy the rounded 5/3 and 7/3 multiples).
8. The firing, thruster, arm and idle numbers in `k_suit_geometries` match the tables in Design; the weapon envelope integers match today's; the parts match today's to within the documented rounding.
9. For every suit, a switch to an occupied non-melee slot on tick T admits no fire of that slot (local held/edge or in-time authored) on T..T+14 and admits one on T+15, given no other cooldown, magazine or ammo block. `slotSwitchProgress` is 1 on that same tick and below 1 on every earlier tick.
10. A melee swing and an arm throw on the tick after a slot switch are admitted exactly as without the switch.
11. `crossbowSpinAngle` never decreases between two ticks of one switch-plus-burst sequence because of the switch (its progress is clamped).
12. Thrusters draw at `suitThrusters` positions (scene `thruster_a_idle.sh` unchanged to the eye). Idle weapons draw at the new idle positions. The first-person eye height is unchanged per suit.
13. `bazel build //...` and `bazel test //...` are green after every sequencing step.
14. ISSUES "A Heavy's held weapon floats ~1 m in front of its body in third person" can be closed. A new ISSUES entry lists the remaining floats in `//unbound/common` (mass, air_drag, weapon and projectile radii).

## Test contract

The tester works from headers only. Pin relations; no table literal except the design counts called out (barrels 3/5/4, limbs 2/4/6). **Must not be tested:** individual mm values of the firing, idle, thruster or arm tables; the 150 ms value; the rounding of part offsets; the 20° tilt; internal `detail::` tables; exact float results beyond `EXPECT_NEAR` at 1e-6 mm for the rigid-frame identities.

**`mirroredAcrossRight`**: involution (twice = identity) for zero, positive and negative components; only `right` changes.

**`weaponBoxHalfExtents`** (iterate the whole `weapon::WeaponType` range below `k_count`):
- Zero class: `k_none` and every `k_arm`-category weapon except `k_railgun`.
- Positive class: everything else.
- Family ordering: s < m < l on every axis for chaingun, disc, shuriken, grenade launcher and impaler.
- Impaler and ex-tip share an envelope per size.
- Pistol vs shotgun: longer and narrower.

**`weaponParts`**:
- Empty for weapons outside the listed families.
- Size ≤ `k_weapon_part_max`.
- Containment rules exactly as in the Doxygen (the non-rolled, barrel and limb cases).
- Chaingun spinning-part count == `chaingunBarrelCount`; crossbow `size() - 1 == crossbowLimbCount`.
- Barrel front ends at `+envelope.forward`.

**`chaingunBarrelCount` / `crossbowLimbCount`**: the design counts; 0 for every other weapon.

**`weaponMuzzleOffset`**: zero for every non-chaingun weapon; for a chaingun `right == forward == 0` and `up` == the maximum `offset.up` over its `spins` parts, and > 0.

**`k_suit_geometries` / `suitGeometry` / `suitThrusters` / `firingOffset`**:
- Every invariant in the table's `\detail`, for all three suits.
- Sizes of `suitThrusters`: 3, 5, 5.
- Flame sum == `2 * describe(t).thruster_count`.
- Cross-suit monotonicity of the hand and shoulder magnitudes.
- `firingOffset(t, m) == suitGeometry(t).firing[m]`.

**`firingMount` / `idleMount`**: every `WeaponCategoryType` value including `k_none` and `k_count`, per the Doxygen; `firingMount` never returns `k_throw`.

**`firingMountForSlot`**:
- `k_arm` → right shoulder for a railgun, a throwable, the grapple and `k_none`.
- Numbered positions follow the occupant's category (e.g. a large weapon in `k_weapon_1` → left shoulder).

**`firingPoint`**. Classes: level aims at yaw 0, 90°, 180°, 270°; a pitched aim (±45°); near-vertical (±z).
- Distance to `eyePoint` == `|o|`.
- Translation invariance in `body.position`.
- The level +x identity.
- The near-vertical case is finite.
- Every mount and every suit.

**`firingWeaponPose` / `heldWeaponPose`**:
- `forward == aim_dir`.
- `half_extents` == `weaponFrameVec(weaponBoxHalfExtents)`.
- Front-face centre + rotated muzzle offset == `firingPoint` of the slot's mount, for every weapon each default loadout carries, in every suit, including a chaingun (non-zero muzzle offset).
- `heldWeaponPose == firingWeaponPose(current)`.
- Boundary: `k_none` slot → finite, zero extents.

**`muzzlePoint`**:
- Equality with `firingPoint(firingMountForSlot)`.
- Weapon independence: two different weapons on the same mount give an identical point (e.g. a pistol vs a small grenade launcher on `k_hand`).

**`throwOrigin`, `grappleMuzzlePoint`**: the equalities for every suit and several aims; `grappleMuzzlePoint` is unchanged when the arm slot's content changes.

**`eyeHeightMm` / `eyePoint`**: `height/2 < eyeHeightMm < height`; `eyePoint` = feet + (0, 0, eyeHeightMm).

**`idleWeaponPose`**:
- `rear face == bodyPoint(idle position)` for melee, a sidearm, a small weapon in each of `k_weapon_1..4` (back indices 0..3), and a large weapon (heavy).
- Pitch invariance (same yaw, pitch 0 vs ±60°).
- Side and back `forward == world up`; stowed `forward.z == cos(tilt)` and leans away from the heading.
- `right == heading.right`.
- Back boxes for `k_weapon_1..4` are strictly ordered along `right`.

**`slotSwitchProgress`**: empty `switched_at` → 1; at `switched_at` → 0; at half the duration → 0.5; at `switched_at + duration` and later → 1; strictly increasing in between.

**`crossbowSpinAngle`**: with `cooldown_remaining[slot] > spec.cooldown` (as after a switch) and `fired > 0`, the angle equals the `progress = 0` value (clamped), and it is in [0, 2π).

**`thrusterFires`**: the moved contract, all four sides, with directions on either side of each boundary; exactly on the boundary follows the documented strict inequalities.

**`armPose`** (changed parts only):
- Segment lengths == `arm.segment_length` and `segment_radius == arm.segment_radius` for every suit and phase.
- Root == `bodyPoint(arm.root)`.
- For `k_weapon` held and `k_grapple`, `armWeaponBoxPose`'s muzzle end == `firingPoint(k_right_shoulder)`.
- Existing arm-vs-capsule clearance pins are **dropped for `k_weapon` and `k_grapple` only**; they stay for grenade, protector and flag.

**`step` switch gate** (physics_world_test; derive every tick count from `suit::describe(t).slot_switch_duration / k_physics_tick_ns`):
1. Per suit: switch at T, hold fire with an automatic weapon → the first fire tick is `T + N`.
2. Press edge on each tick T..T+N−1 → never fires; a press at T+N fires.
3. In-time authored `k_fire` inside the window → verdict refused; at T+N → admitted.
4. A slot whose remaining fire cooldown is larger than N ticks → that governs.
5. A late authored switch with lag L → the first fire at `T_now + N − L` ticks (clamped at the current tick).
6. Switch then melee (E) on T+1 → the swing commits.
7. Switch then arm throw → unaffected.
8. Spawn with a weapon slot current and no switch → fires on tick 0 of the life (no delay).
9. A→B→A inside one window → A waits a full N from the second switch, not more.

Precondition violations (undefined, not tested): non-unit `aim_dir`; `FiringMount::k_count`; `SuitType::k_count`; `idleWeaponPose` on the arm slot or an empty slot; `muzzlePoint` with a melee current weapon.

**Smoke scenario** (physics_world_test or `tests/render_sim`-style, via `stepWorld` on the flat test map from `testing/net_test_util.hpp`):
1. A heavy with its default loadout switches to its large weapon and holds fire.
2. The first `k_fire` action appears exactly N ticks after the switch, and its `basis.origin` equals `muzzlePoint(author state, spawn aim)` rounded to mm, which equals `firingPoint(k_left_shoulder)`.
3. A light firing its sidearm in the same world has its origin at `firingPoint(k_hand)` of the light.

Existing suites the coder must rewrite (the coder lists them in the handover; the tester audits them against the new headers):
- `physics:weapon_pose_test` (the muzzle-outside-capsule test is **deleted**: capsule clipping is accepted)
- `physics:weapon_shape_test` and `physics:thruster_layout_test` (their surviving contracts move to the modelling and pose tests)
- `pose:weapon_parts_test`, `pose:weapon_motion_test`, `pose:arm_pose_test`
- the switch-and-fire-same-tick cases in `physics:physics_world_test` and `projectile_test`
- any `game_server_test`, `flag_step_test` or tutorial test that fires within N ticks of a switch

## Playtest steps

The orchestrator copies these into PLAYTEST.md. Build with `bazel build //...` first.

1. **Hand weapons, every suit.** `./play`, local game on `testbed`. Loadout screen (N): Light, then Medium, then Heavy, each with the default loadout. Equip the small weapon, first person.
   - Correct: the weapon sits lower right, close to screen centre; the muzzle is visible; tracers start at the muzzle. A target 5–10 m away under the crosshair is hit where the crosshair is.
   - Wrong: tracers start off-screen or visibly beside the box; the heavy's box is far ahead.
   - Over-corrected: the box covers the crosshair or sits inside the view.
2. **Heavy in third person.** Same heavy, `V` to third person, fire the medium weapon.
   - Correct: the held box is at arm's reach in front of the chest, not ~1 m out (closes the ISSUES entry). Clipping into the capsule is expected and accepted.
3. **Large weapon over the shoulder.** Heavy, equip the large slot (mortar or chaingun L).
   - Correct: first person, the muzzle is top-left just beside the head, and the shot leaves there. Third person, the box rests on the left shoulder next to the head and reaches back over it.
   - Wrong: the shot leaves from far left or behind the camera.
4. **Arm railgun and grapple.** Loadout with arm item railgun, then grapple.
   - Correct: the beam or cast leaves just right of the head, slightly above eye level. The utility arm reaches the launcher; arm clipping into the capsule is accepted.
   - Wrong: the beam starts far out to the right, as before.
5. **Switch gate.** Any suit; bind or tap weapon keys quickly and fire immediately after each switch.
   - Correct: the new weapon fires as soon as its box has arrived in the hand or shoulder position, about 0.15 s. The HUD pip of the new weapon briefly shows not-ready.
   - Wrong: a shot leaves mid-swing from the idle position, or switching feels sluggish (well above 0.2 s).
   - Over-corrected: every switch costs a noticeable pause before firing.
   - Also check that melee (E) and grenades (G) right after a switch are not delayed.
6. **Idle weapons.** Third person, all suits.
   - Correct: sidearm upright at the right hip, melee at the left hip, small/medium in the back stack above the back jet, heavy's large weapon tilted behind the left shoulder. Nothing clips the back jet flame badly (compare `stack_a_back_clearance_jet.sh`).
7. **Network.** `./play --host` on one machine, `./play --connect IP` on the other. Each player fires every weapon class.
   - Correct: the other player's tracers start at that player's muzzle position as seen, and no shots are refused as implausible (no rubber-banding of shots).
8. **2D slice view.** Toggle the slice view; fire hand and shoulder weapons.
   - Correct: shots start at the suit's silhouette, with no visible jump on the first frame.

For the art critic: re-shoot `weapons_a_heavy_default.sh`, `weapons_e_disc_l_first_person.sh`, `weapons_f_shotgun_first_person.sh`, `weapons_c_chaingun_l.sh`, `arm_b_railgun_fire_third_person.sh`, `arm_c_railgun_fire_side.sh`, `arm_d_grapple_line.sh`, `arm_j_railgun_idle_side.sh`, `stack_a_back_clearance_jet.sh`, `thruster_a_idle.sh`. The thruster scene must look unchanged; the others show the new positions. If a scene selects a slot and fires within 150 ms, move its fire action later by at least 150 ms; the scene must still show a shot.

## Sequencing

Each step builds and passes `bazel test //...` on its own. Commit per step.

1. **Common units and suit data.**
   - Add `MilliMeterI32` and `DegreeI32`.
   - Switch `SuitDescription::height`/`radius` to `MilliMeterI32` and add `slot_switch_duration` (all 150 ms, plus the static_assert).
   - Fix every compile break; grep and fix every integer-division hazard on `.radius`/`.height` `numerical_value_in`.
   - No behaviour change: `replay_test` and the determinism tests stay green unmodified.
2. **Arm throw timing to game.** Move `k_arm_throw_swing_ns`/`k_arm_throw_return_ns` and the static_assert into `unbound/game/arm.hpp`. `physics/weapon_shape.hpp` includes it for now. Adjust includes and `BUILD` deps.
3. **Create `//unbound/modelling`.**
   - `:frame_offset`, `:weapon` and `:suit` with every table and lookup in Design, with the new firing numbers. Nothing reads them yet.
   - The two tests; the `dependency_rules.txt` line `modelling -> common`; assertion 8 in `check_structural_deps.sh`.
4. **Weapon geometry onto modelling.**
   - Delete from `physics/weapon_shape.hpp` everything that moved: the extents, parts, part types, barrel radius and counts. Remove `chaingunRingRadiusMm`; `muzzlePoint` temporarily uses `weaponMuzzleOffset(...).up` for the same value.
   - From `pose/weapon_parts.hpp`, delete `k_weapon_part_max`, `crossbowLimbCount` and `k_grapple_launcher_half_extents_mm`.
   - Point physics, pose and render at `modelling:weapon` (`weaponFrameVec` for conversions; `roll` to radians in `weaponPartPoses`).
   - Add the rules `physics -> modelling`, `pose -> modelling`, and the render edges the build needs.
   - The drawn result changes only by sub-mm rounding.
5. **Suit geometry onto modelling (no weapon mounts yet).**
   - `eyeHeightMm` reads modelling; delete `k_first_eye_offset_mm`.
   - Delete `physics/thruster_layout.hpp`; add `pose/thruster_firing.hpp`; `render/entity_effects.cpp` draws from `suitThrusters`.
   - `pose/arm_pose.hpp` reads `ArmGeometry` (`armKeyframeScale`); delete `k_arm_segment_length_mm`/`k_arm_segment_radius_mm`.
   - `weaponPose`'s back mount reads the back-thruster top from modelling until step 6 replaces it.
   - Move `thruster_layout_test`'s contracts to `suit_geometry_test` and a new `pose:thruster_firing_test`.
   - Visually unchanged except for rounding.
6. **Firing and idle positions** (the gameplay-visible change).
   - Rewrite `physics/weapon_pose.hpp` per the API sketch (`firingPoint`, `firingMountForSlot`, `firingWeaponPose`, the new `heldWeaponPose`/`muzzlePoint`/`throwOrigin`/`grappleMuzzlePoint`); delete `WeaponMount`, `weaponPose` and `suitOffsetScale`.
   - Move `slotSwitchProgress` to `pose/weapon_motion.hpp`, still on 15 ticks via `slot_switch_duration`, which equals it.
   - Reimplement `idleWeaponPose` from idle positions; delete `idleMount`/`idleMountForSlot` from pose.
   - Delete `physics/weapon_shape.hpp` (only `k_slot_switch_ticks` should be left; its readers switch to `slot_switch_duration`).
   - Update `arm_pose.hpp`'s held `k_weapon`/`k_grapple` targets.
   - Rewrite the suites listed in the Test contract; drop the arm-capsule pins for `k_weapon`/`k_grapple` only.
   - Tighten `dependency_rules.txt` if an old edge disappeared.
7. **Switch gate.**
   - Raise the cooldown in `step` after the recovery loop.
   - Update the Doxygen of `step`, `AgentSlots::switched_at` and `cooldown_remaining`; clamp `crossbowSpinAngle` progress.
   - Update the tests that fired within N ticks of a switch; add the switch-gate tests and the smoke scenario. Check the scene scripts named under Playtest.

Parallelism: steps 1–3 touch disjoint files from 4–7 only partially; run the plan serially. It **cannot** run in parallel with any plan touching `unbound/common/suit`, `src/unbound/physics/{weapon_pose,weapon_shape,thruster_layout,suit,physics_world,state}*`, `src/unbound/pose/*`, or `src/unbound/render/entity_effects*`. The follow-up body-model plan builds on step 5's `modelling:suit` and must start after this plan merges.

## Out of scope / follow-ups

- **PLAN (next): suit body model.** Primitive body (limbs and joints as capsules and orbs, torso blocks, head orb, neck cylinder, feet) as data in `modelling:suit`, drawn in both backends instead of the capsule. Re-place the thrusters and the utility arm root on it; revisit capsule clipping of the arm and held weapons. To be planned directly after this one (developer, 2026-09-27).
- Configurable handedness or firing positions (`mirroredAcrossRight` is the hook; the wire already carries every origin).
- Remaining floats in `//unbound/common` (mass, air_drag, weapon and projectile radii) → ISSUES.
- Switch-gating late authored fires, together with NEXT--2's event rework.
- Chaingun barrels spinning during a switch (cosmetic).
- The throwing arm's return trajectory and the throw origin (NEXT--3 "final minor point").

## Open questions

None. Decisions recorded, 2026-09-27, developer:
- The body model is a separate plan, drafted next.
- The switch time gates firing.
- `height`/`radius` become integer in this plan.
- The sidearm uses the right-hand position (CSV).
- A firing position is where the round leaves, and the weapon is aligned to it.
- Capsule clipping is accepted.
- The firing numbers are the table as proposed.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (CSV row, today's value converted, the developer-approved table, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; no include cycle (`modelling` depends on common only; physics, pose and render depend on it; no reverse edge).
- [x] Simulation invariants hold: `stepWorld` stays pure and deterministic (the gate is a function of state and tick); authoritative state stays fixed-point; the only time math is `now - switched_at` (a duration) against a duration.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
