# PLAN-direct-hit-blunt: direct hits of exploding rounds from mass and speed

Status: ready
Pair: normal
Backlog source: docs/backlog/weapon-balancing.md ("disc: direct hit by mass and speed", "grenade launcher/thumper: direct hit by mass and speed"), docs/backlog/weapon-balance-pass.md ("Disc, thumper, grenade launchers and mortar deal the 1-hp floor on a direct hit")
Concept sources: guidance/unbound - numbers - weapons.csv rows "small disc launcher ... medium direct hit dmg", "small grenade launcher ... miniscule direct hit", and the header line "There will be no one-shotting, a few exceptions may apply (e.g. mortar)". guidance/deviation-mortar-fuse.md touches the mortar's arming only and stays valid.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of eight plans: this one, then PLAN-armor-reduction-model, PLAN-armor-reduction-sim, PLAN-weapon-numbers, PLAN-weapon-ttk-to-game, PLAN-dps-readouts, PLAN-ttk-model-gaps, PLAN-weapon-test-decoupling. Each leaves `main` green.

## Goal

An exploding round that hits a body deals what its mass and speed give through the existing blunt rule, instead of the 1-hp floor. The disc gets the CSV's "medium" direct hit and the grenade its "miniscule" one, from physics and without per-row tuning, and the floor disappears from the damage rules.

## Scope

- In: blunt direct damage for every row with `hit_impulse == 0`; removal of both 1-hp floors (penetrating path and bouncing path); the TTK model and every comment follow.
- Out: suit damage reduction (next plans); any weapon table number; a push on these hits; rating changes (`nominalShotDamage` keeps ignoring the direct part of an exploding row); the clamped-session shortfall (26-10-28-06).

## Current state

- `src/unbound/physics/projectile.cpp`: `projectileImpactDamage` is `max(1, llround(penetratingHitpoints(|projectileHitImpulse|)))`, line 725. `resolveProjectileCollisions` has a second floor on the bouncing path, line 904: `max(1, llround(bluntHitpoints(bounce_impulse)))`.
- `projectileHitImpulse` scales `hit_impulse` by relative speed over `launch_speed`; it is the zero vector for `hit_impulse == 0`.
- `unbound/kinematics/weapon_ttk.cpp` `directHit` copies the floor at line 46.
- `unbound/common/weapon/weapon_description.hpp` `Firing::hit_impulse` and `unbound/kinematics/weapon_ttk.hpp` document the floor; `src/unbound/physics/projectile.hpp` line 700 documents `projectileImpactDamage`.
- Blunt rule: `bluntHitpoints` in `unbound/game/damage.hpp`, 0.125 hp per N·s. An unarmed mortar shell already deals blunt damage on the bouncing path, so an armed shell dealing 1 hp is the inconsistency this removes.
- STATUS.md line 38 describes damage; issue 26-10-28-09 lists the floor among its questions and stays open until PLAN-weapon-numbers.

## Design

- New leaf `unbound/game/direct_hit.hpp`, target `//unbound/game:direct_hit`, deps `:damage`, `//unbound/common:units`, `//unbound/common:weapon`. It avoids editing `damage.hpp` (310 dependents). Sim and TTK model both call it, so they cannot drift. `game -> common` only; no new module edge.
- `//src/unbound/physics:sim` and `//unbound/kinematics:weapon_ttk` gain `//unbound/game:direct_hit`.
- `projectileImpactDamage` keeps its signature and delegates: `directImpactHitpoints(projectile.spawn.weapon, magnitude(relative_velocity))`. Its Doxygen drops the floor.
- The bouncing path becomes `llround(bluntHitpoints(bounce_impulse))`. 0 is a valid result; `applyDamage` no-ops on it.
- `projectileHitImpulse` is unchanged, so these hits push nothing: the blast does the pushing, and `onlyTheExTipCrossbowsExplodeAndHitDirectly` in `explosion.hpp` stays true.
- `directHit`: `impact_hp = directImpactHitpoints(t, launch speed of t)`.
- A round that hits at relative speed near 0 now deals 0. That is the rule, not a defect.
- No wire, map, config or key change. Weapon data is static, so no version bump. Damage stays computed through doubles at the same point in the tick and rounded with `llround`.

Numbers, all derived (`mass · launch_speed · 0.125`, point-blank): disc 104, launcher grenade 10, mortar 125, thrown grenade 6. Bullets, bolts, shurikens and the rail keep `hit_impulse`.

### Public API sketch

```cpp
// unbound/game/direct_hit.hpp

/// \brief Hitpoints a non-bouncing direct hit by a round of `w` demands at `relative_speed`, before
///   any suit reduction.
/// \pre `w` is a valid `weapon::WeaponType`; `relative_speed >= 0`.
/// \detail A row with `firing.hit_impulse > 0` and `launch_speed > 0` is penetrating:
///   `llround(penetratingHitpoints(hit_impulse * relative_speed / launch_speed))`. Every other row
///   is blunt: `llround(bluntHitpoints(body mass * relative_speed))`, the body being
///   `weapon::describe(weapon::projectile(w))`. 0 at `relative_speed == 0`, and 0 for a row whose
///   body has no mass. There is no minimum. Non-decreasing in `relative_speed`. Pure.
[[nodiscard]] std::int32_t directImpactHitpoints(weapon::WeaponType w, Speed relative_speed);
```

```cpp
// src/unbound/physics/projectile.hpp

/// \brief Hitpoints a non-bouncing direct hit by `projectile` deals:
///   `directImpactHitpoints(projectile.spawn.weapon, |relative_velocity|)`.
/// \detail 0 for a zero `relative_velocity`. Non-decreasing in `|relative_velocity|`. Pure.
[[nodiscard]] std::int32_t projectileImpactDamage(ProjectileState const& projectile,
                                                  Vec3<Speed> const& relative_velocity);
```

```cpp
// unbound/kinematics/weapon_ttk.hpp, directHit's \detail

/// `impact_hp = directImpactHitpoints(t, launch speed of t)`.
```

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `weapon_description.hpp` (comment only) | `//unbound/common:weapon` | 787 |
| `projectile.hpp` | `//src/unbound/physics:types` | 183 |
| `weapon_ttk.hpp` | `//unbound/kinematics:weapon_ttk` | 17 |
| `direct_hit.hpp` (new) | `//unbound/game:direct_hit` | 0 today |

The `weapon_description.hpp` comment is the only edit the whole tree sees, so it is the first step on its own.

Size: 9 changed files (`weapon_description.hpp`, `direct_hit.hpp`, `game/BUILD.bazel`, `physics/BUILD.bazel`, `projectile.hpp`, `projectile.cpp`, `kinematics/BUILD.bazel`, `weapon_ttk.hpp`, `weapon_ttk.cpp`) plus test updates. Three modules, because the sim and the TTK model must change together: `weapon_ttk_sim_test` compares them. About 60 coder turns.

## Acceptance criteria

- `grep` finds no `max<std::int64_t>(1,` or `max<long long>(1,` around hitpoints in `projectile.cpp` or `weapon_ttk.cpp`.
- A direct hit by every row with `hit_impulse == 0` that fires a body with mass deals `directImpactHitpoints` at the relative speed, and pushes the target by nothing.
- Every row with `hit_impulse > 0` deals what it dealt before at any relative speed that gave more than the old floor.
- At launch speed: disc direct exceeds launcher grenade direct, and mortar direct exceeds disc direct.
- For each disc row (S, M, L), direct plus blast at falloff 1 stays below `killHitpoints(k_light)`.
- `directHit(t).impact_hp` equals `directImpactHitpoints(t, launch speed)` for every modelled row.
- `weapon_ttk_sim_test` passes for every slot row against every suit.
- No comment or test name mentions a 1-hp floor.

## Test contract

- `directImpactHitpoints`:
  - Penetrating row: at launch speed equals rounded `penetratingHitpoints(hit_impulse)`; half the speed gives half (within rounding); 0 at speed 0; above launch speed exceeds the launch value.
  - Blunt row: at launch speed equals rounded `bluntHitpoints(mass * launch speed)`; 0 at speed 0.
  - Row whose body has no mass: 0 at any speed.
  - Monotonic over a sweep of speeds for one row of each class.
  - A violated precondition is undefined; do not test it.
- `projectileImpactDamage`: equals `directImpactHitpoints` for one row of each class; a head-on target takes more than a fleeing one.
- `resolveProjectileCollisions`:
  - Rework `ExplodingRoundDespawningOnAnAgentDealsOneAndPushesNothing` for disc S, grenade launcher M and mortar: damage equals `directImpactHitpoints`, velocity unchanged.
  - A bouncing contact that exchanges no impulse removes nothing and emits no `DamageEvent`; an armed round hitting at relative speed 0 does the same.
- `directHit`, `shotHitpoints`: `impact_hp` relation above; exploding rows no longer read 1.
- Smoke: through `stepWorld`, a disc S fired at a stationary light removes direct plus blast in the same tick.
- Do not test: the derived hp values as literals, constants, internals.

## Playtest steps

`./play --host`, a bot at 10 m. Disc S on a bot, direct then at its feet: the feed damage differs by about a fifth, and the direct hit reads as the better shot. Wrong: both read the same. Over-corrected: one direct disc nearly strips a full shield and more.

## Sequencing

1. Rewrite the `Firing::hit_impulse` comment in `weapon_description.hpp` to the blunt rule. Tree-wide rebuild, nothing else in this commit.
2. Add `direct_hit.hpp`, its BUILD target and test. Nothing uses it yet.
3. `projectile.cpp`, `projectile.hpp`, `physics/BUILD.bazel`, `weapon_ttk.cpp`, `weapon_ttk.hpp`, `kinematics/BUILD.bazel`, and the tests they break, in one commit: the sim test needs both sides.

Must land before PLAN-armor-reduction-model (`weapon_ttk.cpp` overlaps).

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
