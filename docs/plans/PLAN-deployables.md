# PLAN-deployables: mines and the protector turret

Status: in progress (coder live, 2026-09-07)
Backlog source: docs/backlog/add-deployables.md
Concept sources: "csvs/unbound - numbers - weapons.csv" rows `mine — hovers where you place it (also mid-air), explodes on proximity (friend and foe)`, `deployables`, `protectorturret — (needs at least 5 gren slots) shoots down all slow projectiles/grenades within small radius (1/[s])`; "csvs/unbound - weapons - public summary.csv" rows `(mine) — stays where it is (does hover), no friend or foe detection, explodes on contact or damage`, `deployables — alternative to grenades, one takes all greande slots`, `(protector) — has beam gun, shoots down incoming projectiles within certain range/frequency`, `no automation — no aim assist, auto aim, no-player damage (turrets etc.)`; "csvs/unbound - loadout.csv" rows `arm-slot — all armors; usually grenades (# carried varies on armor), or deployables …`, `deployables — are an alternative to grenades and take up all grenade slots`; "csvs/unbound - numbers - armors.csv" rows `armor [hitpoints] 500/1500/3500`, `shield [hitpoints] 500/500/500` (the protector's own numbers are scaled from these).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The developer's draft, verbatim:

> Generate a plan to add deployables.
> - the mine chassis for the grenades is a deployable internally (model es 30cm Radius disc)
> - deployables are non-player objects that can be placed and interacted with
> - placed means that the large utility arm that is also used to throw grenades puts them somewhere within its reach (2m around ego) on the ground
> - windup same as grenade throwing, animation similar
> - they have hit points and may have shields, if they run out of hit points, they are destroyed and removed from play
> - if they are placed outside the out of bound grid, they get destroyed
> - their behavior is simple and reproducible, the mine, for instance, explodes if any suit moves farther away from it, once they were in 80% of its blast radius
> - the second introduced deployable is the protector turret. (Modelled as 50cm radius 50cm height tower with a half sphere top (same radius) that sports a light chain gun.) => It tracks any enemy-team large projectile within 10m radius and shoots straight at it (taking a linear extrapolation of the projectiles` trajectories into account). If there are multiple targets, it shoots at the closest one.

Resolved with the developer (2026-09-07), binding for this plan:

1. **Two mine chassis.** `mine` (the existing hover mine) is *thrown* and becomes a mine deployable the tick it would settle (1 s of flight or first contact, mid-air allowed, CSV "also mid-air"). A new `ground_mine` chassis is *placed* like the turret (2 m reach, on the ground). Both are grenade chassis (they use the grenade pouch, 3/4/5 per suit, 10 s refill each).
2. **Mine trigger = nearest-distance rises.** Each tick take the nearest agent distance `d` (any team, the owner included). The mine arms once `d <= 80 %` of its blast radius; while armed it detonates on the first tick `d` is strictly greater than the previous tick's `d`. Contact, any damage (hitpoints 1) and lifetime expiry also detonate it. No agent on the field: disarmed.
3. **The turret fires ordinary light-chaingun rounds** (`ProjectileKind::k_chaingun_round`, `weaponSpec(k_chaingun_s)`: 66.7 ms cadence, 833 m/s), lead-aimed. **No magic rules:** a round hurts any agent that steps into it exactly like a hand-fired chaingun round would (friendly-fire rule included, "your own fault"); a struck *explosive* projectile **detonates in place**; a struck *non-explosive* projectile (ball, later shurikens) is pushed off course by the existing body collision. This "a bullet detonates an explosive projectile" rule is general: hand chainguns get it too.
4. **Turret pouch:** the protector needs 5 grenade slots (heavy only), the heavy carries **1**, refill **50 s** (5 × the grenade refill), and **at most one alive per owner** — placing a new one destroys the owner's previous one.

## Goal

The arm slot grows from "throw a grenade" into the CSV's multifunctional utility arm: it can *place* objects that persist and act on their own — a ground mine, a hover mine that settles into a real object, and the protector turret that shoots incoming ordnance down. This is TARGET.md's "more weapons / suits" horizon done through the one arm slot the loadout CSV reserves for it, on top of the destructible-deployable substrate that already exists (STATUS "Deployables: destructible placed boxes"), and it turns the mine from a special projectile state into the same object class every future deployable will use.

## Scope

- In:
  - `DeployableState` gains a `kind` (`k_box` = today's tutorial block, `k_mine`, `k_protector_turret`) and the per-kind behaviour state (mine arming, turret aim/cooldown/round counter, lifetime); `WorldState` gains a deterministic `next_deployable_id` counter that `stepWorld` and `GameServer::addDeployable` both mint from.
  - The arm places deployables: `ArmItem::k_protector_turret` and the new `GrenadeChassis::k_ground_mine` are *placed* (2 m reach along the aim, dropped to the ground by a downward clearance cast) with the unchanged `stepArm` spin-up/cooldown, so the throwing-arm animation (`armMotion`/`armPose`) applies as is.
  - The thrown `k_mine` grenade converts into a mine deployable the tick `stepProjectile` would set `ProjectileMotion::k_hover`; the hovering-projectile proximity code is deleted.
  - Mine behaviour (arm/trigger/contact/damage/lifetime → explosion with the grenade yield and the mine's payload) and protector behaviour (target selection within 10 m, closest first, lead-aimed light-chaingun rounds at the chaingun S cadence, aim state for rendering).
  - Projectile-vs-projectile: a bullet (`isSmall` kind) striking an explosive projectile (`has_explosion`) detonates it (both despawn); every other pair keeps today's bounce.
  - Deployables outside `effectivePlayBounds(map)` (PLAN-out-of-bounds-grid) are destroyed without a blast, the tick they are placed/settle/found there.
  - One alive protector per owner; placing another destroys the previous.
  - Loadout: `Loadout::arm_item` (`grenade` | `protector`), validated (protector ⇒ ≥ 5 grenade slots ⇒ heavy), config key `loadout_N_arm_item`, loadout-screen combo, loadout-stats line, `SpawnRequestData` byte; `grenade_chassis` gains the `ground_mine` token.
  - HUD arm row: pip count/refill from `armCapacity`/`armReloadNs` (1 pip, 50 s for the protector); name "Protector".
  - Wire: snapshot format 17 → 18 (new deployable fields, `next_deployable_id` in every snapshot's header); deployables ride the **lean** snapshot too.
  - Render 3D: mine = 30 cm-radius disc, protector = 50 cm tower + hemisphere + barrel along its aim; 2D keeps the box cross-section. Scene viewer `--deployables` + a checked-in scene.
  - Events: `FireEvent` per turret round (owner = the placer), `DespawnEvent` for a converting mine, `ExplosionEvent` for a mine blast, `DeployableDestroyedEvent` for every removal (cap replacement, bounds, detonation, damage).
- Out (non-goals and follow-ups):
  - The marker turret, `emp`/`rubber` payloads, flag/ball arm items (ISSUES "Weapons-balance follow-ups").
  - Turret spin-up, slew-rate limits, pitch limits, gravity/drag-aware ballistics (linear extrapolation only, per the draft).
  - Placing onto another deployable (the ground cast sees map solids only); refusing a placement that overlaps an agent/deployable (overlaps coexist as two solids; the kernel pushes agents out).
  - A placement sound, a "deployed" HUD marker, minimap/overview symbols for deployables, 2D silhouettes per kind, browser panel UI for the new key beyond the generic `key = value` round-trip.
  - Turret kill/damage stats beyond what falls out of `owner` attribution (a turret's hit is the placer's `DamageEvent`).
  - Bots never place deployables.

## Current state

- **Deployables** (STATUS "Deployables: destructible placed boxes", landed `78f14a6`): `src/unbound/physics/deployable.hpp` (`:types`) `DeployableState{id, owner, team_id, center, half_extents, yaw, hitpoints, hitpoints_max, shield, shield_max, last_damage}` + `deployableSolid` (a `StructureKind::k_box`); `physics/deployable_step.{hpp,cpp}` (`:sim`) `worldSolids`, `applyDeployableDamage`, `stepDeployableShield`; `WorldState::deployables`; `world_step.cpp` L108–112 builds `solids` once per tick, L200–222 direct-hit damage on a deployable impact, L268–274 splash via `applyExplosionForce(..., &next.deployables, ...)`, L282–306 shield regen, destroyed events (killer = last `DeployableDamageEvent` naming it this tick, else 0) and prune. Producer: only `GameServer::addDeployable`/`removeDeployable` (`server/game_server.{hpp,cpp}` L58–84, `m_next_deployable_id`) fed by `physics/tutorial_course.cpp` `courseDeployables()`. Wire: `sync/serialization.cpp` `putDeployable`/`getDeployable` L454–490, `SnapshotSections::k_deployables` only in `k_full`; `game_host.cpp` L654–656 builds full (`k_full`) and lean (`k_agents_only`) datagrams, `k_full_snapshot_period = 4`. Render: `render/renderer.cpp` `drawDeployableSlices` (2D box cross-section + bars), `render/renderer3d_impl.cpp` L635–662 (box + shield shell, `deployableColor`), `app/session.cpp` L757 publishes `world.deployables`, `app/frame_scene.cpp` L82 copies them into `FrameScene::deployables`; `client/remote_projectile_reconstructor.hpp` `step(..., deployables)`.
- **The arm** (STATUS "The arm slot", "Weapons balance … modular grenades"): `physics/arm_item.hpp` `ArmItem{k_grenade}` (`k_arm_item_count = 1`); `physics/weapon.hpp` `projectileKindFor`, `armItemName`; `physics/grenade.hpp` `GrenadeChassis{k_impact,k_bouncy,k_sticky,k_mine}` (`k_grenade_chassis_count = 4`, tokens), `GrenadePayload`, `GrenadeSpec`, `ProjectileMotion{k_free,k_stuck,k_hover}`; `physics/physics_world.hpp` `stepArm(charge, cooldown, held, release_locked, grenades_ready, spinup, reload, dt)`; `physics_world.cpp` L1372–1408 pouch refill (`Suit::grenadeCount()`, `k_grenade_reload_ns`) and the `stepArm` call, L1456 `throw_requested_this_tick`; `world_step.cpp` L184–199 spawns the thrown projectile with id `(agent_id << 32) | projectiles_spawned` and a `FireEvent`; `physics/arm_pose.hpp` `armMotion`/`armPose` read only `arm_charge_ns`/`arm_cooldown_remaining`; `physics/weapon_table.hpp` `k_arm_throw` row (300 ms cooldown, 41.7 m/s) and `k_chaingun_s` row (66'666'667 ns, 833'333.33 mm/s, `flat_hit_damage` 30); `physics/constants.hpp` `k_arm_spinup_ns`, `k_grenade_reload_ns`; `physics/suit.hpp` `grenadeCountForSuit` 3/4/5, `suitRadiusMm` 300/500/700.
- **Mine projectile today**: `physics/projectile.cpp` L458–476 sticky/mine settle transition (`motion_out = k_hover`), L606–660 per-chassis proximity (`k_mine` gated on `k_hover`), L175–180 stuck/hover skip motion; `projectile.hpp` `chassisProperties(k_mine) = {settle 1 s, lifetime 60 s, proximity 500 mm}`; `ProjectileState{owner, owner_team, chassis, payload, motion, damage_percent, weapon, impact_solid (transient), should_despawn}`; `resolveProjectileCollisions` pair loop L740–776 (`sweptAabbOverlapPairs`, `isSmall` small-vs-small skip, `resolveBodyCollision`); `world_step.cpp` L242–274 explosion pass keyed on `should_despawn && has_explosion`, `DespawnEvent` per despawn.
- **Loadout / config / HUD**: `physics/loadout.hpp` `Loadout{suit, weapons, grenade}`, `validateLoadout`/`repairLoadout`; `config/game_config.hpp` L403–481 nine `loadout_N_*` groups (8 keys each), `config/game_config_fields.cpp` L18–80 registration, `app/loadout_config.cpp` bridge, `configs/default.loadouts.cfg` (pinned by `config/default_config_files_test`), `app/loadout_screen.cpp` L131–150 `drawGrenadeChassisCombo` (`k_chassis_options` array of 4), L231–239 the grenade line, `app/loadout_stats.cpp` L65–68 `grenade_line`; `net/messages.cpp` L744–770 `decodeSpawnRequest` (suit, weapons, chassis, payload, …); `app/session.cpp` L350–366 `makeSpawnState…` (the ONE spawn-state builder; `GameHost` gets it injected as `m_spawn_factory`), sets `grenade`, `grenades_ready`; `render/hud.cpp` L68–80 `grenadePipFills`, L473–520 `draw_grenade_row`.
- **Ground/bounds queries**: `world/jet_clearance.hpp` `clearanceAlong(map, start_mm, direction, range_mm, step_mm, probe_mm)` (marching cast, map solids only; `physics:sim` already depends on it); PLAN-out-of-bounds-grid (Status: ready, **must land before this plan**) adds `world/play_bounds.hpp` `PlayBoundsMm`, `boundsContain(bounds, x_mm, y_mm)` and `map_data.hpp` `effectivePlayBounds(map)`; its Out-of-scope line "Deployables thrown past the bounds land outside … allowed for now" is what this plan closes.
- **Render 3D helpers**: `render/entity_renderer.hpp` `addOrientedCylinder(center, axis, radius, half_length, color)`, `addSphere(center, radius, color)`, `addOrientedBox`; `render/visuals.hpp` `deployableColor`, `colorForProjectileKind`, `weaponColor`; `physics/weapon_pose.hpp` `aimDirFromYawPitch(yaw_rad, pitch_rad)`, `core/angle.hpp` `yawFromQuantum`/`pitchFromQuantum`, `k_pitch_quarter_turn_units`.
- **ISSUES.md touched**: "Weapons-balance follow-ups" (c) deployables (turret/sensor chassis) — the protector half closes, the marker stays; (e) mines detonating on damage — closes; "Deployables leftovers … No placement path exists yet" — closes. STATUS "Deployables", "The arm slot", "Weapons balance" sections get the landed capability.

## Design

### Data (all `physics:types` leaves)

`src/unbound/physics/deployable.hpp`:

```cpp
enum class DeployableKind : std::uint8_t { k_box, k_mine, k_protector_turret };
inline constexpr std::size_t k_deployable_kind_count = 3;

struct DeployableState {
    // existing fields unchanged: id, owner, team_id, center, half_extents, yaw, hitpoints,
    // hitpoints_max, shield, shield_max, last_damage
    DeployableKind kind = DeployableKind::k_box;
    GrenadePayload payload = GrenadePayload::k_explosive;   // k_mine only
    std::uint8_t damage_percent = 100;                      // k_mine only
    NanosecondI64 lifetime_remaining_ns = 0 * ns;           // 0 = unlimited; k_mine: counts down
    bool mine_armed = false;                                // k_mine only
    std::int32_t mine_nearest_mm = 0;                       // k_mine only, valid while mine_armed
    std::uint16_t aim_yaw = 0;                              // k_protector_turret: barrel yaw (quantum)
    std::int16_t aim_pitch = 0;                             // k_protector_turret: barrel pitch (quantum)
    NanosecondI64 fire_cooldown_remaining_ns = 0 * ns;      // k_protector_turret
    std::uint32_t rounds_fired = 0;                         // k_protector_turret: round id counter
};
```

Shape constants (draft numbers) live beside the struct: `k_mine_radius_mm = 300.0 * mm`, `k_mine_half_thickness_mm = 50.0 * mm` (engineering choice: a 10 cm disc), `k_protector_radius_mm = 500.0 * mm`, `k_protector_tower_height_mm = 500.0 * mm` (the hemisphere adds another 500 mm, so the solid is a 1 m cube). `deployableHalfExtents(kind)`: mine `{300, 300, 50}`, protector `{500, 500, 500}`, box `{0,0,0}` (caller-defined). Geometry convention: `center` is the solid's centre; for the protector the tower spans `center.z − 500 … center.z`, the hemisphere is centred **at `center`** with radius 500 (its top at `center.z + 500`); the barrel pivot is `center`. `deployableSolid` is unchanged (still the box from `half_extents`).

Behaviour constants, same header: `k_mine_arm_fraction_percent = 80` (draft), `k_protector_track_radius_mm = 10000.0 * mm` (draft), `k_protector_muzzle_mm = 1100.0 * mm` (engineering: outside the cube's 866 mm half-diagonal plus the 60 mm round radius, so a round never spawns inside its own turret), `k_protector_hitpoints = 1500`, `k_protector_shield = 500` (engineering choice: the medium suit's armor/shield row), `k_mine_hitpoints = 1` (CSV "explodes on … damage": any hit destroys it), `k_deployable_projectile_id_flag = 1ull << 63`.

`src/unbound/physics/world_state.hpp`: `std::uint64_t next_deployable_id = 1;` on `WorldState` (doc: minted by `stepWorld` placements/conversions and by `GameServer::addDeployable`; never 0; rides every snapshot).

`src/unbound/physics/grenade.hpp`: `GrenadeChassis::k_ground_mine` appended (raw byte 4), token `"ground_mine"`, `k_grenade_chassis_count = 5`; doc: "placed by the arm within reach, never flies; `chassisProperties(k_ground_mine)` is `{}`". `chassisProperties(k_mine)`: `proximity_radius_mm` becomes 0 (unused; the deployable's 80 % rule replaces it), `settle`/`lifetime` unchanged. `ProjectileMotion::k_hover` doc: "transient — set by `stepProjectile` on the settle tick; `stepWorld` converts such a projectile into a mine deployable before the tick ends, so no `k_hover` projectile ever survives a `stepWorld` or rides the wire".

`src/unbound/physics/arm_item.hpp`: `ArmItem::k_protector_turret` (byte 1), `k_arm_item_count = 2`, `armItemToken` ("grenade"/"protector") and `armItemFromToken` (unknown → `k_grenade`), constexpr like the grenade tokens.

`src/unbound/physics/constants.hpp`: `k_protector_min_grenade_slots = 5` (CSV), `k_protector_reload_ns = 5 * k_grenade_reload_ns` (50 s: "takes up all grenade slots", one refill per slot), `k_deploy_reach_max_mm = 2000.0 * mm` (draft), `k_deploy_clearance_mm = 100.0 * mm`, `k_deploy_probe_up_mm = 1000.0 * mm`, `k_deploy_probe_range_mm = 4000.0 * mm`, `k_deploy_probe_step_mm = 50.0 * mm` (engineering choices for the ground cast).

`src/unbound/physics/weapon.hpp` (`:types`): `armCapacity(SuitType, ArmItem)`, `armReloadNs(ArmItem)`, `armPlaces(ArmItem, GrenadeSpec)`, `armItemName(k_protector_turret) = "Protector"`, `projectileKindFor(k_protector_turret) = k_grenade` (never used: `armPlaces` is true for it — documented).

`src/unbound/physics/loadout.hpp`: `Loadout::arm_item = ArmItem::k_grenade` (last member, aggregate-compatible); `validateLoadout` adds: raw `arm_item` byte `< k_arm_item_count`, and `arm_item == k_protector_turret` requires `grenadeCountForSuit(suit) >= k_protector_min_grenade_slots`; `repairLoadout` resets a failing `arm_item` to `k_grenade`; the `grenade.chassis` range check uses the new count.

### Placement (`physics/deployable_step.{hpp,cpp}`, `:sim`)

`deployPlacement(placer, input, map, kind)`:
1. `aim = input.aim_target − capsule centre` (capsule centre = feet + `suitHeightMm/2`), horizontal part `h = (aim.x, aim.y)`. If `|h| < 1 mm`, `h = (cos(yawFromQuantum(input.view_yaw)), sin(…))` (the sim's yaw convention, 0 ⇒ world +x).
2. `reach = clamp(|h|, reach_min, k_deploy_reach_max_mm)` with `reach_min = suitRadiusMm(placer.suit_type) + deployableHalfExtents(kind).x + k_deploy_clearance_mm` (light+mine 700 mm, heavy+protector 1300 mm — always < 2000).
3. `xy = capsule centre xy + ĥ · reach`, rounded to int mm.
4. Ground: `clearanceAlong(map, {x, y, feet.z + k_deploy_probe_up_mm}, {0,0,−1}, k_deploy_probe_range_mm, k_deploy_probe_step_mm, 0)`. `hit && distance > 0` ⇒ `ground_z = start.z − distance`; `hit && distance == 0` (the start sample is already solid: the spot is inside a wall) or no hit (a drop deeper than 4 m) ⇒ `ground_z = feet.z` (placed at the placer's level; it hovers or sits embedded — accepted, follow-up in ISSUES).
5. `center = (x, y, ground_z + deployableHalfExtents(kind).z)`.

`placedDeployable(kind, placer, input, center, id, now)`: owner/team from the placer, `half_extents = deployableHalfExtents(kind)`, `yaw = input.view_yaw`, `aim_yaw = input.view_yaw`, `aim_pitch = 0`; mine: `hitpoints = hitpoints_max = k_mine_hitpoints`, no shield, `payload = placer.grenade.payload`, `damage_percent = weaponSpec(k_arm_throw).damage_percent` halved for `k_kinetic` (exactly `spawnThrownProjectile`'s rule), `lifetime_remaining_ns = chassisProperties(k_mine).lifetime`; protector: `hitpoints = hitpoints_max = k_protector_hitpoints`, `shield = shield_max = k_protector_shield`, `lifetime 0`.

`mineFromProjectile(p, id)`: kind `k_mine`, `center = p.position` (mid-air allowed), owner `p.owner`, team `p.owner_team`, `payload`/`damage_percent` copied, `lifetime_remaining_ns = chassisProperties(k_mine).lifetime`, yaw 0, mine numbers as above.

### Mine (`stepMine`)

Blast radius `R = yieldPropertiesForProjectile(k_grenade).explosion_radius_mm` (6000 mm); arm radius `R · k_mine_arm_fraction_percent / 100` (4800 mm). Per tick, with `agents` = every agent still on the field (the dying ones included, they are pruned later in the same `stepWorld`):
1. `d` = min over agents of the distance from `center` to the agent's capsule **axis segment** (`feet + radius … feet + height − radius`, `collisionVolumeForSuitType`), rounded to int mm; `contact` = that agent's `d <= suitRadiusMm + k_mine_radius_mm`.
2. Lifetime: `lifetime_remaining_ns = max(0, lifetime − dt)`; reaching 0 this tick ⇒ `detonate`.
3. No agent at all ⇒ `mine_armed = false`, return (lifetime rule still applies).
4. `contact` ⇒ `detonate`.
5. `mine_armed && d > mine_nearest_mm` ⇒ `detonate`.
6. `mine_armed = (mine_armed || d <= arm radius) && d <= R`; `mine_nearest_mm = d`.
Returns `{next state, detonate}`; the caller zeroes `hitpoints` on `detonate`. A mine at `hitpoints <= 0` for any reason other than the bounds rule explodes (see the tick order). Consequence to document: an agent that dies inside the arm radius makes `d` jump to the next-nearest agent, which may detonate the mine — accepted.

### Protector (`stepProtector`)

1. `fire_cooldown_remaining_ns = max(0, cooldown − dt)`.
2. Target: among `projectiles` those with `!isSmall(kind)`, `!should_despawn`, `motion == k_free`, `hostileToDeployable(p, turret)`, and `|p.position − center| <= k_protector_track_radius_mm` — the closest (ties: lowest vector index).
3. With a target: `t` from the intercept quadratic `(v·v − s²) t² + 2 (r·v) t + r·r = 0` (`r = p.position − center`, `v = p.velocity`, `s = weaponSpec(k_chaingun_s).muzzle_speed`; `|a| < 1e-9` ⇒ `t = −c/b` if that is positive else 0; no positive root ⇒ `t = 0`); `dir = normalize(r + v t)` (`|r + v t| == 0` ⇒ `dir = (1,0,0)`); `aim_yaw`/`aim_pitch` = quantised `atan2(dir.y, dir.x)` / `asin(dir.z)` (pitch clamped to `±k_pitch_quarter_turn_units`). Without a target the aim is unchanged.
4. With a target and `fire_cooldown_remaining_ns == 0`: `round = ProjectileState{kind k_chaingun_round, weapon k_chaingun_s, owner = turret.owner, owner_team = turret.team_id, id = deployableProjectileId(turret.id, rounds_fired), position = center + dir · k_protector_muzzle_mm, prev_position = position, velocity = dir · s (rounded to int mm/s), spawn_timestamp = now, damage_percent = spec.damage_percent}`; `++rounds_fired`; cooldown = `spec.fire_cooldown`.

`hostileToDeployable(p, d)`: both teams non-zero ⇒ `p.owner_team != d.team_id`; otherwise `p.owner != d.owner`. `isSmall` is `projectile.hpp`'s existing predicate (chaingun rounds only today).

Rounds are ordinary chaingun rounds: `resolveProjectileCollisions` damages agents with `damageLands(owner, owner_team, …)`, the owner grace (`k_owner_collision_grace`) shields the *placer* for the round's first ticks as for any own shot, and `DamageEvent.source_owner` is the placer (stats attribute the turret's hits to them).

### Bullet detonates explosive (`resolveProjectileCollisions` pair loop)

Inside the `sweptAabbOverlapPairs` loop, after `sweptSphereSphereOverlap` reports a hit: if exactly one of the pair `isSmall` and the other's `yieldPropertiesForProjectile(kind).has_explosion` is true, then both positions move to `hit_t` and both get `should_despawn = true`; no `resolveBodyCollision`, no separation nudge. Every other hitting pair keeps today's body collision. The explosion pass then spawns the blast with the explosive's own owner/team/payload (its owner is "who fired the mortar", the deliberate reading of "your own fault"). A `k_stuck` sticky is in the loop with a static sweep and therefore also detonates when shot.

### `stepWorld` tick order (`world_step.cpp`)

0. Carry-forward, `solids = worldSolids(map, next.deployables)` (unchanged: a deployable placed *this* tick is a solid from the next tick on).
1. Agents step; hand fires (unchanged).
2. Arm launches: for each agent with `throw_requested_this_tick`: if `armPlaces(agent.arm_item, agent.grenade)` ⇒ `kind = arm_item == k_protector_turret ? k_protector_turret : k_mine`; `center = deployPlacement(...)`; if protector: every existing deployable with `kind == k_protector_turret && owner == agent.agent_id` gets `hitpoints = 0` and `DeployableDestroyedEvent{agent.agent_id, id}` **now** (it is skipped by every later pass this tick because `hitpoints <= 0`); push `placedDeployable(kind, agent, in, center, next.next_deployable_id++, next.tick)`. Else today's throw (unchanged).
3. Protector pass over `next.deployables` (`kind == k_protector_turret && hitpoints > 0`): `stepProtector(d, next.projectiles, next.tick, dt)`; a returned round is pushed to `next.projectiles` and a `FireEvent{tick, owner, id, kind, position, velocity}` emitted — before the projectile step, so the round takes its first `stepProjectile` this tick like an agent's.
4. Projectiles step (unchanged, includes structure-impact damage on deployables).
5. Mine conversion: every projectile with `kind == k_grenade && chassis == k_mine && motion == k_hover` ⇒ `DespawnEvent{tick, owner, id, kind, position}`, push `mineFromProjectile(p, next.next_deployable_id++)`, erase the projectile (order: vector order, ids ascend in that order).
6. `resolveProjectileCollisions` (+ pair rule), melee, agent collisions (unchanged).
7. Mine pass over `kind == k_mine && hitpoints > 0`: `stepMine(d, next.agents, dt)`; `detonate` ⇒ `hitpoints = 0`.
8. Bounds: every deployable with `!boundsContain(effectivePlayBounds(map), center.x, center.y)` ⇒ `hitpoints = 0`, `DeployableDestroyedEvent{0, id}`, and it is marked `suppressed` (a local `std::vector<bool>` by index) so it never explodes.
9. Explosion pass: today's projectile loop, then the mine loop: repeat over `next.deployables` in index order — a mine with `hitpoints <= 0`, not `suppressed`, not yet `detonated[i]` ⇒ `detonated[i] = true`; `Explosion{center, R, k_grenade, tick, damage_percent, impulse_percent = payload == k_kinetic ? 200 : 100}`; `ExplosionEvent{tick, owner, deployableProjectileId(id, 0), k_grenade, center}`; `applyExplosionForce(explosion, yield.peak_impulse, yield.peak_damage, owner, team_id, &agents, &projectiles, damage_out, friendly_fire, &deployables, deployable_damage_out)` — until a full sweep finds nothing (chain reactions resolve within the tick; each mine at most once). `applyExplosionForce`'s deployable pass skips deployables with `hitpoints <= 0` (so a dead mine neither takes damage nor spawns events).
10. Shield regen (unchanged), destroyed events for everything at `hitpoints <= 0` that has not already got one this tick (the existing "last damage event's owner, else 0" rule; step 2 and 8 push theirs first, so the loop must skip ids already named in `events_out->deployable_destroyed`), prune.

Determinism: all inputs are `WorldState` + `WorldInput` + map; ids come from the counter; `double` maths is confined to the same helpers the projectile code uses, and every stored value is rounded to int mm / int mm/s / int ns at the boundary. An empty `deployables` vector and no placing agent reproduce today's results byte-for-byte except for (a) the pair rule (a bullet–explosive contact no longer bounces) and (b) the removed hover-mine proximity, both intended.

### Ids

`deployableProjectileId(deployable_id, counter) = k_deployable_projectile_id_flag | (deployable_id << 32) | counter` (`\pre deployable_id < 2^31`). Agent shots are `(agent_id << 32) | counter` with agent ids `< 2^31` in practice, so the flag keeps the two spaces disjoint. Nothing decodes projectile ids (verified: no `>> 32` reader outside the minting sites); the reconstructor and sound lead dedup only compare them.

### Wire (`sync/serialization.{hpp,cpp}`, `net/messages.cpp`)

- `k_snapshot_format_version` 17 → 18.
- Header (always present, right after `tick`): `u64 next_deployable_id` (decode: `< 1` ⇒ `"deserialize: bad next_deployable_id"`).
- `putDeployable`/`getDeployable` append in this order: `u8 kind` (`>= k_deployable_kind_count` ⇒ throw `"deserialize: bad DeployableKind"`), `u8 payload` (range-checked via the existing `GrenadePayload` check), `u8 damage_percent`, `i64 lifetime_remaining_ns` (`< 0` ⇒ throw), `u8 mine_armed` (`> 1` ⇒ throw), `i32 mine_nearest_mm` (`< 0` ⇒ throw), `u16 aim_yaw`, `i16 aim_pitch` (`|v| > k_pitch_quarter_turn_units` ⇒ throw), `i64 fire_cooldown_remaining_ns` (`< 0` ⇒ throw), `u32 rounds_fired`.
- `game_host.cpp` L655: the lean datagram becomes `encodeSnapshot(state, SnapshotSections::k_agents_only | SnapshotSections::k_deployables)` (turret aim and new placements reach clients at 20 Hz, not 5 Hz).
- `SpawnRequestData`: one `u8 arm_item` after `grenade_payload` (`>= k_arm_item_count` ⇒ `"net message: bad arm item"`); update the layout comment and `header_bytes`.
- `PlayerState::arm_item` already rides with `checkedArmItem`; the range bump is the count constant.

### Config, loadout screen, stats, spawn

- `config/game_config.hpp`: `std::string loadout_N_arm_item = "grenade";` for N = 1..9 (after `_grenade_payload`); `game_config_fields.cpp`: nine keys per loadout, the `"_arm_item"` suffix with literal choices `grenade|protector` (same physics-free pattern as chassis/payload); `configs/default.loadouts.cfg` gains the nine lines (`default_config_files_test` pins the file set, the round-trip test pins the key).
- `app/loadout_config.cpp`: `arm_item` ↔ `armItemToken`/`armItemFromToken`.
- `app/loadout_screen.cpp`: on the grenade line, before the chassis combo, an `##arm` combo with entries "Grenade" and "Protector"; the Protector entry is `BeginDisabled` unless `grenadeCountForSuit(row.loadout.suit) >= k_protector_min_grenade_slots` and its label reads "Protector (heavy)" then; chassis/payload combos are `BeginDisabled` while `arm_item == k_protector_turret`; `k_chassis_options` gains `k_ground_mine` ("Ground_mine" through the existing `capitalizedToken`; acceptable).
- `app/loadout_stats.cpp`: `grenade_line` = `"1 x Protector turret"` for the protector, today's text otherwise; `grenade_count = armCapacity(suit, arm_item)`.
- `app/session.cpp` `makeSpawnState…`: `state.arm_item = loadout.arm_item; state.grenades_ready = armCapacity(loadout.suit, loadout.arm_item);` — the one spawn builder, injected into `GameHost`.
- `physics_world.cpp` step(): the refill block uses `armCapacity(Suit::kind…, prev.arm_item)` and `armReloadNs(prev.arm_item)` instead of `Suit::grenadeCount()`/`k_grenade_reload_ns` (`PlayerState::grenades_ready`/`grenade_reload_remaining_ns` docs updated: "of `armCapacity(suit_type, arm_item)`", "starts at `armReloadNs(arm_item)`").
- `tutorial_course.hpp` loadouts: unchanged (`arm_item` defaults to grenade).

### HUD (`render/hud.{hpp,cpp}`)

`grenadePipFills`: capacity `armCapacity(state.suit_type, state.arm_item)`, total `armReloadNs(state.arm_item)`. `draw_grenade_row`: pip count from the same capacity; item name `armItemName(arm_item)` when `arm_item != k_grenade`, else today's "Chassis Payload" text. KEYS.md: no new key; the F row's description gains "or places the arm's deployable".

### Render 3D (`render/renderer3d_impl.cpp` deployable loop)

Switch on `kind`: `k_box` today's path; `k_mine` ⇒ `addOrientedCylinder(center, (0,0,1), k_mine_radius_mm, k_mine_half_thickness_mm, colorForProjectileKind(k_grenade))`; `k_protector_turret` ⇒ `addOrientedCylinder(center − (0,0,250), (0,0,1), 500, 250, deployableColor(fraction))` + `addSphere(center, 500, deployableColor(fraction))` (the sphere's lower half is hidden inside the tower) + barrel `addOrientedCylinder(center + dir·500, dir, 60, 300, weaponColor(k_chaingun_s))` with `dir = aimDirFromYawPitch(yawFromQuantum(aim_yaw), pitchFromQuantum(aim_pitch))`. The shield shell keeps inflating the box `half_extents`. 2D `drawDeployableSlices`: unchanged (box cross-section; the mine's box is 600 × 600 × 100 mm, the turret's a 1 m cube).

### Scene viewer

`tools/scene_viewer/scene_script.hpp`: `bool deployables = false;` set by `--deployables`; `scene_viewer.cpp` then appends to `FrameSceneInput::deployables` a protector at `agent + (3000, −1500, ground)` (`aim_yaw` = quantum of 30°, `aim_pitch` = quantum of 20°, full hitpoints, shield 500) and a mine at `agent + (2000, 1500, ground + 50)`, both team 0. New checked-in scene `tools/scene_viewer/scenes/deployables.sh` (third-person camera, `--deployables`, `--hud default`).

### Threads / ownership

Everything simulated lives in `stepWorld` (physics thread). The app only publishes `world.deployables` (already does) and the loadout `arm_item` at spawn. The host relays `FireEvent`s (turret rounds) and `ExplosionEvent`s (mines) through the existing reliable event path; joined clients reconstruct turret rounds whose `owner != local` in `RemoteProjectileReconstructor` and render the local player's own turret rounds from the predicted world (its prediction runs the turret pass with the same ids). Sounds: turret rounds ride the fire-sound path at the turret's position; mine blasts the explosion path.

### Dependency edges

None new at package level: `physics:sim` already depends on `world` (`jet_clearance`, `map_data`), `render` on `physics`, `app` on all. `deployable.hpp` (`:types`) now includes `grenade.hpp` (`:types`) — no cycle. `scripts/dependency-graph.sh --check` must stay green.

### Public API sketch

```cpp
// src/unbound/physics/deployable.hpp  (namespace unbound, :types)

/// \brief What a deployable is: `k_box` (a plain destructible block, the tutorial's), `k_mine`
///   (a settled hover mine or a placed ground mine: explodes with the grenade yield), or
///   `k_protector_turret` (tracks and shoots hostile large projectiles within 10 m).
enum class DeployableKind : std::uint8_t { k_box, k_mine, k_protector_turret };
inline constexpr std::size_t k_deployable_kind_count = 3;

/// \brief The solid half extents each kind is created with: mine {300, 300, 50} mm (a 30 cm disc
///   10 cm thick), protector {500, 500, 500} mm (50 cm tower + 50 cm hemisphere, 1 m cube),
///   box {0, 0, 0} (the caller decides). Pure.
[[nodiscard]] constexpr Vec3<ExactLength> deployableHalfExtents(DeployableKind kind);

/// \brief The stable id of the `counter`-th round deployable `deployable_id` fires:
///   `k_deployable_projectile_id_flag | (deployable_id << 32) | counter`, disjoint from every
///   agent-minted `(agent_id << 32) | n` id.
/// \pre `deployable_id < 2^31`.
[[nodiscard]] constexpr std::uint64_t deployableProjectileId(std::uint64_t deployable_id,
                                                              std::uint32_t counter);

// src/unbound/physics/arm_item.hpp

/// \brief `item`'s config token: "grenade" / "protector".
[[nodiscard]] constexpr std::string_view armItemToken(ArmItem item);
/// \brief Inverse of armItemToken; an unrecognised token yields `k_grenade`.
[[nodiscard]] constexpr ArmItem armItemFromToken(std::string_view token);

// src/unbound/physics/weapon.hpp

/// \brief How many of `item` a `suit` carries when full: `grenadeCountForSuit(suit)` for
///   `k_grenade` (3/4/5), 1 for `k_protector_turret` (CSV: a deployable takes every grenade slot).
[[nodiscard]] constexpr std::uint8_t armCapacity(SuitType suit, ArmItem item);
/// \brief The refill time of one `item`: `k_grenade_reload_ns` (10 s) for a grenade,
///   `k_protector_reload_ns` (50 s) for the protector.
[[nodiscard]] constexpr NanosecondI64 armReloadNs(ArmItem item);
/// \brief True when a launch of `item` with `grenade` PLACES a deployable (protector, or a grenade
///   with `chassis == k_ground_mine`) instead of throwing a projectile.
[[nodiscard]] constexpr bool armPlaces(ArmItem item, GrenadeSpec grenade);

// src/unbound/physics/loadout.hpp  (doc deltas)
/// validateLoadout \detail addition: `arm_item` must be a valid ArmItem byte, and
///   `k_protector_turret` requires `grenadeCountForSuit(suit) >= k_protector_min_grenade_slots`
///   (heavy only). repairLoadout resets a failing `arm_item` to `k_grenade`.

// src/unbound/physics/deployable_step.hpp  (:sim)

/// \brief Where the arm puts a placed deployable of `kind`: along the horizontal aim from the
///   placer's capsule centre (`input.aim_target`, else `input.view_yaw` when the aim has no
///   horizontal part), at a reach clamped to [suit radius + half extent + k_deploy_clearance_mm,
///   k_deploy_reach_max_mm], on the ground found by a downward clearanceAlong cast from 1 m
///   above the placer's feet (range 4 m, step 50 mm); the returned centre sits half the kind's
///   height above that ground.
/// \detail No ground within range, or a start sample already solid (the spot is inside a wall),
///   places it at the placer's own feet height. Deployables are not ground (map solids only).
///   Pure; int-mm result.
[[nodiscard]] Vec3Point<ExactLength> deployPlacement(PlayerState const& placer,
                                                     PlayerInputState const& input,
                                                     GameMap const& map, DeployableKind kind);

/// \brief The DeployableState a placement of `kind` by `placer` becomes, at `center` with `id`.
/// \pre `kind != k_box`; `id != 0`.
/// \detail owner/team from the placer; `yaw`/`aim_yaw` = `input.view_yaw`; mine: hitpoints 1, no
///   shield, payload = placer.grenade.payload, damage_percent = weaponSpec(k_arm_throw).
///   damage_percent halved for k_kinetic, lifetime = chassisProperties(k_mine).lifetime;
///   protector: k_protector_hitpoints / k_protector_shield, unlimited lifetime. Pure.
[[nodiscard]] DeployableState placedDeployable(DeployableKind kind, PlayerState const& placer,
                                               PlayerInputState const& input,
                                               Vec3Point<ExactLength> center, std::uint64_t id);

/// \brief The mine deployable a settling hover-mine projectile becomes: centre = its position
///   (mid-air allowed), owner/team/payload/damage_percent copied, yaw 0, mine numbers as
///   placedDeployable, lifetime = chassisProperties(k_mine).lifetime.
/// \pre `projectile.kind == k_grenade && projectile.chassis == k_mine`; `id != 0`.
[[nodiscard]] DeployableState mineFromProjectile(ProjectileState const& projectile,
                                                 std::uint64_t id);

/// \brief One mine tick: `next` with lifetime/arming advanced, `detonate` when it must explode.
/// \pre `mine.kind == k_mine`; `dt > 0`.
/// \detail d = nearest agent distance from the centre to any agent's capsule axis segment, int
///   mm; R = grenade blast radius (6000 mm), arm radius = R * k_mine_arm_fraction_percent / 100.
///   Rules in order: lifetime reaching 0 this tick detonates; no agent at all disarms (no other
///   change); contact (`d <= suitRadiusMm + k_mine_radius_mm`) detonates; `mine_armed && d >
///   mine_nearest_mm` detonates; then `mine_armed = (mine_armed || d <= arm radius) && d <= R`,
///   `mine_nearest_mm = d`. The arming tick never detonates. Pure.
struct MineTick { DeployableState next; bool detonate; };
[[nodiscard]] MineTick stepMine(DeployableState const& mine, std::vector<PlayerState> const& agents,
                                NanosecondI64 dt);

/// \brief Whether projectile `p` is a target for deployable `d`: with both teams numbered, a
///   different team; otherwise (FFA / world-owned) a different owner.
[[nodiscard]] constexpr bool hostileToDeployable(ProjectileState const& p, DeployableState const& d);

/// \brief The linear-extrapolation lead: the unit direction from `origin` that meets a target at
///   `target_pos` moving at `target_vel` when the round flies straight at `round_speed`.
/// \pre `round_speed > 0`.
/// \detail Smallest positive root of |r + v t| = s t; no positive root => aim at the current
///   position; a zero vector => (1, 0, 0). Gravity and drag are ignored on both sides. Pure.
[[nodiscard]] Vec3<double> protectorAimDirection(Vec3<double> const& origin,
                                                 Vec3<double> const& target_pos,
                                                 Vec3<double> const& target_vel,
                                                 double round_speed);

/// \brief One protector tick: cooldown decayed, aim turned at the closest hostile large projectile
///   within k_protector_track_radius_mm, and -- when the cooldown is spent and a target exists --
///   one chaingun-S round from `center + dir * k_protector_muzzle_mm`.
/// \pre `turret.kind == k_protector_turret`; `dt > 0`.
/// \detail Candidates: `!isSmall(kind) && !should_despawn && motion == k_free &&
///   hostileToDeployable`; ties by lowest index. Without a target the aim is left as it was.
///   The round: kind k_chaingun_round, weapon k_chaingun_s, owner = turret.owner, owner_team =
///   turret.team_id, id = deployableProjectileId(turret.id, rounds_fired), velocity = dir *
///   muzzle speed (int mm/s), spawn_timestamp = now; `rounds_fired` increments and the cooldown
///   restarts at weaponSpec(k_chaingun_s).fire_cooldown. Pure.
struct ProtectorTick { DeployableState next; std::optional<ProjectileState> round; };
[[nodiscard]] ProtectorTick stepProtector(DeployableState const& turret,
                                          std::vector<ProjectileState> const& projectiles,
                                          TickPoint now, NanosecondI64 dt);

// src/unbound/physics/projectile.hpp  (doc delta on resolveProjectileCollisions)
/// \detail addition: a hitting pair of which exactly one is `isSmall` and the other's kind
///   `has_explosion` is a detonation: both move to the hit point and both get `should_despawn`;
///   no velocity exchange. Every other hitting pair resolves as before.

// src/unbound/physics/explosion.hpp  (doc delta)
/// \detail addition: deployables with `hitpoints <= 0` are skipped by the deployable pass.

// src/unbound/physics/world_state.hpp
/// \brief Next id stepWorld (placements, mine conversions) and GameServer::addDeployable mint;
///   starts at 1, never 0, monotonic, rides every snapshot.
std::uint64_t next_deployable_id = 1;

// src/unbound/server/game_server.hpp  (doc delta)
/// addDeployable \detail: `state.id == 0` takes `state().next_deployable_id` and increments it
///   (the member counter is gone); `kind` must be `< k_deployable_kind_count`. The constructor
///   raises `next_deployable_id` above the highest id in a pre-composed world.
```

## Acceptance criteria

- `DeployableState` carries `kind`, `payload`, `damage_percent`, `lifetime_remaining_ns`, `mine_armed`, `mine_nearest_mm`, `aim_yaw`, `aim_pitch`, `fire_cooldown_remaining_ns`, `rounds_fired`; `deployableSolid` is unchanged; `deployableHalfExtents` returns the numbers above.
- `WorldState::next_deployable_id` exists, is serialized in every snapshot's header, and `GameServer::addDeployable` mints from it (`m_next_deployable_id` removed).
- `GrenadeChassis::k_ground_mine` (token `ground_mine`), `ArmItem::k_protector_turret` (token `protector`), counts 5 and 2, `Loadout::arm_item`, `armCapacity`/`armReloadNs`/`armPlaces`, `validateLoadout`/`repairLoadout` rules as specified.
- A heavy with `arm_item = protector` and F held ≥ 0.5 s then released places one protector at `deployPlacement`; its pouch shows 1 pip and refills in 50 s; a second placement destroys the first (event killer = owner, no explosion).
- A `ground_mine` grenade places a mine at `deployPlacement` and consumes one grenade; a thrown `mine` grenade becomes a mine deployable at its settle tick with a `DespawnEvent`; no `k_hover` projectile survives `stepWorld`.
- Mine rules: arming at ≤ 4800 mm, detonation on the first tick the nearest distance rises while armed, on contact, on any damage, on lifetime expiry; explosion = grenade yield with the mine's payload (`impulse_percent` 200 for kinetic) and owner attribution; `ExplosionEvent.projectile_id = deployableProjectileId(id, 0)`.
- Protector rules: closest hostile large `k_free` projectile within 10 m, lead-aimed chaingun-S rounds at 66.7 ms, muzzle 1100 mm from the centre, `FireEvent` per round, `aim_yaw`/`aim_pitch` updated while a target exists; rounds hurt agents under the normal friendly-fire rule.
- A bullet hitting an explosive projectile detonates it (both despawn, blast at the hit point); a bullet hitting a ball deflects it as before.
- Any deployable outside `effectivePlayBounds(map)` is destroyed the same tick without a blast (`DeployableDestroyedEvent{0, id}`).
- Chain reactions (a mine's blast zeroing another mine) resolve within the tick; a mine already at 0 hitpoints takes no further damage events.
- `k_snapshot_format_version == 18`; `getDeployable` rejects every out-of-range field named above; `SpawnRequestData` round-trips `arm_item` and rejects a bad byte; lean snapshots carry deployables.
- `loadout_N_arm_item` round-trips through config, the loadout screen shows the arm combo with Protector disabled for non-heavy suits, `loadout_stats` prints "1 x Protector turret".
- 3D draws the mine as a disc and the protector as tower + hemisphere + aimed barrel; `scene_viewer --deployables` renders both; `tools/scene_viewer/scenes/deployables.sh` is checked in.
- `replay_test` still pins determinism with a world containing a protector, a mine and placing agents (new fixture).
- `scripts/dependency-graph.sh --check` passes; `bazel test //...` is green.
- Docs: KEYS.md F-row text; the orchestrator moves STATUS/ISSUES/PLAYTEST entries on landing.

## Test contract

Do not test: the exact tuning constants (radii, hitpoints, reload times, muzzle offset), render colours, the precise mine distance value after rounding, ImGui layout.

- `deployableHalfExtents`: each kind returns positive extents for mine/protector and zeros for box.
- `deployableProjectileId`: flag bit set; `(id 1, counter 0)` ≠ `(id 2, counter 0)` ≠ `(id 1, counter 1)`; never equals `(agent_id << 32) | n` for any agent id `< 2^31`.
- `armItemToken`/`armItemFromToken`: round-trip both values; unknown token → `k_grenade`.
- `armCapacity`: grenade → `grenadeCountForSuit` for all three suits; protector → 1 for all three. `armReloadNs`: grenade → `k_grenade_reload_ns`, protector → `5 × k_grenade_reload_ns`. `armPlaces`: (grenade, ground_mine) true; (grenade, mine/bouncy/impact/sticky) false; (protector, any) true.
- `validateLoadout`/`repairLoadout`: protector on heavy valid; on light/medium invalid and repaired to grenade; raw byte ≥ 2 invalid and repaired; `k_ground_mine` chassis valid; raw chassis byte 5 invalid.
- `deployPlacement`: flat test map (`testing/map_fixtures.hpp`): (a) aim 5 m ahead ⇒ centre exactly 2000 mm horizontally from the capsule centre along the aim, `z = ground + half height`; (b) aim 0.3 m ahead ⇒ reach = `suit radius + half extent + 100`; (c) aim straight down (no horizontal part) ⇒ falls back to `view_yaw`; (d) on a fixture with a raised box under the spot ⇒ z on the box top; (e) placer standing on a 6 m ledge with the spot over the drop ⇒ z = placer's feet height (no ground within 4 m).
- `placedDeployable`: mine/protector fields as documented (payload halving for kinetic, hitpoints, shield, lifetime 60 s vs 0, owner/team, yaw = view_yaw); `\pre` violations (box kind, id 0) are undefined and not tested.
- `mineFromProjectile`: copies position/owner/team/payload/damage_percent; lifetime 60 s.
- `stepMine`: (a) no agents ⇒ not armed, no detonation, lifetime decays; (b) an agent approaching from 10 m to 3 m over ticks ⇒ armed at ≤ 4800, no detonation while `d` decreases; (c) then one tick with `d` larger ⇒ `detonate`; (d) an agent entering the arm radius and standing still ⇒ never detonates; (e) contact distance ⇒ detonate even on the arming tick; (f) lifetime reaching 0 ⇒ detonate; (g) armed, then the only agent removed ⇒ disarm, no detonation; (h) armed, agent jumps to `> R` in one tick ⇒ detonates (d rose).
- `hostileToDeployable`: team 1 vs team 2 true; team 1 vs 1 false; team 0 vs team 0 with different owner true, same owner false; team 0 vs team 1 different owner true.
- `protectorAimDirection`: (a) static target ⇒ direction of `r`; (b) target moving perpendicular at half the round speed ⇒ the returned direction reaches the target: `|origin + dir·s·t − (pos + vel·t)| < 1 mm` for the solved `t`; (c) target receding faster than the round ⇒ aims at the current position; (d) zero `r` ⇒ (1,0,0).
- `stepProtector`: (a) no projectiles ⇒ cooldown decays, aim unchanged, no round; (b) one hostile disc at 5 m ⇒ round with kind chaingun, weapon chaingun_s, owner/team = turret's, id = `deployableProjectileId(id, 0)`, position at 1100 mm from the centre along the aim, `|velocity| ≈ 833 333 mm/s`, cooldown = chaingun-S cooldown, `rounds_fired == 1`; the next tick fires nothing (cooldown); (c) a friendly disc, a hostile chaingun round, a hostile disc at 11 m, a `should_despawn` disc, a `k_stuck` sticky ⇒ no round; (d) two hostile targets ⇒ the closer one is aimed at (check `aim_yaw` against the expected quantum within 1 unit); (e) `aim_pitch` stays within `±k_pitch_quarter_turn_units`.
- `resolveProjectileCollisions` pair rule: chaingun round sweeping through a grenade ⇒ both `should_despawn`; through a test ball ⇒ neither despawns, the ball's velocity changes; two chaingun rounds ⇒ untouched (existing).
- `stepWorld` (world_step / physics_world_test): (a) heavy with protector, `throw_held` for 60 ticks then released ⇒ one deployable of kind protector, `grenades_ready` 0, `next_deployable_id` advanced by 1; released again after refill ⇒ the first is at 0 hp with a destroyed event (killer = agent) and a new one exists; (b) light with `ground_mine` ⇒ a mine deployable and `grenades_ready` 2; (c) thrown `mine` grenade ⇒ after ≥ 100 ticks the projectile is gone, a mine deployable stands at its last position, a `DespawnEvent` was emitted on the conversion tick; (d) a mine at 0 hp from a chaingun hit ⇒ `ExplosionEvent` with `kind k_grenade` and `projectile_id` flagged, agents inside R damaged, the mine pruned; (e) a mine placed at `x` outside `effectivePlayBounds` ⇒ destroyed event with killer 0, no `ExplosionEvent`; (f) two mines 1 m apart, one detonated ⇒ both explode in the same tick, exactly one `ExplosionEvent` each; (g) a protector and a hostile disc ⇒ a `FireEvent` whose owner is the placer and a chaingun round in `projectiles`; the disc despawns with an explosion when hit; (h) `prev.deployables` empty and no placing agent ⇒ byte-identical to a pre-plan world minus the pair-rule/hover cases — reuse the existing replay fixture.
- Serialization: encode/decode round-trip of a world with a mine (armed, nearest 1234) and a protector (aim, cooldown, rounds_fired 7) and `next_deployable_id 9`; each range check throws on a forged byte; version 18 pinned; a lean snapshot decodes deployables.
- `SpawnRequestData`: round-trip `arm_item = protector`; byte 2 throws.
- `GameServer::addDeployable`: id continues from `next_deployable_id`; a pre-composed world with ids {5, 9} and counter 1 mints 10; a `kind` byte ≥ 3 is refused (returns 0).
- Config: `loadout_1_arm_item` parses and serializes; unknown value → grenade after the bridge.
- HUD `grenadePipFills`: protector with `grenades_ready 0` and half the 50 s elapsed ⇒ `fills[0] == 0.5`, the other four 0.
- Scene script: `--deployables` parses; `scene_viewer_smoke_test` runs the new scene.
- Smoke: `net_session_test`-style host + client with a heavy placing a protector: the client's snapshot contains the turret; a disc fired by the client at the host's turret gets shot down (host-side explosion event reaches the client).

## Playtest steps

1. Loadout: heavy, arm = Protector. Spawn on `testbed`, hold F 0.5 s, release: a grey tower with a dome and a yellow-ish barrel appears ~2 m ahead on the ground; the arm plays the throw animation; the HUD arm row shows one pip refilling over 50 s. Correct: exactly 2 m ahead along the crosshair, sits on the terrain. Wrong: floating, embedded, or at the feet.
2. Bot with grenade launcher/disc (or a second client) lobbing at the turret from 15 m: rounds crackle from the turret when the projectile is within 10 m; the disc explodes mid-air. Correct: most discs die before reaching the turret; grenades sometimes get through (lead misses on a curved path). Over-corrected: nothing ever reaches it.
3. Stand between the turret and the incoming shot: you take chaingun hits (friendly fire off ⇒ only if the turret is not your team's). Correct: damage lands on an enemy standee, none on a teammate.
4. Place a second protector: the first vanishes without a blast.
5. Loadout: light, grenade chassis = ground_mine. Place one (F): an orange disc ~0.7 m ahead. Walk in, then back out: it detonates the moment you step back, not while approaching. Stand still on top of it: it detonates on contact. Shoot one with the pistol: detonates.
6. Chassis = mine: throw one; it arcs, then hangs in the air after 1 s as the same orange disc; jet past it and away: it explodes as you leave.
7. Throw a hover mine over the yellow bounds grid (PLAN-out-of-bounds-grid): it disappears on settling, no blast.
8. Chaingun a bouncing grenade in flight: it detonates on the hit.
9. Join a hosted session as a second client: the host's turret is visible with its barrel tracking your shots; its rounds and the mine blasts are audible and visible on the client.
10. 2D slice view (`--2d`): the mine shows as a low box cross-section, the turret as a 1 m box — acceptable.

## Sequencing

Requires PLAN-out-of-bounds-grid merged (`effectivePlayBounds`, `boundsContain`). Every step leaves the tree green.

1. Data leaves (`:types`): `deployable.hpp` (kind, fields, constants, `deployableHalfExtents`, `deployableProjectileId`), `grenade.hpp` (`k_ground_mine`), `arm_item.hpp` (`k_protector_turret`, tokens), `constants.hpp`, `weapon.hpp` (`armCapacity`, `armReloadNs`, `armPlaces`, names), `loadout.hpp` (`arm_item`, rules), `world_state.hpp` (`next_deployable_id`), doc deltas on `ProjectileMotion::k_hover` and `chassisProperties(k_mine)`; `deployable_test`, `grenade_test`, `loadout_test`, `weapon_test` updated. — parallel-safe with any plan not touching these headers.
2. Wire: `sync/serialization` (version 18, header counter, deployable fields, lean sections in `game_host.cpp`), `net/messages` (`SpawnRequestData.arm_item`); tests.
3. `GameServer::addDeployable` on the world counter; `game_server_test`.
4. `explosion.cpp` dead-deployable skip; `projectile.cpp` pair rule + removal of the hover proximity branch; `projectile_test`, `explosion_test`.
5. `deployable_step.{hpp,cpp}`: `deployPlacement`, `placedDeployable`, `mineFromProjectile`, `stepMine`, `hostileToDeployable`, `protectorAimDirection`, `stepProtector`; `deployable_step_test`.
6. `physics_world.cpp` refill via `armCapacity`/`armReloadNs`; `world_step.cpp` tick order (placement, protector pass, conversion, mine pass, bounds, mine explosions, destroyed-event dedup); `physics_world_test`, `replay_test` fixture.
7. App: `session.cpp` spawn builder, `loadout_config`, `game_config` + fields + `default.loadouts.cfg`, `loadout_screen`, `loadout_stats`; tests.
8. HUD `grenadePipFills`/arm row; `hud_test`.
9. Render 3D kinds; scene viewer `--deployables` + scene; `scene_script_test`, smoke test.
10. KEYS.md F row; run `scripts/dependency-graph.sh --check`; `bazel test //...`.

Steps 7–9 are disjoint from 4–6 and may run in parallel once 1–3 are in.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (draft, CSV row, existing table, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; no include cycle (`deployable.hpp` → `grenade.hpp`, both `:types`).
- [x] Simulation invariants hold: everything in `stepWorld`, ids from a state counter, int mm / mm/s / ns at every boundary, no wall-clock, no RNG.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not verified by the planner: that `boundsContain`/`effectivePlayBounds` land with exactly the names in PLAN-out-of-bounds-grid (this plan uses those names; adjust if that plan's coder renamed them); the exact `sanitizeLoadout` symbol in `loadout_screen.cpp` (it wraps `repairLoadout`; no change to its contract is needed).
