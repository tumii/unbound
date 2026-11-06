# PLAN-damage-model-3b-direct-hits: every direct hit is a contact plus a yield

Status: ready
Pair: normal (sim rule change in game and physics, a kernel re-pin, many tests that follow an API change)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the damage model series decided with the developer (`PLAN-damage-model-handover.md`, part 3).
Concept sources: `guidance/unbound - movement.csv` row `,general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"`. `guidance/unbound - weapons - public summary.csv` rows `,,(kinetic),"half damage, same knockback; can force flagdrop on direct hit (flies away (conced..))"` (no longer matched since part 1; the developer writes the deviation file) and `,shuriken launcher,"...first does good direct-hit damage, but has no splash..."`. No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Runs after `PLAN-damage-model-3a-yields-and-contact.md` has landed** (it reads `Firing::hit_yield` and `game/contact.hpp`), and so after parts 1 and 2 (κ = 1/16, `weapon::roundMass`).

Developer decisions (planning sessions):
- "All projectiles' direct hit push shall come from the same collision rules as player-player and player-geometry (infinite mass)." "Any blunt hit (e.g. by an unarmed grenade/mortar, or even by a disc before it explodes) shall be modelled correctly." "Kinetic delta speed scaling can go. Only what comes from the normal collision rule should be enough."
- A round that ends its flight on an agent has e = 0. Its push and push damage use the **normal component** of the closing velocity along the contact normal ("Normal component only").
- A round on a **deployable** (which never moves) takes the stopping-round damage at the round's **full speed**, bouncing or not, as today's single formula ("Full speed, no new field").
- Yields per row are 3a's `hit_yield`. The shuriken L must not one-shot a fresh light below 150 m/s closing speed.

## Goal

A direct hit pushes and damages by what its round physically delivers: the contact impulse of its mass at the normal closing speed, plus the row's flat yield. Discs, unarmed grenades and mortar shells now push on a direct hit, impalers no longer shove like a blast, and the rail slug hits harder. The weapon rating, the TTK model and the info page read the same rule as the simulation. This closes the shuriken L one-shot issue.

## Scope

- In:
  1. `unbound/game/direct_hit.hpp`: the direct-hit rule on `contact.hpp` + `hit_yield` (`directHitDemand`, `directImpactHitpoints`, `directImpactImpulse`, `bounceContactHitpoints`, `k_nominal_target_suit`, `nominalDirectHitDemand`, `nominalDirectHitImpulse`). The old `directImpactHitpoints(WeaponType, Speed)` goes.
  2. `unbound/game/weapon_rating.hpp`: `nominalShotDamage` / `nominalShotImpulse` of a non-exploding row read the nominal direct hit.
  3. `unbound/game/weapon_ttk.cpp`: `directHit(t).impact_hp` is the nominal direct hit.
  4. `tools/info_stats/info_stats.cpp`: key `"hit_impulse"` prints `nominalDirectHitImpulse` (the info page's "force" column).
  5. `src/unbound/physics/projectile.cpp`: a stopping direct hit on an agent pushes `directImpactImpulse` along the contact normal and deals `directImpactHitpoints`; a bouncing contact deals `bounceContactHitpoints`; a shock grenade's direct hit adds `shockHitpoints` to the contact damage. `projectileHitImpulse` and `projectileImpactDamage` are deleted.
  6. `src/unbound/physics/world_step.cpp`: a round on a deployable deals `directImpactHitpoints(weapon, immovable, |v0|)`.
- Out:
  - Deleting `Firing::hit_impulse`, `everyHitImpulseRowLaunchesRounds`, re-keying `onlyTheExTipCrossbowsExplodeAndHitDirectly`, and the stale field comments in `unbound/common/weapon/weapon_description.hpp` and `unbound/state/projectile.hpp:60-64`: plan 3c, right after this one. After this plan nothing outside `unbound/common/weapon/` reads `firing.hit_impulse`.
  - The round-round pair pass (no damage; masses from part 2), crashes and landings (part 4), melee and `k_penetration_factor` (part 5).
  - A suit-dependent TTK direct hit: the TTK and rating use the nominal light target for every suit (see Design).
  - `resolveImpactVelocity` for rounds off terrain (part 4 asks the developer).

## Current state

Read on main at `3e6cc14` (parts 1, 2 and 3a landed; kernel hash `0x7a0520dae15194a9`).

- `unbound/game/direct_hit.hpp` (`//unbound/game:direct_hit`, 343 dependents; deps `:damage`, `//unbound/common:units`, `//unbound/common:weapon`): `directImpactHitpoints(w, relative_speed)`:
  - a row with `hit_impulse > 0` is penetrating: `llround(penetratingHitpoints(hit_impulse * v / launch_speed))`;
  - every other row is blunt: `llround(bluntHitpoints(roundMass(w) * v))`.
  - It carries `\todo ISSUE 26-11-03-02`.
  - Callers: `physics/projectile.cpp:735-738` (`projectileImpactDamage`) and `game/weapon_ttk.cpp:81`.
- `src/unbound/physics/projectile.cpp` `resolveProjectileCollisions`, agent pass (lines 809-1000):
  - `best_normal` comes from `sweptSphereCapsuleOverlap`. It points from the capsule toward the round: the round is pushed out by `positions[i] + best_normal * best_penetration` (line 912), and `resolveBodyCollision(round, agent, best_normal)` treats it as "from b toward a" (`physics/collision.hpp:131`).
  - `impact_velocity = flight_velocity - agent_velocities[best_agent]` (line 903).
  - Bouncing branch (`k_ball` or `!rule.armed`): `resolveBodyCollision` with the round's restitution, damage `llround(bluntHitpoints(agent mass * |Δv_agent|))` (lines 908-917).
  - Stopping branch: the agent gains `projectileHitImpulse(round, impact_velocity) / agent mass` (`hit_impulse * relative velocity / launch_speed`, 0 for rows without `hit_impulse`: discs, grenades, mortar), damage `projectileImpactDamage` (lines 917-926).
  - A shock-payload round then *replaces* the damage by `shockHitpoints(energy, 1)` (line 927).
  - Damage lands per `damageLands`; the push applies regardless; a sticky round attaches after the push.
- `src/unbound/physics/projectile.hpp:694-710` declares `projectileHitImpulse` and `projectileImpactDamage`; lines 517-587 (Doxygen of `resolveProjectileCollisions`) describe both branches and the shock rule ("its row's `hit_impulse` is 0, so it pushes nothing").
- `src/unbound/physics/world_step.cpp:502-522`: a round whose `stepProjectile` contact hit a deployable deals `projectileImpactDamage(projectile, v0)` (`v0` its pre-step velocity) through `applyDeployableDamage`, bouncing or not, armed or not, shockwave parts included; `k_landing` rounds deal none. Documented in `src/unbound/physics/world_state.hpp:224-231`. The face normal of that contact is not kept (`ProjectileScratch` in `unbound/state/projectile.hpp` has `impact_solid` but no normal).
- `unbound/game/weapon_rating.hpp:79-111` (`//unbound/game:weapon_rating`, 131 dependents; deps `:damage`, `//unbound/common:units`, `//unbound/common:weapon`). For a non-exploding row:
  - `nominalShotDamage` = `penetratingHitpoints(hit_impulse)`;
  - `nominalShotImpulse` = `hit_impulse`.
  - Exploding rows read the blast. Rated non-exploding rows: shotgun, chaingun S/M/L, shuriken S/M/L, impaler S/M/L; `k_rating_tolerance` 0.15.
- `unbound/game/weapon_ttk.cpp:77-91` (`//unbound/game:weapon_ttk`, 340 dependents; already depends on `:direct_hit` and `//unbound/common:suit`): `directHit(t).impact_hp = directImpactHitpoints(t, launch_speed)`; documented at `weapon_ttk.hpp:66-74`. Test `NoShotOfAnyRowButTheMortarKillsAFreshLightInOneHit` (`weapon_ttk_test.cc:732`) checks one shot at launch speed against `killHitpoints(light)`.
- `game/loadout_stats.cpp:160-161` (`shot_damage`, `knockback_ns`) and through it `serve/config_server.cpp:382` (`"knockback_ns"`) read `nominalShotDamage` / `nominalShotImpulse` and follow by themselves.
- `tools/info_stats/info_stats.cpp:217-218` prints `"hit_impulse"` = `row.firing.hit_impulse` in kg·m/s. `src/unbound/serve/info_page/make_info_page.py:778` adds it to `blast_push` as the table's "force" column; `info_stats_test.py` does not compare that key with a reference.
- `unbound/game/contact.hpp` (3a): `k_contact_safe_speed`, `reducedMass`, `contactImpulse`, `contactHitpoints`. `Firing::hit_yield` (3a) on 17 rows.
- Issue `high-26-11-03-02-decide-shuriken-l-one-shot.md`: closed by this plan (the test now covers closing speed).

## Design

Modules: `game` (direct_hit, weapon_rating, weapon_ttk), `physics` (projectile, world_step), `tools/info_stats` (one key). New intra-game edges: `:direct_hit` -> `:contact` and `//unbound/common:suit`; `:weapon_rating` -> `:direct_hit` (no cycle: `direct_hit` does not read the rating). No wire, snapshot or state change.

### The rule

For a round of weapon `w` (mass `m = weapon::roundMass(w)`) and a target of mass `M`, with μ = `reducedMass(m, M)`, or μ = `m` for an immovable target:

| Contact | Closing speed `w_c` | Push on the target | Hitpoints demanded |
|---|---|---|---|
| Stopping hit on an agent (armed round that despawns, sticks or explodes on it) | `-dot(v_round - v_agent, n)`, n the contact normal from the capsule toward the round | `contactImpulse(μ, 0, w_c)` along `-n` | `llround(contactHitpoints(μ, 0, w_c) + hit_yield)` |
| Bouncing contact on an agent (`k_ball` body, or an unarmed round) | same | unchanged: `resolveBodyCollision` with the round body's restitution e (equals `contactImpulse(μ, e, w_c)`) | `llround(contactHitpoints(μ, e, w_c))`, no yield |
| Any round on a deployable (except `k_landing`) | `|v0|`, the round's pre-step speed | none (deployables never move) | `llround(contactHitpoints(m, 0, |v0|) + hit_yield)` |
| Shock-payload round (arm shock throwables), either agent branch | as its branch | as its branch | its branch's hitpoints `+ shockHitpoints(energy, 1)` (the shock's energy share is its yield) |

A stopping hit with `w_c <= 0` (the bodies separate along `n`, e.g. a round that overlaps the capsule at tick start while moving away) pushes nothing and deals the yield alone. Damage still lands per `damageLands`; the push applies regardless, before a sticky round attaches. Nothing else in the branch changes (events, flag drops, overcharge, attach, despawn).

Nominal figures (rating, TTK, info page, loadout panel): the target is a light suit at rest (`k_nominal_target_suit`), struck head on at the row's launch speed. Engineering choice: one value per row. The push part is a small share of every rated row's damage. Against a heavy the shuriken L's push part is 46.4 hp instead of 43.8, so the TTK model's heavy figures understate it by at most 3 hp per shot.

### Numbers

All recomputed from κ = 1/16 hp per N·s, w_safe = 15 m/s, part 2's masses, 3a's yields; light 100 kg, heavy 700 kg.

Nominal direct hit (a light at rest, head on, at launch speed):

| Rows | Push J (N·s) | Light Δv today -> new (m/s) | Demand (hp), today | Nominal dps vs target (rated rows) |
|---|---|---|---|---|
| shotgun pellet, chaingun S/M/L | 33.3 | 0.33 -> 0.33 | 33.05 (33) | +0.15 % vs today |
| pistol | 33.3 | 0.55 -> 0.33 | 55.05 (55) | unrated |
| railgun | 499.5 | 2.5 -> 5.0 | 281.1 (252) | unrated |
| wrist crossbow, impaler S/M/L | 31.2 | 4.0 -> 0.31 | 401.7 (400) | +0.4 % vs today |
| ex-tip crossbow and impalers, direct part | 31.2 | 0.5 -> 0.31 | 51.7 (50), then the blast | rated on the blast, unchanged |
| shuriken S | 534 | 6.7 -> 5.3 | 664.8 (665) | 997.2 vs target 997.5 |
| shuriken M | 661 | 8.3 -> 6.6 | 831.9 (831) | 1247.8 vs 1246.9 |
| shuriken L | 786 | 10.0 -> 7.9 | 993.8 (998) | 1490.7 vs 1496.3 (-0.4 %) |
| disc S / M / L, direct part | 534 / 661 / 786 | 0 -> 5.3 / 6.6 / 7.9 | 29.8 / 36.9 / 43.8 (35 / 43 / 52 after part 2), then the blast | rated on the blast, unchanged |
| impact-chassis grenade, direct part (explodes) | 49.4 | 0 -> 0.49 | 2.0 (2.5), then the blast | |

Bouncing contacts (no yield), on a light at rest, head on:
- Unarmed mortar shell at 100 m/s (e 0.15, μ 9.09 kg): J 1045 N·s (10.5 m/s), demand 55.5 hp (today 65 after part 1: κ·J with no dead zone).
- Ball at 30 m/s (e 0.9, μ 4.76 kg): J 271 N·s, demand 8.5 hp (today 17).
- Bouncy grenade at 41.7 m/s (e 0.5, μ 1.19 kg): J 74 N·s, demand 2.4 hp (today 4.6).

Shuriken L one-shot (`splitArmorHit`: a fresh light needs a demand of 1001):
- `950 + 0.0625·5.660·(w_c - 15) >= 1000.5` needs `w_c >= 157.7 m/s`. At `w_c = 150 m/s` the demand is 997.8, so `llround` gives 998.
- The stricter "shot < `killHitpoints(light)` = 1000" holds up to `w_c = 156.3 m/s`.
- An off-centre hit has a smaller `w_c`, so it is further from a one-shot.

### Public API sketch

`unbound/game/direct_hit.hpp` (deps gain `:contact`, `:shield` and `//unbound/common:suit`; includes `<optional>`, `unbound/common/suit/suits.hpp`, `unbound/common/weapon/round_mass.hpp`, `unbound/game/contact.hpp`). File comment: "What a round demands of and does to what it hits directly: the contact rule (contact.hpp) plus the row's yield. Shared by the simulation kernel (projectile.cpp, world_step.cpp), the weapon rating and the time-to-kill model."

```cpp
/// \brief The suit the nominal direct-hit figures assume as target: the light suit, at rest, struck
///   head on at the row's launch speed.
inline constexpr suit::SuitType k_nominal_target_suit = suit::SuitType::k_light;

/// \brief Unrounded hitpoints a round of `w` demands, before any suit reduction, when it ends its
///   flight on a target (it despawns, sticks or explodes there):
///   `contactHitpoints(μ, 0, closing_speed) + weapon::describe(w).firing.hit_yield`, with
///   μ = `reducedMass(weapon::roundMass(w), *target_mass)`, or `weapon::roundMass(w)` for an
///   immovable target (`target_mass` empty: a deployable).
/// \pre `w` is a valid `weapon::WeaponType`; `*target_mass > 0` when present. Violated: undefined.
/// \detail `closing_speed` is the normal closing speed for an agent, the round's speed for a
///   deployable. The push part is 0 up to `k_contact_safe_speed` and for `closing_speed <= 0`; the
///   yield always applies, so a direct hit that does not approach still deals it. 0 for a row
///   without round mass and yield. Non-decreasing in `closing_speed`; for a movable target,
///   non-decreasing in `*target_mass`. Pure, constexpr.
[[nodiscard]] constexpr double directHitDemand(weapon::WeaponType w,
                                               std::optional<KilogramF64> target_mass,
                                               Speed closing_speed);

/// \brief `llround(directHitDemand(w, target_mass, closing_speed))`.
/// \pre as `directHitDemand`.
[[nodiscard]] inline std::int32_t directImpactHitpoints(weapon::WeaponType w,
                                                        std::optional<KilogramF64> target_mass,
                                                        Speed closing_speed);

/// \brief Momentum a round of `w` that ends its flight on a target of `target_mass` gives it, along
///   the contact normal away from the round: `contactImpulse(reducedMass(weapon::roundMass(w),
///   target_mass), 0, closing_speed)`; 0 for `closing_speed <= 0`. No dead zone, no yield.
/// \pre `w` valid; `target_mass > 0`. Violated: undefined.
/// \detail The round's own momentum change is the opposite; it despawns, sticks or explodes, so the
///   simulation does not apply it. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 directImpactImpulse(weapon::WeaponType w,
                                                        KilogramF64 target_mass,
                                                        Speed closing_speed);

/// \brief Hitpoints a round of `w` that bounces off a target of `target_mass` (a `k_ball` body, an
///   unarmed round) demands: `llround(contactHitpoints(reducedMass(weapon::roundMass(w),
///   target_mass), e, closing_speed))`, e = `weapon::describe(weapon::projectile(w)).restitution`.
///   No yield.
/// \pre `w` valid; `target_mass > 0`. Violated: undefined.
/// \detail 0 up to `k_contact_safe_speed`. The push is `resolveBodyCollision`'s, which equals
///   `contactImpulse` with the same μ, e and closing speed. Pure.
[[nodiscard]] inline std::int32_t bounceContactHitpoints(weapon::WeaponType w,
                                                         KilogramF64 target_mass,
                                                         Speed closing_speed);

/// \brief The nominal direct hit of one round of `w`: `directHitDemand(w,
///   suit::describe(k_nominal_target_suit).mass, launch speed of w)`. 0 for a row that launches
///   nothing and has no yield.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr double nominalDirectHitDemand(weapon::WeaponType w);

/// \brief The nominal push of one round of `w`: `directImpactImpulse(w,
///   suit::describe(k_nominal_target_suit).mass, launch speed of w)`; 0 for a row that launches
///   nothing.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 nominalDirectHitImpulse(weapon::WeaponType w);

/// \brief Normal closing speed up to which no single round of any row kills a fresh light suit
///   with its direct hit: 150 m/s.
/// \detail Balance contract (developer decision): for every `weapon::WeaponType` `w`,
///   `directHitDemand(w, light mass, k_no_one_shot_closing_speed) < k_shield_max_hitpoints +
///   light armor` (`suit::describe(suit::SuitType::k_light)`). The `static_assert` below checks
///   it. A faster closing speed may one-shot (rounds inherit the shooter's velocity). A blast is
///   not a direct hit; its own one-shot rules are the TTK model's.
inline constexpr Speed k_no_one_shot_closing_speed = 150.0 * m / s;

namespace detail {
/// \brief Whether every row's direct hit at `k_no_one_shot_closing_speed` on a fresh light stays
///   below its shield plus armor.
consteval bool noDirectHitOneShotsAFreshLightUpToTheContractSpeed();
}  // namespace detail
static_assert(detail::noDirectHitOneShotsAFreshLightUpToTheContractSpeed(),
              "a direct hit at k_no_one_shot_closing_speed never one-shots a fresh light");
```

`direct_hit.hpp` also includes `unbound/game/shield.hpp` and its target gains the dep `:shield`. The `\todo ISSUE 26-11-03-02` line is deleted.

`unbound/game/weapon_rating.hpp` (deps gain `:direct_hit`). Bodies change on the non-exploding branch only:
- `nominalShotDamage(t)`: "...Otherwise `nominalDirectHitDemand(t)` (game/direct_hit.hpp), the direct hit on the nominal target at launch speed."
- `nominalShotImpulse(t)`: "...otherwise `nominalDirectHitImpulse(t)`." Its `\detail`: "Twin of `nominalShotDamage` on the same branch."
- Both stay `constexpr`; `pellets == 0` rows stay 0.

`unbound/game/weapon_ttk.hpp`, `directHit` `\detail`: "`impact_hp = llround(nominalDirectHitDemand(t))`: the direct hit on the nominal target (a light at rest) at launch speed, used for every suit." `DirectHit::impact_hp` comment: "the nominal direct hit (game/direct_hit.hpp), applied on the hit tick". `weapon_ttk.cpp:81` reads it.

`tools/info_stats/info_stats.cpp`: `"hit_impulse"` prints `nominalDirectHitImpulse(row.type)` in kg·m/s; `printWeapon`'s Doxygen says so ("the push of a direct hit on the nominal target, `nominalDirectHitImpulse`"). Target deps gain `//unbound/game:direct_hit`.

`src/unbound/physics/projectile.hpp`: `projectileHitImpulse` and `projectileImpactDamage` are deleted. In `resolveProjectileCollisions`'s Doxygen, the two kinds of contact become:

```cpp
///   - A direct hit is a round that despawns or sticks on the agent: armed, not a `k_ball`
///     body (and not a `k_landing` round, which never reaches an agent). With `n` the contact
///     normal (from the capsule toward the round) and `w = -dot(round velocity − agent velocity,
///     n)` the normal closing speed, the agent's velocity changes by
///     `-n · directImpactImpulse(weapon, agent mass, w) / agent mass` (game/direct_hit.hpp),
///     whether or not `damageLands`, before a sticky round attaches. Its damage is
///     `directImpactHitpoints(weapon, agent mass, w)`: the contact's push part plus the row's
///     `hit_yield`. A hit with `w <= 0` pushes nothing and deals the yield alone.
///   - A bouncing contact (a `k_ball` body, or an unarmed round: `!contactRule(p, now).armed`)
///     keeps `resolveBodyCollision` with the round body's restitution (the round bounces off and
///     keeps flying). Its damage is `bounceContactHitpoints(weapon, agent mass, w)`, `w` measured
///     before the bounce.
```

The shock sentence becomes "a round whose `projectilePayload(p)` is `k_shock` (only the arm's shock throwables) adds `shockHitpoints(agent.live.vitals.energy, 1.0)` to its contact damage (its yield is the shock's energy share)"; "its row's `hit_impulse` is 0, so it pushes nothing" goes.

`src/unbound/physics/world_state.hpp:224-231` (`stepWorld` Doxygen, rounds on deployables): "that deployable takes `directImpactHitpoints(round's weapon, immovable (std::nullopt), |round velocity before this tick's step|)`: a deployable never moves, so the round's speed is the closing speed and nothing is pushed". The rest is unchanged.

### Blast radius

Tree: 1212 targets.

| Header / file | Target | Dependents | Step |
|---|---|---|---|
| `unbound/game/direct_hit.hpp` | `//unbound/game:direct_hit` | 343 | 1, 3 |
| `unbound/game/weapon_rating.hpp` | `//unbound/game:weapon_rating` | 131 | 2 |
| `unbound/game/weapon_ttk.hpp` / `.cpp` | `//unbound/game:weapon_ttk` | 340 | 2 |
| `tools/info_stats/info_stats.cpp` | `//tools/info_stats:info_stats` | leaf | 2 |
| `src/unbound/physics/projectile.hpp` | `//src/unbound/physics:types` | 233 | 3 |
| `src/unbound/physics/projectile.cpp`, `world_step.cpp`, `world_state.hpp` | `//src/unbound/physics:sim` | 225 | 3 |

No edit to `//unbound/common:weapon` (894) or `//unbound/state` (that is why 3a and 3c exist). Expected size: 10 production files plus 3 BUILD files, 3 modules (`game`, `physics`, `tools`; the tools edit is one key), about 120 coder turns. Most turns go to tests that call the old `directImpactHitpoints(w, Speed)`, `projectileHitImpulse` or `projectileImpactDamage`, or that pin direct-hit damage or push: `direct_hit_test`, `weapon_ttk_test`, `weapon_rating_test`, `weapon_family_test`, `damage_test`, `loadout_stats_test`, `config_server_test`, `projectile_test`, `projectile_contact_test`, `round_on_deployable_test`, `physics_world_test`, `force_damage_smoke_test`.

### Derived data

- Kernel identity hash: re-pinned in step 3 (sim change); the commit message names the rule. The orchestrator copies it into STATUS's version block.
- Snapshot version: unchanged (no serialized field). Old replays replay differently (dev only).
- Info page: `impact_hp`, `hit_impulse` ("force"), `dps`, TTK columns follow (regenerated from the tables).
- Loadout panel and config page "knockback" lines follow `nominalShotImpulse` (e.g. shuriken L 998 -> 786 N·s, impaler 400 -> 31 N·s).
- Weapon rating: every rated row moves by under 0.5 % (Numbers); `weapon_rating_test` stays green.
- `docs/STATUS.md` line 34 ("direct hits `game/direct_hit.hpp`") gains "contact rule (`game/contact.hpp`) plus a yield per row" (orchestrator).
- `docs/issues/high-26-11-03-02-decide-shuriken-l-one-shot.md`: deleted by the orchestrator on landing; the coder deletes its code link in step 3.
- No relation tests on geometry or placement are touched.

## Acceptance criteria

1. `unbound/game/direct_hit.hpp` declares the eight names of the API sketch (`k_no_one_shot_closing_speed` included) and the one-shot `static_assert` with that Doxygen; no `directImpactHitpoints(weapon::WeaponType, Speed)` overload remains; no `ISSUE 26-11-03-02` link remains in the tree.
2. `nominalShotDamage` and `nominalShotImpulse` read `nominalDirectHitDemand` / `nominalDirectHitImpulse` on the non-exploding branch; `weapon_rating_test` green.
3. `directHit(t).impact_hp == llround(nominalDirectHitDemand(t))` for every row `directHit` models.
4. `info_stats`'s `"hit_impulse"` is `nominalDirectHitImpulse` in N·s.
5. `grep -rn "projectileHitImpulse\|projectileImpactDamage" src unbound tools` finds nothing.
6. `grep -rn "firing.hit_impulse" src unbound tools --include=*.cpp --include=*.hpp --include=*.cc` finds matches only under `unbound/common/weapon/` (3c's scope).
7. `resolveProjectileCollisions` and the deployable pass implement the rule table; their Doxygen is as sketched.
8. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` green.
9. `kernel_identity_test` re-pinned in step 3; the commit message names the change.
10. Retargeted tests assert relations to `contactHitpoints`, `contactImpulse`, `roundMass`, `hit_yield` and suit masses, not literals.

## Test contract

- `directHitDemand(w, target_mass, w_c)`:
  - Classes of `w`: a row with yield and mass (chaingun, shuriken, impaler, rail); a row with mass and no yield (disc, grenade, mortar, ball launcher); a row with neither (sword, protector, `k_none`): 0 for every `w_c`.
  - `w_c` boundaries: `k_contact_safe_speed − 1 mm/s` and `k_contact_safe_speed`: exactly `hit_yield`. `k_contact_safe_speed + 1 mm/s`: more than `hit_yield`. `w_c <= 0` (0, −1 mm/s): `hit_yield`.
  - Movable target: equals `contactHitpoints(reducedMass(roundMass(w), M), 0, w_c) + hit_yield`. Immovable target (`std::nullopt`): equals `contactHitpoints(roundMass(w), 0, w_c) + hit_yield`, and is not less than the value for any finite `M`.
  - Monotonic: non-decreasing in `w_c`; non-decreasing in `M` (light <= medium <= heavy).
  - Usable in a constant expression.
  - Precondition violations (`*target_mass <= 0`, invalid `w`): undefined; not tested.
- `directImpactHitpoints`: `llround` of the above; one case per class.
- `directImpactImpulse(w, M, w_c)`: `w_c <= 0`: 0. Otherwise `contactImpulse(reducedMass(roundMass(w), M), 0, w_c)`. Linear in `w_c`; no dead zone (positive at `w_c = 1 mm/s`). For a 0-mass row: 0.
- `bounceContactHitpoints(w, M, w_c)`: 0 at and below `k_contact_safe_speed`. Above it equals `llround(contactHitpoints(reducedMass(roundMass(w), M), describe(projectile(w)).restitution, w_c))`. It never includes `hit_yield`: for a row with a yield, it is less than `directImpactHitpoints` at the same inputs.
- `nominalDirectHitDemand` / `nominalDirectHitImpulse`: equal `directHitDemand` / `directImpactImpulse` with `suit::describe(k_nominal_target_suit).mass` and the row's launch speed. `nominalShotDamage` / `nominalShotImpulse` equal them for every non-exploding row with `pellets > 0`, and keep the blast values for exploding rows.
- One-shot contract (`k_no_one_shot_closing_speed`, closes `high-26-11-03-02`): for every `WeaponType` (every pellet), against a light: `directImpactHitpoints(row, light mass, k_no_one_shot_closing_speed) < killHitpoints(k_light)`. Also, through `resolveProjectileCollisions`, a fresh light hit head on by a shuriken L round at a closing speed of `k_no_one_shot_closing_speed − 1 mm/s` keeps armor above 0. Also, at the row's launch speed, the existing `NoShotOfAnyRowButTheMortarKillsAFreshLightInOneHit` stays green.
- `resolveProjectileCollisions`, stopping hit (through the function, a single agent):
  - Head on through the capsule axis, light at rest: the agent's velocity change is `contactImpulse(...)/light mass` along the round's flight, within 2 mm/s (the agent's velocity before and after is stored rounded to whole mm/s per component, at most √3/2 mm/s off each, so their difference is off by at most √3 mm/s); hitpoints removed equal `directImpactHitpoints(weapon, light mass, |v_round|)` (shield first). The same round on a heavy pushes less and removes no less.
  - Off-centre: a round passing the capsule axis at a lateral offset of half the capsule radius. The agent's velocity change has a component perpendicular to the flight, pointing away from the side the round passed. Its magnitude is smaller than the head-on case's, and the hitpoints removed are no more.
  - A target moving toward the round removes more and pushes more than the same target at rest; moving away, less.
  - A disc S round hitting a light head on pushes it (velocity change > 0 before the blast); previously 0.
  - Friendly fire off, teammate: pushed, no hitpoints removed, no `DamageEvent`.
- Bouncing contact: an unarmed mortar shell or a ball hitting a light head on at a closing speed above `k_contact_safe_speed` removes `bounceContactHitpoints` and bounces. The same at a closing speed of `k_contact_safe_speed − 1 mm/s` removes nothing and emits no `DamageEvent`.
- Shock grenade direct hit on a target with energy E: removes its branch's whole hitpoints (`directImpactHitpoints` or `bounceContactHitpoints`) plus `shockHitpoints(E, 1)` (an `int32`); with E = 0 still emits the `DamageEvent` with its flag drop.
- Deployables (`stepWorld`): a round of `w` striking a deployable at speed `|v0|` removes `directImpactHitpoints(w, std::nullopt, |v0|)` from it, bouncing round or not; a `k_landing` round removes nothing.
- Smoke (through `stepWorld`): a shuriken L fired by an agent at a light standing 10 m away on flat ground, aimed at its capsule's centre height, shooter at rest. On the hit tick, the light's hitpoints drop by `directImpactHitpoints(k_shuriken_launcher_l, light mass, w_c)`, `w_c` the round's speed in the state before the hit tick (head on, so the normal closing speed is the round's speed; the light is at rest). A control run without the shot gives the light's velocity on the same tick (ground friction and gravity alike). The light's horizontal velocity minus the control's equals `directImpactImpulse(k_shuriken_launcher_l, light mass, w_c)/light mass` toward the far side, within 2 mm/s (two stored velocities, each rounded per component). If the head-on alignment leaves the hitpoints one off because the normal is not exactly along the flight, the drop may be one less, never more. It survives (shield and armor above 0).
- Must not be tested: the yields' literals, κ, 15 m/s, any row's mass, the light's or heavy's mass, the derived figures in Numbers (33.05, 993.8, 786 N·s, ...).

## Playtest steps

Next free ID after part 2: `P-WPN-65` (re-check `docs/PLAYTEST.md`).

- P-WPN-65 Direct hits by contact (`testbed`, `bots 3`, tdm, a light, a medium and a heavy bot standing still; 3D):
  - Impaler S burst on the light: about the same damage as before; the bot barely moves. Wrong: it slides away as before. Over-corrected: the hits do visibly less damage.
  - Railgun on the light: same kill count as before (4 hits on a fresh light). The bot is clearly shoved (5 m/s instead of 2.5).
  - Shuriken L direct hit on the light, standing still, shooter standing: the light survives with a sliver of armor (about 7). Rounds inherit the shooter's velocity, so the closing speed is about 500 km/h plus your speed toward the bot. Hit it while moving toward it at up to 40 km/h (HUD, `speed_unit kmh`): no one-shot. From about 70 km/h toward it, a one-shot is allowed (closing speed above 158 m/s). Wrong: a one-shot while standing.
  - Disc S direct hit on the heavy: the heavy is pushed slightly further than by the blast alone.
  - Grenade launcher shell, unarmed (point blank, before it arms) at the heavy: a light thud, small damage, the shell bounces off. Mortar shell unarmed at the light: a solid shove (about 10 m/s) and modest damage.
  - Correct overall: hits to kill match the info page's TTK table, which reads the same rule. Shifts derived by hand: rail on a fresh heavy 17 -> 15 hits; impaler on a fresh medium 6 -> 5 bolts; rail on the light and medium, shuriken L on every suit, impaler on the light and heavy unchanged. Wrong: the pistol or chaingun knocking targets around. Over-corrected: a disc S direct hit launches a light.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own and is one commit.

1. `unbound/game/direct_hit.hpp`: add `k_nominal_target_suit`, `directHitDemand`, the new `directImpactHitpoints(w, optional<KilogramF64>, Speed)` overload, `directImpactImpulse`, `bounceContactHitpoints`, `nominalDirectHitDemand`, `nominalDirectHitImpulse`, `k_no_one_shot_closing_speed` and its `static_assert` beside the old `directImpactHitpoints(w, Speed)` (unchanged for now). BUILD deps `:contact`, `:shield`, `//unbound/common:suit`. No behaviour change, no hash change. Commit "direct hits: contact rule plus yield (unused)".
2. Nominal readers: `weapon_rating.hpp` (`nominalShotDamage` / `nominalShotImpulse`, BUILD dep `:direct_hit`), `weapon_ttk.cpp` / `.hpp` (`impact_hp`), `tools/info_stats/info_stats.cpp` (`"hit_impulse"`, BUILD dep). Retarget the tests these break (relations, Test contract). No sim change, no hash change. Commit "rating, TTK and info page read the nominal direct hit".
3. The simulation: `src/unbound/physics/projectile.cpp` (stopping hits, bounces, shock add), `world_step.cpp` (deployables), delete `projectileHitImpulse` / `projectileImpactDamage` from `projectile.hpp` / `.cpp`, Doxygen of `resolveProjectileCollisions` and `world_state.hpp`; delete the old `directImpactHitpoints(w, Speed)` overload and the `\todo ISSUE 26-11-03-02` line from `direct_hit.hpp`. Run `tools/run_tests.sh`; retarget every failing test as a relation and list them in the hand-off. Re-pin the hash. Commit "direct hits push and damage by the contact rule plus the row's yield".

Does not run in parallel with any plan that re-pins the kernel hash or edits `src/unbound/physics/projectile.cpp`. Shares no file with `PLAN-runway.md` or `PLAN-stress-host-profile.md` except possibly `kernel_identity_test.cc`.

## Open questions

None.

## Out of scope / follow-ups

- 3c: delete `Firing::hit_impulse` and the comments that still name it (`weapon_description.hpp`, `state/projectile.hpp:60-64`), `everyHitImpulseRowLaunchesRounds`; `onlyTheExTipCrossbowsExplodeAndHitDirectly` keys on `hit_yield`; `weapon_family_test`-style checks move to `hit_yield`.
- Part 4: crashes and landings on `contact.hpp`; the developer decides whether rounds off terrain (`resolveImpactVelocity`) move to the contact rule.
- Part 5: melee onto push + yield; `penetratingHitpoints` and `k_penetration_factor` deleted (their last reader after this plan is melee and `damage_test`).
- A per-suit TTK direct hit (`directHit(t, suit)`), if the heavy figures ever matter.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none: the normal's direction is cited from the code, line 912); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples (none); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`; the rule is a pure function; no new state).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
