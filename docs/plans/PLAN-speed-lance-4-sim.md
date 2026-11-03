# PLAN-speed-lance-4-sim: hold to deploy, and the speed lance's hit pass

Status: ready
Pair: normal (a sim rule inside `step()`'s authored-action path and a new `stepWorld` pass; every decision is written down)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance", refined with the developer in planning. The developer's draft, verbatim:

> Generate a plan to add the "speed lance" weapon.
> Melee, 100 damage per hit + a vale dependent on the impact speed.
> The lance is 3m long, held by left, supported by right hand. I.e. it hits before a collision between players happens (if the yielder is facing into the collision)
> The damage shall be scaled quadratically thus that with 300kph delta v you can one-shot a full-health heavy.
> Visually, it is just a long thin white cylinder with a sharp  point (last meter grows every thinner). But it has three rings below the point that start glowing when enough speed is reached to one-shot a standing light/medium/heavy (in player color).
> It is held under the left arm, held by the left hand and supported by the right hand, facing directly at the view direction but so that the tip is actually in the center in 3m distance (so that visuals are identical to physical hit zone).
> This weapon needs a hold-melee mechanic: you hold the melee key, while you hold it, the lance is deployed. If you let go, it is retracted, time between re deploys as normal melees

Decisions taken with the developer in planning: the first landing hit retracts the lance (one hit per deploy); the speed is the closing speed along the lance, `max(0, (v_wielder - v_target) . lance direction)`; a hit pushes the target with the blade's impulse along the lance, and the push deals no damage of its own; no deviation file is needed.

Concept sources: guidance/unbound - numbers - weapons.csv rows "speedlance,damage dependent on current velocity" and the melee note "melee has its own slot and key ... Melee ignores shield"; guidance/unbound - weapons - public summary.csv rows "(speed) lance,weapon with a bit of range, damage proportional to relative speed" and "melee weapons are mounted to left arm, always ready"; guidance/deviation-armor-damage-reduction.md ("each ... melee swing pays it once").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 4 of 5. Series: 1 wire (`PLAN-speed-lance-1-wire.md`) -> 2 row (`PLAN-speed-lance-2-row.md`) -> 3 rules (`PLAN-speed-lance-3-rules.md`) -> **4 sim** (this) -> 5 visuals (`PLAN-speed-lance-5-visuals.md`, draft).

## Goal

With the speed lance in the melee slot, holding the melee key holds the lance out. It hits the first enemy its 3 m axis reaches for 100 + c·s² armour damage, where s is the closing speed. Its 3 m reach means it lands before the two bodies collide. Releasing the key retracts it. This is the gameplay of the draft. A dedicated rider at 300 km/h one-shots a full heavy, which rewards the movement skill the game is built on (CSV: "melee will be seldom and should be rewarding").

## Scope

- In: the hold-to-deploy rule in `step()` (deploy on the melee commit, held by the key level, the fire/arm lock while deployed, spawn-held bodies never deployed); `resolveMeleeHits` skipping hold-to-deploy weapons; the new pass `resolveSpeedLanceHits` in `stepWorld` right after `resolveMeleeHits`; `meleeHitArmorDamage` reporting the lance's base; `meleeStatLines` giving the lance's lines.
- Out: drawing the lance, rings, poses (plan 5; until then a deploy plays the blade's grip animation on the forearm, see Playtest); lance hits on deployables, flags or structures; flag drops (no melee drops a flag); an energy cost (the lance is free, like the blade); the info page's one-shot speeds (follow-up below); bots using the lance.

## Current state

- `src/unbound/physics/physics_world.cpp` `step()`, melee block (search `melee_wants_to_swing`): commit from `input.intents.melee_pressed || (input.intents.fire_pressed && new_current_slot == k_melee)` through `meleeGate`, or from authored `k_melee_swing` actions in apply mode (late ones with `!held` and energy, the in-time one with `!held && meleeGate`). It sets `new_melee_swing = melee_spec.swing`, `new_melee_cooldown = meleeCooldown(...)` and latches `swing_yaw/pitch`. `melee_locks_other_weapons = new_melee_swing > 0` feeds `fire_gate.melee_locks_weapons` and `stepArm`'s `release_locked`. `out.live.melee.*` is written near `out.live.melee.swing_remaining_ns = new_melee_swing`. A spawn-held body is stepped with `heldInput(input)`, which drops every intent and `fire_held`/`melee_held`.
- `physics_world.hpp`: `step()`'s Doxygen has the melee paragraph (search "Melee commits on"). `resolveMeleeHits`' Doxygen and the `AgentStepOutput::melee_committed` doc are there too. `applyArmorDamage`, `damageYawToward` and `damageLands` are declared there.
- `src/unbound/physics/world_step.cpp`: `resolveMeleeHits(&next.agents, outputs, next.tick, damage_out, next.rules.friendly_fire);`, then `resolveProjectileCollisions`, `applyShockwavePushes`, `resolveAgentCollisions`. So a hit resolved right after the melee pass lands before agent collisions on the same tick. The `MeleeSwingEvent` is emitted per `melee_committed`.
- `src/unbound/physics/world_state.hpp`: `stepWorld`'s Doxygen lists which passes report `DamageEvent::source_yaw` origins.
- After plans 1-3: `PlayerControls::melee_held`, `AgentMelee::deployed` (on the wire, unread); `k_speed_lance` with `meleeOf(k_speed_lance) == k_blade_melee`; `//unbound/game:speed_lance` (`speedLanceHitpoints`, `speedLanceOneShotSpeed`, `holdsToDeploy`, `k_speed_lance_base_hitpoints`); `//unbound/kinematics:speed_lance` (`speedLanceAxis`, `speedLanceTouches`, `speedLanceClosingSpeed`).
- `unbound/game/damage.hpp` `meleeHitArmorDamage(t)` (read by `resolveMeleeHits`, `loadout_stats`, `config_server`'s `/loadout_tables`, `tools/info_stats`); `unbound/game/loadout_stats.cpp` `meleeStatLines`.
- STATUS "Melee (`resolveMeleeHits`) ...". ISSUE 26-09-20-10 (a downward melee hit pushes a grounded target into the floor) applies to the lance's push as well; this plan does not fix it.

## Design

Modules: `physics` (rule + new pass, `:sim` and `:types`), `game` (two display functions). New edges: `//src/unbound/physics:sim` -> `//unbound/game:speed_lance` and `//unbound/kinematics:speed_lance`; `//unbound/game:damage` and `:loadout_stats` -> `//unbound/game:speed_lance`. All are allowed package edges (physics -> game, kinematics; game -> game).

**Rule in `step()`.** Let `hold = holdsToDeploy(melee_weapon)`.
1. The commit (gate, press rules, authored paths, cooldown reset, latched angles, energy payment, `melee_committed`, the `k_melee_swing` action, and so the `MeleeSwingEvent` as the deploy cue) is unchanged. Exception: for `hold` it starts no swing, so `new_melee_swing` keeps its decayed value. A lance never has a swing out, so it is 0.
2. `deploy_level = input.controls.melee_held || (input.controls.fire_held && new_current_slot == k_melee)`. This mirrors the existing "fire with the melee slot equipped is a melee request".
3. `new_deployed = hold && (melee_commits || (prev.live.melee.deployed && deploy_level))`. A tap shorter than a tick is out for its commit tick only. A spawn-held body has no intents and no levels (`heldInput`), so it never commits and is never held out. A dead body is pruned.
4. `melee_locks_other_weapons = new_melee_swing > 0 * ns || new_deployed`. While held out, the right hand supports the lance, so neither the hand weapon fires nor the arm launches (draft: "supported by right hand").
5. `out.live.melee.deployed = new_deployed`.
Consequences that need no extra code: after a release, a re-deploy needs a fresh press once the cooldown (counted from the deploy) has run out. Holding the key through the cooldown does not re-deploy (no edge). Overcharge does not block it, as it does not block the blade.

**`resolveMeleeHits`.** Skip every attacker with `holdsToDeploy` of its melee-slot weapon (the lance's hits are the next pass). Nothing else changes.

**`resolveSpeedLanceHits`**, new files `src/unbound/physics/speed_lance.hpp` / `speed_lance.cpp` in `:sim`. Two phases, so that two lances meeting head-on both land whatever the vector order:
- Phase 1 (read only, on the agents as this pass receives them): for every agent `a` with `live.melee.deployed`, compute `axis = speedLanceAxis(a)`. Its candidates are every other agent `t` with `speedLanceTouches(axis, t)`, `damageLands(a.agent_id, a.team_id, t, friendly_fire)` and `t.live.vitals.armor > 0`. The struck target is the candidate with the smallest `dot(t's capsule centre - axis.butt, axis.direction)` (nearest along the lance; ties go to the lower vector index). Record `(a, t, s = speedLanceClosingSpeed(a.velocity, t.velocity, axis.direction), axis.direction)`. A teammate without friendly fire is no candidate; the lance passes through them.
- Phase 2 (in attacker vector order): set `a.live.melee.deployed = false` (the hit retracts it). If `t` already has `armor <= 0` (an earlier hit of this pass killed it), do nothing more. Otherwise `damage = speedLanceHitpoints(s)`, `removed = applyArmorDamage(t, reducedArmorDamage(damage, t's armor_damage_reduction), now)` (the shield is ignored, like every melee hit), and `t`'s velocity gains `dv = direction * (meleeOf(k_speed_lance).hit_impulse / t's suit mass)` (the blade's push). If `removed > 0` and `damage_out` is not null, append `DamageEvent{a.agent_id, t.agent_id, removed, t.position, dv, DamageSource::k_melee, k_speed_lance}` with `source_yaw = damageYawToward(` the horizontal vector from `t` toward `a``)`. This mirrors `resolveMeleeHits`' event rules.
- Call site `world_step.cpp`: directly after `resolveMeleeHits`, with the same arguments minus `outputs`.

**Display.** `meleeHitArmorDamage(t)` returns `k_speed_lance_base_hitpoints` for `holdsToDeploy(t)` and is unchanged otherwise, so `/loadout_tables`, the info page and the panel show the lance's minimum per hit. `meleeStatLines(t)` for `holdsToDeploy(t)` gives four lines: the display name; `"per hit <base> + speed\xC2\xB2 (armor)"`; the existing knockback line; `"one-shot <l> / <m> / <h> km/h"` with each value `llround(speedLanceOneShotSpeed(suit) in m/s * 3.6)` for light, medium, heavy.

**Docs (orchestrator, on landing):** KEYS.md `bind_melee` row: "Melee attack (locks fire and throw for the swing; holds the speed lance out while held)". STATUS "Melee": the speed lance sentence.

### Public API sketch

```cpp
// src/unbound/physics/speed_lance.hpp  (target //src/unbound/physics:sim)
/// \brief Resolves this tick's held-out speed lances against every other agent.
/// \pre `agents` non-null; every agent's `live.melee.deployed` was set by this tick's step().
/// \detail For each agent `a` (vector order) with `live.melee.deployed`, with `axis =
///   speedLanceAxis(a)` (kinematics/speed_lance.hpp): its candidates are every other agent `t`
///   with `speedLanceTouches(axis, t)`, `damageLands(a.spawn.agent_id, a.spawn.team_id, t,
///   friendly_fire)` and `t.live.vitals.armor > 0`. All candidates, closing speeds and directions
///   are taken from the agents as passed in, before any hit of this call is applied. So two
///   lances that reach each other's wielder on the same tick both land, whatever their order.
///   The struck target is the candidate whose capsule centre (feet + half the capsule height) is
///   nearest along the lance, i.e. the smallest `dot(centre - axis.butt, axis.direction)`; on a tie,
///   the lower vector index. An agent with no candidate keeps its lance out. Then, in attacker
///   vector order, each struck pair `(a, t)` with `s = speedLanceClosingSpeed(a's velocity, t's
///   velocity, axis.direction)`:
///   - `a.live.melee.deployed` becomes false (one hit per deploy), whether or not damage lands.
///   - if `t.live.vitals.armor <= 0` by now (an earlier hit of this call killed it): nothing else
///     (no push, no `last_damage` touch, no event).
///   - else `t` takes `applyArmorDamage(t, reducedArmorDamage(speedLanceHitpoints(s), r), now)`,
///     `r` its suit's `armor_damage_reduction`. The shield is never touched, and a spawn-held `t`
///     takes nothing (`applyArmorDamage`'s rule). Its velocity gains `axis.direction *
///     (meleeOf(k_speed_lance).hit_impulse / suit::describe(t's suit).mass)`. When the removal is
///     positive and `damage_out` is not null, a `DamageEvent{a's id, t's id, removed, t's position,
///     that velocity change, DamageSource::k_melee, k_speed_lance}` with `source_yaw =
///     damageYawToward(` the horizontal vector from `t` toward `a``)` is appended.
///   No line-of-sight test (as the blade); deployables, flags and rounds are never hit; no flag is
///   ever forced out. An agent never strikes itself. Pure over its arguments; deterministic.
void resolveSpeedLanceHits(std::vector<PlayerState>* agents, TickPoint now,
                           std::vector<DamageEvent>* damage_out, bool friendly_fire);

// src/unbound/physics/physics_world.hpp, step()'s Doxygen: add after the melee paragraph
///   A melee weapon with `holdsToDeploy` (game/speed_lance.hpp: the speed lance) is held out
///   instead of swung. Its commit follows every rule above (gate, presses, authored actions,
///   cooldown reset, latched angles, energy, `melee_committed`, the `k_melee_swing` action) but
///   starts no swing: `melee.swing_remaining_ns` stays 0. `melee.deployed` is true on a commit
///   tick, and on every later tick on which `prev.live.melee.deployed` holds and so does the
///   deploy level `input.controls.melee_held || (input.controls.fire_held &&` this tick's resolved
///   `current_slot == InventorySlot::k_melee)`; it is false otherwise and always false for a
///   swung melee weapon. A spawn-held body (stepped with `heldInput`) never commits and is never
///   deployed. While `melee.deployed` is true, including the commit tick, the hand weapon's fire
///   rule and the arm's launch are locked exactly as during a swing. A landing hit retracts it
///   (`resolveSpeedLanceHits`). A held key never re-deploys by itself: the next deploy needs a new
///   press after the cooldown.

// src/unbound/physics/physics_world.hpp, resolveMeleeHits' \detail: add
///   An attacker whose melee-slot weapon `holdsToDeploy` is skipped (its hits are
///   `resolveSpeedLanceHits`').

// unbound/game/damage.hpp
/// \brief Armor hitpoints one landing hit of melee weapon `t` demands, shock and speed terms
///   excluded: `k_speed_lance_base_hitpoints` when `holdsToDeploy(t)` (its speed term,
///   `speedLanceHitpoints`, comes on top at hit time), else
///   `llround(penetratingHitpoints(meleeOf(t).hit_impulse))`.
/// \detail A `t` without a `weapon::Melee` extension reads the blade, as `meleeOf` does.
///   `resolveMeleeHits` and the loadout panels both read this; a shock weapon adds
///   `shockHitpoints(target energy, 1.0)` at hit time on top. Pure.
[[nodiscard]] inline std::int32_t meleeHitArmorDamage(weapon::WeaponType t);

// unbound/game/loadout_stats.hpp, meleeStatLines' \brief: add
///   A hold-to-deploy weapon (`holdsToDeploy(t)`) gives instead: the display name, "per hit <b> +
///   speed² (armor)" with `<b>` = `k_speed_lance_base_hitpoints` ("²" spelled U+00B2), the
///   knockback line as above, and "one-shot <l> / <m> / <h> km/h" with each value
///   `speedLanceOneShotSpeed(suit)` in km/h rounded to an integer for light, medium, heavy, so
///   four lines.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/physics/physics_world.hpp`, `world_state.hpp` | `//src/unbound/physics:types` | 184 |
| `src/unbound/physics/speed_lance.hpp` (new) | `//src/unbound/physics:sim` | 177 |
| `unbound/game/damage.hpp` | `//unbound/game:damage` | 317 |
| `unbound/game/loadout_stats.hpp` | `//unbound/game:loadout_stats` | (fewer than `:damage`) |

No header that most of the tree includes changes: plans 1 and 2 took those edits. The `physics:types` edit is Doxygen only, and the `game:damage` edit is a one-line body plus Doxygen. Size: `physics_world.hpp`, `physics_world.cpp`, `world_state.hpp`, `speed_lance.hpp`, `speed_lance.cpp`, `world_step.cpp`, `src/unbound/physics/BUILD.bazel`, `damage.hpp`, `loadout_stats.hpp`, `loadout_stats.cpp`, `unbound/game/BUILD.bazel`: 11 files, 2 modules, about 90 coder turns.

## Acceptance criteria

- With the lance in the melee slot, holding the melee key holds it out (`deployed` true) from the commit tick until the first tick the key is up, and it is never out with the blade or the shock lance. Holding fire with the melee slot equipped does the same.
- While deployed, the hand weapon cannot fire and the arm cannot launch. On the tick after release both work again (if their own gates allow).
- A release followed by a press before the melee cooldown (counted from the deploy) has run out does not deploy. A press after it does. Holding the key across the cooldown's end does not re-deploy.
- A deployed lance whose axis reaches an enemy's capsule deals `reducedArmorDamage(speedLanceHitpoints(s), r)` armour damage with `s` the closing speed, never touches the shield, pushes the target along the lance by the blade's impulse over the target's mass, and retracts.
- For each suit, a lance hit at closing speed `speedLanceOneShotSpeed(suit)` on a fresh agent of that suit kills it (armour 0, death event). At 0.99 of that speed it survives.
- Two agents charging each other with lances out, both reaching on the same tick, both take damage, whichever comes first in the vector.
- When the lance reaches a body, the hit lands before `resolveAgentCollisions` sees the two bodies: on a head-on approach the lance damage appears on an earlier tick than (or the same tick as) any collision damage, never later.
- `resolveMeleeHits` never resolves a lance. Blade and shock lance behaviour is unchanged (existing tests stay green unmodified).
- `meleeHitArmorDamage(k_speed_lance) == k_speed_lance_base_hitpoints`; `meleeStatLines(k_speed_lance)` gives the four lines.
- `replay_test` (determinism) passes; merge gates pass.

## Test contract

- `step()` hold rule (through `step` or `stepWorld` on `testing::flatFloor`, states from `rules::makeSpawnState`): input classes: melee key level held over N ticks with the press on the first; fire held with the melee slot equipped; fire held with another slot equipped (no deploy); a tap (pressed for one tick, level up the next: out exactly on the commit tick); a spawn-held body (never deployed). Boundaries: the press one tick before and one tick after the cooldown ends. Lock: a `fire_pressed` on a gun slot while deployed fires nothing; the arm launch is refused while deployed. Apply mode: an authored `k_melee_swing` with `melee_held` controls deploys exactly as the local decision does (compare the two modes' resulting `deployed` and cooldown).
- `resolveSpeedLanceHits` (direct calls on hand-built agent vectors): no deployed agent -> no change; deployed but nothing reached -> stays deployed, no event; one target reached -> damage relation, push along `speedLanceAxis(a).direction` with magnitude `hit_impulse / mass`, retract, one event with the attacker's id and `k_speed_lance`; two targets reached -> only the nearer along the lance is hit; teammate without friendly fire in front of an enemy -> the enemy is hit; teammate with friendly fire on -> the teammate (nearer) is hit; mutual lances -> both hit; a target killed by the first attacker and also struck by a second -> second attacker retracts, no second event; `damage_out` null -> same state changes, no crash; target moving away faster than the wielder -> damage equals `reducedArmorDamage(k_speed_lance_base_hitpoints, r)`.
- `meleeHitArmorDamage`, `meleeStatLines`: the lance's values as in the sketch, the blade and shock lance unchanged. Compare against the named constants and `speedLanceOneShotSpeed`, never literals.
- Smoke: `stepWorld` with a light attacker given a velocity toward a standing heavy at `speedLanceOneShotSpeed(k_heavy)` (plus a margin for the ticks of friction before contact, or with the closing speed checked at the hit from the `DamageEvent`), melee key pressed and held: within the ticks the gap needs, a `DamageEvent` from the attacker with `k_speed_lance` arrives, and the heavy dies. The same run at a third of that speed leaves the heavy alive with armour reduced by `reducedArmorDamage(speedLanceHitpoints(s), r)` for the `s` at the hit, with `r` the heavy row's `armor_damage_reduction` read from `suit::describe`.
- Do not test: the 100 hp / 300 km/h literals, the one-shot km/h figures as numbers, phase internals, the tick on which the hit lands as a number (assert the ordering against collisions instead).

## Playtest steps

`P-SPEEDLANCE-02`: `./play --host`, chat `/mode tdm`, `/map rolling_hills`, `/bot spawn 2 1 h`. Loadout (L): light suit, melee Speed Lance. HUD speed in km/h.
- Ski toward the heavy bot at about 320 km/h on the HUD, look at it, hold E from about 20 m out. Correct: the bot dies from one hit before your bodies meet. Wrong: no hit, or a hit only on contact.
- Same at about 150 km/h. Correct: a heavy hit (roughly a quarter of its armour) but no kill; the lance retracts (E must be released and pressed again, after 0.7 s, to hit again).
- Hold E while standing next to the bot: one hit of about 100 armour, then nothing until a new press.
- Hold E and try to fire the gun: no shot while E is held.
- Known until plan 5: no lance is drawn; a deploy plays the blade's grip animation on the left forearm.

## Sequencing

1. `game`: `damage.hpp` and `loadout_stats.*` changes with the BUILD deps on `:speed_lance`. Builds and the game tests pass.
2. `physics`: `speed_lance.hpp/.cpp` added to `:sim` with deps `//unbound/game:speed_lance`, `//unbound/kinematics:speed_lance` (and whatever else the `.cpp` includes directly). Not called yet; builds.
3. `step()` rule and its Doxygen, the `resolveMeleeHits` skip, the `world_step.cpp` call and the `world_state.hpp` doc line. Then `tools/run_tests.sh`.

Needs plans 1, 2 and 3 landed. Cannot run in parallel with another plan that edits `physics_world.cpp`.

## Out of scope / follow-ups

- `PLAN-speed-lance-5-visuals.md`: the lance mesh, rings, hand pose, 2D draw (the draft's visual paragraph).
- Info page and browser: show the one-shot speeds (`tools/info_stats` would need a `one_shot_kmh` triple for hold-to-deploy rows).
- Bots: no bot deploys a lance.
- Architecture note for the developer: `step()` in `physics_world.cpp` carries every action rule in one function, and `physics_world.hpp`'s Doxygen is its specification. Every new action costs a 184-dependent header edit. A later refactor could move each action's rule (melee, arm, fire) into its own leaf with its own header, as `action_gate` began to.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
