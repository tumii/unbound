# PLAN-visual-fidelity-weapons-arm: distinct weapon mocks, remote heading on the wire, back-stack clearance, throwing arm

Status: in progress (coder live, night 2026-09-06)
Backlog source: developer's request in the planning session 2026-09-06 (no backlog file; quoted verbatim below)
Concept sources: `csvs/unbound - weapons - public summary.csv` rows "(small),3-barrel chaingun", "(medium),5-barrel chaingun, increased spinup", "(large),pair of two 4-barrel chainguns in one chassis, increased spinup", "shuriken launcher,disc projectile (straight trajectory, medium+ velocity)"; `csvs/unbound - armors - public summary.csv` rows "commonalities,... the multi-functional 3rd arm(-array)", "general,... there is one major (main-) arm at the top of the array (between upper shoulders)", "main arm,has approximately the same size as a normal arm. hand actuator interchangable (arm-slot) but by default a multifunctional 'hand' that can toss grendes/grab the flag"; `csvs/unbound - gunplay.csv` row "the arm slot,your armor is equipped with a multi-function arm, usually used to toss grenades".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The developer's request, verbatim:

> Generate a plan to improve visual fidelity:
> - weapon mocks shall be visually more distinct: shotgun shall be 2 blocks next to each other (double barrel), chain gun shall be a short block with 3 cylinders, rotating around their middle (5 for medium, 2x for heavy), disc launcher is a flat long box, projectiles shall be discs (flat cylinders), not balls (here only the size of both the barrel and the disc increase with m/l)
> - fix the issue that other players model do not track their heading (I think currently, it is only shown correctly when they are shooting)
> - fix the issue that the weapons stored on the back of the model sometimes clip with the main booster jet
> - add simple model for throwing arm: 2 linked capsules originating between the shoulders (or where that would be if we had a model rather than a capsule) that does a throwing motion over the right shoulder when a grenade is tossed (windup is time for it to snake back, throwing on release, then going back to folded idle position.

Decisions taken with the developer 2026-09-06: chaingun L is two clusters of four barrels (the CSV row); the disc's drawn radius is 100/130/160 mm for s/m/l and **every** disc's physics radius becomes 160 mm; the back stack is raised above the back thruster (not split); chaingun barrels spin only while the slot is cycling.

## Goal

Players can tell a shotgun from a chaingun from a disc launcher at a glance, in first person and on other players, and a remote player's body, weapon and thrusters face where that player is looking instead of where it happens to be drifting. The grenade toss gets a readable body motion (the CSV's main utility arm) so a throw is announced before it lands. This is TARGET.md's "first impressions" work on the render working horse: no gameplay change except the disc hitbox the developer asked for.

## Scope

- In:
  - `PlayerState` carries the input's `view_yaw`/`view_pitch` (copied by `step()`, on the wire); both renderers aim a remote agent's weapon boxes, thrusters and arm from it. The velocity proxies (`aimDirFromVelocity` in `renderer3d_impl.cpp`, `weaponAimDirFromVelocity` in `render/renderer.hpp`) are deleted.
  - `render/thruster_layout` moves to `physics/thruster_layout.hpp` (header-only data leaf in `//src/unbound/physics:types`) so `weapon_pose.hpp` can read the back thruster's placement; the back stack stands above the back thruster sphere plus a gap.
  - Weapons are drawn as **parts** (boxes and cylinders in the weapon's own frame): shotgun = two blocks side by side; chaingun s/m/l = short block + 3 / 5 / 2×4 barrel cylinders that spin about their cluster axis while the slot is cycling; disc launcher s/m/l = one flat long box, flatter than today, growing with size. Every other weapon keeps its single box.
  - `ProjectileKind::k_disc` is drawn as a flat cylinder (3D), radius 100/130/160 mm by the launching weapon's size; its physics radius becomes 160 mm for all three.
  - A two-segment throwing arm (`physics/arm_pose.hpp`, pure) rooted between the shoulders on the back, driven by `arm_charge_ns`/`arm_cooldown_remaining`: snakes back during the windup, throws over the right shoulder to `throwOrigin` on release, folds back to idle. Drawn in 3D (cylinders + spheres) and 2D (rects + hand circle), for the ego (every view) and remotes.
  - New render primitive: `buildCylinder` + `EntityRenderer::addOrientedCylinder`.
  - `tools/scene_viewer`: `--weapons` override so every weapon can be screenshotted without a personal config; checked-in scenes for the reviewer.
- Out (non-goals and follow-ups):
  - No spinup mechanic in the sim (CSV "spinup 0.25 s" is not implemented; the barrel spin is presentation from the existing cooldown).
  - No grenade drawn in the hand during the windup; no flag/ball `ArmItem` poses (post-v0).
  - The minimap's remote heading stays the velocity proxy (`overview/overview.hpp`); switching it to `view_yaw` is a one-line follow-up for ISSUES.
  - The 2D backend keeps drawing projectiles as circles/swept capsules; only the 3D backend draws discs.
  - The heavy's held box floating ~1 m ahead in third person (ISSUES "A Heavy's held weapon floats") is untouched.
  - The thruster near-white palette note (ISSUES "Art-critic one-liners") is untouched.
  - Bots (`spawnBots`) send `view_yaw = 0` and therefore face world +x when idle, exactly as the velocity proxy showed them at rest. Giving bots a heading is not this plan.

## Current state

- `physics/weapon_shape.hpp` (`:types`): `weaponBoxHalfExtents(WeaponType)` (one box silhouette per weapon), `WeaponMount`, `heldMount`/`idleMount`, every eye-frame constant (`k_hand_muzzle_*`, `k_shoulder_muzzle_*`, `k_throw_origin_*`, `k_side_mount_gap_mm`, `k_back_mount_offset_extra_mm = 60 mm`, `k_back_mount_spacing_mm = 100 mm`, `k_melee_pivot_below_eye_mm`, `k_slot_switch_ticks`).
- `physics/weapon_pose.hpp` (header-only, `:types`): `WeaponBoxPose{center, forward, right, up, half_extents}`, `detail::aimBasis`/`headingBasis`, `eyePoint`, `suitOffsetScale`, `weaponPose(state, aim_dir, slot, mount)` — the back branch puts the box at `capsule_center - horizontal * (r + 60 mm) + right * (slot_index - 3) * 100 mm`, standing (`forward = world_up`), z-centred on the capsule centre — `heldWeaponPose`, `idleWeaponPose`, `muzzlePoint`, `throwOrigin` (eye + f·(700 fwd, 350 right, 200 up)), `slotSwitchProgress`, `blendWeaponPose`, `meleeSwingProgress`, `meleeBladePose`, `weaponBoxPoses(state, aim_dir)` (the one iteration both renderers draw). STATUS "Models v2".
- `physics/state.hpp`: `PlayerState` has `arm_charge_ns`, `arm_cooldown_remaining`, `melee_swing_yaw` (a `uint16` view yaw already on the wire) and no view angles; `PlayerInputState` has `view_yaw` (uint16 turns) and `view_pitch` (int16, clamped ±16384). `physics_world.cpp` `step()` copies `input.view_yaw` into `melee_swing_yaw` on a commit (line ~1340) and assembles `out` at ~1410; `heldInput` keeps `view_yaw`/`view_pitch`. `stepArm` (physics_world.hpp, pure): `arm_charge_ns` grows from the commit tick to ≥ `k_arm_spinup_ns` (500 ms, `physics/constants.hpp`), launch resets it to 0 and sets `arm_cooldown_remaining = weaponSpec(WeaponType::k_arm_throw).fire_cooldown` (1 s); charge and cooldown are never both positive. STATUS "The arm slot".
- `sync/serialization.cpp` `putPlayer`/`getPlayer` (field order ends `... melee_cooldown_remaining, melee_swing_yaw, spawn_hold_remaining_ns`), `k_snapshot_format_version = 16` in `serialization.hpp`. `putI16`/`Reader::i16` exist.
- `render/thruster_layout.{hpp,cpp}` (`render:thruster_layout`, deps core + physics:types, namespace `unbound::render`): `ThrusterSide`, `ThrusterSpec{offset_fraction, radius_fraction, flames, side}`, `thrusterLayout(SuitType)` (function-static tables; first entry is the back thruster at `offset_fraction = (0, -0.8, -0.2)`, `radius_fraction` 0.40/0.45/0.50 for light/medium/heavy), `thrusterFires`. `thruster_layout_test.cc` (7 tests). Consumed only by `render/entity_effects.cpp`.
- `render/entity_effects.{hpp,cpp}` (`render:entity_effects`): `addSkiingGlow`, `addThrusters(renderer, map, state, view_yaw_rad, body, effect)`, `addMeleeSwing`, `addWeaponBoxes(renderer, state, aim_dir, color_for_weapon)`.
- `render/entity_renderer.{hpp,cpp}` (`render:entity_renderer`): shared unit meshes (capsules per suit, sphere, box, cone) uploaded once; `addSphere`, `addOrientedBox` (non-uniform scale, separate normal matrix, handedness fix), `addOrientedCone`/`addTranslucentOrientedCone` (basis from an arbitrary perpendicular pair). No unit-testable seam (needs `SDL_GPUDevice`).
- `render/primitives.{hpp,cpp}` (`render:primitives`, pure): `buildCapsule`, `buildUvSphere`, `buildBoxMesh`, `buildCone`; `primitives_test.cc` pins counts, radii, normals, winding, invalid params.
- `render/renderer3d_impl.cpp`: `aimDirFromLook(yaw, pitch)` (ego), `aimDirFromVelocity(state)` (remotes, lines ~76–89); the agent loop (~690–750) calls `addThrusters(..., remote_yaw, ...)`, `addMeleeSwing`, `addWeaponBoxes`; `drawProjectiles` (~780) draws the tracer streak (translucent spheres) and an opaque head sphere of `physicsPropertiesForProjectile(p.kind).radius_mm`.
- `render/renderer.{hpp,cpp}` + `renderer2d_impl.cpp` (2D): `weaponAimDirFromWorldPoint` (ego), `weaponAimDirFromVelocity` (remotes, called at `renderer2d_impl.cpp:196`), `drawWeaponBoxRect` (a pose's forward×up rect projected onto the slice), `drawWeaponBoxes`, `drawPlayer(..., aim_dir, ...)`, `drawProjectiles`. `renderer_test.cc` has five `weaponAimDirFromVelocity` tests (lines ~400–455).
- `physics/projectile.hpp` `DiscProjectile::k_radius_mm = 130 mm`; `physics/projectile_properties.hpp` row `k_disc {130 mm, 6 kg, 0, 1e-8/mm, false}`; `projectile_test.cc:1020` pins 130. `ProjectileState` carries `weapon` (the launching `WeaponType`) and `velocity`. Owner self-collision grace (`k_owner_collision_grace`) already covers a round that overlaps its firer at spawn.
- `tools/scene_viewer/scene_script.{hpp,cpp}`: `--suit`, `--loadout default|1..9` (personal config), `--camera front|side|back|top|first|third`, `--distance`, `--size`, `--at`, `--do <action>@<ms>` with kinds `fire`, `fire_hold:<ms>`, `throw` (one-tick `throw_held`, launches when the charge reaches spinup), `throw_hold:<ms>`, `switch:<slot>`, `look:<yaw>:<pitch>`, `jet:<ms>`, `thrust_z:u|d:<ms>`, `move`, `ski`, `jump`, `dash`. `defaultLoadout` covers only pistol, shotgun, chaingun_s, disc_s/m, mortar. Checked-in scenes in `tools/scene_viewer/scenes/`.
- ISSUES: "Weapon-box follow-ups (a)" (aim on the wire) — this plan closes it; "Modelled thrusters" STATUS note "Remote agents' thrust direction and yaw are the velocity proxy" — the yaw half is closed here (thrust direction is still `debug.thrust_accel`, not replicated; remotes' flames keep pointing down).

## Design

### Modules touched, dependency direction

| Change | Files | Target | New edges |
|---|---|---|---|
| view angles on the wire | `physics/state.hpp`, `physics/physics_world.cpp`, `sync/serialization.{hpp,cpp}`, `physics/weapon_pose.hpp` (`aimDirFromYawPitch`, `aimDirFromViewAngles`) | existing | none |
| thruster table to physics | `physics/thruster_layout.hpp` (new, header-only, namespace `unbound`), `physics/thruster_layout_test.cc`; delete `render/thruster_layout.{hpp,cpp}`, `render/thruster_layout_test.cc`, the `render:thruster_layout` target and its `scripts/dependency_rules.txt` lines (`render:thruster_layout -> core`, `render:thruster_layout -> physics`, `render:entity_effects -> render:thruster_layout`) | `//src/unbound/physics:types` | none (physics → core already allowed) |
| back stack raise | `physics/weapon_shape.hpp` (`k_back_mount_thruster_gap_mm`), `physics/weapon_pose.hpp` (back branch), `weapon_pose_test.cc` | existing | `weapon_pose.hpp` includes `physics/thruster_layout.hpp` (same target) |
| weapon parts | `physics/weapon_shape.hpp` (`WeaponPartShape`, `WeaponPart`, `weaponParts`, `chaingunBarrelCount`, `discRenderRadiusMm`, `k_disc_half_thickness_fraction`), `physics/weapon_pose.hpp` (`WeaponPartPose`, `WeaponPartPoses`, `weaponPartPoses`, `chaingunSpinAngle`), `render/entity_effects.cpp`, `render/renderer.cpp` | existing | none |
| cylinder primitive | `render/primitives.{hpp,cpp}` (`buildCylinder`), `render/entity_renderer.{hpp,cpp}` (`addOrientedCylinder`) | existing | none |
| disc projectile | `physics/projectile.hpp` + `projectile_properties.hpp` (radius 160), `render/disc_pose.{hpp,cpp}` (new `render:disc_pose`, member of `render:common`), `render/disc_pose_test.cc`, `render/renderer3d_impl.cpp` | new `render:disc_pose` | rules: `render:disc_pose -> core`, `render:disc_pose -> physics`, `render:common -> render:disc_pose`, `render:backend_3d -> render:disc_pose` |
| arm | `physics/weapon_shape.hpp` (arm constants), `physics/arm_pose.hpp` (new, header-only, `:types`), `physics/arm_pose_test.cc`, `render/entity_visual_tuning.hpp` (`k_arm_darken_scale`), `render/entity_effects.{hpp,cpp}` (`addArm`), `render/renderer.{hpp,cpp}` (`drawArm`), `renderer3d_impl.cpp`, `renderer2d_impl.cpp` | existing | none |
| scene viewer | `tools/scene_viewer/scene_script.{hpp,cpp}`, `scene_script_test.cc`, `scene_viewer.cpp`, `tools/scene_viewer/scenes/weapons_*.sh`, `arm_*.sh`, `stack_*.sh` | existing | none |

Data/algorithm split: `weapon_shape.hpp` and `thruster_layout.hpp` are constexpr data (plus the one predicate `thrusterFires`, kept beside its table as today); `weapon_pose.hpp`, `arm_pose.hpp`, `disc_pose.hpp` are the algorithms. Render code stays untyped: `entity_effects.cpp` converts `Vec3<Length>` at its edge as it does today.

Threads: none of this touches the sim thread's structure; `step()` gains two field copies. Render-side code is per-frame stateless (no accumulators): the barrel spin and the arm phase are functions of `PlayerState` alone, so a joined client and the host draw the same thing.

Wire format: `PlayerState` gains `view_yaw` (u16) and `view_pitch` (i16) after `melee_swing_yaw`; `k_snapshot_format_version` 16 → 17. No back-compat reader (GUIDELINES). No config keys, no key bindings, no map-format change.

### Numbers (every constant with its source)

| Constant | Value | Where | Source |
|---|---|---|---|
| `DiscProjectile::k_radius_mm` and the `k_disc` properties row | 160 mm (was 130) | `physics/projectile.hpp`, `projectile_properties.hpp` | developer 2026-09-06: "all have the 160 mm hitbox" |
| `discRenderRadiusMm(WeaponType)` | s 100, m 130, l 160 mm; any other weapon 160 (= the physics radius) | `weapon_shape.hpp` | developer 2026-09-06 |
| `k_disc_half_thickness_fraction` | 0.12 (× render radius: 12/16/19 mm half thickness) | `weapon_shape.hpp` | engineering choice: a "flat cylinder" that still shows an edge from the side |
| disc launcher envelopes | s (90, 22, 200), m (105, 27, 250), l (120, 32, 300) | `weaponBoxHalfExtents` | draft "flat long box"; lengths +20/+20/+20 mm and heights roughly halved from today's (90,40,180)/(105,45,230)/(120,50,280); s<m<l in every component kept |
| shotgun parts | two boxes, half (25, 45, 110) mm at offsets x = ±32 mm (14 mm gap); envelope unchanged (60, 50, 110) | `weaponParts` | draft "2 blocks next to each other" |
| chaingun_s parts | block half (60, 60, 80) at z = −120; 3 barrels: cylinder radius 14, half length 120, at z = +80, ring radius 30, angles 90°, 210°, 330°; cluster axis (0, 0) | `weaponParts` | CSV "3-barrel chaingun"; envelope (60, 60, 200) unchanged, barrel tips at z = 200 = the muzzle |
| chaingun_m parts | block half (70, 70, 100) at z = −160; 5 barrels radius 14, half 160, at z = +100, ring 40, angles 90° + k·72° | `weaponParts` | CSV "5-barrel chaingun"; envelope (70, 70, 260) unchanged |
| chaingun_l parts | block half (110, 75, 120) at z = −200; two clusters at x = ±55, each 4 barrels radius 14, half 200, at z = +120, ring 34, angles 45° + k·90° | `weaponParts` | CSV "pair of two 4-barrel chainguns in one chassis"; envelope (110, 75, 320) unchanged; outer reach 55+34+14 = 103 ≤ 110 |
| `chaingunBarrelCount` | s 3, m 5, l 4 (per cluster); 0 otherwise | `weapon_shape.hpp` | CSV rows above |
| barrel spin period | `chaingunBarrelCount(w) × weaponSpec(w).fire_cooldown` (s 200 ms, m 250 ms, l 160 ms) | derived in `chaingunSpinAngle` | engineering choice: one barrel step per shot, so the barrel that fired is always "up" again after one cooldown |
| `k_back_mount_thruster_gap_mm` | 40 mm | `weapon_shape.hpp` | engineering choice (same size as `k_side_mount_gap_mm`) |
| back stack bottom | `thruster_top_z + gap`, where `thruster_top_z = capsule_center_z + back.offset_fraction.z × half_segment + back.radius_fraction × r` | `weaponPose` | draft "clip with the main booster jet"; fits under the capsule top for every suit (heavy + mortar: bottom 1410, top 2130 < 2200 mm) |
| `k_arm_segment_length_mm` | 600 mm × `suitOffsetScale` | `weapon_shape.hpp` | engineering choice: 2L (1200 light / 2800 heavy) ≥ the root-to-`throwOrigin` distance (≈1120 light / ≈2480 heavy) so the release pose reaches |
| `k_arm_segment_radius_mm` | 40 mm × `suitOffsetScale` | `weapon_shape.hpp` | CSV "approximately the same size as a normal arm" |
| `k_arm_hand_radius_scale` | 1.4 (× segment radius) | `weapon_shape.hpp` | engineering choice: the manipulator reads as a hand |
| `k_arm_hand_idle_fraction` | (0.25, −0.35, −0.60) in (right, forward, up) units of L | `weapon_shape.hpp` | draft "folded idle position": hand tucked down along the pack |
| `k_arm_hand_windup_fraction` | (0.70, −0.90, 0.90) | `weapon_shape.hpp` | draft "snake back": behind and above the right shoulder |
| `k_arm_elbow_hint` | (0.6, −0.2, 0.8), normalised in code | `weapon_shape.hpp` | engineering choice: elbow bends out-right and up, over the shoulder |
| `k_arm_throw_swing_ns` | 120 ms | `weapon_shape.hpp` | engineering choice; melee swing is 250 ms, a toss is faster |
| `k_arm_throw_return_ns` | 300 ms | `weapon_shape.hpp` | engineering choice; swing + return = 420 ms < the 1 s reload, so the arm is folded before the next commit can start |
| `k_arm_darken_scale` | 0.8 (body colour × 0.8 for segments and joints) | `render/entity_visual_tuning.hpp` | engineering choice (thruster bodies use 0.7; the arm sits between body and thruster) |
| `buildCylinder` unit mesh | radius 1 mm, half length 1 mm, `k_capsule_segments` | `entity_renderer.cpp` | same scheme as the unit cone |
| `k_snapshot_format_version` | 17 | `sync/serialization.hpp` | wire-layout change |

### Geometry conventions

- **Weapon frame**: `WeaponBoxPose`'s `(right, up, forward)`; a part `offset` is `right·x + up·y + forward·z`. A cylinder part's axis is `forward`; its `half_extents` are `(radius, radius, half_length)`.
- **Barrel spin**: a spinning part's `offset` is rotated about the axis through `spin_axis_offset` parallel to `forward` by `chaingunSpinAngle` (right-hand rule about `forward`), before adding `pose.center`.
- **Envelope rule**: `weaponParts(type)` returns an **empty** span for every weapon that is one plain box (melee, pistol, thumper, ball launcher, grenade launchers, mortar, disc launchers). `weaponPartPoses` then emits exactly one box part equal to the given pose (so `meleeBladePose`'s stretched blade and a swap blend stay correct without the parts table knowing about them).
- **Disc axis**: with `v = velocity`, `up = (0,0,1)`: `|v| < 1 mm/s` → axis `up`; else `v̂`, and if `|v̂.z| > k_weapon_pose_near_vertical_dot` → axis `(1,0,0)`; else `axis = normalize(up − v̂ (up·v̂))` (the disc plane contains the flight direction and is as flat as possible).
- **Arm body frame**: root `R = capsule_center + world_up × half_segment − heading.horizontal × r` (the back surface at the top of the straight section — CSV "at the top of the array (between upper shoulders)"), with `heading = detail::headingBasis(aim_dir)`; frame `right = heading.right`, `forward = heading.horizontal`, `up = world_up`. `half_segment = (suitHeightMm − 2r)/2`.
- **Arm IK**: given `R`, hand `H`, segment length `L`: `d = |H − R|`; if `d > 2L` the hand is pulled in to `R + d̂·2L` (documented clamp); `M = (R+H)/2`, `h = sqrt(max(L² − (d/2)², 0))`, `n = hint − d̂ (hint·d̂)` normalised (hint = `k_arm_elbow_hint` expressed in the body frame; if `|n| < 1e-6` use `world_up`, then `(1,0,0)`), `E = M + n·h`.
- **Arm timeline** (`armMotion`): `arm_charge_ns > 0` → `k_windup`, progress `clamp(charge / k_arm_spinup_ns, 0, 1)` (holding past spinup stays cocked at 1); else `arm_cooldown_remaining > 0` with `elapsed = reload − cooldown_remaining` (`reload = weaponSpec(k_arm_throw).fire_cooldown`): `elapsed < swing` → `k_throw`, progress `elapsed / swing`; `elapsed < swing + return` → `k_return`, progress `(elapsed − swing) / return`; else `k_idle`; else `k_idle` (progress 0). Hand targets: idle `H_idle = R + L·idle_fraction`, windup `lerp(H_idle, H_wind, smoothstep(p))`, throw `lerp(H_wind, H_rel, p)` with `H_rel = throwOrigin(state, aim_dir)`, return `lerp(H_rel, H_idle, smoothstep(p))`. `smoothstep(p) = p²(3 − 2p)`.

### 3D drawing

- `addWeaponBoxes`: for every `weaponBoxPoses` entry, `weaponPartPoses(pose, weapon, chaingunSpinAngle(state, slot))`; boxes via `addOrientedBox`, cylinders via `addOrientedCylinder(center, forward, radius, half_length, color)`. Colour per slot unchanged (`weaponColor`).
- `drawProjectiles`: `radius_mm = p.kind == k_disc ? discRenderRadiusMm(p.weapon) : physics radius` for both streak and head; the head of a `k_disc` is `addOrientedCylinder(head, disc.axis, disc.radius, disc.half_thickness, color)` instead of `addSphere`.
- `addArm(renderer, state, aim_dir, body_color, effect_color)`: cylinders `R→E`, `E→H` of `segment_radius`, spheres at `R` and `E` of `segment_radius`, all `body_color × k_arm_darken_scale`; sphere at `H` of `segment_radius × k_arm_hand_radius_scale` in `effect_color`. Called after `addWeaponBoxes` for remotes and for the ego whenever `ego_has_body` (every view mode, like the boxes).
- Remote agents: `aim = aimDirFromViewAngles(agent.state)`; thrusters get `yawFromQuantum(agent.state.view_yaw)`. The ego keeps `aimDirFromYawPitch(s.look_heading_yaw, s.look_view_pitch)` (the local, zero-latency look); `renderer3d_impl.cpp`'s private `aimDirFromLook` is replaced by the shared function.

### 2D drawing

- `drawWeaponBoxes` iterates the same `weaponPartPoses`; every part (cylinders included) draws through `drawWeaponBoxRect` using its `half_extents.y`/`.z` (a cylinder's bounding rect).
- `drawArm(renderer, camera, slice, state, aim_dir, body_color, effect_color)`: the two segments as rects of half width `segment_radius` around the projected `R→E`, `E→H` lines, the hand as a full-circle `appendArcFan` (0 → 2π) of the hand radius, colours as in 3D. Called from `drawPlayer` for every agent.
- Remotes: `aimDirFromViewAngles(agent.state)` replaces `weaponAimDirFromVelocity` at `renderer2d_impl.cpp:196`; `weaponAimDirFromVelocity` and its five tests are deleted. The ego keeps `weaponAimDirFromWorldPoint`.

### Scene viewer

`--weapons <token>[,<token>]…` (1–5 `weaponConfigToken`s in `InventorySlot` order; missing trailing slots are `none`) replaces the loadout's weapons after `--loadout` is applied; `parseSceneArgs` rejects an unknown token (`"unknown weapon 'x'"`), more than five (`"--weapons: at most 5 slots"`), and a set for which `validateLoadout(Loadout{suit, weapons})` is false (`"--weapons do not fit suit <suit>"`). `SceneScript` gains `std::optional<std::array<WeaponType, k_inventory_slot_count>> weapons`.

### Public API sketch

```cpp
// physics/state.hpp -- PlayerState, after melee_swing_yaw
    /// The input's view angles at this tick (`PlayerInputState::view_yaw`/`view_pitch`, same
    /// units), copied verbatim by step() -- including for a held body, via heldInput -- so every
    /// client draws a remote agent's weapon, thrusters and arm facing where it looks (the
    /// renderers' `aimDirFromViewAngles`). Authoritative, rides the wire, never read by the sim.
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;

// sync/serialization.hpp
inline constexpr std::uint8_t k_snapshot_format_version = 17;
// getPlayer: `view_pitch` outside [-k_pitch_quarter_turn_units, +k_pitch_quarter_turn_units]
// throws std::runtime_error("deserialize: view_pitch out of range"), like the other range checks.

// physics/thruster_layout.hpp (moved from render/, namespace unbound, header-only)
/// \brief Which world-space axis, if any, can turn a thruster off ... (doc unchanged)
enum class ThrusterSide : std::uint8_t { k_none, k_left, k_right, k_down };
/// \brief One thruster's placement and firing rule ... (doc unchanged)
struct ThrusterSpec { Vec3<double> offset_fraction; double radius_fraction = 0.0; int flames = 0; ThrusterSide side = ThrusterSide::k_none; };
/// \brief The thrusters of `suit` ... (doc unchanged: light 3, medium 5, heavy 5; first entry is the
///   back thruster, `side == k_none`). Now constexpr over `inline constexpr std::array` tables.
[[nodiscard]] constexpr std::span<ThrusterSpec const> thrusterLayout(SuitType suit);
/// \brief (doc unchanged)
[[nodiscard]] constexpr bool thrusterFires(ThrusterSide side, Vec3<double> const& t, Vec3<double> const& right);

// physics/weapon_shape.hpp -- additions
/// \brief `weaponPose`'s back mount: the gap between the back thruster sphere's top
///   (`thrusterLayout(suit)[0]`, physics/thruster_layout.hpp) and the lowest box face.
inline constexpr MilliMeterF64 k_back_mount_thruster_gap_mm = 40.0 * mm;

/// \brief A weapon part's solid: a box (half extents along right/up/forward) or a cylinder whose
///   axis is the weapon's `forward` (`half_extents = (radius, radius, half_length)`).
enum class WeaponPartShape : std::uint8_t { k_box, k_cylinder };

/// \brief One solid of a weapon in the weapon's own frame (`WeaponBoxPose`'s right/up/forward):
///   `offset` is the part centre from the envelope centre; `spins` marks a chaingun barrel, whose
///   `offset` `weaponPartPoses` rotates about the line through `spin_axis_offset` parallel to
///   `forward` by the spin angle.
struct WeaponPart {
    WeaponPartShape shape = WeaponPartShape::k_box;
    Vec3<Length> offset{};
    Vec3<Length> half_extents{};
    bool spins = false;
    Vec3<Length> spin_axis_offset{};
};

/// \brief Upper bound of `weaponParts(...).size()` over every weapon (chaingun L: 1 block + 8
///   barrels).
inline constexpr std::size_t k_weapon_part_max = 9;

/// \brief The parts of `type` (Design "Numbers" table): shotgun two boxes side by side, chaingun
///   s/m/l a block plus 3/5/2x4 spinning barrel cylinders; EMPTY for every other weapon,
///   meaning "one box, the envelope as posed" (`weaponPartPoses`). Every part lies inside the
///   envelope `weaponBoxHalfExtents(type)` (barrels: ring radius + barrel radius + cluster offset
///   <= half width/height; the barrel tips sit exactly at `+half_extents.z`, the muzzle).
[[nodiscard]] constexpr std::span<WeaponPart const> weaponParts(WeaponType type);

/// \brief Barrels per cluster: chaingun s 3, m 5, l 4; 0 for every other weapon.
[[nodiscard]] constexpr int chaingunBarrelCount(WeaponType type);

/// \brief The drawn radius of a `k_disc` launched by `weapon`: 100 / 130 / 160 mm for the s/m/l
///   disc launcher, 160 mm (the physics radius) for any other weapon. Never above the physics
///   radius.
[[nodiscard]] constexpr MilliMeterF64 discRenderRadiusMm(WeaponType weapon);

/// \brief A drawn disc's half thickness as a fraction of its drawn radius.
inline constexpr double k_disc_half_thickness_fraction = 0.12;

/// \brief Arm segment length / radius for a Light; multiplied by `suitOffsetScale(suit)`.
inline constexpr MilliMeterF64 k_arm_segment_length_mm = 600.0 * mm;
inline constexpr MilliMeterF64 k_arm_segment_radius_mm = 40.0 * mm;
/// \brief Hand sphere radius as a multiple of the segment radius.
inline constexpr double k_arm_hand_radius_scale = 1.4;
/// \brief Hand keyframes in the arm's body frame (right, forward, up), in units of the segment
///   length, relative to the root: folded idle and fully wound up (behind/above the right shoulder).
inline constexpr Vec3<double> k_arm_hand_idle_fraction{0.25, -0.35, -0.60};
inline constexpr Vec3<double> k_arm_hand_windup_fraction{0.70, -0.90, 0.90};
/// \brief Elbow bend direction hint in the body frame (normalised by `armPose`).
inline constexpr Vec3<double> k_arm_elbow_hint{0.6, -0.2, 0.8};
/// \brief Throw swing (windup pose -> release) and return (release -> idle) durations after a
///   launch; their sum is below the arm's reload so the arm is idle before the next commit.
inline constexpr NanosecondI64 k_arm_throw_swing_ns = 120'000'000 * ns;
inline constexpr NanosecondI64 k_arm_throw_return_ns = 300'000'000 * ns;

// physics/weapon_pose.hpp -- additions and the changed back branch
/// \brief The unit aim direction of `(yaw, pitch)` radians: `(cos p cos y, cos p sin y, sin p)`
///   -- the formula `render/camera3d.hpp`'s camera basis and the first-person camera use.
[[nodiscard]] inline Vec3<double> aimDirFromYawPitch(double yaw_rad, double pitch_rad);

/// \brief `aimDirFromYawPitch(yawFromQuantum(state.view_yaw), pitchFromQuantum(state.view_pitch))`
///   -- a remote agent's authoritative aim for every presentation pose.
[[nodiscard]] inline Vec3<double> aimDirFromViewAngles(PlayerState const& state);

/// \brief `weaponPose` -- \detail for `k_back` changes to: the box stands (`forward = world_up`)
///   behind the spine at `radius + k_back_mount_offset_extra_mm`, laterally at
///   `(slot_index - 3) * k_back_mount_spacing_mm` along `right`, and its LOWEST face sits
///   `k_back_mount_thruster_gap_mm` above the back thruster sphere's top: `center.z =
///   capsule_center.z + back.offset_fraction.z * half_segment + back.radius_fraction * radius +
///   gap + half_extents.z`, with `back = thrusterLayout(suit)[0]` and `half_segment =
///   (suitHeightMm - 2 radius) / 2`. For every suit and every weapon `validateLoadout` lets it
///   carry, the box top stays below the capsule top (`feet.z + suitHeightMm`).

/// \brief One posed part: its solid kind and the world pose of that solid (for a cylinder:
///   `pose.forward` is the axis, `half_extents = (radius, radius, half_length)`).
struct WeaponPartPose { WeaponPartShape shape; WeaponBoxPose pose; };

/// \brief A fixed-capacity list of posed parts (no allocation in the pose path).
struct WeaponPartPoses { std::array<WeaponPartPose, k_weapon_part_max> parts{}; std::size_t count = 0; };

/// \brief The parts of `type` placed in `envelope`'s frame: each part's centre is
///   `envelope.center + right*o.x + up*o.y + forward*o.z` with `o` the part's `offset` (rotated
///   by `spin_rad` about the line through `spin_axis_offset` parallel to `forward`, right-hand
///   rule, when `spins`), basis = the envelope's, half extents = the part's. When
///   `weaponParts(type)` is empty the result is exactly one `k_box` part equal to `envelope`.
///   `count` equals `weaponParts(type).size()` or 1.
/// \pre `envelope`'s axes are unit and mutually orthogonal (as `weaponBoxPoses` yields).
[[nodiscard]] inline WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope, WeaponType type, double spin_rad);

/// \brief Barrel spin angle in radians for the weapon in `slot`: 0 unless the weapon is a chaingun
///   AND `state.slot_cooldown_remaining[slot] > 0` (the slot is cycling); then
///   `2*pi * ((toNanos(state.timestamp) mod period) / period)` with `period =
///   chaingunBarrelCount(w) * toNanos(weaponSpec(w).fire_cooldown)` -- one barrel step per shot.
///   Pure; in [0, 2*pi).
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double chaingunSpinAngle(PlayerState const& state, InventorySlot slot);

// physics/arm_pose.hpp (new, header-only, :types)
/// \brief Where the arm is in its throw cycle (Design "Arm timeline").
enum class ArmPhase : std::uint8_t { k_idle, k_windup, k_throw, k_return };

/// \brief Phase plus progress within it, in [0, 1]; `progress` is 0 for `k_idle`.
struct ArmMotion { ArmPhase phase = ArmPhase::k_idle; double progress = 0.0; };

/// \brief The arm's phase from `state` alone: `arm_charge_ns > 0` -> `k_windup` with
///   `clamp(charge / k_arm_spinup_ns, 0, 1)` (charge wins if a cooldown is also positive); else
///   `arm_cooldown_remaining > 0` -> with `elapsed = weaponSpec(k_arm_throw).fire_cooldown -
///   arm_cooldown_remaining`: `k_throw` (`elapsed / k_arm_throw_swing_ns`) while `elapsed <
///   swing`, `k_return` (`(elapsed - swing) / k_arm_throw_return_ns`) while `elapsed < swing +
///   return`, else `k_idle`; else `k_idle`. Pure.
[[nodiscard]] inline ArmMotion armMotion(PlayerState const& state);

/// \brief The two-segment arm in world space: `root` on the back between the shoulders, `elbow`,
///   `hand`, and the segment radius (`k_arm_segment_radius_mm * suitOffsetScale`).
struct ArmPose { Vec3<Length> root; Vec3<Length> elbow; Vec3<Length> hand; Length segment_radius; };

/// \brief The arm's pose for `state` at aim `aim_dir` (Design "Arm body frame" / "Arm IK" / "Arm
///   timeline"): root = capsule centre + world_up * half_segment - heading * radius; hand from the
///   phase's keyframes (idle/windup fractions in the body frame, `throwOrigin(state, aim_dir)` at
///   release); elbow by two-link IK with `L = k_arm_segment_length_mm * suitOffsetScale`.
/// \pre `aim_dir` is a unit vector.
/// \detail Invariants: `|elbow - root| == L` and `|hand - elbow| == L` (1e-6 relative) whenever
///   the target hand is within `2L` of the root; a farther target is pulled onto the sphere of
///   radius `2L` (then elbow = midpoint). `k_idle` hand = `root + L * k_arm_hand_idle_fraction`
///   (body frame); `k_windup` at progress 1 = `root + L * k_arm_hand_windup_fraction`;
///   `k_throw` at progress 1 = `throwOrigin(state, aim_dir)` (reachable for every suit and
///   aim). Pure.
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, Vec3<double> const& aim_dir);

// render/disc_pose.hpp (new, render:disc_pose, pure)
/// \brief A drawn disc: centre (the projectile's current position -- the caller substitutes its
///   sub-tick head), unit `axis` (the disc normal), drawn radius and half thickness in mm.
struct DiscPose { Vec3<double> center_mm; Vec3<double> axis; double radius_mm; double half_thickness_mm; };

/// \brief The disc for `p` (Design "Disc axis"): axis = world up when `|velocity| < 1 mm/s`,
///   world +x when `|v_hat.z| > k_weapon_pose_near_vertical_dot`, else `normalize(up - v_hat
///   (up . v_hat))`; `radius_mm = discRenderRadiusMm(p.weapon)`, `half_thickness_mm =
///   k_disc_half_thickness_fraction * radius_mm`. Pure; defined for every `p` (kind is not
///   checked -- the caller only asks for `k_disc`).
[[nodiscard]] DiscPose discPose(ProjectileState const& p);

// render/primitives.hpp
/// \brief A closed cylinder mesh on the z axis: radius `radius_mm`, spanning
///   `z in [-half_length_mm, +half_length_mm]`, `segments` sides, hard edges (side quads with
///   radial normals `normalize(x, y, 0)`, two cap fans with normals (0,0,+-1), no shared
///   vertices between side and caps). Closed form: `vertices = 4*segments + 2*(segments + 1)`,
///   `triangles = 2*segments + 2*segments` (`indices = 12*segments`). Outward CCW winding.
/// \pre `radius_mm > 0`, `half_length_mm > 0`, `segments >= 3` -- returns an empty mesh otherwise.
[[nodiscard]] MeshData buildCylinder(float radius_mm, float half_length_mm, int segments);

// render/entity_renderer.hpp
/// \brief Submits an OPAQUE cylinder of `radius_mm` about `axis` (unit length, either sign),
///   spanning `center_mm +- axis * half_length_mm` (weapon barrels, arm segments, discs).
/// \detail The shared unit cylinder mesh (`buildCylinder(1, 1, k_capsule_segments)`) is placed by
///   a basis whose +z column is `axis * half_length_mm` and whose other two columns are an
///   orthonormal pair perpendicular to it scaled by `radius_mm` (built like `addOrientedCone`'s,
///   right-handed by construction); the normal matrix is the separately derived inverse-transpose
///   as for `addOrientedBox`. `radius_mm <= 0`, `half_length_mm <= 0` or a non-unit/zero `axis`
///   (|axis| outside [0.999, 1.001]) is ignored.
void addOrientedCylinder(Vec3 const& center_mm, Vec3 const& axis, double radius_mm, double half_length_mm, SDL_FColor const& color);

// render/entity_effects.hpp
/// \brief `addWeaponBoxes` -- \detail gains: every slot's box is expanded through
///   `weaponPartPoses(pose, weapon, chaingunSpinAngle(state, slot))`; `k_box` parts go to
///   `addOrientedBox`, `k_cylinder` parts to `addOrientedCylinder(center, forward, half_extents.x,
///   half_extents.z, colour)`.
/// \brief The throwing arm (`physics/arm_pose.hpp`'s `armPose(state, aim_dir)`): cylinders
///   root->elbow and elbow->hand plus spheres at root and elbow, all of `segment_radius`, in
///   `body_color` scaled by `k_arm_darken_scale`; the hand sphere (`segment_radius *
///   k_arm_hand_radius_scale`) in `effect_color`. Drawn in every phase (the idle arm is part of the
///   silhouette). From state alone, so a joined client draws a remote throw identically.
/// \pre `aim_dir` is a unit vector.
void addArm(unbound::render3d::EntityRenderer& entity_renderer, unbound::PlayerState const& state,
            unbound::Vec3<double> const& aim_dir, SDL_FColor body_color, SDL_FColor effect_color);

// render/entity_visual_tuning.hpp
constexpr double k_arm_darken_scale = 0.8;

// render/renderer.hpp (2D)
// `weaponAimDirFromVelocity` is DELETED. `drawPlayer`'s \detail gains "and the arm (`drawArm`)".
/// \brief The 2D arm: the two segments of `armPose(state, aim_dir)` as slice-projected rects of
///   half width `segment_radius`, the hand as a filled circle of `segment_radius *
///   k_arm_hand_radius_scale`; colours as the 3D `addArm`.
void drawArm(SDL_Renderer* renderer, Camera const& camera, Slice const& slice, PlayerState const& state,
             Vec3<double> const& aim_dir, SDL_FColor const& body_color, SDL_FColor const& effect_color);

// tools/scene_viewer/scene_script.hpp
    /// `--weapons a,b,c[,d[,e]]`: `weaponConfigToken`s in `InventorySlot` order, the rest `k_none`,
    /// replacing the loadout's weapons after `--loadout`; `parseSceneArgs` requires
    /// `validateLoadout(Loadout{suit, weapons})`. `nullopt` = the loadout's own weapons.
    std::optional<std::array<WeaponType, k_inventory_slot_count>> weapons;
```

## Acceptance criteria

- `PlayerState` has `view_yaw`/`view_pitch`; `step()` sets them from the (possibly held) input every tick; they survive `serializeWorldState`/`deserializeWorldState`; `k_snapshot_format_version == 17`; an out-of-range pitch byte pair throws.
- `renderer3d_impl.cpp` contains no `aimDirFromVelocity` and no private `aimDirFromLook`; remotes' boxes, thrusters and arm use `aimDirFromViewAngles` / `yawFromQuantum(view_yaw)`; the ego still uses the local look. `render/renderer.hpp` has no `weaponAimDirFromVelocity`; `renderer2d_impl.cpp` uses `aimDirFromViewAngles` for remotes.
- `render/thruster_layout.*` and the `render:thruster_layout` target no longer exist; `physics/thruster_layout.hpp` is in `//src/unbound/physics:types`, namespace `unbound`, constexpr tables; `scripts/dependency-graph.sh --check` passes with the three rules lines removed and the four `disc_pose` lines added.
- For every suit and every back-mounted weapon, `idleWeaponPose(...).center.z − half_extents.z ≥ thruster_top_z + 40 mm` and `center.z + half_extents.z ≤ feet.z + suitHeightMm`; lateral placement and the distance behind the spine are unchanged.
- `weaponParts`: shotgun 2 boxes, chaingun_s 4 parts (1 box + 3 cylinders), chaingun_m 6, chaingun_l 9, every other weapon 0; every part inside its envelope; barrel tips at `+half_extents.z`.
- `weaponPartPoses` on a single-box weapon returns the envelope pose unchanged (`count == 1`, `shape == k_box`); on a chaingun with `spin_rad = 2π/N` the barrel set maps onto itself (as a set of centres, 1e-6).
- `chaingunSpinAngle` is 0 for non-chainguns and for an idle slot; strictly in `[0, 2π)`; advances by `2π / barrels` per `fire_cooldown` of that weapon.
- Disc launcher envelopes are (90, 22, 200) / (105, 27, 250) / (120, 32, 300) mm; `DiscProjectile::k_radius_mm` and the properties row are 160 mm; `discRenderRadiusMm` is 100/130/160 for s/m/l and 160 otherwise.
- `discPose` follows the axis rule above; the 3D head of a `k_disc` is an `addOrientedCylinder`, its streak uses the render radius.
- `buildCylinder` matches its closed form, radii, cap z, unit outward normals, CCW winding and rejects invalid params; `EntityRenderer::addOrientedCylinder` exists and is used by barrels, discs and the arm.
- `armMotion`/`armPose` behave per the API sketch: idle when `charge == 0 && cooldown == 0`; windup progress tracks `charge / 500 ms` and clamps at 1; after a launch the phase is `k_throw` for 120 ms, `k_return` for the next 300 ms, then `k_idle`; segment lengths hold; the throw-end hand equals `throwOrigin` for every suit and every axis-aligned aim.
- The arm is drawn in 3D for remotes and for the ego in every view mode (`ego_has_body`), and in 2D from `drawPlayer`.
- `scene_viewer --weapons` parses, validates against the suit and applies; the six scenes listed under Playtest exist, are executable, and follow the existing scene-file header convention.
- `bazel test //...` green; `tools/format_and_tidy.sh` clean; no new `//` comment blocks (GUIDELINES: Doxygen, no inline comments).

## Test contract

What must NOT be tested: the numeric values of any `k_*` tuning constant (gap sizes, part offsets, keyframe fractions, durations, darken scales, disc thickness fraction); `EntityRenderer` (no seam); exact pixel output; the barrel angle at a particular timestamp beyond the step-per-shot property.

- **`step()` view angles** (`physics_world_test.cc`): input yaw/pitch (0; 0), (12345; −16384), (65535; 16384) → the output state carries them verbatim; a held body (`spawn_hold_remaining_ns > 0`) also carries them; two consecutive ticks with different inputs update. Nothing else in the output changes when only `view_pitch` changes and the constraint is CLAMPED (the sim ignores it there).
- **Serialization** (`serialization_test.cc`): `ViewAnglesSurviveASnapshot` (yaw 40000, pitch −1000 round-trip); `ViewPitchOutOfRangeThrows` (forge a buffer with pitch 16385 → `std::runtime_error`); `StaleFormatVersionThrows` keeps working at 16 vs 17.
- **`aimDirFromYawPitch` / `aimDirFromViewAngles`** (`weapon_pose_test.cc`): (0, 0) → (1, 0, 0); (π/2, 0) → (0, 1, 0); (0, π/2) → (0, 0, 1); result unit length for a grid of angles; `aimDirFromViewAngles` equals `aimDirFromYawPitch(yawFromQuantum, pitchFromQuantum)` of the state's fields.
- **`thrusterLayout` / `thrusterFires`** (moved `physics/thruster_layout_test.cc`): the seven existing tests unchanged in substance; add `TablesAreConstexpr` (a `static_assert` on `thrusterLayout(SuitType::k_heavy).size() == 5`).
- **Back mount** (`weapon_pose_test.cc`): replace `BackMountsAreThreeSlotsWithTheMediumOnTheSpine` with: lateral offsets still (−100, 0, +100) mm along `right`, spine distance still `r + 60 mm`; for every suit × every weapon that suit's `defaultLoadout` carries plus, for the heavy, every `WeaponType` except `k_arm_throw`/`k_none`: `bottom ≥ thruster_top + 40 mm` and `top ≤ feet.z + suitHeightMm`. Boundary: the heavy mortar (the tallest stack) fits.
- **`weaponParts` / `chaingunBarrelCount` / `discRenderRadiusMm`** (`weapon_shape_test.cc`): part counts per weapon (2 / 4 / 6 / 9 / 0); every part's `|offset| + half extents` inside the envelope per axis (for spinning parts, the ring radius + barrel radius + |spin_axis_offset| against half width and half height); barrel tip `offset.z + half_extents.z == envelope.z`; `chaingunBarrelCount` 3/5/4/0; `discRenderRadiusMm` 100/130/160 for s/m/l, 160 for `k_pistol` and `k_none`, and `≤ physicsPropertiesForProjectile(k_disc).radius_mm` for every weapon. `DiscLauncherFamilyStrictlyIncreases…` and the other existing pins stay.
- **`weaponPartPoses`** (`weapon_pose_test.cc`): single-box weapon → `count 1`, pose identical to the envelope (a stretched melee blade pose keeps its half extents); shotgun with an identity basis at the origin → two boxes at x = ±32 mm; chaingun_s at spin 0 → one barrel centre at `up * 30 mm + forward * 80 mm`; spin `2π/3` maps the 3 barrel centres onto the same set; chaingun_l spin `π/2` maps the 8 barrel centres onto the same set and the block does not move; a rotated envelope basis (forward = +y) places parts in that frame.
- **`chaingunSpinAngle`** (`weapon_pose_test.cc`): pistol slot → 0; chaingun with cooldown 0 → 0; chaingun with cooldown > 0 → in `[0, 2π)`; advancing `timestamp` by `fire_cooldown` advances the angle by `2π / barrels` (mod 2π) for s, m and l; `timestamp` at a multiple of the period → 0.
- **`discPose`** (`disc_pose_test.cc`): velocity (1000, 0, 0) → axis (0, 0, 1); (0, 0, 1000) → axis (1, 0, 0); (1000, 0, 1000) → axis ⟂ velocity, unit, positive z; zero velocity → axis (0, 0, 1); radius 100/130/160 by `p.weapon`; half thickness = 0.12 × radius; centre = `p.position`.
- **`buildCylinder`** (`primitives_test.cc`, mirroring `BuildConeTest`): counts closed form for segments 3 and 16; every side vertex at exact radius; cap vertices at z = ±half; normals unit, side normals horizontal and radial, cap normals ±z; CCW from outside (signed-volume / face-normal agreement as the existing tests do); no orphan/out-of-range indices; invalid params (radius 0, half length −1, segments 2) → empty.
- **`armMotion`** (`arm_pose_test.cc`): all-zero state → idle/0; charge 250 ms → windup/0.5; charge 500 ms and 900 ms → windup/1; charge 0, cooldown = reload → throw/0; cooldown = reload − 60 ms → throw/0.5; cooldown = reload − 120 ms → return/0; cooldown = reload − 270 ms → return/0.5; cooldown = reload − 420 ms → idle; cooldown 1 ns → idle; charge 10 ms **and** cooldown 500 ms → windup (charge wins).
- **`armPose`** (`arm_pose_test.cc`): for every suit at feet (0,0,0) aiming +x: root = `(−r, 0, capsule_center_z + half_segment)`; idle hand = root + L·(idle fraction expressed through `detail::headingBasis(aim)`: `right`·0.25 + `horizontal`·(−0.35) + world_up·(−0.60)); windup progress 1 → root + L·windup fraction the same way; throw progress 1 → `throwOrigin(state, aim)` (light, medium, heavy; aims ±x, ±y, straight up, straight down); `|elbow − root| == |hand − elbow| == L` in every phase at progress ∈ {0, 0.25, 0.5, 1}; `|hand − root| ≤ 2L` always (the clamp is only observable through this bound — no state can put a keyframe out of reach, so no test constructs one); `segment_radius = 40 mm × suitOffsetScale`; the pose is finite for a vertical aim.
- **`parseSceneArgs --weapons`** (`scene_script_test.cc`): `--weapons melee,pistol,chaingun_m` → slots 0..2 set, 3..4 `k_none`; six tokens → error containing "at most 5"; `--weapons melee,pistol,mortar --suit light` → error containing "do not fit"; unknown token → error containing the token; absent flag → `nullopt`.
- **Smoke** (`render/weapon_presentation_snapshot_test.cc`, extend): build a `WorldState` with a heavy holding `chaingun_l` mid-cooldown, `view_yaw = yawToQuantum(π/2)`, `arm_cooldown_remaining = reload − 60 ms`; serialize/deserialize; assert that `weaponPartPoses(weaponBoxPoses(state, aimDirFromViewAngles(state))[current], w, chaingunSpinAngle(state, current))` and `armPose(state, aimDirFromViewAngles(state))` are identical before and after the round trip, and that the held box's `forward` is (0, 1, 0).

## Playtest steps

The orchestrator runs the scene viewer outside the sandbox (`bazel build //tools/scene_viewer` then the scene scripts; STATUS "Scene viewer"). New scenes (heavy, `--size 1280x720`):

1. `scenes/weapons_a_heavy_default.sh`: `--suit heavy --camera side --distance 3000 --at 300 --do switch:1@0` — the held shotgun shows two separate blocks; the back stack (chaingun_s, disc_m, mortar) sits above the back thruster sphere with visible daylight between. Wrong: a single box; boxes overlapping the sphere. Over-corrected: boxes above the capsule top.
2. `scenes/weapons_b_chaingun_m_firing.sh`: `--suit heavy --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l --camera front --distance 2500 --at 400,430 --do switch:3@0 fire_hold:1000@100` — a short block with five barrels on a ring; the two shots (30 ms apart) show the barrel ring rotated by a visible fraction (one shot = 72°, 30 ms ≈ 43°). Wrong: barrels static across the two shots.
3. `scenes/weapons_c_chaingun_l.sh`: same weapons, `--camera front --at 400 --do switch:4@0 fire_hold:1000@100` — two clusters of four barrels side by side in one block.
4. `scenes/weapons_d_disc_l_flight.sh`: `--suit heavy --weapons melee,pistol,disc_launcher_s,disc_launcher_m,disc_launcher_l --camera side --distance 6000 --at 300,600 --do switch:4@0 fire@100` — the held launcher is a flat long box; the round in flight is a flat disc seen edge-on (thin), 160 mm radius; from `--camera top` (second run) it is a full circle.
5. `scenes/arm_a_throw.sh`: `--suit heavy --camera back --distance 3500 --at 100,350,600,660,800,1100 --do throw@100` — 100: arm folded on the back between the shoulders; 350: half wound, hand rising behind the right shoulder; 600: fully cocked; 660: hand over the right shoulder toward the front-right; 800: returning; 1100: folded again. Run once more with `--camera side`. Wrong: arm through the head, hand not reaching the front at 660, arm jumping at 600 or 1020.
6. `scenes/stack_a_back_clearance_jet.sh`: `--suit heavy --camera back --distance 3500 --at 500 --do jet:1000@0 thrust_z:u:1000@0` — flames go down from the outlets, the stack sits above the thruster; no box intersects a cone.

By hand (only a human can confirm):

7. Remote heading: `./play --host` in one window, `./play --connect 127.0.0.1` in another, both in 3D third person. Turn the joined player in place (no movement): on the host's screen its held weapon, arm and thruster bodies turn with it within a snapshot's delay. Move sideways while looking forward: the weapon keeps pointing where the player looks, not along the travel direction. Wrong: the model faces +x or the travel direction. Repeat in 2D (`view_mode` side) for the box orientation.
8. Throw feel in first person: press F (`bind_throw`) once — the arm appears top-right, cocks back out of view, then snaps forward past the top-right corner as the grenade leaves; hold F longer than 0.5 s — the arm stays cocked until release. Over-corrected: the arm blocks the crosshair.
9. Disc hitbox: with a disc launcher, shots that visibly graze a capsule's edge now hit (160 mm); note anything that feels like a phantom hit.

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green.

1. `render/primitives`: `buildCylinder` + tests. `EntityRenderer`: unit cylinder mesh + `addOrientedCylinder` (no callers yet).
2. Move `thruster_layout` to `physics/thruster_layout.hpp` (header-only constexpr, namespace `unbound`), move the test, repoint `entity_effects.cpp` (BUILD deps: `//src/unbound/physics:types` already present), delete the render target, edit `scripts/dependency_rules.txt`, run `scripts/dependency-graph.sh --check`.
3. View angles: `state.hpp` fields, `step()` copies, `serialization` v17 + range check + tests, `aimDirFromYawPitch`/`aimDirFromViewAngles` + tests, `physics_world_test` pin. (No renderer change yet — the velocity proxies still compile.)
4. Renderers read the wire aim: 3D remotes + ego refactor, 2D remotes; delete `aimDirFromVelocity`, `weaponAimDirFromVelocity` and its five tests.
5. Back stack: `k_back_mount_thruster_gap_mm`, `weaponPose` back branch, replace the pinned test.
6. Weapon parts: `weapon_shape.hpp` data (`WeaponPart`, `weaponParts`, `chaingunBarrelCount`, flatter disc envelopes) + tests; `weaponPartPoses`, `chaingunSpinAngle` + tests; `addWeaponBoxes` (3D) and `drawWeaponBoxes` (2D) draw parts.
7. Disc: physics radius 160 (+ `projectile_test` pin), `discRenderRadiusMm`, `k_disc_half_thickness_fraction`, `render/disc_pose` target + tests + rules lines, `drawProjectiles` head/streak.
8. Arm: constants in `weapon_shape.hpp`, `physics/arm_pose.hpp` + tests, `k_arm_darken_scale`, `addArm` (3D) + call sites (remotes, ego), `drawArm` (2D) from `drawPlayer`; extend the presentation snapshot smoke test.
9. Scene viewer `--weapons` + tests + `scene_viewer.cpp` apply; add the six scene scripts.

Parallelism: steps 1, 2 and 3 are mutually independent (disjoint files) and can run in parallel; 4 needs 3; 5 needs 2; 6 needs 1 and 5; 7 needs 1; 8 needs 1, 3 and 5; 9 needs 6–8 only for the scenes to be meaningful. Conflicts with other plans: any plan touching `sync/serialization.*` (format version), `physics/physics_world.cpp`'s `out` assembly, `renderer3d_impl.cpp`'s agent loop or `render/renderer.{hpp,cpp}` must land before or after this one, not alongside.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`render:disc_pose` is a new `render:common` member with the same edges as `melee_trail`; `thruster_layout` moves down the graph; `weapon_pose.hpp` → `thruster_layout.hpp` is inside `physics:types`).
- [x] Simulation invariants in GUIDELINES.md hold: `step()` gains two verbatim field copies from the input (pure, deterministic, fixed-point untouched); the disc radius is a table constant; every presentation function is a pure function of `PlayerState`/`ProjectileState`; render code stays untyped at the `entity_effects.cpp` edge.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Checks the planner could not do: the fit numbers for the raised stack (heavy mortar top 2130 < 2200 mm; light chaingun_m top 1340 < 1800 mm) and the arm reach (2L vs. the root-to-throw-origin distance) were computed by hand from `suit.hpp`/`weapon_shape.hpp`, not executed — the pinned tests in the contract verify them. `addOrientedCylinder` has no unit seam (ISSUES "Weapon-box follow-ups (c)"); the scenes are its check.
