# PLAN-projectile-weapon-identity: the firing weapon is a projectile's only identity

Status: ready
High pair: yes (serialization, the step kernel, ~150 test construction sites)
Backlog source: none (developer request, session 2026-09-25)
Concept sources: none (no gameplay change)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Since the weapon migration a weapon is one fixed combination of projectile body, impact behavior and payload (`unbound/common/weapon/weapons.hpp`). `ProjectileState` still stores `kind`, `chassis` and `payload` next to `weapon`; the events, `Explosion` and the render/app copies carry `kind` (and payload, push, radius) next to `weapon`; `PlayerState` stores the arm's `GrenadeSpec` and a `stowed_arm_item` next to what the loadout already says. Each duplicate is kept consistent only by the code that spawns it. This plan removes them: the weapon is the single source of truth, and a disagreement becomes impossible. Second of the weapon chain; requires PLAN-weapon-common-cleanup merged.

## Scope

- In:
  1. `ProjectileState` (physics/projectile.hpp): delete `kind`, `chassis`, `payload`. Readers use the new helpers `projectileBody`, `projectileBehavior`, `projectilePayload`. `weapon` defaults to `weapon::WeaponType::k_ball_launcher` (the old default body was `k_ball`).
  2. Delete `firingWeapon` (physics/projectile_properties.hpp): `weapon` is always set. `referenceWeapon(ProjectileType)` stays, for tests and the scene viewer.
  3. Events (physics/events.hpp): `FireEvent`, `DespawnEvent`, `ExplosionEvent`, `DamageEvent`, `DeathEvent` lose `kind`; `ExplosionEvent` also loses `payload` and `impulse_percent`. `Explosion` (physics/explosion.hpp) loses `source_projectile_kind`, `payload`, `impulse_percent` and `radius_mm`, keeping `position`, `source_weapon`, `spawn_timestamp`, `damage_percent`. Readers derive from the weapon (API below).
  4. Presentation copies: `render::TrailEntry` (render/visuals.hpp) and `app::PredictedExplosion` (app/session.hpp) lose `kind`. `OverviewShot::kind`/`OverviewBlast::kind` (overview/overview.hpp) stay: they are a single derived byte for the minimap and browser, filled from `weapon::projectile(weapon)`.
  5. `PlayerState` (physics/state.hpp): `GrenadeSpec grenade` becomes `weapon::WeaponType arm_weapon`: the loadout's arm weapon (`armWeapon(loadout)`) for every arm item. `weapons[k_arm]` keeps today's rule (occupied only while `arm_item == k_weapon`). `stowed_arm_item` is deleted. `arm_item` stays as runtime state (the flag grab sets `k_flag`); release restores `armItemForWeapon(arm_weapon)` (developer decision 2026-09-25).
  6. Delete `GrenadeSpec`, `k_grenade_behaviors`, `isGrenadeBehavior`, `k_grenade_payloads`, `isGrenadePayload`, `grenadeBehaviorFromName`, `grenadePayloadFromName`, the `armThrowWeapon(GrenadeSpec)` overload, `grenadeSpecForWeapon`, `grenadeSpec(Loadout)`, `grenadeSpecForFiredWeapon` (projectile.cpp) and `projectileKindFor(ArmItem)` (physics/weapon.hpp). `physics/grenade.hpp` keeps only `ProjectileMotion`/`k_projectile_motion_count` and is renamed `physics/projectile_motion.hpp`; `grenade_test.cc` is deleted, its surviving name-parsing cases move to `loadout_test.cc` against `armThrowFromNames`.
  7. The loadout layer (physics/loadout.hpp, app/loadout_config.cpp, app/loadout_screen.cpp, app/loadout_panel_model.cpp, physics/loadout_stats.*, tools/scene_viewer) works with the arm throwable's `WeaponType`; the two screen/config choices (behavior, payload) come from `armThrowBehaviors()` / `armThrowPayloads()` over `weapon::k_weapons`. The config format (`loadout_N_grenade_chassis`, `loadout_N_grenade_payload`, `loadout_N_arm_item`) and the scene viewer's `--grenade <behavior>:<payload>` grammar are unchanged.
  8. `armPlaces`, `armCarriesMines` (physics/weapon.hpp) take the arm weapon instead of a `GrenadeSpec`.
  9. `k_mine_air_drag_coeff` (physics/projectile.hpp) is deleted: a thrown mine now flies as its own body `k_mine` (`air_drag` 1e-3/mm, no gravity: the same numbers), not as a `k_grenade` body with a hover override.
  10. Serialization (sync/serialization.cpp): drop the projectile's `kind`/`chassis`/`payload` bytes, the agent's two grenade bytes and `stowed_arm_item` byte (add one `arm_weapon` byte), and the `Explosion` fields listed in item 3. `k_snapshot_format_version` is bumped by one in every sequencing step that changes the layout.
  11. Tests that build a `ProjectileState` by `kind` set `weapon` instead (`referenceWeapon(kind)` where no particular weapon matters).
- Out:
  - The flag as a projectile (PLAN-flag-as-projectile). Behavior of non-grenade projectiles; `chassisProperties` and `fuseProperties` stay as they are, keyed by the behavior helper (PLAN-weapon-behavior-everywhere replaces them).
  - `DeployableState::payload`/`damage_percent` of a mine (a deployable, not a projectile): follow-up.
  - The config format (see item 7). Changing `loadout_N_*` to a single `loadout_N_arm = <weapon name>` is a follow-up.

## Current state

- `src/unbound/physics/projectile.hpp` `ProjectileState` (~line 72-160): `kind` (default `k_ball`), `weapon` (default `k_none`), `chassis`, `payload`, `motion`, `damage_percent`, `armed_remaining_ns`, `impact_solid`. `chassisProperties(ImpactBehavior)`, `fuseProperties(ProjectileType)`, `k_mine_air_drag_coeff`, `k_mine_settle_speed_mm_s`, `k_mine_settle_max_ns`.
- `src/unbound/physics/projectile.cpp`: `stepProjectile` gates the chassis rules on `prev.kind == k_grenade` (stuck/hover early-out ~173, hover drag ~202, bounce ~235, sticky/hover transitions ~509, hard fuse ~531); `resolveProjectileCollisions` gates proximity (~677), shock direct hit (~769), flag drop (~800) and the ball's agent bounce/owner-grace exemption on `kind`; `spawnProjectileFromWeapon` copies `kind`/`GrenadeSpec`; `spawnThrownProjectile` reads `state.grenade` and `projectileKindFor(state.arm_item)` (always `k_grenade`, so a mine flies as a grenade body with `chassis == k_hover`).
- `src/unbound/physics/projectile_properties.hpp`: `firingWeapon(kind, weapon)`, `referenceWeapon(kind)`, `yieldPropertiesForWeapon`.
- `src/unbound/physics/world_step.cpp`: mine conversion (~393-412, `p.kind != k_grenade || p.chassis != k_hover`), `DespawnEvent`/`ExplosionEvent` builds (~480-580).
- `src/unbound/physics/deployable_step.cpp`: protector rounds set `kind = k_bullet_light`, `weapon = k_chaingun_s` (~129); `placedDeployable` reads `placer.grenade` (~255); `mineFromProjectile` copies `projectile.payload` (~288).
- `src/unbound/physics/state.hpp` `PlayerState::arm_item` (238), `grenade` (242), `stowed_arm_item` (372). Only writers of `arm_item`: `app/session.cpp` `makeSpawnStateOnSurface` (426), `physics/flag_step.cpp` grab (249-250) and `releaseFlagArm` (59), the scene viewer (`scene_runner.cpp` 175/242, `scene_script.cpp` 587).
- `src/unbound/physics/loadout.hpp`: `armWeapon`, `armItemForWeapon`, `armItem`, `grenadeSpecForWeapon`, `grenadeSpec`, `armWeaponForChoices(ArmItem, GrenadeSpec, WeaponType)`, `setArmChoices`, `setArmItem`, `setGrenade(Loadout&, GrenadeSpec)`.
- Presentation readers of `== k_grenade` bodies: `render/renderer.cpp` 1608 and `render/renderer3d_impl.cpp` 1353 (`chassisProperties(p.chassis).hovers`); `render/visuals.hpp` 112 and `audio/sound.cpp` 59 already treat `k_grenade` and `k_mine` alike.
- `src/unbound/sync/serialization.cpp` ~440 (agent grenade bytes), ~463 (stowed), ~539-562 (projectile), ~700-716 (explosion); `k_snapshot_format_version` in serialization.hpp.
- `src/unbound/client/remote_projectile_reconstructor.cpp` 22 already builds from `e.weapon`; `net/reliable_events.hpp` `NetGameEvent` already carries only `weapon`.
- STATUS "Weapons", "Inventory", "The arm slot"; ISSUES: none open on this.

## Design

- **Helpers** in `physics/projectile.hpp` (`:types`), next to `ProjectileState`. Each reads the weapon row. A live projectile with `weapon == k_none` violates their precondition: a `assert` in debug builds, and `k_none`'s own row (body `k_none`, radius 0) in release, never UB.
- **Kernel translation, no behavior change.** Every `kind == X` becomes `projectileBody(p) == X`. The grenade-only chassis rules stay grenade-only, gated on `isGrenadeBody(projectileBody(p))` (`k_grenade` or `k_mine`) and keyed by `projectileBehavior(p)`: that is exactly today's set, because a thrown mine was a `k_grenade` body. The ex-tip impaler (a sticky bolt) stays outside this gate. Specific sites:
  - stuck/hover early-out: `p.motion == k_stuck || p.motion == k_hover` (only grenade bodies ever reach those motions);
  - hover flight: `projectileBehavior(p) == k_hover`; drag and gravity come from the body row (`k_mine`: 1e-3/mm, no gravity), so `k_mine_air_drag_coeff` goes; `k_mine_settle_*` stay;
  - world_step mine conversion: `projectileBehavior(p) == k_hover && p.motion == k_hover`;
  - shock direct hit: `projectilePayload(p) == k_shock` (only arm throwables carry shock today);
  - forced flag drop: `isArmThrowable(p.weapon)` plus the payload test, without the body test;
  - ball agent-bounce and owner-grace exemption: `projectileBody(p) == k_ball`;
  - renderers' hover test: `projectileBehavior(p) == k_hover`.
- **Fired grenade rounds** (thumper, grenade launchers) carry their own weapon; their behavior/payload are the row's (thumper `k_impact`/`k_impulse`, launchers `k_bouncy`/`k_impulse`), exactly what `grenadeSpecForFiredWeapon` returned. `chassisProperties(behavior)` still reads the arm grenade's `Fuse` of that behavior, identical to the rows' own for all four.
- **Explosion data from the weapon**: `explosionRadius(e)`, `explosionPushPercent(e)`, `explosionPayload(e)` read `extension<weapon::Explosion>(e.source_weapon)` / `weapon::payload`. `applyExplosionForce` and `physics/flag_step.cpp` (`applyFlagHits`, which read `ExplosionEvent::impulse_percent`) use `weapon::Explosion::push` of the event's `weapon`. Mine-chain explosions keep `source_weapon = weapon::armThrowWeapon(k_hover, mine.payload)` and its row's numbers (radius, peak, push identical to today's grenade yield).
- **Arm**: `PlayerState::arm_weapon` is set by `makeSpawnStateOnSurface` to `armWeapon(loadout)` (the arm slot, or `k_default_arm_throw` for an empty one) and by the scene viewer from its resolved loadout; `step()` carries it forward unchanged. `spawnThrownProjectile` fires `arm_weapon` (body `weapon::projectile(arm_weapon)`, which is `k_mine` for a hover mine). `releaseFlagArm`: `arm_item = armItemForWeapon(agent.arm_weapon)`. The HUD reads `weapon::behavior/payload(snap.arm_weapon)`.
- **Loadout choices**: `armThrowBehaviors()` / `armThrowPayloads()` list the distinct behaviors / payloads of the arm throwables in `k_weapons` order (today: impact, bouncy, sticky, hover, placed / explosive, impulse, shock, the old arrays' order). `armThrowFromNames(behavior_name, payload_name)` replaces the two `…FromName` readers with the same defaults.
- Dependency direction unchanged; `projectile_motion.hpp` replaces `grenade.hpp` in `physics:types`; includes of `grenade.hpp` become `projectile_motion.hpp`, `unbound/common/weapon/weapons.hpp` or nothing.
- Wire/snapshot: layout changes listed in scope item 10; version bumps, no back-compat reader (GUIDELINES "On-disk formats are unversioned in dev").
- Numbers: none new.

### Public API sketch

`src/unbound/physics/projectile.hpp`:

```cpp
/// \brief The body `p` flies as: `weapon::projectile(p.weapon)`.
/// \pre `p.weapon != weapon::WeaponType::k_none` (every spawn path sets it; the default is
///   `k_ball_launcher`). Violated: asserts in debug, returns `k_none` in release.
[[nodiscard]] constexpr weapon::ProjectileType projectileBody(ProjectileState const& p);

/// \brief How `p` reacts to contact: `weapon::behavior(p.weapon)`.
/// \pre as `projectileBody` (violated: `k_none`).
[[nodiscard]] constexpr weapon::ImpactBehavior projectileBehavior(ProjectileState const& p);

/// \brief What `p`'s hit does: `weapon::payload(p.weapon)`.
/// \pre as `projectileBody` (violated: `k_none`).
[[nodiscard]] constexpr weapon::PayloadType projectilePayload(ProjectileState const& p);

/// \brief Whether `body` is a grenade-shaped body: `k_grenade` or `k_mine` -- the bodies the
///   grenade chassis rules (`chassisProperties`) apply to.
[[nodiscard]] constexpr bool isGrenadeBody(weapon::ProjectileType body);
```

`src/unbound/physics/explosion.hpp`:

```cpp
/// \brief The blast radius of `e`: its source weapon's `weapon::Explosion::radius`.
/// \pre `hasExtension<weapon::Explosion>(e.source_weapon)`.
[[nodiscard]] MilliMeterF64 explosionRadius(Explosion const& e);
/// \brief The push scale of `e` in percent: its source weapon's `weapon::Explosion::push`
///   (100 unscaled). \pre as `explosionRadius`.
[[nodiscard]] std::uint8_t explosionPushPercent(Explosion const& e);
/// \brief The payload of `e`: `weapon::payload(e.source_weapon)`.
[[nodiscard]] weapon::PayloadType explosionPayload(Explosion const& e);
```

`src/unbound/physics/state.hpp`:

```cpp
/// The arm's weapon from the loadout (`armWeapon(loadout)`): the throwable, the grapple, the
/// protector or the weapon the arm fires. Set once at spawn, never changed by `step()`; what
/// `spawnThrownProjectile` throws and what a flag release restores `arm_item` from
/// (`armItemForWeapon(arm_weapon)`). Authoritative, rides the wire.
weapon::WeaponType arm_weapon = weapon::k_default_arm_throw;
```

`src/unbound/physics/weapon.hpp`:

```cpp
/// \brief True when launching `item` with `arm_weapon` places a deployable instead of throwing:
///   the protector, or an arm weapon whose behavior is `k_placed` (a ground mine); false for
///   `k_flag` and every other combination.
[[nodiscard]] constexpr bool armPlaces(ArmItem item, weapon::WeaponType arm_weapon);
/// \brief True when `item == k_grenade` and `arm_weapon`'s behavior is `k_hover` or `k_placed`
///   (the pouch holds mines that outlive their throw).
[[nodiscard]] constexpr bool armCarriesMines(ArmItem item, weapon::WeaponType arm_weapon);
```

`src/unbound/physics/loadout.hpp`:

```cpp
/// \brief The distinct behaviors of the arm throwables (`weapon::isArmThrowable`), in
///   `weapon::k_weapons` order -- the loadout screen's chassis options.
[[nodiscard]] constexpr std::span<weapon::ImpactBehavior const> armThrowBehaviors();
/// \brief The distinct payloads of the arm throwables, in `weapon::k_weapons` order.
[[nodiscard]] constexpr std::span<weapon::PayloadType const> armThrowPayloads();

/// \brief The arm throwable named by a behavior name and a payload name (`weapon::name` of each,
///   e.g. "sticky", "shock"): a name that is no arm throwable's behavior reads as `k_bouncy`, a
///   name that is no arm throwable's payload as `k_explosive`, each independently.
/// \detail What the `loadouts` config fields and the scene viewer's `--grenade b:p` read back.
///   Never `k_none`: every behavior x payload of the two lists has a throwable.
[[nodiscard]] constexpr weapon::WeaponType armThrowFromNames(std::string_view behavior,
                                                             std::string_view payload);

/// \brief The arm weapon a loadout screen's separate choices name: the throwable of `behavior` x
///   `payload` for `k_grenade` (`k_default_arm_throw` if none), the protector/grapple for theirs,
///   `fired` for `k_weapon` (`k_railgun` if `fired` cannot sit in the arm slot),
///   `k_default_arm_throw` for anything else (the flag).
[[nodiscard]] constexpr weapon::WeaponType armWeaponForChoices(ArmItem item,
                                                               weapon::ImpactBehavior behavior,
                                                               weapon::PayloadType payload,
                                                               weapon::WeaponType fired);
/// \brief `weapons[k_arm]` of `loadout` from those choices; the default grenade is stored as an
///   empty arm slot.
constexpr void setArmChoices(Loadout& loadout, ArmItem item, weapon::ImpactBehavior behavior,
                             weapon::PayloadType payload, weapon::WeaponType fired);
/// \brief Arms `loadout` with `throwable`. \pre `weapon::isArmThrowable(throwable)`.
constexpr void setGrenade(Loadout& loadout, weapon::WeaponType throwable);
```

`setArmItem(Loadout&, ArmItem)` keeps its signature. It keeps the current throwable's behavior and payload, or `k_bouncy`/`k_explosive` when the arm holds no throwable.

## Acceptance criteria

1. `ProjectileState` has no `kind`, `chassis` or `payload` member; `PlayerState` has no `grenade` or `stowed_arm_item` member; `GrenadeSpec`, `firingWeapon`, `grenadeSpecForFiredWeapon`, `projectileKindFor`, `k_mine_air_drag_coeff`, `grenadeBehaviorFromName`, `grenadePayloadFromName`, `k_grenade_behaviors`, `k_grenade_payloads` do not exist; `physics/grenade.hpp` does not exist.
2. No struct in `physics/events.hpp`, `physics/explosion.hpp`, `render/visuals.hpp` (`TrailEntry`) or `app/session.hpp` (`PredictedExplosion`) stores a `weapon::ProjectileType` next to a `weapon::WeaponType`; `Explosion`/`ExplosionEvent` store no payload, push percent or radius.
3. A thrown mine is a projectile whose body is `k_mine`; it settles and becomes a mine deployable exactly as before.
4. The loadout screen offers the same chassis and payload options in the same order as before; a saved config round-trips to the same arm weapon as before.
5. `k_snapshot_format_version` is higher than before; `bazel test //...` passes; `replay_test` and every determinism test pass without changing an expected trace (they only need the new format version).
6. `scripts/dependency-graph.sh --check` passes.

## Test contract

- `projectileBody` / `projectileBehavior` / `projectilePayload`: for one weapon of every body (via `referenceWeapon(body)` for each body but `k_none`) and for every arm throwable, the helpers return `weapon::projectile/behavior/payload` of that weapon. A default-constructed `ProjectileState` is a ball (`projectileBody == k_ball`). Do not test the `k_none` precondition violation (undefined in the contract beyond "asserts").
- `isGrenadeBody`: true for `k_grenade`, `k_mine`; false for every other body.
- `explosionRadius` / `explosionPushPercent` / `explosionPayload`: for every weapon with an `Explosion`, equal the row's values (compare against the table, never literals).
- `armPlaces` / `armCarriesMines`: over every arm weapon × every `ArmItem`: `armPlaces` is true exactly for (`k_protector_turret`, any) and (`k_grenade`, a `k_placed` weapon); `armCarriesMines` exactly for (`k_grenade`, a `k_hover` or `k_placed` weapon); both false for `k_flag`.
- `armThrowBehaviors` / `armThrowPayloads`: no duplicates; every element is the behavior/payload of some arm throwable; every arm throwable's behavior/payload is listed; every pair has a throwable.
- `armThrowFromNames`: every arm throwable round-trips from `weapon::name(behavior(t))`, `weapon::name(payload(t))`; an unknown behavior name gives the `k_bouncy` throwable of that payload; an unknown payload name gives the `k_explosive` throwable of that behavior; both unknown give `k_default_arm_throw`; a behavior that exists but no throwable has (`"none"`) reads as `k_bouncy`.
- `armWeaponForChoices` / `setArmChoices` / `setGrenade`: the existing loadout tests, migrated from `GrenadeSpec`; the default throwable is stored as an empty arm slot.
- Spawn: an agent spawned (`makeSpawnStateOnSurface` or the equivalent test factory) from a loadout with each arm throwable carries that weapon in `arm_weapon` and `armItemForWeapon` of it in `arm_item`; with the protector and the grapple likewise; with the railgun `weapons[k_arm] == k_railgun` and `arm_item == k_weapon`.
- Throw: `spawnThrownProjectile` for each arm throwable that flies (not `k_placed`) yields `weapon == arm_weapon`.
- Flag release: an agent with any arm weapon grabs a flag (`arm_item == k_flag`) and throws it; afterwards `arm_item == armItemForWeapon(arm_weapon)`.
- Serialization: a `WorldState` with one projectile of every weapon that fires one (`pellets > 0` and body not `k_none`), one agent per arm weapon, and one explosion per exploding weapon round-trips to an equal state; a projectile weapon byte or an agent `arm_weapon` byte `>= k_count` is rejected (throws, like every checked enum); a buffer with the previous format version is rejected.
- Must not test: byte offsets, the format version's value, table numbers.
- Smoke: a two-agent world through `stepWorld` on a flat map: agent A (arm: sticky shock grenade) throws at the ground next to B; the projectile's helpers report the sticky shock throwable on every tick of its flight, it reaches `k_stuck` before it detonates, the detonation emits one `ExplosionEvent` whose `weapon` is that throwable, and B is overcharged afterwards.

## Playtest steps

- `./play --host`, a second client joins. Heavy suit; cycle the arm through every grenade combination (impact/bouncy/sticky × explosive/impulse/shock), a hover mine, a ground mine, the protector; fire the shotgun, thumper, grenade launcher, impaler and ex-tip impaler. Correct: nothing looks or behaves differently from before, on both screens. Wrong: a grenade changing colour or behavior mid-flight, a thrown mine falling like a grenade instead of gliding and settling, the loadout screen showing different options, or the joined client seeing a different projectile than the shooter.
- Grab the enemy flag while holding a mine loadout, throw the flag: the arm shows the mine again (HUD arm row) and the pouch refills toward the mine count.

## Sequencing

Every step builds and passes `bazel test //...` on its own. Bump `k_snapshot_format_version` once in each step that changes the wire layout.

1. Add the helpers, `isGrenadeBody`, the explosion accessors; set `ProjectileState::weapon`'s default to `k_ball_launcher`; switch every reader of `p.kind`/`p.chassis`/`p.payload` to the helpers, file by file (fields still exist and are still written).
2. Events and presentation: drop `kind` (and payload/push/radius) from events, `Explosion`, `TrailEntry`, `PredictedExplosion`; update `net`, `client`, `render`, `audio`, `ui`, `overview`, `app` readers; serialization of `Explosion`; bump.
3. Arm: add `arm_weapon`, switch `spawnThrownProjectile`, `placedDeployable`, `armPlaces`, `armCarriesMines`, HUD, `releaseFlagArm`; delete `grenade`, `stowed_arm_item`; loadout layer without `GrenadeSpec` (`armThrowBehaviors`, `armThrowPayloads`, `armThrowFromNames`, config, screen, panel model, stats, scene viewer); serialization; bump.
4. Delete `ProjectileState::kind/chassis/payload`, `firingWeapon`, `grenadeSpecForFiredWeapon`, `projectileKindFor`, `k_mine_air_drag_coeff`; migrate the ~150 test construction sites; rename `grenade.hpp` → `projectile_motion.hpp`, delete `grenade_test.cc`; serialization; bump.

Runs after PLAN-weapon-common-cleanup; before PLAN-weapon-behavior-everywhere and PLAN-flag-as-projectile (same kernel files). Must not run in parallel with PLAN-client-actions (`physics/state.hpp`, `world_step.cpp`, `sync/serialization.*`, `net/*`, `client/*`, `app/session.*`) or PLAN-arm-item-extensions step 2 (`physics/weapon.hpp`).

Docs (orchestrator, on landing): MAP.md physics (`projectile_motion.hpp` replaces `grenade.hpp`; the helpers), STATUS "Weapons"/"Inventory"/"The arm slot" one line each, ISSUES follow-ups: mine deployable payload from weapon; single `loadout_N_arm` config field.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
