# PLAN-weapon-muzzle-alignment: rounds leave the drawn barrel, the weapon points along the round, no held weapon clips its own body at level and upward aims

Status: ready
High pair: yes (sim spawn path, wire format, pose and both renderers change together; the previous two plans in this area needed the High pair)
Backlog source: none; the developer's request of 2026-09-28 in the planning session, built on the ISSUES entry "Held-weapon audit" (orchestrator, 2026-09-28, on `14858a0`). Request, verbatim: "a) all weapons are always correctly alligned with the projectile and the projectile shall always aim exactly at the crosshair position b) all weapons can easily be held in their idle position without clipping with ego. clipping is accepted when aiming down, the animation part will take part of moving the body in these cases (note that the firing position may also be within the weapon model (where the barrel would be, which is not always center, for the large chaingun there are even two firing positions that shall alternate (left and right upmost barrel, alternating)"
Concept sources: `csvs/unbound - weapons - public summary.csv` rows `,,(small),3-barrel chaingun`, `,,(medium),"5-barrel chaingun, increased spinup"`, `,,(large),"pair of two 4-barrel chainguns in one chassis, increased spinup"`, `,shotgun,"heavy fast projectiles (fixed spread pattern), singleshot",`; `csvs/unbound - numbers - weapons.csv` row `,shotgun,sa,large projectile,3000,slow,low (high burst),-,tiny,fixed spread pattern,,`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A shot should leave the barrel you see and fly along the gun you see, straight into the crosshair. Other players should see the same thing: their guns point where their rounds go. Today rounds spawn 4–30 cm off the drawn muzzle. They leave from between barrels (chaingun L, shotgun). The box is parallel to the view while the round converges on the target (6–17° at 2 m). Remote viewers only have view angles, so a side-view player's gun reads level to everyone else. Also, at level aim several held weapons sit inside their own suit's chest or helmet. TARGET's "zero-ping feel through user-authoritative shot placement" only reads as fair when shots visibly come from the gun.

## Scope

- In:
  1. **One aim model for sim and presentation.** An agent's aim is its eye plus an aim point. The firing mounts hang in the frame pointing from the eye to the aim point. The weapon box points from its firing point to the aim point. The round flies from its muzzle to the aim point. Sim, ego render and remote render all compute this with the same functions.
  2. **The aim point is replicated.** It moves from `PlayerIntents` (never on the wire) to `PlayerControls` (per-tick, on the wire) as an optional. `step()` copies it into `AgentLook`, which snapshots carry. Remote viewers see each gun point where its rounds go. This also covers side-view players, whose view angles are a slice placeholder.
  3. **Muzzles are barrels.** Each weapon has 1 or 2 muzzles in its own frame. A muzzle may sit inside the model (negative `forward`) and off-centre. Chaingun L has two muzzles: the ring top of the left and of the right cluster. The shotgun has two: its left and right barrel. Consecutive shots alternate between them. The fixed firing position of the suit mount holds the midpoint of a weapon's muzzles (its anchor).
  4. **Launch bases agree with the drawn pose.** The fire, throw, flag-throw and grapple bases place their origin along the new aim frame. This fixes audit (1): the capsule-centre direction is removed. The round's direction is one shared function, also used for the box's forward.
  5. **No clipping at level and upward aims.** Per-weapon `forward` insets of the muzzles move the boxes forward, out of the body. The target is that, for pitch 0°…+45°, no held weapon part intersects its own body, for every suit. Downward aims may clip (developer, 2026-09-28).
  6. The scene viewer aims from the eye (audit (4)). Two scene scripts show the new behaviour.
- Out (non-goals, follow-ups; do not add):
  - The chaingun barrel spin is not synchronised to shots. Rounds leave the fixed ring-top point that the spinning barrels pass through. A barrel is not guaranteed to be there on the fire tick (`chaingunSpinAngle` is time-based).
  - Hand-on-grip IK, and the grip within arm reach (audit (9)). The developer confirmed that "easily held" means no intersection only.
  - Seating large weapons onto the shoulder (audit (8)).
  - The pitch-aware mount or body lean for downward aims (audit (2)); a later animation plan owns it.
  - The shotgun pattern's up-right bias (audit (7)).
  - A compact wire encoding for the aim point (it uses the existing `putPoint`).
  - Moving any suit firing position (`k_suit_geometries[].firing` stays the developer-approved table of 2026-09-27).
  - Idle (stowed) mounts; melee.
  - `basisViewAimDirection` (flag throw and grapple cast direction) is unchanged.

## Current state

- `src/unbound/physics/weapon_pose.hpp`:
  - `firingPoint(state, aim_dir, mount)` is the eye plus the suit's `firingOffset` in `detail::aimBasis(aim_dir)`, so it is rigid in the aim frame.
  - `firingWeaponPose(state, aim_dir, slot)` gives a box with `forward = aim_dir`, whose muzzle (front-face centre plus `weaponMuzzleOffset`) sits on the firing point.
  - `muzzlePoint(state, aim_dir)` is the firing point of the current slot's mount.
  - `throwOrigin` and `grappleMuzzlePoint` are the `k_throw` and `k_right_shoulder` firing points.
- `src/unbound/physics/projectile.cpp`:
  - `fireLaunchBasis` and `throwLaunchBasis` place the origin along `spawnAimDirection`, which runs from the capsule centre to `aim_target`. This is audit (1): 4–30 cm off the drawn muzzle.
  - `projectileFromBasis` launches along `normalize(aim_target - origin)`, falling back to `spawnAimDirection` when the aim is within `k_degenerate_aim_from_spawn_mm` (5 mm) or behind.
  - `spawnFromBasis` and `spawnFiredProjectile`/`spawnThrownProjectile` take a `MovementConstraint` only for that fallback.
- `src/unbound/physics/action_gate.cpp`:
  - `flagThrowLaunchBasis` and `grappleLaunchBasis` use `aimDirFromViewAngles`.
  - `judgeBasis` recomputes the server's basis with the action's yaw and pitch.
- `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponMuzzleOffset(type)` has one offset from the front-face centre, always `forward == 0`. Chaingun `up` is the top barrel height; the large chaingun's is centred between the clusters (audit (6)).
- `src/unbound/physics/agent_input.hpp`:
  - `PlayerIntents::aim_target` is never on the wire.
  - For client-driven (`setAuthored`) agents, the server only sees `PlayerControls` plus the `LaunchBasis` of spawn actions. The aim point of a non-firing remote agent is unknown today.
  - `AgentLook` (in `state.hpp`) carries only `view_yaw`/`view_pitch`.
- Side view: `app/main.cpp` sends `view_yaw` = slice direction and `view_pitch = 0` as a placeholder. Both renderers therefore aim the ego's gun with `weaponAimDirFromWorldPoint` (`render/renderer.cpp`, 2D) and `weaponAimDirFromWorldPoint3d` (`render/renderer3d_impl.cpp`), which run from the capsule centre to the mouse point. Remote agents use `aimDirFromViewAngles`, so a side-view peer's gun reads level.
- Pose callers of the held pose:
  - `pose/weapon_motion.hpp` `weaponBoxPoses`.
  - `pose/arm_pose.hpp` `armPose` (arm-weapon grip, grapple grip) and `armWeaponBoxPose`.
  - `render/entity_effects.*` (`addWeaponBoxes`, `addArmWeaponBox`, `addArm`, `addGrappleLine`).
  - `render/renderer.*` (2D `drawPlayer`, `drawArm`, the 2D arm-weapon draw).
  - `tools/scene_viewer`.
- `tools/scene_viewer/scene_runner.cpp` `aimTargetFor` aims from the feet + 10 m (audit (4); Modelling-firing-positions leftovers (c)).
- ISSUES entries this plan closes:
  - "Held-weapon audit" (1), (3), (4), (5), (6).
  - "Modelling-firing-positions leftovers" (c), first half (the aim target).
  - The first-person part of "Modelling-firing-positions leftovers" (a) for chaingun L's barrels around the eye (its box moves forward).
- ISSUES entries it leaves open: audit (2), (7), (8), (9).

## Design

### Aim model (sim and presentation, `physics/weapon_pose.hpp`)

With `eye = eyePoint(state)`, `T` = the aim point and `v` = the view direction:

1. `frame = normalize(T - eye)` if `|T - eye| > k_degenerate_aim_from_spawn_mm`, else `v`.
2. `F(mount) = firingPoint(state, frame, mount)`. The suit table is unchanged.
3. The held weapon box has `forward = roundDirection(F, aim)` and `right`/`up` = `detail::aimBasis(forward)`. It is placed so that its **anchor** sits on `F`. The anchor is `weaponMuzzleAnchor(w)`, the mean of the weapon's muzzles, measured from the front-face centre.
4. The muzzle of shot `k` is `F + R·(muzzle_k − anchor)` (R = the box basis). For a single-muzzle weapon that is `F` itself.
5. Round direction: `roundDirection(spawn, aim) = normalize(T - spawn)` if `|T - spawn| > k_degenerate_aim_from_spawn_mm` and `dot(T - spawn, frame) > 0`, else `frame`. Pellet `i > 0` is then rotated by `k_shotgun_pattern[i]` as today.

Consequences:
- For a single-muzzle weapon the round leaves the drawn muzzle and flies exactly along the drawn box forward. The only error is the mm rounding of the spawn origin.
- For the two-muzzle weapons the box points from the anchor to `T`. Each round leaves its own barrel toward `T`, so it deviates from the box forward by at most `asin(|muzzle_k − anchor| / |T − F|)`: chaingun L ≤ 1.1° at 10 m, shotgun ≤ 0.19° at 10 m. The box does not jitter between shots.
- Every round still passes through `T`: the crosshair.
- In first person `T` lies on the eye ray, so `frame == v`. In third person and side view the frame turns toward what is under the crosshair or cursor.

`T` when unset: `AgentLook::aim_target` / `PlayerControls::aim_target` is `std::optional`. Bots and default inputs have `nullopt`. `effectiveAimTarget` then uses `eye + v · k_view_aim_distance_mm`, where `k_view_aim_distance_mm = 1'000'000 mm` (1 km). This is an engineering choice: the largest mount offset (heavy hand, ~0.7 m) converges by < 0.05° at that distance, i.e. parallel to the view. It lives in `weapon_pose.hpp`.

`k_degenerate_aim_from_spawn_mm` (5 mm, unchanged value) moves from `projectile.hpp` to `weapon_pose.hpp` under the same name. `spawnAimDirection` is deleted: after this plan it has no caller.

### Muzzles (`unbound/modelling/weapon/weapon_geometry.hpp`)

`weaponMuzzleOffset` is removed. Add `k_weapon_muzzle_max = 2`, `weaponMuzzles(type)` and `weaponMuzzleAnchor(type)`. The offsets are in the weapon frame, relative to the envelope's front-face centre, in integer mm:

| weapon | muzzles (index order) | `right`, `up` source |
|---|---|---|
| `k_chaingun_s`, `k_chaingun_m` | 1 | `right = 0`; `up` = the largest `offset.up` among the weapon's `spins` parts (the ring's top barrel; the current values, derived in constexpr as today). |
| `k_chaingun_l` | 2: [0] left cluster, [1] right cluster | `right` = `k_chaingun_l_left_axis.right` / `k_chaingun_l_right_axis.right` (the cluster axes); `up` = the cluster ring radius (distance of a barrel's `offset` from its `spin_axis_offset`) rounded to whole mm. Today's barrels sit at (±74, ±74) around the axis, so the ring radius is 104.65 → 105. Spell it as a constant with a `static_assert` that `(up − 1)² < ring² ≤ (up + 1)²` (integer arithmetic on the part table). |
| `k_shotgun` | 2: [0] left barrel, [1] right barrel | `right`/`up` = `offset.right`/`offset.up` of the two `k_shotgun_parts` (−32/0, +32/0), ordered by `right`. |
| every other weapon with a non-zero envelope | 1 | `right = up = 0` |
| `k_none` and zero-envelope arm items | 1 | all zero, `forward = 0` |

The `forward` of every muzzle of a weapon is `−inset(w)`, with `inset(w)` a non-negative multiple of 10 mm. Rule, an engineering choice: `inset(w)` is the smallest such value for which the clearance contract below holds on every suit. The muzzle must stay inside the model:
- a chaingun muzzle within its barrel: `inset < 2 × barrel half_extents.forward`;
- any other muzzle within the envelope: `inset < 2 × weaponBoxHalfExtents(w).forward`.

The audit's measured order of magnitude is chaingun_m 120, grenade_launcher_m 40, chaingun_l 50, impaler_s/impaler_ex_s 10 (the two share parts). These are expected starting points, not contract. Weapons that already clear keep 0.

If some weapon cannot clear within the model bound, stop and report it to the orchestrator; do not change suit firing positions. Enforce the bound with a `static_assert` on the table.

`weaponMuzzleAnchor(type)` is the componentwise mean of `weaponMuzzles(type)`, exact in integer mm. A `static_assert` checks that each component's sum is divisible by the count.

### Alternation (no new state)

The muzzle index of a shot is `muzzleIndexForShot(w, spawned_before) = (spawned_before / pellets(w)) % weaponMuzzles(w).size()`. `spawned_before` is the low 32 bits of the action's `first_projectile_id`, i.e. the author's `projectiles_spawned` before the shot. `pellets(w)` = `weapon::describe(w).firing.pellets`, at least 1. Consecutive shots of one weapon with no other spawn in between alternate barrels; a thrown grenade in between may repeat a barrel, which is acceptable. Chaingun L starts on whichever barrel the counter's parity gives.

`fireLaunchBasis` receives the id. `world_step.cpp` assigns `first_projectile_id` before it builds the basis. `judgeBasis` passes `action.first_projectile_id`, so the server recomputes the identical origin.

### Wire and state

- `PlayerControls` gains `std::optional<Vec3Point<ExactLength>> aim_target` (last field). `PlayerIntents::aim_target` is removed.
- Every producer sets the control:
  - `input/keymap.cpp`: always present, rounded as today.
  - `app/tutorial_boss.hpp`.
  - `tools/scene_viewer/scene_runner.cpp`: `aimTargetFor` now starts at `eyePoint(agent)`, not the feet; `aim_at` still targets the capsule centre.
  - `physics/physics_world.cpp` `heldInput` copies it.
  - Every other reader of `intents.aim_target` switches to `controls.aim_target`: `world_step.cpp`, `projectile.cpp`, tests. Resolve an unset target with `effectiveAimTarget`.
- `AgentLook` gains `std::optional<Vec3Point<ExactLength>> aim_target`. `step()` sets `out.look.aim_target = input.controls.aim_target`, next to the view angles (`physics_world.cpp`, where `out.look.view_yaw` is set).
- `sync/serialization.cpp`:
  - `putControls`/`getControls`/`getCheckedControls` and `putLook`/`getLook` append a presence byte (0/1; any other value throws `std::runtime_error` in the checked readers and in `getLook`), then the point via `putPoint`/`getPoint` when present.
  - `putIntents`/`getIntents` drop the field.
  - `k_snapshot_format_version` 48 → 49. It also versions the controls batch and the player-input encoding. No back-compat readers.
- Bandwidth: +1 byte per controls entry and snapshot agent, +24 bytes when the point is present. Accepted by the developer.
- No other wire message changes. `LaunchBasis` already carries `aim_target`.

### Launch bases (`physics/projectile.*`, `physics/action_gate.*`)

For every base, `aim = weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author))`.

| base | origin |
|---|---|
| `fireLaunchBasis(author, aim_target, first_projectile_id)` | `muzzlePoint(author, aim, first_projectile_id & 0xFFFF'FFFF)`, rounded to mm |
| `throwLaunchBasis(author, aim_target)` | `throwOrigin(author, aim.frame)` |
| `flagThrowLaunchBasis(author, aim_target)` | `throwOrigin(author, aim.frame)` |
| `grappleLaunchBasis(author, aim_target)` | `grappleMuzzlePoint(author, aim.frame)` |

`placementLaunchBasis` is unchanged.

`spawnFromBasis(author, action, pellet_index)` launches along `roundDirection(toLength(basis.origin), weaponAim(author, toLength(basis.aim_target), aimDirFromYawPitch(basis.yaw, basis.pitch)))`, then applies the pellet mix.

The `MovementConstraint` parameter is removed from `fireLaunchBasis`, `throwLaunchBasis`, `spawnFromBasis`, `spawnFiredProjectile`, `spawnThrownProjectile` and the internal `judgeBasis`. `stepAuthored` and `checkAuthoredActions` keep theirs (`step()` needs it).

In side view the old fallback direction was the slice direction; `aimDirFromViewAngles` there is exactly the slice direction at level, so behaviour at the degenerate edge is unchanged.

### Presentation

- Every function that places a held weapon, the arm-slot weapon, the arm's grip or the grapple launcher takes `WeaponAim const& aim` instead of `Vec3<double> const& aim_dir`: `firingWeaponPose`, `heldWeaponPose`, `weaponBoxPoses`, `armPose`, `armWeaponBoxPose`, and the render wrappers `addWeaponBoxes`, `addArmWeaponBox`, `addArm`, `addGrappleLine`, 2D `drawPlayer`, `drawArm` and the 2D arm-weapon draw.
- Inside them, everything that only needs a heading or frame reads `aim.frame`: idle poses, body, `throwOrigin`, `grappleMuzzlePoint`, the grip.
- Functions that take only a direction keep `Vec3<double>`: `bodyPartPoses`, `idleWeaponPose`, `heldFlagPose`, thrusters. Callers pass `aim.frame`.
- The arm-weapon grip in `armPose` and the grapple grip use the held box's `forward`, not `aim.frame`. The grapple launcher box (`armWeaponBoxPose`, `k_grapple`) gets `forward = roundDirection(grappleMuzzlePoint(state, aim.frame), aim)`, with its muzzle end still exactly on `grappleMuzzlePoint`.
- Callers:
  - Remote agents (3D and 2D): `weaponAimOf(agent.state)`.
  - 3D ego: `weaponAim(s.ego, toLength(m_last_aim), view)`. `view` is `aimDirFromYawPitch(s.look_heading_yaw, s.look_view_pitch)` in first and third person and `aimDirFromViewAngles(s.ego)` in side view. `m_last_aim` is the frame's aim point, the same one the controls carry.
  - 2D ego: `weaponAim(snapshot, toLength(screenToWorld(m_camera, s.slice, s.mouse_x, s.mouse_y)), aimDirFromViewAngles(snapshot))`.
- `weaponAimDirFromWorldPoint` (`render/renderer.hpp`/`.cpp`, plus its tests in `renderer_test.cc`) and `weaponAimDirFromWorldPoint3d` are deleted. `view_state.hpp`'s doc reference is updated. The ego's side-view thruster yaw comes from `atan2(aim.frame.y, aim.frame.x)`.

### Modules and dependencies

- Touched modules: modelling:weapon (data), physics (pose and spawn), pose, sync, input, app, render (api, backends, entity_effects), tools/scene_viewer.
- No new dependency edge: `physics/weapon_pose.hpp` already includes the weapon table and modelling headers, and render and pose already include `weapon_pose.hpp`.
- Sim thread only. The sim stays pure: the double math already used by `firingPoint`, with rounding to mm at the `LaunchBasis` boundary.
- No config keys, no bindings (`KEYS.md` unchanged). Map format unchanged.

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_geometry.hpp

/// \brief Upper bound of `weaponMuzzles(t).size()` over every weapon.
inline constexpr std::size_t k_weapon_muzzle_max = 2;

/// \brief Where rounds leave `type`, in the weapon frame, relative to the envelope's front-face
///   centre; one entry per barrel a round can leave from, in firing order.
/// \detail Size 2 for `k_chaingun_l` ([0] left cluster, [1] right cluster) and `k_shotgun`
///   ([0] left barrel, [1] right barrel); size 1 for every other weapon, including `k_none` and
///   the zero-envelope arm items (whose single muzzle is all zero). Per entry:
///   - `k_chaingun_s`/`k_chaingun_m`: `right == 0`, `up` = the largest `offset.up` among the
///     weapon's `spins` parts (the ring's top barrel).
///   - `k_chaingun_l`: `right` = its cluster's `spin_axis_offset.right` (entry 0 negative, entry 1
///     positive, mirrored: equal `forward` and `up`, opposite `right`); `up` = that cluster's ring
///     radius (distance of a barrel's `offset` from its `spin_axis_offset`) rounded to whole mm.
///   - `k_shotgun`: `right`/`up` = the `offset.right`/`offset.up` of the two `weaponParts` boxes,
///     ordered by increasing `right`.
///   - every other weapon: `right == up == 0`.
///   `forward` is the same for all muzzles of one weapon, `<= 0` (the muzzle sits inside the
///   model), and strictly inside the model: for a chaingun `-forward < 2 * ` its barrels'
///   `half_extents.forward`; otherwise `-forward < 2 * weaponBoxHalfExtents(type).forward`.
///   `forward == 0` for `k_none` and the zero-envelope arm items.
[[nodiscard]] constexpr std::span<FrameOffsetMm const> weaponMuzzles(weapon::WeaponType type);

/// \brief The point of `type` placed on its suit firing position: the componentwise mean of
///   `weaponMuzzles(type)` (exact in integer mm), the muzzle itself for a single-muzzle weapon.
/// \detail For `k_chaingun_l` and `k_shotgun` `right == 0` (the two muzzles are mirrored).
[[nodiscard]] constexpr FrameOffsetMm weaponMuzzleAnchor(weapon::WeaponType type);
```

```cpp
// src/unbound/physics/agent_input.hpp -- PlayerControls gains, as its last member:
/// The world point under the crosshair or cursor (mm), or nullopt when the producer has none
/// (bots, default input): the agent then aims along its view (`effectiveAimTarget`). On the
/// wire every tick; `step()` copies it into `AgentLook::aim_target`.
std::optional<Vec3Point<ExactLength>> aim_target;
// PlayerIntents::aim_target is removed.

// src/unbound/physics/state.hpp -- AgentLook gains:
/// This tick's `PlayerControls::aim_target`, replicated so every viewer poses this agent's
/// weapons toward the point its rounds converge on (`weaponAimOf`).
std::optional<Vec3Point<ExactLength>> aim_target;
```

```cpp
// src/unbound/sync/serialization.hpp -- doc of serializePlayerControls and of the snapshot
// agent layout gain: "... view_yaw, view_pitch, then the aim target: a presence byte (0 = none,
// 1 = present; any other value is rejected with std::runtime_error by every decoder), followed,
// when present, by the point in the `putPoint` layout". k_snapshot_format_version = 49.
```

```cpp
// src/unbound/physics/weapon_pose.hpp

/// \brief Below this distance an aim point is too close to the point it is measured from to
///   define a direction (moved here from projectile.hpp, value unchanged).
inline constexpr MilliMeterF64 k_degenerate_aim_from_spawn_mm = 5.0 * mm;

/// \brief How far along the view an agent without an aim point aims (1 km).
inline constexpr MilliMeterF64 k_view_aim_distance_mm = 1'000'000.0 * mm;

/// \brief An agent's aim for posing and firing: `frame` is the unit direction the suit's firing
///   positions are rigid in, `target` the world point rounds converge on.
struct WeaponAim {
    Vec3<double> frame;
    Vec3<Length> target;
};

/// \brief `aim_target` if present, else `eyePoint(state) + aimDirFromViewAngles(state) *
///   k_view_aim_distance_mm`, rounded to whole mm.
[[nodiscard]] Vec3Point<ExactLength> effectiveAimTarget(
    PlayerState const& state, std::optional<Vec3Point<ExactLength>> const& aim_target);

/// \brief The aim of `state` toward `target` with view direction `view_dir`.
/// \pre `view_dir` is a unit vector.
/// \detail `target` is stored as given. `frame = normalize(target - eyePoint(state))` when that
///   distance exceeds `k_degenerate_aim_from_spawn_mm`, else `view_dir` exactly. So `frame` is
///   always unit; it does not depend on `view_dir` for any target farther than that threshold
///   (including targets behind the view); for a target on the eye ray ahead of the eye it equals
///   `view_dir` up to rounding. Translating the body and the target by the same vector leaves
///   `frame` unchanged.
[[nodiscard]] WeaponAim weaponAim(PlayerState const& state, Vec3<Length> const& target,
                                  Vec3<double> const& view_dir);

/// \brief `weaponAim(state, effectiveAimTarget(state, state.look.aim_target),
///   aimDirFromViewAngles(state))` -- the aim every viewer poses a remote agent with.
[[nodiscard]] WeaponAim weaponAimOf(PlayerState const& state);

/// \brief The direction a round leaving `spawn` flies for `aim` (before any pellet pattern).
/// \detail `normalize(aim.target - spawn)` when `|aim.target - spawn| >
///   k_degenerate_aim_from_spawn_mm` and `dot(aim.target - spawn, aim.frame) > 0`; otherwise
///   `aim.frame` (too close, or behind the spawn along the frame). Always unit. In the first case
///   the ray from `spawn` along the result passes through `aim.target`.
/// \pre `aim.frame` is a unit vector.
[[nodiscard]] Vec3<double> roundDirection(Vec3<Length> const& spawn, WeaponAim const& aim);

/// \brief Which of `weaponMuzzles(weapon)` a shot leaves from, given the author's spawn count
///   before the shot: `(spawned_before / p) % weaponMuzzles(weapon).size()` with
///   `p = max(1, weapon::describe(weapon).firing.pellets)`.
/// \detail Always below `weaponMuzzles(weapon).size()`; 0 for every single-muzzle weapon. Two
///   consecutive shots of a two-muzzle weapon (the second's `spawned_before` = the first's plus
///   `p`) get different indices.
[[nodiscard]] std::size_t muzzleIndexForShot(weapon::WeaponType weapon,
                                             std::uint64_t spawned_before);

/// \brief The box of the weapon in `slot` held at its firing position for `aim`.
/// \pre `aim.frame` unit; `slot < k_inventory_slot_count`; `state.loadout.weapons[slot]` is not
///   `k_none` (for `k_none` the result is finite with zero half extents).
/// \detail With `w` the weapon, `F = firingPoint(state, aim.frame, firingMountForSlot(slot,
///   state.loadout.weapons))`, `a = weaponMuzzleAnchor(w)`:
///   - `forward = roundDirection(F, aim)`; `right`/`up` = `detail::aimBasis(forward)`'s;
///     `half_extents = weaponFrameVec(weaponBoxHalfExtents(w))`;
///   - `center + forward * half_extents.z + right * a.right + up * a.up + forward * a.forward
///     == F` (the anchor sits on the firing position).
///   Hence the box does not depend on which muzzle fires next, and for a single-muzzle weapon the
///   round of `muzzlePoint` flies exactly along `forward`.
///   Clearance contract (developer 2026-09-28; downward aims may clip): for every suit, every
///   weapon whose category fires from `k_hand` or `k_left_shoulder` (melee excluded) held in a
///   numbered slot, and the railgun held in `InventorySlot::k_arm`, at every view pitch in
///   [0, +45] degrees with the target on the view ray at least 10 m from the eye
///   (`aim = weaponAim(state, eye + view * d, view)`), no point of any part of
///   `weaponPartPoses(pose, w, spin)` at any `spin` lies strictly inside any part of
///   `bodyPartPoses(state, aim.frame)` (spheres; capsules, with cylinders taken as capsules of
///   the same radius; boxes as oriented boxes).
[[nodiscard]] WeaponBoxPose firingWeaponPose(PlayerState const& state, WeaponAim const& aim,
                                             InventorySlot slot);

/// \brief `firingWeaponPose(state, aim, state.slots.current)`.
/// \pre as `firingWeaponPose` with `slot = state.slots.current`.
[[nodiscard]] WeaponBoxPose heldWeaponPose(PlayerState const& state, WeaponAim const& aim);

/// \brief Where the current weapon's shot with spawn count `spawned_before` leaves: with `b =
///   heldWeaponPose(state, aim)`, `m = weaponMuzzles(w)[muzzleIndexForShot(w, spawned_before)]`
///   and `a = weaponMuzzleAnchor(w)`: `b.center + b.forward * b.half_extents.z + b.right *
///   m.right + b.up * m.up + b.forward * m.forward` -- a point of the drawn box, equal to
///   `firingPoint(...) + b.right * (m.right - a.right) + b.up * (m.up - a.up) + b.forward *
///   (m.forward - a.forward)`.
/// \detail For a single-muzzle weapon this is exactly the firing position of the current slot's
///   mount for every `spawned_before`. For chaingun L and shotgun two consecutive shots leave
///   points `|m1 - m0|` apart (380 mm / 64 mm apart along `b.right` in today's part tables).
/// \pre as `heldWeaponPose`; the current weapon fires rounds (not melee, not `k_none`).
[[nodiscard]] Vec3<Length> muzzlePoint(PlayerState const& state, WeaponAim const& aim,
                                       std::uint64_t spawned_before);

// Unchanged signatures, callers now pass `aim.frame`:
// firingPoint(state, aim_dir, mount), throwOrigin(state, aim_dir), grappleMuzzlePoint(state, aim_dir).
// Removed: weaponMuzzleOffset (modelling), spawnAimDirection (projectile.hpp).
```

```cpp
// src/unbound/physics/action_gate.hpp

/// \brief The basis a hand-weapon shot of `author` toward `aim_target` leaves from: `origin` =
///   `muzzlePoint(author, aim, first_projectile_id & 0xFFFF'FFFF)` rounded to mm, with `aim =
///   weaponAim(author, aim_target, aimDirFromViewAngles(author))`; `aim_target`;
///   `shooter_velocity` the author's velocity; `yaw`/`pitch` the author's view.
/// \detail The origin is a point of the box `heldWeaponPose(author, aim)` that every viewer draws
///   (the ego with its own aim point, remote viewers through `weaponAimOf` once the tick's look
///   carries the same aim point), within the 1 mm rounding.
/// \pre `currentWeapon(author)` is a projectile weapon.
[[nodiscard]] LaunchBasis fireLaunchBasis(PlayerState const& author,
                                          Vec3Point<ExactLength> aim_target,
                                          std::uint64_t first_projectile_id);

/// \brief As `fireLaunchBasis` for a thrown arm projectile: `origin` = `throwOrigin(author,
///   aim.frame)` rounded to mm.
[[nodiscard]] LaunchBasis throwLaunchBasis(PlayerState const& author,
                                           Vec3Point<ExactLength> aim_target);

/// \brief `origin` = `throwOrigin(author, aim.frame)` rounded to mm (aim as in fireLaunchBasis);
///   otherwise unchanged.
[[nodiscard]] LaunchBasis flagThrowLaunchBasis(PlayerState const& author,
                                               Vec3Point<ExactLength> aim_target);

/// \brief `origin` = `grappleMuzzlePoint(author, aim.frame)` rounded to mm (aim as in
///   fireLaunchBasis); otherwise unchanged.
[[nodiscard]] LaunchBasis grappleLaunchBasis(PlayerState const& author,
                                             Vec3Point<ExactLength> aim_target);

/// \brief The projectile a spawning action produces for pellet `pellet_index` (as before, minus
///   the constraint): velocity = `basis.shooter_velocity` + launch speed along
///   `roundDirection(basis.origin, weaponAim(author, basis.aim_target,
///   aimDirFromYawPitch(basis.yaw, basis.pitch)))`, rotated by `k_shotgun_pattern[pellet_index]`.
/// \pre as before.
[[nodiscard]] ProjectileState spawnFromBasis(PlayerState const& author, AgentAction const& action,
                                             std::size_t pellet_index);

// stepAuthored: an in-time fire is judged against fireLaunchBasis(stepped author with the
// action's view, action.basis.aim_target, action.first_projectile_id) -- doc updated accordingly.
```

```cpp
// src/unbound/physics/projectile.hpp -- constraint parameter removed, docs updated:
ProjectileState spawnFiredProjectile(PlayerState const& state, PlayerInputState const& input,
                                     TickPoint spawn_tick, std::size_t pellet_index = 0);
ProjectileState spawnThrownProjectile(PlayerState const& state, PlayerInputState const& input,
                                      TickPoint spawn_tick);
/// \detail (both) The aim point is `effectiveAimTarget(author, input.controls.aim_target)`, with
///   `author` = `state` taking the input's view angles; the first projectile id's low half is
///   `state.projectiles_spawned`.
```

```cpp
// src/unbound/pose/weapon_motion.hpp, src/unbound/pose/arm_pose.hpp -- `Vec3<double> const&
// aim_dir` becomes `WeaponAim const& aim` in weaponBoxPoses, armPose, armWeaponBoxPose. Docs:
// every former `aim_dir` that orients an idle pose, the body heading or a firing position reads
// `aim.frame`; the held and the previous-slot boxes are `firingWeaponPose(state, aim, slot)`;
// the arm-weapon grip is `held.center - held.forward * (held.half_extents.z -
// k_arm_grip_inset_mm)`; the grapple launcher (armWeaponBoxPose, k_grapple) has
// `forward = roundDirection(grappleMuzzlePoint(state, aim.frame), aim)`, `right`/`up` from
// `detail::aimBasis(forward)`, and its muzzle end (`center + forward * half_extents.z`) exactly
// `grappleMuzzlePoint(state, aim.frame)`; the grapple grip is that muzzle minus `forward *
// (2 * half length - k_arm_grip_inset_mm)`.
```

## Acceptance criteria

1. `weaponMuzzleOffset`, `spawnAimDirection`, `weaponAimDirFromWorldPoint` and `weaponAimDirFromWorldPoint3d` no longer exist; `PlayerIntents` has no `aim_target`.
2. For every suit, every held projectile weapon (hand, left shoulder, arm-slot railgun), yaw 0 and 90°, view pitch −60/−30/0/+30/+60°, and target distances 2 m, 10 m and 100 m along the view: `fireLaunchBasis(author, T, id).origin` is within 1 mm of `muzzlePoint(author, weaponAim(author, T, view), id low half)`. The 1 mm is rounding.
3. Same inputs, single-muzzle weapons: the fired pellet-0 round's launch direction (velocity minus shooter velocity, normalized) and `heldWeaponPose(author, aim).forward` differ by at most `asin(1 mm / |T − origin|) + 1e-9` rad.
4. Same inputs, every weapon: the pellet-0 round's line passes within 1 mm of `T`.
5. Chaingun L and shotgun: two consecutive fires with no other spawn between leave from different muzzles, |Δorigin| equal to the muzzle spacing ±2 mm. All pellets of one shotgun shot share one origin.
6. The clearance contract in `firingWeaponPose`'s `\detail` holds for every suit, every covered weapon and pitch 0°…+45°. The grapple launcher box satisfies it too at level aim.
7. `weaponMuzzles` relations in its `\detail` hold for every weapon (sizes, mirroring, ring top, barrel parts, inside the model); `weaponMuzzleAnchor` is the exact mean.
8. After one `step()` with controls carrying an aim point, `look.aim_target` equals it; with `nullopt` it is `nullopt`. `weaponAimOf` of that state equals the `weaponAim` the ego computes from the same point and view.
9. Controls and snapshot round-trip preserves `aim_target` present or absent. A presence byte outside {0,1} is rejected. The version is 49.
10. Side view (2D and 3D): the ego's held box forward follows the cursor, measured from the eye. A remote viewer's pose of that agent (`weaponAimOf`) is the same box within 1 mm on each corner, given equal state and aim point.
11. `aimTargetFor` starts at the agent's eye.
12. `bazel test //...` is green. `tools/scene_viewer/scenes/weapons_h_chaingun_l_alternate.sh` and `weapons_i_near_target_third_person.sh` exist and run.

## Test contract

Tests live beside the code (`weapon_geometry_test.cc`, `weapon_pose_test.cc`, `projectile_test.cc`, `authored_actions_test.cc`, `serialization_test.cc`, `physics_world_test.cc`, `arm_pose_test.cc`, `weapon_motion_test.cc`, `scene_runner_test.cc`). Existing tests that pin the old contract are rewritten, not deleted without replacement:
- the `weaponMuzzleOffset` "forward == 0" and "zero for non-chaingun" tests;
- `MuzzlePointTest` ("same point for two weapons on one mount" still holds for single-muzzle weapons);
- the `ChaingunMuzzleOffset` test;
- everything passing a constraint to spawn functions;
- `renderer_test`'s `weaponAimDirFromWorldPoint` cases (deleted with the function).

| function | classes and boundaries | assert |
|---|---|---|
| `weaponMuzzles` | each `WeaponType`: chaingun s/m, chaingun l, shotgun, other enveloped, zero-envelope arm items and `k_none` | the size class; the relations in `\detail` (right/up sources from `weaponParts`, mirroring, ring radius rounding by the `(up±1)²` bracket, `forward <= 0` and inside the barrel/envelope, one shared `forward` per weapon) |
| `weaponMuzzleAnchor` | 1- and 2-muzzle weapons | mean; `right == 0` for the mirrored pairs |
| `effectiveAimTarget` | present; absent at level, up, down view | present → returned unchanged; absent → on the view ray from the eye at `k_view_aim_distance_mm` ±1 mm |
| `weaponAim` | target far ahead; on the eye ray; behind the eye; within and exactly at 5 mm of the eye; after translating body+target | `frame` unit; equals `normalize(target − eye)` beyond the threshold (also behind); equals `view_dir` at/below it; ≈ `view_dir` on the eye ray; translation-invariant |
| `weaponAimOf` | look with and without aim point | equals `weaponAim(state, effectiveAimTarget(...), aimDirFromViewAngles(state))` |
| `roundDirection` | target ahead; within 5 mm; behind along the frame; exactly perpendicular (dot == 0) | through the target in the first class; `aim.frame` otherwise; always unit |
| `muzzleIndexForShot` | single-muzzle; chaingun_l with consecutive counts; shotgun with counts differing by 6; count 0 | in range; 0 for single; alternates between consecutive shots |
| `firingWeaponPose` / `heldWeaponPose` | every suit × mount × {level, +45°, −45°, near-vertical ±} × target {2 m, 1 km, degenerate}; `k_none` | orthonormal basis; anchor on `firingPoint`; `forward == roundDirection(F, aim)`; `k_none` finite, zero extents; **clearance contract** (below) |
| `muzzlePoint` | single- and two-muzzle weapons, consecutive counts | on the drawn box (the formula); equals the firing point for single-muzzle; spacing for pairs |
| `fireLaunchBasis` | as criterion 2; id low half even/odd | origin within 1 mm of `muzzlePoint`; unchanged yaw/pitch/velocity/aim_target fields |
| `throwLaunchBasis`, `flagThrowLaunchBasis`, `grappleLaunchBasis` | every suit, level and ±45°, target ahead and 2 m away | origin within 1 mm of `throwOrigin`/`grappleMuzzlePoint` at `weaponAim(...).frame` |
| `spawnFromBasis`, `spawnFiredProjectile`, `spawnThrownProjectile` | criterion 3/4 inputs; degenerate aim (target on origin, behind); shotgun pellets 0..5 | direction per `roundDirection`; pellet 0 exact; pellets share the origin |
| `stepAuthored` / `checkAuthoredActions` | an honest chaingun_l fire at even and odd spawn counts; an origin shifted by > `k_action_origin_tolerance_mm` | honest passes (both barrels); shifted refused `k_implausible_origin` |
| `step` (look) | controls with aim point, without | `look.aim_target` copies it |
| serialization | controls batch and snapshot with present/absent aim point; presence byte 2 | round-trip equal; byte 2 throws `std::runtime_error`; version byte 49 |
| `weaponBoxPoses`, `armPose`, `armWeaponBoxPose` | held slot current and switch complete; grapple | held entry equals `heldWeaponPose(state, aim)`; arm-weapon held box equals `firingWeaponPose(state, aim, k_arm)`; grapple muzzle end on `grappleMuzzlePoint(state, aim.frame)` and forward per its doc; the existing hand-grip identities still hold |
| `aimTargetFor` (scene runner) | look level, up, down | on the ray from `eyePoint` |

Clearance test (criterion 6):
- Setup: body at the origin, yaw 0 plus one other yaw. Pitch 0, 15, 30 and 45°. Target at 10 m and at 1 km on the view ray. 24 evenly spaced spin angles.
- Each weapon part is sampled on a grid of at most 10 mm spacing, surface included.
- A sample must not lie strictly inside any posed body part. Test-local geometry: sphere; capsule, with cylinders treated as capsules; oriented box.
- Report the offending suit, weapon, pitch and part on failure.

Smoke scenario: `stepWorld` with one heavy agent holding chaingun_l, controls with an aim point 20 m ahead and 3 m to the left, fire held for enough ticks for three shots.
- Every spawned round's origin lies on `muzzlePoint` of the pre-step pose.
- Consecutive origins alternate sides.
- Each round's line passes within 1 mm of the aim point.
- The next snapshot's `look.aim_target` carries the point.
- Serialize and deserialize the world: a remote `weaponAimOf` reproduces the same held box.

Do not test:
- inset values, exact muzzle `forward`, ring radius as a literal (only the bracket relation), `k_view_aim_distance_mm`'s value;
- any pixel output, internal helpers, spin phase at a fire tick.

Relations only: "spacing equals `|muzzle1 − muzzle0|`", not "380 mm".

## Playtest steps

The orchestrator copies these into PLAYTEST.md. Settings: `./play --host`, default config, 1920×1080 and 1280×720 windows. Loadouts are edited in the loadout screen (N); weapons are selected with 1–4; Z toggles first/third person, X the side view.

1. **Chaingun L alternation, first person, heavy.** Fire at a wall ~3 m away and then at a distant hill.
   - Correct: tracers visibly alternate between the upper-left and upper-right barrel ring and land on the crosshair centre at both ranges.
   - Wrong: all from one side, from between the clusters, or impacts off-centre.
   - Over-corrected: the whole gun twitches sideways every shot (the box must not move between shots).
2. **Shotgun, first person, each suit.** Fire 4 times at a wall 5 m away. Successive blasts come from the left and the right barrel alternately, and the centre pellet hits the crosshair. The pattern's slight up-right bias is known and out of scope.
3. **No clipping at level and up, third person (Z), each suit.** Weapons: pistol, shotgun, chaingun S/M/L, grenade launcher M, impaler S, mortar, arm railgun, grapple. Look level, then up to about 45°, orbit the camera or use a second client to see the front and the side.
   - Correct: no weapon enters the chest, shoulder or helmet.
   - Accepted: clipping when looking down.
   - Over-corrected: weapons float visibly far in front of the suit (more than a hand's width past where the arms could plausibly reach at level).
4. **Near target, third person.** Put the crosshair on a wall 2 m away, then on the sky. The gun turns a few degrees toward the wall point and rounds hit the crosshair. Developer judgement: is the turn distracting when the crosshair sweeps across a near edge? If yes, open a follow-up; do not smooth in this plan.
5. **Side view (X) and a second client** (`./play --connect 127.0.0.1` on the same machine). The host moves the cursor in a full circle around the suit. On the host, the gun follows the cursor and rounds leave the drawn muzzle through the cursor. On the second client, the host's gun points the same way; before this plan it stayed level.
6. **First person, heavy, chaingun L.** The barrels no longer surround the eye. The view blockage is less than before (reference `after/weapons_c_chaingun_l/700.png` in the modelling-firing-positions art run).

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green.

1. **Muzzle table** (modelling only). Add `k_weapon_muzzle_max`, `weaponMuzzles`, `weaponMuzzleAnchor` with every inset 0 and the `static_assert`s. Keep `weaponMuzzleOffset` for now. Add tests for the new functions. Disjoint from other plans' files except `weapon_geometry.hpp`.
2. **Aim point on the wire.**
   - Move `aim_target` from `PlayerIntents` to `PlayerControls` as an optional, and add `AgentLook::aim_target`, copied by `step()`.
   - Add `effectiveAimTarget`, `k_view_aim_distance_mm` and `k_degenerate_aim_from_spawn_mm` (moved) to `weapon_pose.hpp`.
   - Update the serialization (version 49), `heldInput`, the keymap, the tutorial boss, the scene runner (including `aimTargetFor` from the eye), `world_step.cpp`'s decide path and `spawnFired/ThrownProjectile` (reading `controls.aim_target` through `effectiveAimTarget`), and all tests that set `intents.aim_target`.
   - Behaviour is otherwise unchanged. Cannot run in parallel with any plan touching `agent_input.hpp` or `serialization.cpp`.
3. **Aim model and spawn path, all callers in one step.** The signature change forces the pose, render and tool callers to change together, so this step builds only as a whole.
   - Add `WeaponAim`, `weaponAim`, `weaponAimOf`, `roundDirection` and `muzzleIndexForShot`.
   - Change `firingWeaponPose`, `heldWeaponPose` and `muzzlePoint` to take `WeaponAim`, and remove `weaponMuzzleOffset`.
   - Rewrite the launch bases and `spawnFromBasis`, drop the constraint parameters, delete `spawnAimDirection`, and pass the id to `fireLaunchBasis` in `world_step.cpp` and `judgeBasis`.
   - Switch `weaponBoxPoses`, `armPose`, `armWeaponBoxPose` and every render wrapper and caller to `WeaponAim`. Remove `weaponAimDirFromWorldPoint(3d)`.
   - Rewrite the tests that pinned the old contracts.
4. **Insets.** Add the clearance test, then set each weapon's `inset` by the rule; `static_assert` the inside-the-model bound. Stop and report if a weapon cannot clear.
5. **Scenes and docs.** Add two scripts; each runs `bazel-bin/tools/scene_viewer/scene_viewer --out "$out" --size 1280x720`, like `weapons_c_chaingun_l.sh`:
   - `tools/scene_viewer/scenes/weapons_h_chaingun_l_alternate.sh`: `--suit heavy --weapons melee,pistol,chaingun_s,chaingun_m,chaingun_l --camera front --do "switch:4@0,fire_hold:1000@100"`, with `--at` at four consecutive shot times after 300 ms. The coder derives the times from chaingun_l's fire cooldown and puts the arithmetic in the header comment.
   - `tools/scene_viewer/scenes/weapons_i_near_target_third_person.sh`: `--suit medium --weapons melee,pistol,chaingun_m --camera third --do "switch:2@0,look:0,-20@0,fire@400" --at 300,420`, pitched down so the crosshair ray hits terrain within a few metres. The header comment says what the picture must show.

   Update the `\detail`/header comments that referenced the removed functions (`world_state.hpp`, `projectile.hpp`, `renderer.hpp`, `view_state.hpp`, `entity_effects.hpp`, `weapon_motion.hpp`).

Steps 1 and 2 are independent and may land in either order; 3 needs both; 4 needs 3.

## Open questions

None. Decisions with the developer on 2026-09-28:
- The aim point is replicated through `PlayerControls` and `AgentLook`.
- The shotgun alternates barrels per shot.
- The clip-free range is 0°…+45°.
- "Easily held" means no intersection only; grip reach and shoulder seating stay out of scope.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: suit table (unchanged); part tables for muzzle `right`/`up`; the inset rule (engineering, clearance-driven, audit values as expectation); `k_view_aim_distance_mm` (engineering, < 0.05° convergence); 5 mm (existing); version 48 → 49.
- [x] No new dependency edge violates MAP.md; no include cycle (`weapon_pose.hpp` already includes the weapon table and modelling; `projectile.hpp` keeps not including `weapon_pose.hpp`, its `.cpp` does).
- [x] Simulation invariants hold: `stepWorld` stays pure; the spawn origin is rounded to mm at the `LaunchBasis` boundary as today; the new state (`AgentLook::aim_target`) is fixed-point.
- [x] Acceptance criteria and test contract cover every "In" scope line (1: criteria 2–4, 8, 10; 2: 8–10; 3: 5, 7; 4: 2, 5; 5: 6; 6: 11–12).
- [x] Open questions empty.
