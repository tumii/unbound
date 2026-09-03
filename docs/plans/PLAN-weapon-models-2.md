# PLAN-weapon-models-2: mounts per weapon class, viewport-invariant muzzle, melee swing with trail, swap animation, silhouettes and bullet colours

Status: ready
Backlog source: docs/backlog/improve-weapon-models.md
Concept sources: `csvs/unbound - armors - public summary.csv` rows "utility arm / main arm — has approximately the same size as a normal arm ... by default a multifunctional 'hand' that can toss grenades", "arm array — the upper pairs work as weapon slots. when weapon is inactive they hold it on the armors back ... when active the gun is held such that the human arms can aim it", "melee weapon — is attached to left arm such that it can be drawn at any time", "side arm — is attached to right arm with some mechanic that can snap it into the right hand at any time"; `csvs/unbound - weapons - public summary.csv` rows "melee weapons are mounted to left arm, always ready", "side arms are mounted to the right arm, always ready", "shotgun — heavy fast projectiles (fixed spread pattern), singleshot", "light pistol — small fast projectile", "(large) pair of two 4-barrel chainguns in one chassis"; `csvs/unbound - numbers - weapons.csv` rows "pistol, sa, small projectile", "shotgun, sa, large projectile", "small chaingun, s, large projectile", "mortar, l, high-arced non-aerodynamic ... heavy armor only", "Weapon switching will be almost instantaneously"; `csvs/unbound - hud.csv` row "weapons — by default bars that show the current reload state + remaining amunition, in-hand weapon highlighted"; ISSUES "Shot origin is not viewport-relative across armours", "Melee throws a grenade" (the "no visualization" half only), "Weapon-box follow-ups".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The weapon boxes landed in PLAN-weapon-models Phase B are one pose for everything, Light-tuned, so a Heavy barely sees its gun and its shot leaves the frame at a different place than a Light's (ISSUES "Shot origin is not viewport-relative across armours"); the melee swing is an unreadable bubble arc (ISSUES "Melee throws a grenade", second half); weapon switches teleport. This plan gives every weapon class its own mount on the capsule (melee left, sidearm right, s/m in the hand, large on the shoulder, s/m/l on the back when idle), makes the muzzle and the throw origin sit at the same screen position on every suit, replaces the arc by a swept blade with a fading trail in the player's effect colour, animates the swap, and gives each weapon its own silhouette and its bullet's colour — the readable placeholder models TARGET.md's first-person play needs until asset meshes exist.

## Scope

- In:
  - `physics/weapon_shape.hpp` (new data leaf): per-`WeaponType` box half extents (silhouettes), `WeaponMount`, mount rules per `SlotCategory`, all mount offsets, `k_slot_switch_ticks`.
  - `physics/weapon_pose.hpp` rewrite: eye-relative, muzzle-anchored poses scaled per suit; `weaponBoxPoses` (every drawable box of a state, swap blend and melee sweep applied); `throwOrigin`; `blendWeaponPose`; `meleeSwingProgress` / `meleeBladePose`. `spawnThrownProjectile` spawns at `throwOrigin`.
  - `PlayerState::previous_slot` + `slot_switch_ticks` (set by `step()` on a slot change, decays, rides the wire).
  - `render/visuals.hpp` `weaponColor` = the weapon's projectile colour; `hud.cpp`'s private `weaponHudColor` retired in favour of it.
  - `render/melee_trail.hpp` (new, `render:common`, pure): the trail slabs of a swing. `EntityRenderer::addTranslucentOrientedBox`. `entity_effects` `addMeleeSwing` replaces `addMeleeWedge`; `addWeaponBoxes` draws `weaponBoxPoses`. The 2D backend mirrors both (blade + trail quads, boxes from the same poses).
- Out (non-goals and follow-ups):
  - Arm/hand geometry, capes, thrusters, any mesh beyond boxes (ISSUES "Asset meshes / skeletal animation").
  - The remote agent's aim proxy (`aimDirFromVelocity`) — unchanged, ISSUES "Weapon-box follow-ups (a)".
  - ISSUES "Fired projectile does not start at the muzzle while moving; own fire origin must be authoritative" — a step-order/netcode item, not touched here.
  - Blocking fire during the swap: switching stays instant in the sim (CSV "almost instantaneously"); the swap is presentation only.
  - Any change to melee reach, arc, damage or timing (`melee_table.hpp` untouched); a melee sound for remote swings (ISSUES "Melee leftovers").
  - The HUD's "weapons can be shown emitting their size (s/m/l)" option from `hud.csv` — dropped with the brightness ladder; may return as a config option later.
  - Editing the human-owned CSVs.

## Current state

- `physics/weapon_pose.hpp` (`physics:types`, header-only): `WeaponBoxPose{center, forward, right, up, half_extents}`, `weaponBoxHalfExtents(SlotCategory)` (s 60/60/200, m 70/70/260, l 80/80/320, sidearm 40/40/120, melee 30/30/300), `heldWeaponPose(state, aim_dir)` (box BACK face 300 mm ahead of the eye, 220 right / 260 down scaled by `suitRadiusMm(suit)/suitRadiusMm(light)`, forward NOT scaled — the Heavy's box therefore leaves the frustum: 607 mm down at 300–940 mm ahead is 33° below a 28.5° half-fov), `muzzlePoint` (front face centre), `holsteredWeaponPose(state, heading_dir, slot)` (five slots side by side behind the capsule, `forward == world_up`). Tests `physics/weapon_pose_test.cc` (6 tests, target `weapon_pose_test`, deps `:sim`).
- `physics/projectile.cpp` ~595–684 `spawnProjectileFromWeapon<Suit>(..., origin_above_eye)`: hand weapons spawn at `muzzlePoint(state, aim_direction)`; the arm (`spawnThrownProjectile`) casts from the capsule axis at half-height − `k_arm_throw_eye_inset_mm` (`constants.hpp` 225) to the capsule surface.
- `physics/state.hpp` `PlayerState`: `weapons[5]`, `current_slot`, `melee_swing_remaining_ns`, `melee_cooldown_remaining` (reset to `meleeSpec().cooldown` = 700 ms on commit, decays), `melee_swing_yaw` (u16 quantum), `dash_flash_ticks` (the precedent for a presentation counter the sim decays). `physics/physics_world.cpp` ~1227: switch is instant (`new_current_slot = input.desired_slot` when occupied); ~1332 `out.current_slot`.
- `sync/serialization.cpp` 295–307 / 331–343 `putPlayer`/`getPlayer` (`checkedInventorySlot` for `current_slot`); `serialization_test.cc` `DashFlashTicksSurvivesASnapshot`, `MeleeFieldsRoundTrip`.
- `physics/melee_table.hpp`: `MeleeSpec{range_mm 2500, half_angle_cos 0.5 (60° half angle), swing 250 ms, cooldown 700 ms}`; `physics_world.cpp` `resolveMeleeHits` tests a horizontal wedge with apex at the capsule centre.
- `render/visuals.hpp`: `colorForProjectileKind` (chaingun_round yellow 1/0.9/0.2, disc blue 0.2/0.4/1, grenade orange 1/0.55/0.1, mortar green 0.25/0.8/0.35, test_ball red), `weaponColor(WeaponType)` (own palette: grey pistol, brown shotgun, olive thumper, dim/medium/bright ladders, dark-red mortar, white melee). `render/hud.cpp` 71–85 `weaponHudColor` (per projectile kind, private), used at 239 (`naturalBarColor("arm")`), 417, 420 (`drawWeaponsElement`). The header comment of visuals.hpp explains the HUD retune as deliberate — this plan reverses that.
- `render/entity_effects.hpp/.cpp` (`:entity_effects`, deps `:camera3d :entity_renderer :entity_visual_tuning :suit_render physics:types sdl3`): `addMeleeWedge` (translucent spheres along the arc), `addWeaponBoxes(entity_renderer, state, aim_dir, color_for_weapon)`. `render/entity_visual_tuning.hpp`: `k_melee_wedge_*` (4 constants). `render/entity_renderer.hpp`: `addOrientedBox` (opaque, either handedness, non-uniform normal matrix), `addTranslucentSphere`, `m_box_mesh`, `m_translucent` list sorted back-to-front.
- `render/renderer3d_impl.cpp` 66–86 `aimDirFromLook` (ego) / `aimDirFromVelocity` (remote), 495–528 the per-agent and ego calls (`addMeleeWedge`, `addWeaponBoxes`; the ego's boxes draw in every view mode incl. first person, its capsule/wedge not in first person). `render/renderer.cpp` 556–716 (2D): `drawMeleeWedge` (fan of `SDL_Vertex` with alpha), `drawWeaponBoxRect(pose, color)` (the box's forward×up face projected onto the slice), `drawWeaponBoxes` (`slice.direction` as aim), all called from `drawPlayer`.
- `render/view_cameras.hpp` `firstPersonEyeHeightMm(suit)` = `suitHeightMm − k_first_eye_offset_mm (150)` = `physics/suit.hpp` `eyeHeightMm` (Light 1650, Medium 1850, Heavy 2050); `camera3d.hpp` `vertical_fov 1.0 rad`, `near_mm 100`; conventions z-up, yaw CCW from +x, `right = normalize(cross(forward, world_up))`. Suit radii 300 / 500 / 700 mm, heights 1800 / 2000 / 2200.
- `tools/scene_viewer` (`--suit`, `--camera first|front|...`, `--do switch:N@ms,fire@ms,throw@ms,look@ms`); runs outside the sandbox only (STATUS "Scene viewer").
- STATUS "Weapon boxes and muzzle spawn"; ISSUES "Shot origin is not viewport-relative across armours" (closed by this plan), "Melee throws a grenade" ("no visualization" half closed here; the bug half is PLAN-weapons-balance's), "Weapon-box follow-ups" (unchanged).

## Design

Modules: `physics:types` (`weapon_shape.hpp` new, `weapon_pose.hpp`, `state.hpp`), `physics:sim` (`physics_world.cpp`, `projectile.cpp`, `constants.hpp`), `sync` (`serialization.cpp`), `render:common` (`melee_trail` new, `visuals.hpp`, `entity_visual_tuning.hpp`), `render:backend_3d` (`entity_renderer`, `entity_effects`, `renderer3d_impl.cpp`), `render:backend_2d` (`renderer.cpp`), `render:hud` (`hud.cpp`). New package edges: none (`melee_trail` depends on `core` + `physics:types`, both already allowed for `render`). No config keys, no bindings, no map-format change. Wire: `PlayerState` +2 bytes (dev format, no version, no back-compat).

Threads: the sim thread writes the two new `PlayerState` fields inside `step()`; render threads read snapshots. Every pose is a pure function of `(PlayerState, aim_dir)`; no render-side memory.

### Mounts

`WeaponMount { k_hand, k_shoulder, k_left_side, k_right_side, k_back }`. Rules by the WEAPON'S own catalogue category `weaponSpec(w).slot` (a small disc launcher in a heavy's large slot is still a small weapon):

| category | idle (not `current_slot`) | held (`current_slot`) | source |
|---|---|---|---|
| melee | left side, standing | left side (same pose; a swing moves it) | armors CSV "attached to left arm" |
| sidearm | right side, standing | hand (lower right of the view) | armors CSV "attached to right arm ... snap it into the right hand" |
| small, medium | back stack, standing | hand | armors CSV "when inactive they hold it on the armors back ... when active the gun is held such that the human arms can aim it" |
| large | back stack, standing | shoulder (top-left of the view) | developer decision 2026-09-03: "only mortar/large at the shoulder" |

Throws leave from the top-right mirror of the shoulder muzzle (draft: "throws spawn from the top-right for symmetry").

### Eye-frame poses and the suit scale

`eye = feet + (0, 0, eyeHeightMm(suit))`. Aim basis as today: `right = normalize(cross(aim_dir, world_up))` (world +x when `|aim_dir.z| > k_weapon_pose_near_vertical_dot`), `up = cross(right, aim_dir)`, `forward = aim_dir`. `f = suitRadiusMm(suit) / suitRadiusMm(k_light)` (1, 5/3, 7/3).

A hand/shoulder pose is anchored at its MUZZLE: `muzzle = eye + f * (forward * F + right * R + up * U)` with the constants below; `center = muzzle − forward * half_extents.z`. Because the whole offset scales with `f`, the muzzle's direction from the eye — its screen position — is identical for every suit, and "muzzle outside the capsule" holds for every suit by similarity once it holds for Light (the Light lateral offsets below all exceed 300 mm in the straight-up/-down worst case: hand √(220²+260²) = 340, shoulder √(350²+200²) = 403). Box sizes do not scale (a weapon's size is the weapon's; developer decision 2026-09-03), so a Heavy sees the same gun 2.33× further away.

Side and back mounts use the heading frame as `holsteredWeaponPose` does today: `horizontal = normalize(aim_dir with z = 0)` (world +x when degenerate), `side_right = normalize(cross(horizontal, world_up))`, `side_left = −side_right`, box `forward = world_up` (standing), box `right = side_right`, box `up = −horizontal`. `capsule_center = feet + (0, 0, suitHeightMm/2)`.
- left side: `center = capsule_center + side_left * (suitRadiusMm + half_extents.x + k_side_mount_gap_mm)`.
- right side: mirror with `side_right`.
- back: `center = capsule_center − horizontal * (suitRadiusMm + k_back_mount_offset_extra_mm) + side_right * (slot_index − 3) * k_back_mount_spacing_mm` for `slot_index ∈ {2, 3, 4}` (small/medium/large; the centre index 3 puts the medium slot on the spine, small left of it, large right).

### Melee swing

Clock: `elapsed = meleeSpec(melee weapon).cooldown − state.melee_cooldown_remaining`; a swing is "in flight or fading" iff `melee_cooldown_remaining > 0`. `progress = clamp(elapsed / spec.swing, 0, 1)`. The blade sweeps from the LEFT end of the sim's wedge to the RIGHT end: blade yaw `a(p) = swing_yaw + half_angle − 2 * half_angle * p`, `swing_yaw = yawFromQuantum(state.melee_swing_yaw)`, `half_angle = acos(spec.half_angle_cos)`. Blade pose while `progress < 1`: `pivot = eye − (0, 0, k_melee_pivot_below_eye_mm)`, `forward = (cos a, sin a, 0)`, `right = (sin a, −cos a, 0)`, `up = (0, 0, 1)`, `half_extents = (blade half width, blade half height, range_mm / 2)`, `center = pivot + forward * range_mm / 2` — the slab spans pivot to the sim's reach, so the picture is the hit volume. At `progress == 1` the blade is back at its left-side mount.

Trail (`render/melee_trail.hpp`): `k_melee_trail_segment_count` slabs at yaws `a(q_i)`, `q_i = progress * i / N` for `i = 1..N` (only the swept part), each the blade's radial slab but `k_melee_trail_half_thickness_mm` thin, alpha `k_melee_trail_alpha * max(0, 1 − age / k_melee_trail_window_ns)` with `age = (progress − q_i) * spec.swing + max(0, elapsed − spec.swing)`. With window 400 ms > swing 250 ms the whole arc is on screen at the end of the sweep and gone by `elapsed = 650 ms < 700 ms cooldown`, so nothing pops when the cooldown expires. Colour: the agent's EFFECT colour (`RenderAgent::effect_color` / `FrameScene::ego_effect_color` — the jet/ski colour; the draft's "ego colour"). The blade itself draws in `weaponColor(k_melee)` (white), opaque.

### Swap animation

`step()`: when `new_current_slot != prev.current_slot`: `previous_slot = prev.current_slot`, `slot_switch_ticks = k_slot_switch_ticks`; otherwise `previous_slot` carried, `slot_switch_ticks = max(0, prev − 1)`. `swap_progress = 1 − slot_switch_ticks / k_slot_switch_ticks`. `weaponBoxPoses`: the current slot's box = `blendWeaponPose(idle pose, held pose, swap_progress)`; the previous slot's box (if `previous_slot != current_slot`, occupied, and `slot_switch_ticks > 0`) = `blendWeaponPose(held pose of that slot as if current, its idle pose, swap_progress)`; every other occupied slot at its idle pose; the melee slot at its blade pose while a swing is in flight. `blendWeaponPose`: lerp `center`; lerp `forward` and `right`, then `forward = normalize(forward)`, `right = normalize(right − forward * dot(right, forward))`, `up = cross(right, forward)`; if the lerped `forward` or `right` is shorter than 1e-6 (anti-parallel ends) the result takes `to`'s basis; `half_extents` from `to`. Firing during the swap is unchanged: the round leaves the final `muzzlePoint`.

### Colours

`weaponColor(t)`: `k_melee` → white (1, 1, 1); `k_none` → the fallback red; every other row → `colorForProjectileKind(weaponSpec(t).kind)` (`k_arm_throw` is therefore grenade orange). One table; `hud.cpp` converts with `IM_COL32` at the call sites and deletes `weaponHudColor`. The brightness ladder is gone; size reads from the silhouette. Update visuals.hpp's header comment (the "hud.cpp's weaponHudColor ... deliberate HUD-legibility retune" paragraph is no longer true).

### Numbers

All in `physics/weapon_shape.hpp` unless stated. Light-exact; hand/shoulder/throw offsets scale by `f`. Every value is an engineering seed unless a CSV row is named ("loose, tune by playtest").

| constant | value | source |
|---|---|---|
| `k_hand_muzzle_forward_mm / right / down` | 800 / 220 / 260 | today's 300 back-face + a 520 mm medium box; right/down unchanged from Phase B |
| `k_shoulder_muzzle_forward_mm / left / up` | 700 / 350 / 200 | 26.6° left, 16° up of the eye — inside a 16:9 frustum (44° × 28.5° half-fov); lateral 403 > 300 |
| `k_throw_origin_forward_mm / right / up` | 700 / 350 / 200 | mirror of the shoulder muzzle (draft "symmetry"); lateral 403 > 300 + grenade 70 |
| `k_side_mount_gap_mm` | 40 | box face 40 mm off the capsule surface |
| `k_back_mount_offset_extra_mm`, `k_back_mount_spacing_mm` | 60, 100 | Phase B's holster values, renamed |
| `k_slot_switch_ticks` | 15 (150 ms) | CSV "almost instantaneously" |
| `k_melee_pivot_below_eye_mm` | 400 | shoulder height under the eye; readable in first person (blade tip 17° below the eye line at reach) |
| `weaponBoxHalfExtents` (half width, half height, half length) mm | melee 15/50/350; pistol 25/35/160; shotgun 60/50/110; thumper 55/55/130; chaingun s 60/60/200, m 70/70/260, l 110/75/320; disc s 90/40/180, m 105/45/230, l 120/50/280; grenade launcher s 65/70/170, m 75/80/220, l 85/90/270; mortar 100/100/360; arm_throw and none 0/0/0 | draft "shotgun short and broad, pistol long and thin"; weapons CSV "(large) pair of two 4-barrel chainguns in one chassis" (wide); discs flat; s<m<l strictly per family |
| `render/entity_visual_tuning.hpp` `k_melee_trail_segment_count` | 12 | seed |
| `k_melee_trail_half_thickness_mm` | 8 | seed |
| `k_melee_trail_alpha` | 0.6 | seed |
| `k_melee_trail_window_ns` | 400 ms | > swing 250 ms, < cooldown 700 ms − swing (see Melee swing) |

Removed: `k_held_forward_mm`, `k_held_right_mm`, `k_held_down_mm`, `k_holster_back_offset_extra_mm`, `k_holster_spacing_mm` (weapon_pose.hpp), `k_arm_throw_eye_inset_mm` (constants.hpp, now unused), `k_melee_wedge_*` (entity_visual_tuning.hpp).

### Public API sketch

`physics/weapon_shape.hpp` (new; deps `core`, `physics/slot.hpp`, `physics/weapon_table.hpp`; data leaf, constexpr only):

```cpp
/// \brief Where a weapon box hangs on the capsule: in the hand (lower right of the first-person
///   view), on the shoulder (top left), standing at the left or right side, or standing in the
///   back stack. Which one applies is `heldMount`/`idleMount` of the weapon's own category.
enum class WeaponMount : std::uint8_t { k_hand, k_shoulder, k_left_side, k_right_side, k_back };

/// \brief Box half extents per `WeaponType` -- (half width along `right`, half height along
///   `up`, half length along `forward`), the silhouette table above. `k_arm_throw` and `k_none`
///   are never drawn and return (0, 0, 0); every other row is strictly positive in every
///   component; within each s/m/l family every component strictly increases with size.
[[nodiscard]] constexpr Vec3<Length> weaponBoxHalfExtents(WeaponType type);

/// \brief The mount of a weapon of `category` while it is the equipped slot: melee -> left side,
///   sidearm/small/medium -> hand, large -> shoulder.
[[nodiscard]] constexpr WeaponMount heldMount(SlotCategory category);

/// \brief The mount of a weapon of `category` while it is NOT the equipped slot: melee -> left
///   side, sidearm -> right side, small/medium/large -> back.
[[nodiscard]] constexpr WeaponMount idleMount(SlotCategory category);

/// \brief Ticks `PlayerState::slot_switch_ticks` starts at on a slot change (15 = 150 ms).
inline constexpr std::uint8_t k_slot_switch_ticks = 15;
// plus the k_* offsets of the Numbers table, each with a \brief naming the frame it lives in.
```

`physics/state.hpp` additions to `PlayerState` (after `current_slot`):

```cpp
/// The slot equipped before the most recent slot change (equal to `current_slot` until the
/// first change). Presentation reads it for the swap animation; the sim never branches on it.
/// Authoritative, rides the wire.
std::uint8_t previous_slot = 0;
/// Ticks left of the swap animation: set to `k_slot_switch_ticks` on the tick `current_slot`
/// changes, decremented by 1 per tick down to 0 otherwise. Presentation only, like
/// `dash_flash_ticks`. Authoritative, rides the wire.
std::uint8_t slot_switch_ticks = 0;
```

`physics/weapon_pose.hpp` (rewritten; `WeaponBoxPose` unchanged):

```cpp
/// \brief The suit's eye point: `feet + (0, 0, eyeHeightMm(state.suit_type))`.
[[nodiscard]] inline Vec3<Length> eyePoint(PlayerState const& state);

/// \brief The eye-frame offset scale for a suit: `suitRadiusMm(suit) / suitRadiusMm(k_light)`
///   (1 for Light, 5/3 Medium, 7/3 Heavy). Every hand/shoulder/throw offset is multiplied by it
///   so a muzzle sits at the same screen position on every suit.
[[nodiscard]] constexpr double suitOffsetScale(SuitType suit);

/// \brief The box pose of the weapon in `slot` hung on `mount`, ignoring swaps and swings.
/// \pre `aim_dir` is a unit vector; `state.weapons[slot] != WeaponType::k_none` (an empty slot's
///   pose is meaningless -- callers skip it; the function still returns a finite pose with zero
///   half extents).
/// \detail Hand and shoulder: muzzle-anchored in the aim frame per the "Eye-frame poses" section
///   (`center = muzzle - forward * half_extents.z`, `forward = aim_dir`). Left/right side and
///   back: standing (`forward = world_up`) in the heading frame of `aim_dir`'s horizontal
///   component (world +x when that is degenerate), placed as the "Mounts" section states; `slot`
///   only matters for `k_back` (its lateral index). Pure; either handedness may come out.
[[nodiscard]] inline WeaponBoxPose weaponPose(PlayerState const& state, Vec3<double> const& aim_dir,
                                              InventorySlot slot, WeaponMount mount);

/// \brief `weaponPose` of the equipped weapon at `heldMount(weaponSpec(currentWeapon(state)).slot)`
///   -- the pose the muzzle is read from, unaffected by any swap in flight.
/// \pre `aim_dir` is a unit vector; `state.current_slot < k_inventory_slot_count`.
[[nodiscard]] inline WeaponBoxPose heldWeaponPose(PlayerState const& state, Vec3<double> const& aim_dir);

/// \brief `weaponPose` of `slot` at its `idleMount`.
/// \pre As `weaponPose`.
[[nodiscard]] inline WeaponBoxPose idleWeaponPose(PlayerState const& state, Vec3<double> const& aim_dir,
                                                  InventorySlot slot);

/// \brief Where a fired round spawns: `heldWeaponPose(...).center + forward * half_extents.z`,
///   i.e. `eye + suitOffsetScale * (hand or shoulder muzzle offset)`. Outside the firer's own
///   capsule for every suit and every aim direction (the Light lateral offsets exceed the Light
///   radius in the straight-up/-down worst case; other suits follow by similarity).
/// \pre As `heldWeaponPose`; `currentWeapon(state)` is a projectile weapon (not `k_melee`/`k_none`).
[[nodiscard]] inline Vec3<Length> muzzlePoint(PlayerState const& state, Vec3<double> const& aim_dir);

/// \brief Where a thrown item spawns: `eye + suitOffsetScale * (forward * k_throw_origin_forward_mm
///   + right * k_throw_origin_right_mm + up * k_throw_origin_up_mm)` in the aim frame -- the
///   top-right mirror of the shoulder muzzle. At least `suitRadiusMm + 70 mm` from the capsule
///   axis in the straight-up/-down worst case (a grenade's own radius clears the body).
/// \pre `aim_dir` is a unit vector.
[[nodiscard]] inline Vec3<Length> throwOrigin(PlayerState const& state, Vec3<double> const& aim_dir);

/// \brief Fraction of the swap animation elapsed: `1 - slot_switch_ticks / k_slot_switch_ticks`,
///   so 0 on the tick of the switch and 1 (idle) when `slot_switch_ticks == 0`.
[[nodiscard]] constexpr double slotSwitchProgress(PlayerState const& state);

/// \brief `from` at `t == 0`, `to` at `t == 1`, in between a lerp of `center` and of the
///   `forward`/`right` axes re-orthonormalised (`forward` normalised, `right` made orthogonal to
///   it and normalised, `up = cross(right, forward)`); `half_extents` are `to`'s. `t` is clamped
///   to [0, 1]. If a lerped axis is shorter than 1e-6 (anti-parallel ends) the basis is `to`'s.
///   The result's axes are always unit length and mutually orthogonal.
[[nodiscard]] inline WeaponBoxPose blendWeaponPose(WeaponBoxPose const& from, WeaponBoxPose const& to, double t);

/// \brief Progress of the melee swing in flight or fading, per the "Melee swing" section:
///   `nullopt` when `state.melee_cooldown_remaining <= 0`, else `clamp((cooldown - remaining) /
///   swing, 0, 1)` with `cooldown`/`swing` from `meleeSpec` of the weapon in the melee slot.
[[nodiscard]] inline std::optional<double> meleeSwingProgress(PlayerState const& state);

/// \brief The blade slab at swing `progress` in [0, 1]: horizontal, yaw
///   `melee_swing_yaw + half_angle - 2 * half_angle * progress` (left end at 0, right end at 1),
///   pivot `eyePoint - (0, 0, k_melee_pivot_below_eye_mm)`, spanning the pivot to
///   `meleeSpec(...).range_mm` (`half_extents.z = range / 2`), blade half width/height from
///   `weaponBoxHalfExtents(k_melee)`. `up` is world up, `right = (sin yaw, -cos yaw, 0)`.
/// \pre `progress` in [0, 1].
[[nodiscard]] inline WeaponBoxPose meleeBladePose(PlayerState const& state, double progress);

/// \brief Every box to draw for `state` this frame, indexed by `InventorySlot`; `nullopt` for a
///   slot holding `k_none`.
/// \detail Per occupied slot: the melee slot -> `meleeBladePose` while `meleeSwingProgress` is
///   below 1, else its idle pose; the current slot -> `blendWeaponPose(idle, held,
///   slotSwitchProgress)`; `previous_slot` (when it differs from `current_slot`, is occupied and
///   `slot_switch_ticks > 0`) -> `blendWeaponPose(held-as-if-current, idle, slotSwitchProgress)`;
///   every other slot -> its idle pose. Colour is the caller's (`weaponColor(state.weapons[i])`).
///   Pure; both renderers draw exactly this set.
/// \pre `aim_dir` is a unit vector; `state.current_slot`, `state.previous_slot` < `k_inventory_slot_count`.
[[nodiscard]] inline std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count>
weaponBoxPoses(PlayerState const& state, Vec3<double> const& aim_dir);
```

`physics/projectile.hpp`: `spawnThrownProjectile` keeps its signature; `\detail` now says the origin is `throwOrigin(state, aim_direction)`, no surface cast. The private `origin_above_eye` parameter of `spawnProjectileFromWeapon` and `k_arm_throw_eye_inset_mm` are deleted.

`render/melee_trail.hpp` (new, `render:common`, target `:melee_trail`, deps `core`, `physics:types`; no SDL):

```cpp
/// \brief One trail slab: a thin translucent box along the blade's radial span at an earlier
///   yaw of the current swing, with its fade alpha.
struct MeleeTrailSlab { WeaponBoxPose pose; float alpha; };

/// \brief The fading trail of `state`'s melee swing, per the "Melee swing" section: empty when
///   `meleeSwingProgress(state)` is `nullopt`; otherwise up to `k_melee_trail_segment_count` slabs
///   at yaws `q_i = progress * i / N`, `i = 1..N`, each `meleeBladePose(state, q_i)` with
///   `half_extents.x = k_melee_trail_half_thickness_mm`, alpha `k_melee_trail_alpha * max(0, 1 -
///   age / k_melee_trail_window_ns)`, `age = (progress - q_i) * swing + max(0, elapsed - swing)`.
///   Slabs whose alpha would be 0 are omitted. Alphas are non-increasing from the newest slab
///   (`i = N`) to the oldest (`i = 1`).
[[nodiscard]] std::vector<MeleeTrailSlab> buildMeleeTrail(PlayerState const& state);
```

`render/entity_renderer.hpp`:

```cpp
/// \brief `addOrientedBox`'s translucent twin: same basis/handedness/normal-matrix handling,
///   submitted to the translucent pass (alpha-blended, depth-sorted back-to-front with the other
///   translucent draws). Any half extent `<= 0` is ignored.
void addTranslucentOrientedBox(Vec3 const& center_mm, Vec3 const& half_extents_mm,
                               Vec3 const& forward, Vec3 const& right, Vec3 const& up,
                               SDL_FColor const& color);
```

`render/entity_effects.hpp`: `addMeleeWedge` deleted;

```cpp
/// \brief The melee swing: the blade slab (opaque, `blade_color`) at `meleeBladePose` while
///   `meleeSwingProgress` is below 1, plus `buildMeleeTrail`'s slabs as translucent boxes in
///   `effect_color` at each slab's alpha. Draws nothing when no swing is in flight or fading.
///   From state alone, so a joined client draws a remote swing identically.
void addMeleeSwing(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::PlayerState const& state, SDL_FColor blade_color, SDL_FColor effect_color);

/// \brief One opaque box per entry of `weaponBoxPoses(state, aim_dir)` in
///   `color_for_weapon(state.weapons[i])`. (Signature unchanged; the doc replaces the Phase B one.)
void addWeaponBoxes(...);
```

`render/visuals.hpp`: `weaponColor` doc replaced by the "Colours" section's rule. `render/hud.cpp`: `weaponHudColor` deleted; `drawWeaponsElement` and `naturalBarColor("arm")` use `weaponColor`.

`render/renderer.cpp` (2D): `drawMeleeWedge` → `drawMeleeSwing(renderer, camera, slice, state, effect_color)` (blade via `drawWeaponBoxRect` in `weaponColor(k_melee)`, then one `drawWeaponBoxRect` per trail slab with `effect_color.a = slab.alpha`); `drawWeaponBoxes` iterates `weaponBoxPoses(state, slice.direction)`.

## Acceptance criteria

- `weaponBoxHalfExtents` is per `WeaponType` with the Numbers table; arm_throw/none are zero; each s/m/l family strictly increases per component; the pistol is longer and narrower than the shotgun.
- `heldMount`/`idleMount` implement the Mounts table.
- `muzzlePoint` for a sidearm/small/medium weapon is `eye + f·(800 fwd, 220 right, −260 up)`, for a large weapon `eye + f·(700 fwd, −350 right, +200 up)`, `f = suitOffsetScale`; for any two suits with the same weapon and aim, `normalize(muzzle − eye)` is identical.
- `throwOrigin` is `eye + f·(700 fwd, +350 right, +200 up)`; `spawnThrownProjectile`'s position equals it; `k_arm_throw_eye_inset_mm` no longer exists.
- Side mounts stand (`forward == world_up`) at `suitRadiusMm + half_extents.x + 40 mm` off the axis, left for melee, right for a sidearm; back mounts are at the Phase B distances for slots 2–4 only, the medium slot on the spine.
- `step()` sets `previous_slot`/`slot_switch_ticks = 15` on a slot change, decrements otherwise, carries `previous_slot`; both survive a serialization round trip; `getPlayer` rejects `previous_slot >= k_inventory_slot_count`.
- `weaponBoxPoses`: on the switch tick the new slot's box is at its idle pose and the old one at its held pose; 15 ticks later both are at their destinations; every other occupied slot is at its idle pose; the melee slot follows `meleeBladePose` during a swing.
- `meleeSwingProgress` is `nullopt` at rest, 0 on the commit tick, 1 from `swing` after it, and stays a value until the cooldown expires; `buildMeleeTrail` is empty at rest, non-empty during the sweep, and empty again before `melee_cooldown_remaining` reaches 0.
- `weaponColor(t) == colorForProjectileKind(weaponSpec(t).kind)` for every projectile weapon, white for melee; `hud.cpp` has no colour table of its own.
- 3D: `addMeleeWedge` and `k_melee_wedge_*` are gone; `addMeleeSwing` uses `addTranslucentOrientedBox` for the trail; the ego's boxes still draw in first person; 2D draws the same boxes and the swing from the same pure functions.
- `bazel test //...` green; `scripts/dependency-graph.sh --check` passes; `replay_test` unchanged.

## Test contract

Do not test: the literal mm values of any offset or half extent, colours' RGB values, `k_slot_switch_ticks`' value, alpha constants, anything drawn (no GPU in tests; `EntityRenderer` has no seam — ISSUES "Weapon-box follow-ups (c)").

- `weaponBoxHalfExtents` (`physics/weapon_shape_test.cc`, new): every `WeaponType` except `k_arm_throw`/`k_none` is > 0 per component; those two are exactly 0; for each family (chaingun, disc, grenade launcher) s < m < l in x, y and z; `pistol.z > shotgun.z` and `pistol.x < shotgun.x`. `heldMount`/`idleMount`: all five categories against the table.
- `weaponPose` / `heldWeaponPose` / `idleWeaponPose` (`physics/weapon_pose_test.cc`, rewritten): (1) Light at the origin aiming +x with the default loadout: the held sidearm's muzzle is ahead of, right of and below the eye; a Heavy with `k_mortar` current: the muzzle is ahead, LEFT and ABOVE. (2) Suit invariance: for each of the three suits with the same weapon and aim, `normalize(muzzle − eye)` agrees to 1e-9. (3) Muzzle outside the capsule: for every suit × every weapon that fits that suit's default loadout plus `k_mortar` on Heavy × aim ∈ {±x, ±y, ±z}: horizontal distance from the axis > `suitRadiusMm` OR z outside `[0, suitHeightMm]` (keep Phase B's test, widened). (4) Near-vertical aim yields a finite orthonormal basis. (5) Side mounts: `forward == world_up`; melee centre at `−side_right`, sidearm centre at `+side_right`, both at `radius + half width + gap` from the axis (assert against the named constants, not literals); back mounts: three slots, `dot(center − capsule_center, horizontal) < 0`, medium on the spine (zero lateral), small and large symmetric. (6) `blendWeaponPose`: t ≤ 0 returns `from`'s centre, t ≥ 1 `to`'s, t = 0.5 the midpoint; the result basis is orthonormal for a 90° rotation between `from` and `to`; anti-parallel `forward` falls back to `to`'s basis. (7) `slotSwitchProgress`: 0 at `k_slot_switch_ticks`, 1 at 0. (8) `weaponBoxPoses`: empty slots are `nullopt`; with `slot_switch_ticks = k_slot_switch_ticks`, `previous_slot = 1`, `current_slot = 2` the slot-2 box equals its idle pose and the slot-1 box equals its held pose; with `slot_switch_ticks = 0` slot 2 equals its held pose, slot 1 its idle pose; during a swing (`melee_cooldown_remaining = cooldown − swing/2`) the melee slot equals `meleeBladePose(state, 0.5)`.
- `throwOrigin`: the same three suit-invariance and outside-capsule (with +70 mm) checks; mirror of the shoulder muzzle across the aim's vertical plane (`right` component negated, `up`/`forward` equal) for a Light aiming +x.
- `meleeSwingProgress` / `meleeBladePose`: rest → `nullopt`; `remaining = cooldown` → 0; `remaining = cooldown − swing` → 1; `remaining = 1 ns` → 1. Blade at 0 has yaw `swing_yaw + half_angle`, at 1 `swing_yaw − half_angle` (compare `forward` to `(cos, sin, 0)`); `half_extents.z == range/2`; centre is `range/2` from the pivot; pivot z is `eyeHeightMm − k_melee_pivot_below_eye_mm` above the feet.
- `step()` (`physics/physics_world` tests, wherever `current_slot` switching is already tested): switch 1→2 sets `previous_slot = 1`, `slot_switch_ticks = k_slot_switch_ticks`; the next tick decrements; after `k_slot_switch_ticks` ticks it is 0 and `previous_slot` still 1; a switch to an empty slot changes nothing; a switch back mid-swap restarts at `k_slot_switch_ticks` with `previous_slot = 2`.
- `sync/serialization_test.cc`: `SlotSwitchFieldsSurviveASnapshot` (both fields round-trip); `previous_slot = k_inventory_slot_count` on the wire throws like `current_slot` does.
- `spawnThrownProjectile` (`physics/projectile_test.cc`, whose ~1244–1330 block today pins the surface-cast origin via `k_arm_throw_eye_inset_mm` — rewrite that block): position equals `throwOrigin(state, aim)` for a Light and a Heavy; the Heavy's origin is further from its eye than the Light's by exactly `suitOffsetScale(k_heavy)`.
- `step()` switch tests go in `physics/physics_world_test.cc` (already exercises `desired_slot`).
- `buildMeleeTrail` (`render/melee_trail_test.cc`, new): rest → empty; at progress 0.5 → slabs with yaws strictly between the left end and the current blade yaw, alphas non-increasing from newest to oldest, all in (0, `k_melee_trail_alpha`]; at `elapsed = swing + window` → empty; every slab's `half_extents.x == k_melee_trail_half_thickness_mm` and `.z == range/2`.
- `weaponColor` (`render/visuals_test.cc`, new `cc_test` `visuals_test` with deps `:visuals`, gtest; there is no visuals test today): for every `WeaponType` with `pellets > 0` and kind ≠ test_ball, equals `colorForProjectileKind(kind)`; melee is white; `k_arm_throw` equals the grenade colour.
- Smoke: `net_session_test`-style host + joined client (existing fixture): the client switches 1→2 and swings; after the snapshot the client's `PlayerState` for that agent has `previous_slot == 1`, `slot_switch_ticks > 0`, `melee_cooldown_remaining > 0`, and `weaponBoxPoses`/`buildMeleeTrail` computed on the server's state and on the client's applied snapshot are identical.

## Playtest steps

Settings: GPU machine, 1280×720, `scene_viewer` first (outside the sandbox), then the game in 3D (first and third person) and 2D. Default loadouts unless stated.

1. **Viewer, heavy first person, mortar on the shoulder.** `bazel run //tools/scene_viewer -- --out $TMPDIR/w --suit heavy --camera first --at 0,300,600 --do switch:4@0,fire@250`: `300.bmp` shows a green tube entering from the top-left corner with its muzzle end inside the frame, upper left of the crosshair; `600.bmp` a green shell leaving that muzzle end. Wrong: the tube at the lower right, or no tube; the shell leaving the chest or the bottom of the frame.
2. **Viewer, muzzle position is suit-invariant.** `--suit light --camera first --at 0,300 --do switch:2@0,fire@250` and the same with `--suit medium`, `--suit heavy` (`switch:2` = the small slot): the shot in `300.bmp` leaves the lower-right of the frame at the same pixel position (±10 px) on all three; the box is smaller on medium and heavy. Wrong: a different screen position per suit, or the box invisible on heavy.
3. **Viewer, side mounts and back stack.** `--suit heavy --camera front --at 0,100`: a white standing blade at the capsule's left, a yellow standing box at its right, three boxes on the back (yellow, blue, green left to right as seen from behind). Wrong: five boxes on the back; the blade or the sidearm on the back.
4. **Viewer, swap animation.** `--suit heavy --camera front --at 0,50,100,150,200 --do switch:2@0`: across the five frames the chaingun box travels from the back to the hand pose and nothing teleports; at 200 ms it is at rest in the hand. Wrong: it is already in the hand at 50 ms; two copies of the box at any frame.
5. **Viewer, melee sweep.** `--suit light --camera third --at 0,100,200,300,600 --do switch:0@0,fire@50`: `100.bmp` the blade extended forward-left with a short trail behind it; `200.bmp` the blade forward-right, the trail spanning most of the arc in the effect colour, brightest at the blade; `300.bmp` the blade back at the left side, the trail fading; `600.bmp` no trail. Wrong: the old ring of spheres; a trail that pops out instead of fading; the blade still out at 600.
6. **Game, first person, colours match the HUD.** Play a heavy; cycle through the slots: the box colour of the equipped weapon equals its HUD bar colour (shotgun yellow, chaingun yellow, disc blue, mortar green); melee white. Throw a grenade (F): it leaves from the upper right of the view. Wrong: brown/olive/dark-red boxes; the grenade leaving from the centre or the left.
7. **Game, joined client sees remote swaps and swings.** `--host` plus a second client `--connect`: from the host's third-person view the joined player's switch and melee swing animate. Wrong: the remote box teleports, or the remote swing shows nothing.
8. **2D.** In the 2D backend the equipped box, the side boxes and the swing blade + fading trail draw at the same places as in 3D (projected on the slice). Wrong: the wedge triangle.

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green.

1. `physics/weapon_shape.hpp` + `weapon_shape_test.cc` (add to `physics:types` hdrs and a new `cc_test`). Nothing uses it yet.
2. `state.hpp` fields; `physics_world.cpp` switch ticks; `serialization.cpp` put/get + tests; sim switch tests.
3. `weapon_pose.hpp` rewrite on top of `weapon_shape.hpp`; `weapon_pose_test.cc` rewritten; `projectile.cpp` `throwOrigin` (delete `origin_above_eye`, `k_arm_throw_eye_inset_mm`); projectile tests. Both renderers still compile: keep `heldWeaponPose`; `holsteredWeaponPose` is deleted in this step together with its two call sites (`entity_effects.cpp`, `renderer.cpp`) switched to `weaponBoxPoses` — one commit.
4. `visuals.hpp` `weaponColor`; `hud.cpp` retire `weaponHudColor`; visuals test.
5. `render/melee_trail.hpp/.cpp/_test.cc` + BUILD target `:melee_trail` in `render:common`.
6. `EntityRenderer::addTranslucentOrientedBox`.
7. `entity_effects` `addMeleeSwing` (delete `addMeleeWedge`, `k_melee_wedge_*`); `renderer3d_impl.cpp` call sites (pass `weaponColor(WeaponType::k_melee)` as `blade_color`); `entity_effects` BUILD dep on `:melee_trail`.
8. `renderer.cpp` 2D `drawMeleeSwing`.
9. Run `scripts/dependency-graph.sh --check`; build `//tools/scene_viewer`; the orchestrator runs playtest steps 1–5 outside the sandbox.

Not parallel with PLAN-weapons-balance (both edit `state.hpp`, `serialization.cpp`, `projectile.cpp`, `physics_world.cpp`, `hud.cpp`): land one, rebase the other. Parallel with PLAN-hud-editor and PLAN-classic-maps is fine (disjoint files) except `hud.cpp` if the HUD editor touches `drawWeaponsElement` — check before starting step 4.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (Numbers table).
- [x] No new dependency edge violates MAP.md; no include cycle (`melee_trail` → `physics:types` is an existing `render → physics` edge; `weapon_shape.hpp` depends on `slot.hpp`/`weapon_table.hpp` only).
- [x] Simulation invariants hold: `step()` adds two integer fields set from its own inputs; every pose is pure and double-only outside the state; time stays `TickPoint`/ns.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: the frustum figures (26.6°/16° for the shoulder, 15°/18° for the hand) assume `vertical_fov = 1.0 rad` at 16:9 and a 100 mm near plane; a different aspect or fov shifts them — playtest step 1/2 confirms. No GPU run was possible in this session.
