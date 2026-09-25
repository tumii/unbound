# PLAN-weapon-common-cleanup: finish the switch to //unbound/common weapon types

Status: ready
High pair: no
Backlog source: none (developer request, session 2026-09-25, after the weapon migration playtested fine)
Concept sources: none (no gameplay change). `csvs/unbound - numbers - weapons.csv` row "heavy pistol,sa,large projectile,3000,medium,low+,-,small" is the only design mention of a heavy round; it is not implemented, which is why `k_bullet_heavy` goes (developer decision 2026-09-25).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The weapon migration (commits after `4d50cef`) moved every weapon, projectile, payload, behavior and category definition into `//unbound/common`, but left transitional glue in `src/` so the 150-file change stayed reviewable: using-declarations, one-line wrapper functions, physics-side predicates that belong next to the data, and a blast-push rule computed in code although the table already holds its result. This plan removes that glue so every concept has exactly one name and the physics reads the common data directly. No gameplay changes. It is the first of the weapon chain (this plan → PLAN-projectile-weapon-identity → PLAN-weapon-behavior-everywhere → PLAN-flag-as-projectile; PLAN-arm-item-extensions runs beside the chain).

## Scope

- In:
  1. Remove `using weapon::WeaponType;` and `using weapon::DamageProfile;` from `src/unbound/physics/weapon_table.hpp`; every use in `src/`, `tools/`, `tests/` is spelled `weapon::WeaponType` / `weapon::DamageProfile` (inside `namespace unbound`; code inside `namespace unbound::weapon` keeps the bare name).
  2. Move `isArmThrowable`, `isArmItemWeapon`, `isArmOnly` (physics/weapon_table.hpp) and `armThrowWeapon`, `k_default_arm_throw` (physics/grenade.hpp) into `unbound/common/weapon/weapons.hpp` (namespace `unbound::weapon`). `armThrowWeapon` takes `(ImpactBehavior, PayloadType)`; `physics/grenade.hpp` keeps a one-line `armThrowWeapon(GrenadeSpec)` overload forwarding to it until PLAN-projectile-weapon-identity deletes `GrenadeSpec`.
  3. Add `weapon::weaponFromName` next to `payloadFromName`/`projectileTypeFromName`.
  4. Delete the wrappers and read the common accessors at every call site: `weaponConfigToken` → `weapon::name`; `weaponFamilyToken` → `weapon::describe(t).family`; `weaponName` (physics/weapon.hpp) → `weapon::displayName`; `slotCategoryForWeapon` → `weapon::category`; `projectileKindForWeapon` → `weapon::projectile`; `weaponTypeFromConfigToken` → `weapon::weaponFromName`; `weaponFromConfigToken` → `weapon::weaponFromName(token).value_or(weapon::WeaponType::k_none)`.
  5. Delete `k_weapon_type_count` and `k_projectile_kind_count`; range checks use `toUnderlying(weapon::WeaponType::k_count)` / `toUnderlying(weapon::ProjectileType::k_count)`.
  6. Blast push from the table: `world_step.cpp` sets `Explosion::impulse_percent` from `extension<weapon::Explosion>(source_weapon)->push` and `Explosion::payload` from `weapon::payload(source_weapon)`, for projectile explosions and for the mine-chain explosions alike. Delete `kineticImpulsePercent` and `k_fired_kinetic_push_cap_vs_disc` (physics/grenade.hpp), `k_shock_impulse_percent` (physics/shock.hpp), the literal `200` in the mine chain, and the `TODO(review)` in `unbound/common/weapon/explosion.hpp`.
  7. Delete `src/unbound/physics/projectile_kind.hpp` (only the count is left in it after item 5), its BUILD entry and every include; `projectile_kind_test.cc` includes `unbound/common/weapon/projectiles.hpp` instead (renamed `projectile_type_test.cc`, target `projectile_type_test`).
  8. Delete `weapon::ProjectileType::k_bullet_heavy`, its row in `unbound/common/weapon/projectiles.hpp` (with its `TODO(review)`), its `case` in `referenceWeapon` (physics/projectile_properties.hpp) and in `audio/sound.cpp`. The enumerators after it shift down by one, so bump `k_snapshot_format_version` (sync/serialization.hpp) by one.
- Out:
  - Removing `ProjectileState::kind/chassis/payload` or `PlayerState::grenade` (PLAN-projectile-weapon-identity).
  - Any number change. `referenceWeapon` stays (tests and the scene viewer spawn projectiles by body).
  - Grapple/protector numbers (PLAN-arm-item-extensions).

## Current state

- `src/unbound/physics/weapon_table.hpp`: only derived helpers (`isArmThrowable`, `isArmItemWeapon`, `isArmOnly`, `projectileKindForWeapon`, `launchSpeedMmPerSecond`, `damagePercent`, `magazineRounds`, `magazineReload`, `hasMagazine`, `weaponConfigToken`, `weaponFromConfigToken`, `weaponFamilyToken`, `weaponTypeFromConfigToken`, `ShotgunPelletMix`, `k_shotgun_pattern`, `k_weapon_type_count`) plus the two using-declarations. About 1480 unqualified `WeaponType`/`DamageProfile` mentions in 105 files; about 200 mentions of the wrappers, counts and `projectile_kind.hpp`.
- `src/unbound/physics/grenade.hpp`: `k_grenade_behaviors`, `isGrenadeBehavior`, `k_grenade_payloads`, `isGrenadePayload`, `GrenadeSpec`, `armThrowWeapon(GrenadeSpec)`, `k_default_arm_throw`, `grenadeBehaviorFromName`, `grenadePayloadFromName`, `k_fired_kinetic_push_cap_vs_disc`, `kineticImpulsePercent`, `ProjectileMotion`, `k_projectile_motion_count`.
- `src/unbound/physics/weapon.hpp`: `weaponName`, `slotCategoryForWeapon` wrappers.
- `src/unbound/physics/world_step.cpp` ~480-580: the projectile explosion build (`impulse_percent` from `kineticImpulsePercent` / `k_shock_impulse_percent`, `payload` from `p.payload` for grenade bodies, else `k_explosive`) and the mine chain (`impulse_percent` 200 / 50 / 100 by `mine.payload`, `source_weapon = armThrowWeapon(GrenadeSpec{k_hover, mine.payload})`).
- Equivalence already checked by the planner: the table's `Explosion::push` equals today's computed value for every exploding weapon (thumper and grenade launchers 200, since `kineticImpulsePercent(false, …)` caps at 200 with today's peaks; arm grenades and mines 100 / 200 / 50 by payload; disc, ex-tip impaler, mortar 100), and `weapon::payload(w)` equals today's `explosion.payload` for every exploding weapon (all non-grenade bodies that explode have payload `k_explosive`). This plan changes no replay.
- `unbound/common/weapon/weapons.test.cpp`: the common module's test (target in `unbound/common/BUILD.bazel`).
- Tests touching the deleted names: `physics/weapon_token_test.cc` (config/family tokens), `physics/projectile_kind_test.cc`, `physics/grenade_test.cc` (`KineticImpulsePercentTest.*`).
- `GUIDELINES.md` "Separate data from algorithm" names `projectile_kind.hpp` as its example; MAP.md lists it under physics.

## Design

- `unbound/common/weapon/weapons.hpp` gains the predicates, `armThrowWeapon`, `k_default_arm_throw` (with its `static_assert(k_default_arm_throw != WeaponType::k_none)`) and `weaponFromName`, after `payload()`. No new include is needed (all data is in the file already).
- `physics/weapon_table.hpp` keeps `launchSpeedMmPerSecond`, `damagePercent`, `magazineRounds`, `magazineReload`, `hasMagazine`, `ShotgunPelletMix`, `k_shotgun_pattern` (physics-side conversions, not glue).
- Explosion build, one rule for both sites (`world_step.cpp`): `w = explosion.source_weapon`; `e = extension<weapon::Explosion>(w)` (non-null: the site is only reached for weapons with an explosion, see `static_assert` in explosion.hpp); `explosion.impulse_percent = static_cast<std::uint8_t>(e->push.numerical_value_in(percent))`; `explosion.payload = weapon::payload(w)`. The mine chain's `source_weapon` is `weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, mine.payload)` as today.
- Dependency direction unchanged: `//src/unbound/physics` → `//unbound/common:weapon`. No new edge. `physics:types` loses the `projectile_kind.hpp` header.
- Wire: `k_snapshot_format_version` +1 (item 8 shifts `ProjectileType` bytes). No layout change otherwise. The browser watch view's projectile palette is generated from the C++ enum loop in `serve/config_server.cpp`, so it follows without edits.
- Numbers: none new.

### Public API sketch

In `unbound/common/weapon/weapons.hpp` (module style: `@brief`):

```cpp
namespace unbound::inline common::weapon {
/// @brief Whether \p t is thrown or placed by the arm: an arm-category weapon whose projectile is
///        \ref ProjectileType::k_grenade or \ref ProjectileType::k_mine (every behavior x payload)
[[nodiscard]] constexpr bool isArmThrowable(WeaponType t);

/// @brief Whether \p t is an arm item (a throwable, the grapple, the protector) rather than a
///        weapon for an inventory slot: arm category and not \ref WeaponType::k_railgun
/// @details the railgun is arm-only but a slot weapon (it sits in the arm slot and is fired)
[[nodiscard]] constexpr bool isArmItemWeapon(WeaponType t);

/// @brief Whether \p t fits only the arm slot: arm category and not an arm item (the railgun)
[[nodiscard]] constexpr bool isArmOnly(WeaponType t);

/// @brief The arm throwable (\ref isArmThrowable) whose behavior is \p b and payload is \p p,
///        \ref WeaponType::k_none if no weapon has that combination
/// @details linear scan of \ref k_weapons; e.g. (k_placed, k_shock) is the shock ground mine,
///          (k_impact, k_none) and (k_none, k_explosive) are k_none
[[nodiscard]] constexpr WeaponType armThrowWeapon(ImpactBehavior b, PayloadType p);

/// @brief The arm weapon of the default grenade: <tt>armThrowWeapon(k_bouncy, k_explosive)</tt>
inline constexpr WeaponType k_default_arm_throw =
    armThrowWeapon(ImpactBehavior::k_bouncy, PayloadType::k_explosive);

/// @brief The weapon whose \ref WeaponDescription::name is \p name, if any
/// @details exact, case-sensitive match; "none" names \ref WeaponType::k_none (it is a row);
///          a family name ("disc_launcher") or "" names nothing
[[nodiscard]] constexpr std::optional<WeaponType> weaponFromName(std::string_view name);
}
```

In `src/unbound/physics/grenade.hpp` (temporary, removed by PLAN-projectile-weapon-identity):

```cpp
/// \brief `weapon::armThrowWeapon(spec.chassis, spec.payload)`.
[[nodiscard]] constexpr weapon::WeaponType armThrowWeapon(GrenadeSpec spec);
```

## Acceptance criteria

1. `grep -rnw "using weapon::" src tools tests` finds nothing.
2. None of these names exists anywhere in `src/`, `tools/`, `tests/`, `unbound/`: `weaponConfigToken`, `weaponFamilyToken`, `weaponName`, `slotCategoryForWeapon`, `projectileKindForWeapon`, `weaponFromConfigToken`, `weaponTypeFromConfigToken`, `k_weapon_type_count`, `k_projectile_kind_count`, `kineticImpulsePercent`, `k_fired_kinetic_push_cap_vs_disc`, `k_shock_impulse_percent`, `k_bullet_heavy`.
3. `isArmThrowable`, `isArmItemWeapon`, `isArmOnly`, `armThrowWeapon(ImpactBehavior, PayloadType)`, `k_default_arm_throw`, `weaponFromName` are declared in `unbound/common/weapon/weapons.hpp` and nowhere else (the `GrenadeSpec` forwarding overload excepted).
4. `src/unbound/physics/projectile_kind.hpp` does not exist; no BUILD file lists it.
5. `world_step.cpp` contains no push percentage literal and no payload branch when it builds an `Explosion`; both come from the source weapon's table data.
6. `explosion.hpp` in `unbound/common/weapon` has no `TODO(review)`; `projectiles.hpp` has no `TODO(review)` on a heavy bullet.
7. `k_snapshot_format_version` is one higher than before the plan.
8. `bazel test //...` passes; no test changes an expected number except by removing a test of a deleted function; `replay_test` passes unchanged.
9. `scripts/dependency-graph.sh --check` passes.

## Test contract

Tester works from `unbound/common/weapon/weapons.hpp`, `explosion.hpp` and `src/unbound/physics/*` headers.

- `weapon::weaponFromName`: every row's own `name` round-trips to that row's `type` (all `k_count` rows, `"none"` included); `""`, a family token that is not also a weapon name (`"disc_launcher"`), a display name (`"Pistol"`) and a case variant (`"PISTOL"`) give `nullopt`.
- `weapon::isArmThrowable` / `isArmItemWeapon` / `isArmOnly`, over every row: `isArmOnly` and `isArmItemWeapon` are never both true; either is true exactly when the category is `k_arm`; `isArmThrowable` implies `isArmItemWeapon`; `isArmOnly` holds for `k_railgun` and for no other row; `k_grapple` and `k_protector` are arm items but not throwables.
- `weapon::armThrowWeapon`: for every row with `isArmThrowable`, `armThrowWeapon(behavior(t), payload(t)) == t`; a combination no throwable has (`k_impact` × `k_kinetic`, `k_none` × `k_explosive`) gives `k_none`. `k_default_arm_throw` is an arm throwable with behavior `k_bouncy` and payload `k_explosive`.
- Blast push (through `stepWorld`, physics headers only): three arm grenades of the same behavior with payloads explosive, impulse, shock, detonated at the same distance from identical resting agents: the impulse blast's velocity change is greater than the explosive one's, the shock one's is smaller. A mine deployable of each payload gives the same ordering. Relations only, never the percent values.
- Explosion event: an exploding round's `ExplosionEvent::payload` equals `weapon::payload` of its weapon for one weapon of every exploding body (disc, bolt, grenade, mortar shell, mine).
- Must not test: the percent values (100/200/50), launch speeds, any table number; the enumerator values of `ProjectileType`.
- Smoke: throw one impulse arm grenade at a bot on a flat map through `stepWorld` and check the bot moves away from the blast and takes less damage than from an explosive grenade at the same spot.

## Playtest steps

No gameplay change. One check that the push rule survived:
- `./play`, practice map, heavy suit with loadout arm set to an impulse grenade, then an explosive one, then a shock one; throw each at a standing bot from 5 m. Correct: impulse throws the bot visibly furthest, shock least, same as before this plan. Wrong: all three push the same.

## Sequencing

Every step builds and passes `bazel test //...` on its own.

1. Add the common functions to `weapons.hpp` (and `weaponFromName`), with their tests in `weapons.test.cpp`. Replace the bodies of the old physics functions by forwarding one-liners (so both names exist for the moment).
2. Replace call sites file by file (`src/`, `tools/`, `tests/`), wrappers first, then the counts.
3. Delete the wrappers, the counts and the physics predicates; migrate `weapon_token_test.cc` to `weapon::weaponFromName` / `describe(t).family`; move `projectile_kind_test.cc` to `projectile_type_test.cc`; delete `projectile_kind.hpp`.
4. Remove the two using-declarations and qualify every use (a scripted replace of `\bWeaponType\b` → `weapon::WeaponType` and `\bDamageProfile\b` → `weapon::DamageProfile` outside `namespace weapon` and outside already-qualified spellings, then build).
5. Blast push from the table; delete `kineticImpulsePercent`, the cap constant, `k_shock_impulse_percent`, `KineticImpulsePercentTest.*`, the explosion.hpp TODO.
6. Delete `k_bullet_heavy`; bump `k_snapshot_format_version`.

Runs alone at the head of the weapon chain; must not run in parallel with PLAN-client-actions (both edit `physics/world_step.cpp`, `sync/serialization.*`). Shares only `unbound/common/weapon/weapons.hpp` with PLAN-arm-item-extensions, so run that one after this merges.

Docs (orchestrator, on landing): MAP.md physics (drop `projectile_kind.hpp`, name the moved predicates under a new `unbound/common` section if MAP has none yet); GUIDELINES.md "Separate data from algorithm" example becomes `weapon::ProjectileType` in `unbound/common/weapon/projectile_type.hpp`; STATUS "Weapons" one line.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
