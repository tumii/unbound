# PLAN-damage-model-3d-ball-nominal: the nominal contact of a row whose round always bounces

Status: ready
Pair: low (two game functions and one shared predicate; no sim behaviour, wire or threading change; every value follows from code)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the damage model series (`PLAN-damage-model-handover.md`, part 3). Raised by the reviewer of 3b: the ball launcher's nominal figures show a stopping hit, but a ball always bounces.
Concept sources: `guidance/unbound - movement.csv` row `,general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"` (the shown numbers follow the simulated rule).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Runs after `PLAN-damage-model-3c-drop-hit-impulse.md`** (the series runs one plan at a time; the two share no file).

## Goal

The loadout panel, the config page and the info page show for every row what the simulation does with its round on a target at rest. Today the ball launcher's nominal figures assume a stopping hit (e = 0) although a ball always bounces off an agent (e = 0.9): its shown push is about half the real one and its shown damage is not what a hit deals. One predicate decides "always bounces" for both the simulation and the nominal figures.

## Scope

- In:
  1. `unbound/game/direct_hit.hpp`: `alwaysBouncesOffAgents(WeaponType)` (true exactly for rows whose body is `k_ball`) and `bounceContactDemand` (the unrounded bounce demand; `bounceContactHitpoints` becomes its `llround`).
  2. `nominalDirectHitDemand` / `nominalDirectHitImpulse` and the one-shot `static_assert`: for a row that always bounces, the bounce contact (the body's restitution, no yield) on the nominal target at launch speed; every other row unchanged.
  3. `src/unbound/physics/projectile.cpp:889`: `bounces` reads `alwaysBouncesOffAgents(round_weapon) || !rule.armed` instead of `kind == weapon::ProjectileType::k_ball || !rule.armed`. No behaviour change.
  4. Doxygen that names the nominal figures as "the direct hit": `nominalShotDamage` / `nominalShotImpulse` (`unbound/game/weapon_rating.hpp`), `printWeapon` (`tools/info_stats/info_stats.cpp`).
- Out:
  - The owner-grace exemption of the `k_ball` body (`projectile.cpp`, `kind != weapon::ProjectileType::k_ball && is_owner`): a different rule; it stays as it is.
  - Nominal figures of unarmed hits of fused rows (grenades, mortar before arming): the nominal hit is the armed one, as today.
  - The TTK model: the ball launcher is not a slot damage row (`isSlotDamageRow`), so `directHit` does not model it.

## Current state

Read on main at `40e3b93` (3c landed; kernel hash `0x180f6c0f73991707`).
- Issue `low-26-11-07-00-decide-ball-launcher-nominal-hit.md` names three options. This plan takes the first, "the nominal figures take the bouncing contact for rows whose round bounces off agents" (planner decision: the shown numbers then match the simulation, and only the ball launcher's readouts change). The coder deletes the `\todo ISSUE 26-11-07-00` line in `direct_hit.hpp`; the orchestrator deletes the issue file on landing.
- `unbound/game/direct_hit.hpp`:
  - `directHitDemand(w, optional<KilogramF64>, Speed)` = `contactHitpoints(μ, 0, w_c) + hit_yield`;
  - `directImpactImpulse(w, M, w_c)` = `contactImpulse(μ, 0, w_c)`;
  - `bounceContactHitpoints(w, M, w_c)` = `llround(contactHitpoints(μ, e_body, w_c))`, not constexpr;
  - `nominalDirectHitDemand(w)` = `directHitDemand(w, light mass, launch speed)` (line 86, with `/// \todo ISSUE 26-11-07-00` at line 85) and `nominalDirectHitImpulse(w)` = `directImpactImpulse(w, light mass, launch speed)` (line 95);
  - `k_no_one_shot_closing_speed` and its `static_assert`.
- Readers of the nominal pair:
  - `weapon_rating.hpp:92,110` (`nominalShotDamage`, `nominalShotImpulse`), and through them `loadout_stats.cpp:160-161` (panel per-shot damage and "knockback") and `serve/config_server.cpp:382` (`"knockback_ns"`);
  - `weapon_ttk.cpp:81` (`impact_hp`, only for rows `directHit` models);
  - `tools/info_stats/info_stats.cpp:221` (`"hit_impulse"`, the info page's "force" column).
- `src/unbound/physics/projectile.cpp:889`: `bool const bounces = kind == weapon::ProjectileType::k_ball || !rule.armed;` (`kind = projectileBody(p) = weapon::projectile(p.spawn.weapon)`). A bouncing contact deals `bounceContactHitpoints` and adds `shockHitpoints` for a shock-payload round.
- `k_ball_launcher` (`weapons.hpp:119`): body `k_ball` (5 kg, restitution 0.9, `projectiles.hpp`), launch speed 30'000 mm/s, `hit_yield` 0, unrated (`ratingApplies` false). It is the only row whose body is `k_ball`.

## Design

Game-only rule plus a one-line physics swap to the shared predicate. No new file, target or edge (physics `:sim` already depends on `//unbound/game:direct_hit`). No state, wire or kernel-hash change.

Numbers (ball launcher, light 100 kg at rest, head on at 30 m/s; μ = 5·100/105 = 4.762 kg, e = 0.9, κ = 1/16, w_safe = 15 m/s):
- Nominal push: today `contactImpulse(μ, 0, 30)` = 142.9 N·s; new `contactImpulse(μ, 0.9, 30)` = 271.4 N·s, which is what `resolveBodyCollision` gives the light.
- Nominal damage: today `contactHitpoints(μ, 0, 30)` = 4.46 hp; new `contactHitpoints(μ, 0.9, 30)` = 8.48 hp, unrounded as the rating reads it. A hit deals `llround` = 8.

### Public API sketch

`unbound/game/direct_hit.hpp`:

```cpp
/// \brief Whether every contact of a round of `w` with an agent is a bounce, armed or not: true
///   exactly for rows whose body is `weapon::ProjectileType::k_ball`. Any other round bounces
///   only while unarmed (`contactRule(p, now).armed` false, physics/projectile.hpp).
/// \pre `w` valid. Pure, constexpr.
/// \detail The one place this rule lives: `resolveProjectileCollisions` and the nominal figures
///   below both read it.
[[nodiscard]] constexpr bool alwaysBouncesOffAgents(weapon::WeaponType w);

/// \brief Unrounded hitpoints a round of `w` that bounces off a target of `target_mass` demands:
///   `contactHitpoints(reducedMass(weapon::roundMass(w), target_mass), e, closing_speed)`,
///   e = `weapon::describe(weapon::projectile(w)).restitution`. No yield.
/// \pre `w` valid; `target_mass > 0`. Violated: undefined.
/// \detail 0 up to `k_contact_safe_speed`. Pure, constexpr.
[[nodiscard]] constexpr double bounceContactDemand(weapon::WeaponType w, KilogramF64 target_mass,
                                                   Speed closing_speed);

/// \brief `llround(bounceContactDemand(w, target_mass, closing_speed))`.   (body changes, contract same)
[[nodiscard]] inline std::int32_t bounceContactHitpoints(weapon::WeaponType w,
                                                         KilogramF64 target_mass,
                                                         Speed closing_speed);

/// \brief The nominal contact of one round of `w` with the nominal target at rest, head on, at the
///   row's launch speed: `bounceContactDemand(w, light mass, launch speed)` when
///   `alwaysBouncesOffAgents(w)`, else `directHitDemand(w, light mass, launch speed)`. 0 for a
///   row that launches nothing and has no yield.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr double nominalDirectHitDemand(weapon::WeaponType w);

/// \brief The nominal push of one round of `w` on the same contact: `contactImpulse(μ, e, launch
///   speed)` with the body's restitution e when `alwaysBouncesOffAgents(w)`, else
///   `directImpactImpulse(w, light mass, launch speed)`; μ = `reducedMass(roundMass(w), light
///   mass)`. 0 for a row that launches nothing.
/// \pre `w` valid. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 nominalDirectHitImpulse(weapon::WeaponType w);
```

`k_no_one_shot_closing_speed`: its `\detail` and `unbound::detail::noDirectHitOneShotsAFreshLightUpToTheContractSpeed` check the contact a row's round actually makes: `bounceContactDemand` for a row that `alwaysBouncesOffAgents`, `directHitDemand` for every other row. (The ball at 150 m/s: 0.0625·4.762·1.9·135 = 76 hp, far below the bound.)

`unbound/game/weapon_rating.hpp`: in `nominalShotDamage` and `nominalShotImpulse`, "the direct hit on the nominal target at launch speed" becomes "the nominal contact on the nominal target at launch speed (a bounce for a row that `alwaysBouncesOffAgents`)". Code unchanged.

`tools/info_stats/info_stats.cpp` `printWeapon`: "`hit_impulse` is the push of a direct hit on the nominal target" becomes "`hit_impulse` is the push of the nominal contact (a direct hit, or the bounce of a row that always bounces) on the nominal target". Code unchanged.

`src/unbound/physics/projectile.cpp:889`: `bool const bounces = alwaysBouncesOffAgents((*projectiles)[i].spawn.weapon) || !rule.armed;`. The `resolveProjectileCollisions` Doxygen ("A bouncing contact (a `k_ball` body, or an unarmed round ...)") gains "(`alwaysBouncesOffAgents`)" after "a `k_ball` body".

### Blast radius

| Header / file | Target | Dependents (of 1212) |
|---|---|---|
| `unbound/game/direct_hit.hpp` | `//unbound/game:direct_hit` | 343 |
| `unbound/game/weapon_rating.hpp` (Doxygen) | `//unbound/game:weapon_rating` | 131 |
| `src/unbound/physics/projectile.cpp` | `//src/unbound/physics:sim` | 225 |
| `tools/info_stats/info_stats.cpp` (Doxygen) | `//tools/info_stats:info_stats` | leaf |

Expected size: 4 production files, 3 modules (`game`, `physics` one line, `tools` a comment), about 20 coder turns.

### Derived data

- Kernel hash: unchanged (the predicate is the same set of rounds). `kernel_identity_test` passes without a re-pin.
- Info page "force" for the ball launcher 143 -> 271 N·s; loadout panel and config page "knockback" likewise. Per-shot damage 4.5 -> 8.5. Nothing else changes (no other row's body is `k_ball`).
- Rating: the ball launcher is unrated.

## Acceptance criteria

1. `direct_hit.hpp` declares `alwaysBouncesOffAgents` and `bounceContactDemand` with the sketched Doxygen; no `ISSUE 26-11-07-00` link remains in the tree; `bounceContactHitpoints` is `llround(bounceContactDemand(...))`; the nominal pair branches on `alwaysBouncesOffAgents`.
2. `grep -n "ProjectileType::k_ball || !rule.armed" src/unbound/physics/projectile.cpp` finds nothing; the line reads `alwaysBouncesOffAgents(...) || !rule.armed`.
3. `weapon_rating.hpp` and `info_stats.cpp` Doxygen as sketched.
4. `kernel_identity_test` passes unchanged.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` green.

## Test contract

- `alwaysBouncesOffAgents(w)`: over every `WeaponType`, true exactly when `weapon::projectile(w) == ProjectileType::k_ball` (`k_ball_launcher` today); false for `k_none`, melee, a grenade and a disc row. Usable in a constant expression.
- `bounceContactDemand(w, M, w_c)`: 0 at `k_contact_safe_speed` and at `k_contact_safe_speed − 1 mm/s`; positive at `k_contact_safe_speed + 1 mm/s`. Equals `contactHitpoints(reducedMass(roundMass(w), M), describe(projectile(w)).restitution, w_c)`. `bounceContactHitpoints == llround(bounceContactDemand)` for a sweep of `w_c`.
- `nominalDirectHitDemand` / `nominalDirectHitImpulse`:
  - for `k_ball_launcher`: equal `bounceContactDemand` / `contactImpulse(μ, e, v)` with the light's mass and the row's launch speed; the impulse is `(1 + e)` times `directImpactImpulse(k_ball_launcher, light mass, v)` within 1e-9 relative;
  - for every row with `!alwaysBouncesOffAgents`: unchanged (`directHitDemand` / `directImpactImpulse`).
- Consistency with the simulation (through `resolveProjectileCollisions`): a ball (`k_ball_launcher` round) hitting a light at rest head on at the launch speed removes `bounceContactHitpoints(k_ball_launcher, light mass, v)`. The light's velocity changes by `nominalDirectHitImpulse(k_ball_launcher) / light mass`, within 2 mm/s (velocities are stored rounded to whole mm/s per component, at most √3/2 mm/s off each).
- Shock throwable bounce (listed as untested after 3b): not reachable with today's rows. No shock-payload row has a `Fuse::arm_delay` (`k_grenade_bouncy_shock` has none, `fuse.hpp`), so a shock round is never unarmed and never takes the bounce branch on an agent. Not tested. If a shock row ever gets an arm delay, its plan adds the case.
- Must not be tested: the ball's 5 kg, 0.9, 30 m/s, or the derived 271 N·s / 8.48 hp.

## Playtest steps

None: the change is in shown numbers only (the info page's ball launcher row and the loadout panel's ball launcher knockback), and the simulation is unchanged.

## Sequencing

1. One commit: `direct_hit.hpp` (two new functions, the nominal branch, `bounceContactHitpoints` through `bounceContactDemand`), `projectile.cpp:889` and its Doxygen line, `weapon_rating.hpp` and `info_stats.cpp` Doxygen; delete the `\todo ISSUE 26-11-07-00` line. Retarget the tests that pinned the ball launcher's nominal figures (`weapon_rating_test`, `loadout_stats_test`, `config_server_test`, `info_stats` tests if any) as relations. Commit "nominal contact of an always-bouncing row is its bounce".

Touches no hash. Shares no file with 3c.

## Open questions

None.

## Out of scope / follow-ups

- Part 4 (crashes, landings, ski turn) and part 5 (melee): blocked on developer decisions, see `PLAN-damage-model-handover.md`.
- `tools/info_stats`'s JSON key `"hit_impulse"` now carries the nominal contact push (`nominalDirectHitImpulse`). Renaming it (for example to `"hit_push"`, with `make_info_page.py:778` and its test) is a small follow-up; it is not done here.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (main `196ac50`).
- [x] Geometric, manoeuvre or search premises carry a probe result (none); derived data is listed.
- [x] Playtest and issue IDs are free or exist (none); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no behaviour change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
