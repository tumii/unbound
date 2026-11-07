# PLAN-buckler-4-block: the buckler takes frontal hits out of its wielder's energy

Status: ready
Pair: normal (one new damage function and three call sites in the sim; fully specified)
Backlog source: none. The developer asked for it in the planning session; the draft and the planning decisions are quoted in `PLAN-buckler-3-deploy.md`. The bullet this plan delivers: "it acts like the normal body shield (taking damage), but drains the energy bar of the wielder instead of their health. The factor is 2 energy for blocking 1 damage (tuning factor, may be too strong)". The decision it applies: a hit the buckler absorbs completely is not body damage (no `last_damage` reset, no `DamageEvent`); at 0 energy the buckler collapses.
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler,"no dmg, but absorbs frontal dmg at cost of energy"" and the melee note "Melee ignores shield"; guidance/unbound - weapons - public summary.csv row "buckler,energy-based shield that can absorb some frontal damage at the cost of energy". No deviation or under-playtest file touches these rows. (The pack row "shield,[active] adds energy as additional armor (4:1)" is a different, unbuilt item.)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 4 of 5. Series: 1 wire -> 2 row -> 3 deploy (`PLAN-buckler-3-deploy.md`) -> **4 block** (this) -> 5 visuals (`PLAN-buckler-5-visuals.md`, draft).

## Goal

Once raised for 200 ms, the buckler stands as a half orb in front of its wielder's view. Every damage instance the body shield would take from that half takes the buckler first, at 2 energy per hitpoint, unreduced as the shield takes it. What the energy cannot pay goes on to the body shield and armour, and the buckler falls. This is the trade the concept row describes: frontal damage paid in energy.

## Scope

- In: `bucklerBlocking`, `bucklerCentreMm`, `bucklerCovers` in `kinematics/buckler.hpp`; `applyFrontalDamage` in a new physics file; the three `applyDamage` call sites (projectile direct hit, explosion splash, shockwave part) use it with their incoming direction; the doc of each.
- Out: melee, crash, landing and surface damage (they go through `applyArmorDamage`, which ignores every shield: unchanged); block feedback (a dome flash, a sound, the shooter's hit marker, damage stats for blocked hitpoints: a follow-up plan); any drawing (plan 5); the push, the shock overcharge and a forced flag drop (still applied as today: the buckler stops hitpoints only).

## Current state

- After plans 1 to 3: `AgentMelee::deployed_at`; `k_buckler`; `game/buckler.hpp` (`k_buckler_setup` 200 ms, `k_buckler_energy_per_hitpoint` 2, `bucklerBlock(damage, energy)`); `kinematics/buckler.hpp` `bucklerUp`; the buckler drains, blocks regen and retracts at 0 energy.
- `src/unbound/physics/physics_world.hpp:330` `applyDamage(state, damage, now)`: no-op for `damage <= 0` or a spawn-held body; the shield absorbs first and unreduced, the overflow loses `armor_damage_reduction` (`splitArmorHit`) and comes off armour; `last_damage = now` whenever `damage > 0`; returns shield absorbed plus armour lost. Its only callers (`grep -rn 'applyDamage(' --include=*.cpp src`, tests aside):
  - `projectile.cpp:912` (`resolveProjectileCollisions`, direct hit): `impact_velocity = flight_velocity - agent_velocities[best_agent]` is in scope (line ~882); the event's `source_yaw` is taken from `-flight_velocity`.
  - `explosion.cpp:95` (`applyExplosionForce`, splash): with `now = explosion.spawn_timestamp`; `toward_blast` is computed from the feet (`agent.live.body.position`) after the call.
  - `shockwave.cpp:151` (shockwave part sweep): `capsule_centre` (the swept capsule centre) and `centre` (the part's) are in scope; `toward_part = centre - capsule_centre` is computed after the call.
  Each caller reads `shield_before`/after for `DamageEvent::shield_blocked` and raises an event only when `removed > 0` (the direct hit also on a forced flag drop).
- `unbound/kinematics/weapon_pose.hpp:165` `aimDirFromViewAngles(state)`: `(cos p cos y, cos p sin y, sin p)` from `look.view_yaw`/`view_pitch`, yaw 0 = +x, pitch up positive. `unbound/kinematics/suit.hpp:54` `suitCapsule(suit)`, `Capsule::heightMm()` (`volume.hpp:20`); `resolveMeleeHits` documents a capsule's centre as feet plus half its height. `weapon_pose` and `suit` reach no `left_hand` (`bazel query somepath` empty), so `kinematics:buckler` may depend on them.
- Docs to update: `physics/projectile.hpp` (lines ~525, ~567), `physics/explosion.hpp` (lines 33-41), `physics/shockwave.hpp` (line ~89).

## Design

- `kinematics/buckler.hpp` gains three functions (API below); `//unbound/kinematics:buckler` gains deps `//unbound/game:buckler`, `//unbound/common:units`, `:suit`, `:volume`, `:weapon_pose`.
- The covered half: the half space in front of the dome centre along the view direction, `dot(aimDirFromViewAngles(state), toward_source) > 0` with `toward_source` measured from `bucklerCentreMm(state)`. This is exactly the drawn half orb's open side (plan 5 draws the dome centred there, its pole on the view direction). It has no radius: whatever reaches the body from that side meets the dome first. Sign check from the cited formula: at yaw 0, pitch 0 the view is +x; a source at +x gives a positive dot (covered); a round flying toward the wielder from +x has velocity along -x, so `-impact_velocity` points to +x (covered).
- New `src/unbound/physics/buckler_block.hpp`/`.cpp` in `//src/unbound/physics:sim`: `applyFrontalDamage` (API below), which calls `applyDamage` for whatever reaches the body.
- Call sites, each passing the direction from the dome centre toward where the hit comes from:
  - direct hit: `-impact_velocity`, the round's velocity relative to the target, reversed, as mm/s numbers. Direction only: a round at relative rest (below 1 mm/s) is uncovered.
  - splash: `explosion.position - bucklerCentreMm(agent)`.
  - shockwave part: `centre - capsule_centre` (the part's centre minus the swept capsule centre), computed before the damage call.
  Event code is unchanged: `removed` is what reached the body, `shield_blocked` is still "the body shield dropped".
- Consequences to state in the docs: own splash counts like anyone's (a disc jump fired at the feet while looking down is taken by the buckler, the push is unchanged); friendly fire is decided before (`damageLands`), so the buckler never pays for a hit that would not land; a spawn-held body takes nothing (applyDamage's rule, checked first).
- No new package edge, no wire change, no config key.

Numbers (from `game/buckler.hpp`): a full pool absorbs `energy / 2` hitpoints before the first overflow: light 500, medium 1000, heavy 2000, which is one, two and four body shields. A hit of `D` on a pool `E >= 2D` costs exactly `2D` energy; on `E < 2D` it costs `2 * floor(E / 2)`, leaves 0 or 1 energy and sends `D - floor(E / 2)` on to the body.

### Public API sketch

```cpp
// unbound/kinematics/buckler.hpp (added to bucklerUp)

/// \brief Whether `state`'s buckler blocks at `now`: `bucklerUp(state)`,
///   `state.live.melee.deployed_at` set and `now - *deployed_at >= k_buckler_setup`
///   (game/buckler.hpp).
/// \detail False through the setup, true from the tick `deployed_at + k_buckler_setup` on (20
///   ticks after the commit). A `now` before `deployed_at` is false. Pure.
[[nodiscard]] bool bucklerBlocking(PlayerState const& state, TickPoint now);

/// \brief The buckler dome's centre in world mm: the feet `state.live.body.position` raised by
///   half the suit capsule's height (`suitCapsule(suit).heightMm() / 2`), the capsule centre.
///   Pure.
[[nodiscard]] Vec3<double> bucklerCentreMm(PlayerState const& state);

/// \brief Whether a hit arriving from `toward_source_mm` lies in `state`'s buckler half:
///   `|toward_source_mm| >= 1` and `dot(aimDirFromViewAngles(state), toward_source_mm) > 0`.
/// \detail `toward_source_mm` points from `bucklerCentreMm(state)` toward where the hit comes
///   from; its length does not matter beyond the 1 mm floor. The boundary plane
///   (`dot == 0`) is uncovered. Reads only the view angles (pitch included: looking up covers
///   from above). Does not read `deployed`: callers combine it with `bucklerBlocking`. Pure.
[[nodiscard]] bool bucklerCovers(PlayerState const& state, Vec3<double> const& toward_source_mm);

// src/unbound/physics/buckler_block.hpp

/// \brief Applies one damage instance of `damage` hitpoints arriving from `toward_source_mm`
///   (from `bucklerCentreMm(state)` toward the hit's origin), with the raised buckler in front of
///   the body shield. Returns the hitpoints removed from the body (shield plus armour), as
///   `applyDamage` does.
/// \detail In order:
///   1. `damage <= 0` or `state.live.vitals.spawn_hold_remaining_ns > 0`: returns 0, `state`
///      untouched (energy, `deployed`, shield, armour, `last_damage`).
///   2. Not (`bucklerBlocking(state, now)` and `bucklerCovers(state, toward_source_mm)`):
///      returns `applyDamage(state, damage, now)`; energy and `deployed` untouched.
///   3. Otherwise, with `b = bucklerBlock(damage, state.live.vitals.energy)`: the energy loses
///      `b.energy_spent`; `rest = damage - b.absorbed`; when `rest > 0` or the energy is now 0,
///      `state.live.melee.deployed` becomes false (the buckler falls); returns
///      `applyDamage(state, rest, now)`, which is 0 with shield, armour and `last_damage`
///      untouched when `rest == 0`.
///   The buckler takes its share unreduced, as the shield does; the suit's armour reduction
///   applies only to what overflows the shield. Absorbed hitpoints are not in the result, so a
///   fully absorbed hit raises no `DamageEvent` at the callers. Deterministic.
/// \pre `state.live.vitals.energy >= 0`.
std::int32_t applyFrontalDamage(PlayerState& state, std::int32_t damage,
                                Vec3<double> const& toward_source_mm, TickPoint now);
```

The three caller docs (`resolveProjectileCollisions` in `projectile.hpp`, `applyExplosionForce` in `explosion.hpp`, the shockwave pass in `shockwave.hpp`) say "through `applyFrontalDamage` (physics/buckler_block.hpp) with `toward_source` = <their vector as in Design>" where they now say `applyDamage`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/kinematics/buckler.hpp` | `//unbound/kinematics:buckler` | `left_hand` and its dependents (about 330) |
| `src/unbound/physics/buckler_block.hpp` (new), `shockwave.hpp` | `//src/unbound/physics:sim` | 232 |
| `projectile.hpp`, `explosion.hpp` (doc only) | `//src/unbound/physics:types` | 240 |

`kinematics/buckler.hpp` gains three declarations and no change to `bucklerUp`. Size: 10 files (`kinematics/buckler.hpp`, `kinematics/BUILD.bazel`, `buckler_block.hpp/.cpp`, `physics/BUILD.bazel`, `projectile.cpp`, `explosion.cpp`, `shockwave.cpp`, `projectile.hpp`, `explosion.hpp`, `shockwave.hpp`), 2 modules, about 60 coder turns.

### Derived data

- Kernel identity hash: unchanged expected (no buckler in the scenario); re-pin with the reason only if it moves.
- Snapshot version: unchanged.
- Info stats, TTK and rating: unchanged (they model an unbuckled target).
- STATUS damage line ("shield first for weapons", orchestrator): "a raised buckler first for frontal weapon damage, then shield".

## Acceptance criteria

Each holds for light, medium and heavy alike.

- With the buckler blocking and the source in front, a hit of `D` on a pool of at least `2D` leaves shield, armour and `last_damage` unchanged and lowers the pool by exactly `2D` against the same tick without the hit.
- With a pool below `2D`, the pool ends below 2, the body takes `D - floor(E/2)` through `applyDamage`, and the buckler is down.
- From behind (`dot < 0`), on the boundary plane, during the 200 ms setup, or with the buckler down, the hit lands exactly as `applyDamage` lands it, and energy and `deployed` are unchanged.
- Melee, crash and landing damage are unchanged by a raised buckler (no change to `applyArmorDamage` or its callers).
- A fully absorbed direct hit, splash or shockwave part raises no `DamageEvent`; the push (velocity change), a shock hit's overcharge and a thrown grenade's forced flag drop still apply.
- `applyDamage` has no caller left outside `buckler_block.cpp` and tests (`grep -rn 'applyDamage(' --include=*.cpp src`).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `bucklerBlocking`: buckler down false; up with `now - deployed_at` one tick below `k_buckler_setup` false, at it true, far above true; `deployed_at` nullopt false; a lance with `deployed` true false.
- `bucklerCentreMm`: equals feet plus half `suitCapsule(suit).heightMm()` on z for each suit; x and y are the feet's.
- `bucklerCovers` (yaw 0, pitch 0 unless stated): `(1000, 0, 0)` true; `(-1000, 0, 0)` false; `(0, 1000, 0)` false (boundary); `(1, 1000, 0)` true and `(-1, 1000, 0)` false (one mm either side of the boundary); `(0.5, 0, 0)` false (below 1 mm); a source straight above `(0, 0, 1000)`: false at pitch 0, true at a pitch above 0; at yaw a quarter turn, `(0, 1000, 0)` true.
- `applyFrontalDamage`: each branch of `\detail` with the observable fields (return, energy, `deployed`, shield, armour, `last_damage`): `damage` 0 and negative; spawn-held; buckler down (equal to `applyDamage` on a copy); setup not done; behind; covered with `E >= 2D`; covered with `E == 2D` (energy 0, buckler down, return 0, `last_damage` untouched); covered with `E == 2D - 1`; covered with `E` 0 or 1 (absorbs nothing, buckler down, whole hit to `applyDamage`). Write the factor as `k_buckler_energy_per_hitpoint`.
- Call sites, through `resolveProjectileCollisions`, `applyExplosionForce` and the shockwave pass (or `stepWorld`): a blocking buckler facing the source keeps shield and armour and loses energy; turned away (yaw plus half a turn), the same hit takes the shield as without a buckler. The velocity change is equal in both.
- Smoke: `stepWorld` on `testing::flatFloor`, agents A and B 10 m apart facing each other on one line. A holds `k_buckler`, raises it at T and holds it; B fires a disc launcher at A after T plus 300 ms. Run 1: A's shield and armour are unchanged by the hit. From the impact tick on, A's energy is lower than in run 0 (run 1 without B's shot) by twice the hitpoints the same shot removes in run 2. Run 2: A holds `k_sword`, same inputs; the hitpoints removed are A's shield loss (direct hit and splash together). Choose the disc size and A's suit so that run 2 leaves A's shield above 0; then no armour reduction applies and the removed hitpoints equal the demand the buckler takes in run 1. Run 3: as run 1 with A facing away; A's shield loss equals run 2's.
- Do not test: the factor's or the setup's literal, a specific weapon's damage number (compare runs), internals of the call sites.

## Playtest steps

- `P-WPN-69` Buckler block (`testbed`, tdm, 3D; `./play --host` for the buckler player, a second `./play --connect 127.0.0.1` on the other team as the shooter with a disc launcher; buckler player light, then heavy; melee Buckler, weapon 1 disc):
  - Raise the buckler and face the shooter: discs hit you but your shield and armour bars do not move, and the energy bar drops instead. On the light it loses the same share of its length as the shield bar loses to the same disc with the buckler down (energy 1000 at 2 per hitpoint, shield 500); on the heavy a quarter of that share. Turn your back: the shield takes the hit as usual.
  - Stay raised under fire until the energy is gone: the buckler falls, and the hit that broke it reaches the shield.
  - Raise it and take a hit at once (within a fifth of a second): the shield takes that one. Wrong: blocked from the first instant.
  - Disc-jump with the buckler raised, looking down: energy pays instead of the shield, and the jump is as high as without it.
  - Judge for the developer: is 2 energy per hitpoint too strong on the heavy (four body shields of blocking)?

## Sequencing

1. `kinematics/buckler.hpp`: `bucklerBlocking`, `bucklerCentreMm`, `bucklerCovers` and the BUILD deps (own commit). `bazel build --config=quiet //...`.
2. `buckler_block.hpp`/`.cpp` in `:sim` (BUILD). Build.
3. The three call sites and their header docs. `tools/run_tests.sh`.

Needs plan 3 landed (`kinematics:buckler`, the retract rules). Disjoint from plans outside `physics:sim`/`:types` and `kinematics:buckler`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (The covered-half sign is derived from `aimDirFromYawPitch` and checked on the yaw 0 example; the smoke's run 3 pins it end to end. No probe run was made.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`weapon_pose`, `suit`, `volume` reach no `left_hand`).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
