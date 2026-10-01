# PLAN-unify-force-damage: every hitpoint comes from momentum

Status: in-progress (steps 1–5 and 7 merged 2026-10-01 `1e63f1b`; remaining: step 6 loadout panels and step 4's `meleeHitArmorDamage`, coder running)
High pair: no
Backlog source: docs/backlog/unify-force-damage.md ("Can we unify a damage formula that fits collision and knockback ... The idea is to have one representation of damage from force and tune only the additional explosion damage for explosives.")
Concept sources:
- csvs/unbound - movement.csv row `general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"`
- csvs/unbound - numbers - weapons.csv payload row `kinetic,"half damage, double knockback, cause flagdrop"`, and the general row "Explosive damage falloff linear or invers quadratic in radius."
- csvs/unbound - weapons - public summary.csv row `control,no form of preventing enemy actions ... but pure damage/knockback to deny areas`; melee general "Melee ignores shield" (numbers sheet)
- csvs/unbound - numbers - armors.csv rows `mass [kg],100,300,700` and `armor [hitpoints],500,1500,3500` (5 hp per kg for every suit)

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Damage today comes from four separate models: flat hitpoints per direct hit plus a negligible `k_damage_per_joule` term, a blast `peak_damage` independent of its push, the specific energy of crashes and surface impacts, and the melee blade's own fixed numbers. This plan replaces them with one quantity, the momentum a body receives, and two constants: κ for blunt contacts (blasts, crashes, surface impacts and bouncing rounds) and κ·P for penetrating direct hits (rounds and the blade). Only the explosive payload keeps a separately tuned extra damage. Knockback and damage can no longer disagree. Because every suit carries 5 hp per kg, the fraction of armor a blunt contact removes depends only on the velocity change it causes, which is the "everything in forces and impulses" rule of the movement CSV.

## Scope

In:
1. `unbound/game/damage.hpp`: κ = `k_hitpoints_per_newton_second` (1/8), P = `k_penetration_factor` (8), `bluntHitpoints`, `penetratingHitpoints`, `blastCentreHitpoints`; `k_damage_per_joule` deleted.
2. Surface impacts and agent crashes take damage from the normal impulse above a per-body dead zone `mass · k_impact_safe_speed` (replaces the specific-energy model, `CrashEnergySplit` and `k_impact_lethal_speed`).
3. Blasts: one falloff for push and damage (full out to half the radius, linear to 0 at the radius) for agents, projectiles and flags. Damage is `f · (bluntHitpoints(peak_impulse) + explosive_damage)`. The shock payload adds its shock term on top of the push term.
4. Penetrating direct hits push the target by the round's hit momentum, which scales with the relative speed at impact. Damage is `max(1, llround(penetratingHitpoints(|J|)))`.
5. Bouncing contacts (the ball, an unarmed round) deal `bluntHitpoints` of the momentum the bounce gave the agent.
6. Melee: the blade and the shock lance carry a `hit_impulse`. The knockback is `hit_impulse / target mass` and the armor damage is `penetratingHitpoints(hit_impulse)` (the lance adds its shock term).
7. Data: `Firing::flat_hit_damage`, `Firing::damage`, `damagePercent`, `Explosion::peak_damage` and `Explosion::push` are replaced by `Firing::hit_impulse` and `Explosion::explosive_damage`, and every row is retuned (table below). `ProjectileState`, `Explosion` (physics) and `DeployableState` lose `damage_percent`, the wire drops those bytes, and the snapshot format goes up by one.
8. The rating (`nominalShotDamage`) and the explosion sound loudness read the new data.
9. Loadout panels, both the native screen and the browser panel:
   - every ranged weapon card, the railgun's included, gains a "knockback <N·s> N·s" line after "per hit";
   - melee cards show the armor damage per hit and the knockback for the blade and for the lance (the lance keeps its shock lines);
   - the arm grenade block gains a blast line with centre damage, knockback and splash for the chosen chassis and payload.
   All numbers come from the same functions the sim uses (developer 2026-10-01).

Out (follow-ups, do not add):
- Shooter recoil (momentum conservation on the firer).
- A smaller damage radius than the push radius (the weapons CSV's "knockback radius is a bit bigger than damage splash radius"; today both are the same radius, and this plan keeps that).
- Jet-exhaust knockback (ISSUES "Jet blast knockback on others").
- The flag's blast dynamics. Flags switch to the shared falloff and their pushes change with the rows; the developer accepts degraded flag behaviour because the flag blast physics will be refactored after this plan (developer 2026-10-01). Flag tests that pin today's push thresholds or distances may be relaxed to the falloff relation or deleted; do not retune flag constants.
- Knockback as a velocity change per target suit in the panels (the developer chose momentum), and a sustained push-per-second line.
- Retuning beyond the table below; a per-suit impact knob.
- Disc "medium direct hit dmg" (weapons CSV), which is not implemented today and stays that way.

## Current state

- `unbound/game/damage.hpp` (`//unbound/game:damage`, no deps) holds `k_damage_per_joule = 5.76e-5`. Readers are `src/unbound/physics/projectile.cpp` (`projectileImpactDamage`) and `unbound/game/weapon_rating.hpp` (`nominalShotDamage`).
- `src/unbound/physics/impact_damage.hpp` (`:types`, core only) provides `surfaceImpactEnergy`, `impactHitpoints(armor_max, specific energy)` with `k_impact_safe_speed` 15 m/s and `k_impact_lethal_speed` 45 m/s, and `crashEnergies` with `CrashEnergySplit` and `k_crash_energy_split`. Callers in `physics_world.cpp`:
  - `step()` sums `surfaceImpactEnergy` over the `resolve_wall` and `resolve_impact` lambdas, then sets `output.impact_hitpoints = impactHitpoints(suit_row.armor, impact_energy)`.
  - `resolveAgentCollisions` calls `crashEnergies`, then `applyCrashDamage` (`applyArmorDamage`, which ignores the shield).
  - Restitution is `k_impact_bounce_fraction` = 0.05 (`physics/constants.hpp`).
- Direct hits: `projectileImpactDamage` = `max(1, llround((k_damage_per_joule·½mv² + flat_hit_damage)·damage_percent/100))`. A despawning or sticking round imparts no knockback. Only a `k_ball` body or an unarmed round bounces off the agent (`resolveBodyCollision`), and that bounce is the only push a direct hit gives today.
- Blasts: `applyExplosionForce` (`src/unbound/physics/explosion.{hpp,cpp}`):
  - The push uses a linear falloff (`explosionVelocityDelta`) on `peak_impulse·push/100`.
  - Damage uses `explosionDamageFalloffFraction` (full to R/2, then linear) times `peak_damage·damage_percent/100`.
  - The shock payload replaces damage with `shockHitpoints(energy, f)`.
  - Deployables take damage only.
  - Flags use `flagBlastVelocityDelta` and `plantedFlagBlastVelocityDelta` (`physics/flag_hit_volume.hpp`, linear falloff), and `flag_step.hpp` sums `peak_impulse * push / 100`.
- Melee: `weapon::Melee{armor_damage, knockback (a Δv)}` in `unbound/common/weapon/melee.hpp`. The blade has 200 hp and 3 m/s; the lance has 0 hp and 1.5 m/s. Applied in `resolveMeleeHits` (`physics_world.cpp` ~500-540).
- Data lives in `unbound/common/weapon/weapons.hpp` (rows), `explosion.hpp` (`k_explosion_extensions`), `weapon_description.hpp` (`Firing`), `weapon_table.hpp` (`damagePercent`) and `projectile_properties.hpp` (`ProjectileYieldProperties::explosion_peak_damage`). `damage_percent` is copied into `ProjectileState` (`physics/projectile.hpp`), `Explosion` (`physics/explosion.hpp`) and `DeployableState` (`physics/deployable.hpp`), and is serialised in `src/unbound/sync/serialization.cpp`. `k_snapshot_format_version` is 58 in `serialization.hpp`.
- Other readers: `src/unbound/audio/sound.cpp:82` (`explosion_peak_damage` as blast loudness), `unbound/game/loadout_stats.cpp` (`nominalShotDamage`).
- Loadout panels (PLAN-loadout-screen-v2, PLAN-loadout-weapon-cards):
  - `unbound/game/loadout_stats.{hpp,cpp}` builds `WeaponStats` (`shot_damage = nominalShotDamage`; no knockback field), `meleeStatLines` (empty for the blade; name, energy cost and the shock "Hit:" line for the lance), and the `grenadeChassisDescription`/`grenadePayloadDescription` text (no numbers).
  - `src/unbound/app/loadout_panel_model.{hpp,cpp}` turns these into native card lines: `weaponLines` with a `StatKey` per line, and deltas on preview cards.
  - `src/unbound/serve/config_server.{hpp,cpp}` serves `GET /loadout_tables`: "weapons" entries come from `weaponStats`, "melee_weapons" entries carry `{token,name,shock,energy_cost,shock_damage_percent,overcharge_s}`, and "chassis"/"payloads" carry descriptions. The embedded JS (`config_server.cpp` ~1625-1655) mirrors the native lines ("dps", "per hit", "rate", "speed", "splash", "magazine").
- ISSUES "Physical-damage leftovers" (a) asks for a crash-split verdict, which this plan makes moot. ISSUES "Chaingun-mass-mortar-unique leftovers" (g) notes that direct hits do not push; after this plan they do.

## Design

### The formula

| Contact | Momentum J the body receives | Hitpoints demanded | Shield |
|---|---|---|---|
| Blast at falloff f | `f · peak_impulse` (outward; `+z` at the centre) | `llround(f·(bluntHitpoints(peak_impulse) + explosive_damage))`; for shock `llround(f·bluntHitpoints(peak_impulse) + shockHitpoints(energy, f))` | shield first (`applyDamage`) |
| Penetrating direct hit | `projectileHitImpulse` = `v_rel · hit_impulse / launch_speed` | `max(1, llround(penetratingHitpoints(|J|)))`; a shock round keeps `shockHitpoints(energy, 1)` | shield first |
| Bouncing round (ball, unarmed) | what `resolveBodyCollision` gave the agent, `M·|Δv_agent|` | `max(1, llround(bluntHitpoints(J)))` | shield first |
| Melee swing | `hit_impulse` along the swing's forward | `llround(penetratingHitpoints(hit_impulse))`, plus `shockHitpoints(energy, 1)` for the lance | armor only (CSV "Melee ignores shield") |
| Surface impact (one tick) | `M · Σ surfaceImpactSpeed` over the tick's contacts | `impactHitpoints(M, J)` = `floor(bluntHitpoints(J − M·k_impact_safe_speed))`, 0 below | armor only (unchanged) |
| Agent crash | `crashImpulse` (equal for both bodies) | `impactHitpoints(own mass, J)` per body | armor only (unchanged) |

Blast falloff f, for every push and every blast damage (agents, projectiles, flags, deployables), at distance d measured as today:
- f = 1 for d ≤ R/2;
- f = (R − d)/(R/2) for R/2 < d < R;
- f = 0 for d ≥ R.

This is today's `explosionDamageFalloffFraction`, which now also drives the push (developer 2026-10-01).

Friendly fire, spawn hold and `damageLands` gate damage exactly as today. A push always applies, for direct hits as well as blasts: a teammate's round shoves you without hurting you, which is the blast rule today.

### Numbers

- `k_hitpoints_per_newton_second` κ = 0.125 hp/(N·s). The anchor is the disc launcher S, whose 4000 N·s centre push deals its 500 hp (developer 2026-10-01). The splash rows today span 0.09–0.19 hp/(N·s).
- `k_penetration_factor` P = 8, so κ·P = 1 hp/(N·s) (developer 2026-10-01). At P = 8 the chaingun L's sustained push is about 740 N, 38 % of a light suit's 1950 N jet.
- `k_impact_safe_speed` stays at 15 m/s. The head-on lethal Δv becomes 15 + (5 hp/kg)/κ = 55 m/s for every suit (today 45 m/s). With restitution 0.05 that is about 52 m/s of approach speed.
- Row retune principle (developer 2026-10-01): every row keeps its damage per hit or per blast centre, and the push follows from κ. The two exceptions are the disc launcher S, whose push and damage both already fit κ, and the arm throwables, which are rescaled so that the CSV's "half damage, double knockback" holds exactly.

Blast rows (`weapon::Explosion`; radius unchanged):

| Row(s) | peak_impulse N·s (was ×push) | explosive_damage | centre hp (was) |
|---|---|---|---|
| disc_launcher_s / _m / _l | 4000 (4000) | 0 / 125 / 250 | 500 / 625 / 750 (same) |
| impaler_ex_s / _m / _l | 500 (500) | 537.5 / 497.5 / 537.5 | 600 / 560 / 600 (same) |
| grenade_launcher_s / _m / _l (impulse) | 1200 / 1488 / 1800 (1600) | 0 | 150 / 186 / 225 (same) |
| thumper (impulse) | 1800 (1600) | 0 | 225 (same) |
| mortar | 9600 (12000) | 0 | 1200 (same) |
| every arm explosive grenade and mine (impact, bouncy, sticky, hover, ground) | 600 (800) | 225 | 300 (same) |
| every arm impulse grenade and mine | 1200 (1600) | 0 | 150 (same); 2× the explosive push, ½ its damage (CSV) |
| every arm shock grenade and mine | 300 (400) | 0 | 37.5 + shock term (was shock term only) |

Direct-hit rows (`Firing::hit_impulse`, N·s at muzzle-speed relative velocity; because κ·P = 1 it equals the old damage per hit):

| Row | hit_impulse | Light / heavy Δv per hit (m/s) |
|---|---|---|
| pistol | 55.8 | 0.56 / 0.08 |
| shotgun (per pellet, 6 pellets) | 42 | 0.42 / 0.06 |
| chaingun_s / _m / _l | 33 / 31 / 29.7 | 0.33 / 0.05 |
| shuriken_launcher_s / _m / _l | 500 / 625 / 750 | 5.0–7.5 / 0.71–1.07 |
| impaler_s / _m / _l | 823 / 763.7 / 810.5 | 8.2 / 1.2 |
| impaler_ex_s / _m / _l (direct part) | 150 / 140 / 150 | 1.5 / 0.21 |
| railgun | 252 | 2.5 / 0.36 |
| every other row (disc, grenade launcher, thumper, mortar, ball launcher, arm throwables, mines, grapple, flag, deployables) | 0 | 0 |

Melee (`weapon::Melee::hit_impulse`): blade 200 N·s (200 armor hp; light 2.0 m/s, heavy 0.29 m/s; today 3 m/s for every suit). Shock lance 100 N·s, half the blade's, following the shock payload's half push (100 armor hp plus the shock term; light 1.0 m/s, heavy 0.14 m/s).

The ball launcher's 20 flat hp goes away. A ball now deals `bluntHitpoints` of its bounce momentum, about 35 hp at 30 m/s. Its row is unrated.

### Modules and dependencies

- `//unbound/game:damage` gains deps `//unbound/common:units` and `//unbound/common:weapon` (game → common, allowed by MAP "Layering: common <- game <- physics").
- `//src/unbound/physics:types` gains `//unbound/game:damage`, which `impact_damage.hpp` now needs (physics → game, allowed; `:sim` already has it). Update MAP's `impact_damage.hpp` blurb ("deps core only") in the writeback; that is the orchestrator's job.
- No other new edge. `audio` already reads `projectile_properties.hpp`; it switches to `blastCentreHitpoints` and adds `//unbound/game:damage` to its target.
- Threads: none touched. Everything runs inside `stepWorld` (pure, double maths then rounded to mm and mm/s as today, no RNG, no clock).
- Wire: the projectile, deployable and explosion records lose their `damage_percent` byte, and `k_snapshot_format_version` goes up by exactly one from whatever main holds when step 5 lands (58 today). There are no back-compat readers (GUIDELINES "On-disk formats are unversioned in dev"), and replay files recorded before the bump stop loading.
- No config keys, no bindings, no map-format change.

### Loadout panels

One source per number: the panels call the same `unbound/game` functions the sim and the rating use, never a re-derived formula.
- **Ranged cards** (native and browser): after "per hit <shot_damage>" comes "knockback <n> N·s", where n is `WeaponStats::knockback_ns` rounded to an integer.
  - On a preview card the line gets a delta like the others: new `StatKey::k_knockback`, higher is better.
  - The browser line is `'knockback ' + Math.round(weapon.knockback_ns) + ' N·s'`, and the "weapons" JSON entries gain `"knockback_ns"`.
  - The railgun's arm card gets it through `weaponStats` with no extra code.
  - The "N·s" text uses U+00B7 (middle dot), which the native panel already prints in the railgun arm line ("\xC2\xB7").
- **Melee cards**: `meleeStatLines(t)` returns lines for every melee weapon, not only the shock lance:
  1. the display name;
  2. "per hit <meleeHitArmorDamage(t)> (armor)";
  3. "knockback <round(hit_impulse in N·s)> N·s";
  4. for a shock weapon, the existing "Energy cost <n>" and "Hit: <pct> % of target energy, overcharge <s> s" lines.
  The native melee card shows these lines without the name, as today. Melee previews keep their no-delta rule. "melee_weapons" JSON entries gain `"armor_damage"` and `"knockback_ns"`, and the JS melee block prints the same lines for every melee weapon (today it prints nothing for the blade).
- **Arm grenade block**: `grenade_lines` gains a third line, `grenadeBlastLine(chassis, payload)`, on the native screen.
  - The line reads "Blast <hp> hp, knockback <n> N·s, splash <r> m", where hp = `llround(blastCentreHitpoints(w))`, n = round(peak_impulse in N·s), r = the radius in m with one decimal, and w = `weapon::armThrowWeapon(chassis, payload)`.
  - A shock payload reads "Blast <hp> hp + shock, ...".
  - `GET /loadout_tables` gains `"grenade_blasts":[{"chassis","payload","line"}…]`, one entry per (chassis, payload) pair of `armThrowBehaviors()` × `armThrowPayloads()` in enum order, with `line` the `grenadeBlastLine` text verbatim. The JS grenade block shows the entry matching the current chassis and payload under the two description lines.

### Public API sketch

`unbound/game/damage.hpp`:

```cpp
/// \brief Hitpoints per N·s of momentum a blunt contact delivers (κ): a blast's push, an agent
///   crash, a surface impact, a bouncing round.
/// \detail Anchored on the disc launcher S, whose 4000 N·s blast-centre push deals its 500 hp
///   (developer 2026-10-01). With every suit at 5 armor hp per kg, a blunt contact that changes a
///   suit's velocity by Δv removes Δv·κ/5 of its full armor, the same fraction for every suit.
inline constexpr double k_hitpoints_per_newton_second = 0.125;

/// \brief How many times more hitpoints a penetrating hit (a round that does not bounce, a melee
///   swing) deals per N·s than a blunt contact (developer 2026-10-01).
inline constexpr double k_penetration_factor = 8.0;

/// \brief Unrounded hitpoints a blunt contact delivering `impulse` deals:
///   `k_hitpoints_per_newton_second · impulse` (impulse in N·s), 0 for `impulse <= 0`.
/// \detail Linear and non-decreasing; `bluntHitpoints(a + b) == bluntHitpoints(a) +
///   bluntHitpoints(b)` for non-negative a, b. Pure, constexpr.
[[nodiscard]] constexpr double bluntHitpoints(MomentumF64 impulse);

/// \brief Unrounded hitpoints a penetrating hit delivering `impulse` deals:
///   `k_penetration_factor · bluntHitpoints(impulse)`, 0 for `impulse <= 0`. Pure, constexpr.
[[nodiscard]] constexpr double penetratingHitpoints(MomentumF64 impulse);

/// \brief Unrounded hitpoints at the centre of `w`'s blast (falloff 1):
///   `bluntHitpoints(explosion.peak_impulse) + explosion.explosive_damage` of `w`'s
///   `weapon::Explosion`; 0 for a weapon without one.
/// \detail For a shock-payload weapon this is the push part only; the energy-dependent shock term
///   (`shockHitpoints`) comes on top in `applyExplosionForce` and is not included. Pure, constexpr.
[[nodiscard]] constexpr double blastCentreHitpoints(weapon::WeaponType w);
```

`unbound/common/weapon/explosion.hpp`:

```cpp
/// @brief Splash of an exploding payload
struct Explosion {
    MilliMeterF64 radius = 0.0 * mm;
    /// @brief Push at the centre; full out to half the radius, then linear to 0 at the radius
    MomentumF64 peak_impulse = 0.0 * kg * mm / s;
    /// @brief Hitpoints at the centre on top of the push's own (same falloff); > 0 only for the
    ///        explosive payload
    double explosive_damage = 0.0;
};
```
Two consteval checks replace `everyPushFitsAByte`: every row has `peak_impulse > 0` and `explosive_damage >= 0`, and `explosive_damage > 0` only on rows whose payload is `k_explosive`.

`unbound/common/weapon/weapon_description.hpp`, `Firing`: delete `damage` and `flat_hit_damage`, and add

```cpp
/// @brief Momentum a penetrating direct hit delivers when it strikes at `launch_speed` relative to
///        its target; scales linearly with the relative speed (see physics' projectileHitImpulse).
///        0 for a row whose rounds deal no penetrating hit.
MomentumF64 hit_impulse = 0.0 * kg * mm / s;
```
Add a consteval check in `weapons.hpp`: every row with `hit_impulse > 0` has `launch_speed > 0` and `pellets > 0`.

`unbound/common/weapon/melee.hpp`, `Melee`: delete `armor_damage` and `knockback`, and add `MomentumF64 hit_impulse` ("momentum a landing swing delivers along the swing's forward; its armor damage is `penetratingHitpoints` of it"). `weapon_table.hpp`: delete `damagePercent`. `projectile_properties.hpp`, `ProjectileYieldProperties`: rename `explosion_peak_damage` to `explosion_explosive_damage` (copied from `explosive_damage`).

`src/unbound/physics/impact_damage.hpp` (delete `CrashEnergySplit`, `k_impact_lethal_speed`, `k_crash_energy_split`, `surfaceImpactEnergy`, `crashEnergies` and the old `impactHitpoints`):

```cpp
/// \brief Normal impulse per kg (as a speed) at and below which an impact removes no armor; the
///   per-body dead zone of `impactHitpoints`.
inline constexpr Speed k_impact_safe_speed = 15.0 * m / s;

/// \brief Speed change along `normal` an impact resolution caused: `max(0, dot(after − before,
///   normal))`.
/// \pre `normal` is a unit vector pointing out of the surface, toward the body.
/// \detail Fed with `before` and `resolveImpactVelocity(before, n)` or `resolveWallImpact(before,
///   n)`: about `(1 + k_impact_bounce_fraction)·|before|·σ` for an approach at sine σ to the
///   surface, 0 for motion along or away from it. The tangential change (energy redirected into
///   sliding) does not count. Zero vectors give 0. Pure.
[[nodiscard]] constexpr Speed surfaceImpactSpeed(Vec3<Speed> const& before,
                                                 Vec3<Speed> const& after,
                                                 Vec3<double> const& normal);

/// \brief Magnitude of the equal and opposite impulse two bodies exchange when their velocities
///   are resolved along `normal` (from b toward a) with `restitution`.
/// \pre `mass_a > 0`, `mass_b > 0`; `normal` is a unit vector; `0 <= restitution <= 1`.
/// \detail With closing speed `w = −dot(velocity_a − velocity_b, normal)`: 0 when `w <= 0`;
///   otherwise `μ·w·(1 + restitution)`, `μ = mass_a·mass_b/(mass_a + mass_b)`. Equals the momentum
///   change `resolveBodyCollision` gives each body. Unchanged by adding the same velocity to both
///   bodies, by tangential relative velocity, and by swapping a and b together with negating
///   `normal`. Strictly increasing in `w` while `w > 0`. Pure.
[[nodiscard]] constexpr MomentumF64 crashImpulse(Vec3<Speed> const& velocity_a, KilogramF64 mass_a,
                                                 Vec3<Speed> const& velocity_b, KilogramF64 mass_b,
                                                 Vec3<double> const& normal, double restitution);

/// \brief Armor hitpoints an impact delivering `impulse` to a body of `mass` demands:
///   `floor(bluntHitpoints(impulse − mass·k_impact_safe_speed))`, 0 when
///   `impulse <= mass·k_impact_safe_speed`.
/// \pre `mass > 0`.
/// \detail Non-negative, non-decreasing in `impulse`, non-increasing in `mass`. Two bodies whose
///   impulse is the same multiple of their own mass (the same speed change) above the dead zone
///   demand hitpoints in proportion to their masses, so suits with equal armor per kg lose the
///   same fraction. There is no upper clamp; `applyArmorDamage` removes at most the armor left.
[[nodiscard]] std::int32_t impactHitpoints(KilogramF64 mass, MomentumF64 impulse);
```

`src/unbound/physics/projectile.hpp`:

```cpp
/// \brief The momentum a direct hit by `projectile` delivers at relative velocity
///   `relative_velocity` (round minus target): `relative_velocity · hit_impulse / launch_speed`
///   of `weapon::describe(projectile.weapon)`.
/// \detail The zero vector when the row's `hit_impulse` is 0 or `relative_velocity` is zero. Its
///   direction is that of `relative_velocity`. Its magnitude is linear in `|relative_velocity|`
///   and equals `hit_impulse` at `|relative_velocity| == launch_speed`, so a target running into a
///   round takes more and one fleeing it takes less. Pure.
[[nodiscard]] Vec3<MomentumF64> projectileHitImpulse(ProjectileState const& projectile,
                                                     Vec3<Speed> const& relative_velocity);

/// \brief Hitpoints a penetrating direct hit by `projectile` deals:
///   `max(1, llround(penetratingHitpoints(|projectileHitImpulse(projectile, relative_velocity)|)))`.
/// \detail At least 1 for any input (a row with `hit_impulse == 0` deals exactly 1). Non-decreasing
///   in `|relative_velocity|`. Pure.
[[nodiscard]] std::int32_t projectileImpactDamage(ProjectileState const& projectile,
                                                  Vec3<Speed> const& relative_velocity);
```

`ProjectileState::damage_percent` is deleted. In `resolveProjectileCollisions`' Doxygen, replace the direct-hit damage and "imparts none" sentences with:
- A penetrating hit is a round that despawns or sticks on the agent: armed, not a `k_ball` body, not `k_landing`. It adds `projectileHitImpulse(round, round velocity − agent velocity) / agent mass` (suit mass) to the agent's velocity, whether or not `damageLands`. This happens before a sticky round attaches, so the attached round takes the pushed velocity. Its damage is `projectileImpactDamage`, except for a `k_shock` round, which keeps `shockHitpoints(energy, 1.0)`.
- A bouncing contact (`k_ball` body or unarmed round) keeps `resolveBodyCollision`. Its damage is `max(1, llround(bluntHitpoints(agent mass · |agent velocity after − before|)))`, gated by `damageLands` as today.

`src/unbound/physics/explosion.hpp`:
- Delete `explosionPushPercent` and `Explosion::damage_percent`.
- `applyExplosionForce` takes `double explosive_damage` in place of `double peak_damage` (the caller passes `yieldPropertiesForWeapon(...).explosion_explosive_damage`).
- Its `\detail` states:
  - the falloff f above;
  - each agent's velocity change is `f·peak_impulse / suit mass` outward from the centre (`+z` when coincident);
  - damage follows the table (shock: push term plus `shockHitpoints(energy, f)`, overcharge as today when f > 0);
  - free projectiles take `f·peak_impulse / body mass`, flags as today times `k_flag_impulse_scale` but with the same f;
  - deployables take `llround(f_nearest·(bluntHitpoints(peak_impulse) + explosive_damage))` for every payload (shock included), and no push.
- `physics/flag_hit_volume.hpp`'s `flagBlastVelocityDelta` and `plantedFlagBlastVelocityDelta` switch from the linear falloff to f; their Doxygen says so. In `flag_step.hpp`, `peak_impulse * push / 100` becomes `peak_impulse`.

`src/unbound/physics/physics_world.hpp`, Doxygen deltas:
- `step()`: `impact_hitpoints = impactHitpoints(suit mass, suit mass · Σ surfaceImpactSpeed)` over every `resolveImpactVelocity`/`resolveWallImpact` contact of the tick, 0 while spawn-held as today.
- `resolveAgentCollisions`: each body of a crashing pair demands `impactHitpoints(own suit mass, crashImpulse(..., k_impact_bounce_fraction))` (credit, gate and hurt direction as today).
- `resolveMeleeHits`: the blade demands `meleeHitArmorDamage(t)` armor hp, and the lance demands `shockHitpoints(energy, 1.0) + meleeHitArmorDamage(t)`. Both use `applyArmorDamage`, and the knockback velocity change is `spec.hit_impulse / target suit mass` along the swing's forward `f` (the event's velocity field carries that change). Gating and dead-target rules are unchanged.

`unbound/game/weapon_rating.hpp`, `nominalShotDamage`: an exploding row returns `blastCentreHitpoints(t)`; otherwise `penetratingHitpoints(firing.hit_impulse)`, which is the hit at muzzle-speed relative velocity; 0 when `pellets == 0`. Nothing else in the rating changes.

`src/unbound/audio/sound.cpp`: the blast loudness `load` becomes `blastCentreHitpoints(fired_by)`.

`unbound/game/damage.hpp`, also:

```cpp
/// \brief Armor hitpoints one landing swing of melee weapon `t` demands, shock term excluded:
///   `llround(penetratingHitpoints(meleeOf(t).hit_impulse))`.
/// \detail `resolveMeleeHits` and the loadout panels both read this; a shock weapon adds
///   `shockHitpoints(target energy, 1.0)` at hit time on top. Pure.
[[nodiscard]] std::int32_t meleeHitArmorDamage(weapon::WeaponType t);
```

`unbound/game/weapon_rating.hpp`, beside `nominalShotDamage`:

```cpp
/// \brief The momentum ONE projectile of `t` nominally delivers to its target: an exploding row's
///   `weapon::Explosion::peak_impulse` (its blast centre); otherwise `firing.hit_impulse` (a hit
///   at muzzle-speed relative velocity). Zero for a row with `pellets == 0`.
/// \pre `t` is a valid weapon::WeaponType.
/// \detail Twin of `nominalShotDamage`, which equals `blastCentreHitpoints(t)` or
///   `penetratingHitpoints(nominalShotImpulse(t))` on the same branch. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 nominalShotImpulse(weapon::WeaponType t);
```

`unbound/game/loadout_stats.hpp`:
- `WeaponStats` gains the member `double knockback_ns = 0.0; ///< nominalShotImpulse(type) in N·s (kg·m/s).`
- The `weaponStats` Doxygen names it.
- `meleeStatLines` Doxygen becomes: for every melee weapon `t`, `weapon::describe(t).display_name`, then "per hit <meleeHitArmorDamage(t)> (armor)", then "knockback <n> N·s" (n = `meleeOf(t).hit_impulse` in N·s rounded to an integer); a shock weapon (`meleeIsShock(t)`) then adds "Energy cost <energy_cost>" and "Hit: <percent> % of target energy, overcharge <seconds> s" exactly as today. Pure. The precondition is unchanged.
- New:

```cpp
/// \brief The numeric line of the arm grenade `armThrowWeapon(chassis, payload)`:
///   "Blast <hp> hp, knockback <n> N·s, splash <r> m" with `hp = llround(blastCentreHitpoints(w))`,
///   `n` = its `weapon::Explosion::peak_impulse` in N·s rounded to an integer, `r` = its radius
///   in m printed with one decimal ("%.1f"); for a `k_shock` payload "<hp> hp" reads
///   "<hp> hp + shock". "N·s" is spelled with U+00B7. Pure.
/// \pre `chassis` is one of `armThrowBehaviors()` and `payload` one of `armThrowPayloads()`
///   (game/loadout.hpp); every such pair has a throwable with a `weapon::Explosion`.
[[nodiscard]] std::string grenadeBlastLine(weapon::ImpactBehavior chassis,
                                           weapon::PayloadType payload);
```

`src/unbound/app/loadout_panel_model.hpp`, `loadoutPanelModel` Doxygen:
- A non-melee card's lines become "dps", "per hit", "knockback <knockback_ns> N·s" (integer), "rate", "speed", "splash", "magazine", "reload" in that order, with knockback counted among the higher-is-better lines for deltas.
- The melee card's lines are `meleeStatLines(w)` without its first line, now present for the blade too.
- `grenade_lines` is `{grenadeChassisDescription(chassis), grenadePayloadDescription(payload), grenadeBlastLine(chassis, payload)}`.
- Add `k_knockback` to the internal `StatKey`.

`src/unbound/serve/config_server.hpp`, the `GET /loadout_tables` comment:
- "weapons" entries gain `"knockback_ns"` (`WeaponStats::knockback_ns`);
- "melee_weapons" entries gain `"armor_damage"` (`meleeHitArmorDamage`) and `"knockback_ns"` (`meleeOf(t).hit_impulse` in N·s);
- a new top-level `"grenade_blasts":[{"chassis","payload","line"}…]` lists every `armThrowBehaviors()` × `armThrowPayloads()` pair in enum order (chassis outer), with tokens as in "chassis"/"payloads" and `line` = `grenadeBlastLine` verbatim.
- The embedded JS prints the same lines as the native model: the knockback line after "per hit"; melee "per hit <armor_damage> (armor)" and "knockback <round(knockback_ns)> N·s" for every melee entry (shock lines as today); the matching `grenade_blasts` line under the grenade descriptions.

## Acceptance criteria

1. These names no longer exist under `src/` and `unbound/`: `k_damage_per_joule`, `flat_hit_damage`, `Firing::damage`, `damagePercent`, `peak_damage` (as an Explosion field or parameter), `Explosion::push`, `explosionPushPercent`, `Melee::armor_damage`, `Melee::knockback`, `CrashEnergySplit`, `k_crash_energy_split`, `k_impact_lethal_speed`, `surfaceImpactEnergy`, `crashEnergies`, and every `damage_percent` field.
2. The rows hold exactly the Design tables' values. For every row with `ratingApplies`, `nominalShotDamage` differs from its value at the plan's base commit by less than 1 hp (the reviewer checks the table against `git show <base>`). The existing rating test passes unchanged.
3. Every arm throwable behaviour (impact, bouncy, sticky, hover mine, ground mine) satisfies: impulse row `peak_impulse` = 2 × explosive row's, impulse row `blastCentreHitpoints` = ½ × explosive row's, shock row `peak_impulse` = ½ × explosive row's.
4. Blast, for every suit: an agent at falloff f gets a velocity change of `f·peak_impulse/mass` (±1 mm/s rounding) and demands `llround(f·blastCentreHitpoints)` hitpoints for a non-shock blast. Two suits at the same distance demand equal hitpoints, and their velocity changes are in the inverse ratio of their masses.
5. Blast falloff: f = 1 at every distance ≤ R/2 for push and damage alike; strictly decreasing on (R/2, R); 0 at ≥ R. This holds for agents, free projectiles, flying and planted flags, and deployables (damage only).
6. Penetrating direct hit, for every suit: the agent's velocity changes by `projectileHitImpulse/mass`, also when friendly fire withholds the damage. Hitpoints equal `projectileImpactDamage`. At equal relative velocity two suits demand equal hitpoints and receive velocity changes in the inverse ratio of their masses.
7. A round's damage and push grow with the speed it hits at relative to the target: hitting a target that moves toward the round gives at least as much as hitting the same target at rest, and a target moving away takes at most as much.
8. Surface impact, for every suit: a tick whose normal speed change is ≤ `k_impact_safe_speed` demands 0. Above it, the three suits lose the same armor fraction at the same normal speed change (this follows from equal armor per kg in the suit table). Sliding along a surface demands 0.
9. Crash: both bodies of a pair get the same `crashImpulse`. The lighter body never demands fewer hitpoints than the heavier, and a pair separating or at relative rest demands nothing.
10. Melee, for every suit: the blade's armor loss is `llround(penetratingHitpoints(hit_impulse))` (shield untouched) and its knockback is `hit_impulse/mass`. The lance adds its shock term on top of its own push damage.
11. Loadout panels, native and browser, for every weapon and every melee weapon:
    - every ranged card (railgun arm card included) shows "knockback <n> N·s" right after "per hit", with n = `round(knockback_ns)`, and a preview card shows a signed delta on it;
    - the blade and the lance cards show "per hit <meleeHitArmorDamage> (armor)" and their knockback line;
    - the grenade block shows `grenadeBlastLine` for every chassis × payload;
    - the browser and the native screen print the same text for the same loadout;
    - no panel number is computed outside `loadout_stats`, `weapon_rating` or `damage.hpp`;
    - at 1280×720 and 1920×1080 the new lines fit their card without clipping (art critic or developer screenshot).
12. The snapshot format is exactly one above its base value, and serialisation and replay round trips pass.
13. `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` are green. The only new dependency edges are `physics:types → //unbound/game:damage`, `//unbound/game:damage → //unbound/common:{units,weapon}` and `audio → //unbound/game:damage`.

## Test contract

The tester works from the headers. Tests must not pin κ, P, `k_impact_safe_speed`, any row's `hit_impulse`, `peak_impulse` or `explosive_damage`, a lethal speed, or the snapshot version number. Relations go through the named constants and functions (for example "`penetratingHitpoints(j) == k_penetration_factor * bluntHitpoints(j)`", "the explosive row's centre damage"), and suit masses come from `suit::describe`.

- `bluntHitpoints` / `penetratingHitpoints`: inputs zero, negative and positive.
  - Zero gives 0 and negative gives 0.
  - Positive is linear: doubling the input doubles the result, and the function is additive on non-negatives.
  - `penetratingHitpoints == k_penetration_factor · bluntHitpoints` everywhere.
- `blastCentreHitpoints`:
  - a weapon without an Explosion (pistol, `k_none`) gives 0;
  - every exploding row gives `bluntHitpoints(peak_impulse) + explosive_damage`;
  - an impulse or shock row equals `bluntHitpoints(peak_impulse)` (its explosive damage is 0);
  - the arm-throwable relations of AC3.
- Table checks (consteval-backed, test the relation, not values):
  - `explosive_damage > 0` only on `k_explosive` payload rows;
  - every `hit_impulse > 0` row has `launch_speed > 0`;
  - exploding rows other than the ex-tip impalers have `hit_impulse == 0`.
- `surfaceImpactSpeed`:
  - head-on into the surface gives a positive result;
  - motion along the surface (tangential change only) gives 0;
  - motion away from the surface gives 0;
  - zero vectors give 0;
  - the result is monotonic in the into-surface approach speed for a fixed `resolveImpactVelocity`.
- `crashImpulse`:
  - separating or equal velocities give 0;
  - head-on approach gives a positive result that equals each body's momentum change after `resolveBodyCollision` with the same restitution (within rounding);
  - it is Galilean invariant;
  - it is symmetric under swapping a with b and negating the normal;
  - tangential relative velocity does not change it;
  - restitution 1 gives twice the result of restitution 0.
  - A violated precondition (mass ≤ 0, non-unit normal) is undefined and must not be tested.
- `impactHitpoints`:
  - at and below `mass·k_impact_safe_speed` it gives 0, and one N·s above that it gives `floor(bluntHitpoints(1 N·s))`;
  - it is non-decreasing in impulse and non-increasing in mass;
  - for two suit masses at the same speed change above the dead zone, the results are in the mass ratio (±1 for flooring).
  - Mass ≤ 0 is undefined.
- `projectileHitImpulse` / `projectileImpactDamage`:
  - a row with `hit_impulse == 0` gives a zero vector and damage 1;
  - at `|v_rel| == launch_speed` the magnitude equals `hit_impulse`;
  - the direction equals `v_rel`;
  - halving `|v_rel|` halves the impulse;
  - damage is at least 1 and non-decreasing in `|v_rel|`;
  - damage equals `llround(penetratingHitpoints(|J|))` whenever that is ≥ 1.
- `resolveProjectileCollisions` (public state only):
  - one chaingun round against a light and one against a heavy at rest: equal hitpoints, velocity changes along the round's flight in the inverse mass ratio;
  - with friendly fire off, a teammate's velocity still changes while armor and shield stay unchanged;
  - a sticky round attached to the agent has the agent's post-push velocity;
  - a ball contact demands `max(1, llround(bluntHitpoints(mass·|Δv|)))`;
  - a shock round deals `shockHitpoints(energy, 1)` and pushes by its row's `hit_impulse`, which is zero.
- `applyExplosionForce`:
  - one agent each at d = 0, R/4, R/2 (all f = 1), 3R/4 (f = ½) and R (f = 0), for each suit: the velocity change and hitpoints follow AC4;
  - an impulse-payload blast's removed hitpoints equal `llround(bluntHitpoints(mass·|Δv|))` (±1);
  - the shock blast demands its push term plus `shockHitpoints(energy, f)` and overcharges at f > 0;
  - a deployable at the nearest-point distance takes `llround(f·blastCentreHitpoints)` for every payload, including shock, and does not move;
  - a free projectile and a flying flag at R/2 get the full push.
- `resolveMeleeHits`: the blade on a light and on a heavy demands equal armor loss with the shield untouched, and the knockback magnitudes are in the inverse mass ratio. The lance's armor loss is greater than its shock term alone.
- `step()` / `resolveAgentCollisions`: a drop onto flat ground for each suit at a normal speed below, and one well above, `k_impact_safe_speed`; the armor fraction lost above is equal across suits (±1 hp). A light ramming a resting heavy loses at least as many hitpoints as the heavy.
- `nominalShotDamage`: an exploding row equals `blastCentreHitpoints`; a direct row equals `penetratingHitpoints(hit_impulse)`; melee gives 0.
- `nominalShotImpulse`:
  - for every row with `pellets > 0`, `nominalShotDamage` equals `blastCentreHitpoints` (exploding) or `penetratingHitpoints(nominalShotImpulse)` (otherwise);
  - an impulse-payload arm row's value is twice the explosive row's of the same behaviour;
  - `pellets == 0` gives 0.
- `meleeHitArmorDamage`: equals `llround(penetratingHitpoints(meleeOf(t).hit_impulse))` for the blade and the lance, and is greater than 0 for both.
- `weaponStats`: `knockback_ns` equals `nominalShotImpulse` in kg·m/s for every row with `pellets > 0`, including the railgun.
- `meleeStatLines`:
  - the blade gives exactly 3 lines (name, "per hit … (armor)", "knockback … N·s"), and the lance gives 5 (those 3, then "Energy cost", then "Hit:");
  - numbers are read back from `meleeHitArmorDamage` and `meleeOf`.
- `grenadeBlastLine`: for every chassis × payload pair:
  - the line starts with "Blast ";
  - it contains `llround(blastCentreHitpoints(armThrowWeapon(...)))`;
  - it contains " + shock" exactly for the shock payload;
  - it ends with the radius formatted "%.1f" and " m".
  Equal payloads across chassis give equal lines (the rows share their Explosion).
- `loadoutPanelModel`:
  - a ranged card's third line is the knockback line;
  - a preview from a weapon to one with larger `knockback_ns` gives a `+` delta with `k_better`;
  - the blade's card has 2 lines;
  - `grenade_lines` has 3 entries while the arm holds a grenade.
- `GET /loadout_tables` (config_server test, as existing ones parse it):
  - "weapons" entries carry "knockback_ns";
  - "melee_weapons" entries carry "armor_damage" and "knockback_ns";
  - "grenade_blasts" has `|armThrowBehaviors()| × |armThrowPayloads()|` entries whose "line" equals `grenadeBlastLine` for that pair.
  The JS rendering has no harness; it is checked by playtest.
- Flags: assert only the falloff relation of AC5 (f = 1 at R/2, 0 at R) for `flagBlastVelocityDelta`/`plantedFlagBlastVelocityDelta`. Existing flag tests that fail only because a blast now pushes a flag more or less may be relaxed to that relation or deleted (degradation accepted, see Out).
- Smoke (through `stepWorld`, the entry the server and client use): a world with one light and one heavy bot at rest on flat ground and a firer.
  1. One chaingun round reaches each bot: the hitpoints removed are equal, and the heavy's speed change is the light's times light mass / heavy mass.
  2. A disc detonates at each bot's feet on the next ticks: both lose the same hitpoints (shield first), and the heavy's upward speed change is the light's times the mass ratio.
  3. Each bot is lifted and dropped so that it lands at the same normal speed above `k_impact_safe_speed`: both lose the same armor fraction.

Do not test the `DamageProfile` or rating factors (unchanged), sound loudness, or any exact Δv or hitpoint literal.

## Playtest steps

Settings: `./play`, local game, map `testbed`, `game_mode = roam`, HUD speed readout on, 1280×720 and 1920×1080. Add bots with `/bot spawn 0 1 l` and `/bot spawn 0 1 h`.

1. **Chaingun shove.** Hold chaingun L on the light bot from 20 m.
   - Correct: it drifts away noticeably (several m/s after a second of fire) but can still jet back toward you; the heavy barely moves.
   - Wrong: no visible push, or the light is pinned or flung beyond 15 m/s.
   - Over-corrected: you cannot track the light because it leaves your crosshair after a short burst.
2. **Shuriken and impaler hits.** Hit each bot once with shuriken L, then with an impaler burst.
   - Correct: the light visibly jolts (a few m/s per hit), the heavy flinches.
   - Wrong: no jolt, or the heavy reacts like the light.
3. **Disc jump.** As the light, disc-jump at your feet with disc S, M and L, then the same as the heavy.
   - Correct: launch height for disc S equals before this plan (push unchanged), and M and L launch the same height but cost more armor.
   - Wrong: a different launch height across sizes.
   - Then fire a disc 2 m beside you (inside half the radius). Correct: full push, unlike the weaker push before.
4. **Grenade launcher and conc grenade.** Fire grenade launcher S, M and L next to the heavy bot, and throw an impulse grenade at a light carrying nothing.
   - Correct: GL S pushes less than before, GL L slightly more, and the conc still clearly displaces a light.
   - Wrong: the conc no longer moves a light off its line.
5. **Mortar jump** (heavy). Correct: still lifts you, with a fifth less launch speed than before (about a third less height). Wrong: no lift.
6. **Falls and walls.** For each suit, ski into a wall head-on at 30, 45 and 55 m/s, then land from a high jet onto flat ground and onto a slope you match.
   - Correct: 30 m/s hurts about 40 % of the armor, 45 m/s about 80 %, and 55 m/s and above kills; at the same speed every suit loses the same share. A matched slope landing is free, and a landing about 30° off the slope at 50 m/s hurts noticeably more than before (by design: the normal impulse counts linearly).
   - Over-corrected: ordinary skiing transitions cost armor.
7. **Crash.** Ram the heavy bot with the light at 40 m/s. Correct: the light loses clearly more armor than the heavy. Wrong: equal loss, or the heavy loses more.
8. **Melee.** Blade the light, then the heavy.
   - Correct: same armor loss, shield untouched, the light is knocked about 2 m/s and the heavy barely moves.
   - Shock lance: overcharge plus some armor loss (new), small knock.
9. **Loadout panels.** At 1280×720 and 1920×1080, open the loadout screen (native) and the browser loadouts tab (`./play --configure`). Compare chaingun L, shuriken L, disc S, grenade launcher L and mortar cards, hover a different weapon into a slot, and switch melee between blade and shock lance and the grenade between explosive, impulse and shock.
   - Correct:
     - each card shows "knockback … N·s" after "per hit", and the preview shows a coloured +/- delta on it;
     - the blade card shows "per hit 200 (armor)" and a knockback line, and the lance adds its shock lines;
     - the grenade block shows "Blast … hp, knockback … N·s, splash … m"; impulse shows half the explosive's hp and twice its knockback, and shock shows "+ shock";
     - both panels read identically.
   - Wrong: a missing or clipped line, the browser and native panels disagreeing, or a blast line that does not change with the payload.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. Steps 1–2 are disjoint from steps 3–4 but share `physics_world.cpp`, so run them in order on one branch. The plan conflicts with any open plan touching `unbound/common/weapon/{weapons,explosion,melee}.hpp`, `physics/{projectile,explosion}.*` or `sync/serialization.*`; PLAN-weapon-warmup has merged (spin-up in `weapon_table.hpp`), so rebase onto it.

1. **κ and P.** Add `k_hitpoints_per_newton_second`, `k_penetration_factor`, `bluntHitpoints` and `penetratingHitpoints` to `unbound/game/damage.hpp`. Keep `k_damage_per_joule` for now. Add `//unbound/common:units` to `:damage`. No behaviour change.
2. **Collisions on impulse.**
   - Rewrite `impact_damage.hpp` (new functions, delete the energy ones and `CrashEnergySplit`), and add `//unbound/game:damage` to `physics:types`.
   - Switch `step()`'s `resolve_wall`/`resolve_impact` lambdas to accumulate `surfaceImpactSpeed` with the contact normal, then `resolveAgentCollisions`/`applyCrashDamage` to `crashImpulse` + `impactHitpoints(mass, J)`.
   - Update `impact_damage_test.cc`, `surface_impact_test.cc` and the crash tests to relations: drop the `k_center_of_mass`/`k_equal_halves` cases, and turn literal speeds into multiples of `k_impact_safe_speed`.
3. **Blasts.**
   - `weapon::Explosion` gets `{radius, peak_impulse, explosive_damage}` with the new rows and checks; delete `push`.
   - Update `ProjectileYieldProperties`, add `blastCentreHitpoints` (`:damage` adds `//unbound/common:weapon`), and change `applyExplosionForce` (falloff f for the push, the new damage formula, the deployable formula).
   - Update the flag falloff (`flag_hit_volume`, `flag_step`), the `world_step.cpp` callers, `sound.cpp` (and its BUILD dep), and `nominalShotDamage`'s exploding branch.
   - `Explosion::damage_percent` is still written but no longer read.
   - Adjust `explosion_test.cc` and the flag/blast-push tests to relations.
4. **Direct hits and melee.**
   - `Firing::hit_impulse` replaces `flat_hit_damage` (rows per the table); add `projectileHitImpulse`; rewrite `projectileImpactDamage`; add the push and the bouncing-contact damage in `resolveProjectileCollisions`.
   - `Melee::hit_impulse` replaces `armor_damage`/`knockback`; add `meleeHitArmorDamage` to `damage.hpp` and use it in `resolveMeleeHits`; `nominalShotDamage` takes its direct branch; delete `k_damage_per_joule`.
   - Update `projectile_test.cc` (drop `ChaingunRoundTest.MatchesChosenConstants`-style literal pins) and the melee tests.
5. **Remove `damage_percent`.** Delete `Firing::damage`, `damagePercent`, and the fields in `ProjectileState`, physics `Explosion` and `DeployableState` with all their writers (`action_gate`, `deployable_step`, `flag_step`, `world_step`). Drop the three bytes in `serialization.cpp`, bump `k_snapshot_format_version` by one, and update the codec tests.
6. **Loadout panels.** Make these changes in this order, so each one builds:
   - add `nominalShotImpulse` and `WeaponStats::knockback_ns`;
   - extend `meleeStatLines`, add `grenadeBlastLine`, and fill `grenade_lines` in the native model;
   - add the knockback line and `StatKey::k_knockback` in `loadout_panel_model.cpp`;
   - add the JSON keys and `grenade_blasts` in `config_server.cpp`, then the JS lines.
   This can run right after step 4 (it needs `hit_impulse`, `meleeHitArmorDamage` and `blastCentreHitpoints`), in parallel with step 5 on a separate commit. The two touch disjoint files except `loadout_stats.cpp`, which step 5 does not touch.
7. **Smoke test** from the test contract, in the physics test package. Run `python3 scripts/unused_deps.py --check`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer decisions 2026-10-01 in the planning session; rows derived by the stated retune principle from the base commit's tables).
- [x] No new dependency edge violates MAP.md; no include cycle (game → common, physics → game, audio → game).
- [x] Simulation invariants hold: all changes are inside the pure `stepWorld` path, with double maths rounded to mm and mm/s as today and no clock or RNG.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
