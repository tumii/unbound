# PLAN-armor-reduction-sim: suits reduce weapon damage on armor

Status: ready
Pair: normal
Backlog source: developer decision in the planning session for docs/backlog/weapon-balancing.md: reduction 1/2/4 on light/medium/heavy, "the idea with the reduction is that a normal disc takes a third shot from full Splash", "shield do not benefit from the reduction", applied to weapons and melee, not to landings or crashes
Concept sources: guidance/unbound - numbers - armors.csv rows "armor [hitpoints],500,1500,3500" and "shield [hitpoints],500,500,500"; guidance/unbound - numbers - weapons.csv melee note "Melee ignores shield". The CSV has no reduction row: when this lands the orchestrator writes `guidance/deviation-armor-damage-reduction.md`, confirmed by the developer.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third of eight plans, after PLAN-armor-reduction-model.

## Goal

Armor shrugs off a little of every hit that reaches it. Disc S blast is exactly half of a light's pool, so without the reduction two full splashes kill; a reduction of 1 makes that three, and the same holds for medium and heavy. Direct hits stay at two on a light, so aim pays.

## Scope

- In: the values 1/2/4; `applyDamage` reduces what overflows the shield; melee swings are reduced; docs on both.
- Out: landing and crash damage (`applyArmorDamage`'s other callers stay exact); deployables (they have no suit); any weapon number.

## Current state

- `src/unbound/physics/physics_world.cpp` line 204 `applyDamage`: shield first, overflow onto armor. Callers: direct hits (`projectile.cpp` line 924), blasts (`explosion.cpp` line 94), shockwave (`shockwave.cpp` line 153).
- Line 216 `applyArmorDamage`. Callers: melee (`physics_world.cpp` line 417), crashes (line 256), surface impacts (`world_step.cpp` line 230).
- `unbound/game/armor_hit.hpp` has `splitArmorHit` and `reducedArmorDamage`. `k_suits` has `armor_damage_reduction` 0. TTK model and page already walk instances.
- `src/unbound/physics/deployable_step.hpp` has its own damage path for deployables, unaffected.

## Design

- `applyDamage` reads `suit::describe(state.spawn.suit_type).armor_damage_reduction` and uses `splitArmorHit` for its shield and armor parts. The existing `damage <= 0` and spawn-hold early returns stay first.
- `last_damage` updates for any `damage > 0`, even when the reduction eats all of it: the suit was hit, so shield regen waits. Such a hit with an empty shield returns 0, and callers already emit no `DamageEvent` for 0.
- Melee: line 417 passes `reducedArmorDamage(damage, reduction)` to `applyArmorDamage`. The shock term and push damage are one instance. `applyArmorDamage` itself is unchanged, so landings and crashes stay exact.
- Direct hits, blasts and shockwaves need no call-site change.
- `//src/unbound/physics:sim` gains `//unbound/game:armor_hit`.
- No wire, map, config or key change: `DamageEvent::amount` already carries the hitpoints actually removed.

Numbers: `armor_damage_reduction` light 1, medium 2, heavy 4 (developer decision), in `k_suits`.

Disc S at falloff 1, from fresh suits, with blast 500 and direct 104:

| Hit type | Light | Medium | Heavy |
|---|---|---|---|
| Full splash only | 3 shots | 5 shots | 9 shots |
| Direct | 2 shots | 4 shots | 7 shots |

### Public API sketch

```cpp
// src/unbound/physics/physics_world.hpp

/// \brief Applies one damage instance of `damage` hitpoints to `state`: the shield absorbs first and
///   unreduced; what overflows loses the suit's `armor_damage_reduction`, at least 0, and comes off
///   armor (`splitArmorHit`), floored at 0. Armor never regenerates.
/// \detail Updates `last_damage` to `now` whenever `damage > 0`, also when the reduction leaves
///   nothing, which is what gates shieldRegenRateHpPerSecond's no-damage window. A no-op for
///   `damage <= 0`, with no timer reset. A no-op returning 0 -- shield, armor and `last_damage`
///   untouched -- while `state.live.vitals.spawn_hold_remaining_ns > 0`. Suicide bypasses this by
///   writing armor directly. Each pellet's hit, each blast and each shockwave part is one instance
///   and pays the reduction once. Returns the hitpoints ACTUALLY removed (shield absorbed + armor
///   lost, after reduction and clamping); 0 for a non-positive, fully reduced or fully wasted hit.
std::int32_t applyDamage(PlayerState& state, std::int32_t damage, TickPoint now);
```

`applyArmorDamage`'s behaviour is unchanged. Its `\brief` stops saying "melee" and says "armor only, unreduced: landings, crashes, and melee after `reducedArmorDamage`". `resolveMeleeHits`' Doxygen in `physics_world.hpp` says the swing's demand is `reducedArmorDamage(damage, target suit's armor_damage_reduction)`.

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `physics_world.hpp` (comments only) | `//src/unbound/physics:types` | 183 |
| `suits.hpp` (three values) | `//unbound/common:suit` | 769 |

The values go in a step of their own, last.

Size: 4 changed files (`physics_world.hpp`, `physics_world.cpp`, `physics/BUILD.bazel`, `suits.hpp`) and test updates. Two modules. About 60 coder turns, most of them physics tests that assumed exact removal on armor.

## Acceptance criteria

- `k_suits` reductions are 1, 2 and 4 for light, medium and heavy, and strictly rise from light to heavy.
- A hit fully absorbed by the shield removes exactly its damage, for every suit.
- A hit that straddles the shield removes the shield's part in full, plus the overflow less the reduction, for every suit.
- A hit on an empty shield removes damage less the reduction, for every suit.
- A melee swing removes its demand less the reduction from armor, touches no shield, for every suit.
- Landing and crash damage equal their values before this plan, for every suit.
- Disc S, blast at falloff 1 only, from a fresh suit: light survives 2 and dies on the 3rd; medium survives 4 and dies on the 5th; heavy survives 8 and dies on the 9th.
- Disc S, direct hits, from a fresh light: dies on the 2nd.
- `weapon_ttk_sim_test`'s kill-tick assertion passes for every slot row against every suit, now with non-zero reductions, and only its per-event amount checks changed.
- The info page shows `Damage reduction` 1 / 2 / 4.

## Test contract

- `applyDamage`, for each suit:
  - Below the shield, exactly the shield, past the shield, empty shield.
  - Overflow at or below the reduction: armor untouched, `last_damage` set, the shield's part returned.
  - `damage <= 0`: no-op, timer untouched.
  - Spawn hold: no-op.
  - Armor floored at 0, and the return value is what was really removed.
- Melee, through `resolveMeleeHits`: a blade swing and a shock swing on each suit, armor loss is demand less the reduction, shield untouched.
- Landing and crash: armor loss equals `landingHitpoints` and `impactHitpoints`, unreduced.
- Multi-instance: one shot of a multi-pellet row on an empty shield pays the reduction once per pellet.
- Regression: `DamageEvent::amount` equals what was removed; a fully reduced hit emits none.
- Smoke: through `stepWorld`, disc S blasts at a fresh suit at falloff 1, the shot counts above, and direct hits on a light.
- `weapon_ttk_sim_test`: its per-event checks (`d.amount == hit.blast_hp`, `d.amount` within `hit.impact_hp` and `hit.impact_hp + 1`) assume no reduction and fail once the values are set. Rewrite them to bounds: an event's `amount` lies between its hp less the target suit's reduction and its upper bound today. The kill-tick assertion stays as it is.
- Existing physics tests that compare armor loss with demanded damage use the reduction from `k_suits` as a relation, never a literal. Do not test the values 1/2/4 outside the one `k_suits` ordering check.

## Playtest steps

`./play --host`, bots on each suit, disc S, full shield. Fire at their feet from a metre or two: a light needs three clean splashes, a medium five, a heavy nine. Direct hits on a light: two. Wrong: a light dies to two splashes. Over-corrected: chaingun rounds feel like they do nothing on heavy armor; a round should lose only about an eighth of its damage there.

## Sequencing

1. `physics_world.cpp`, `physics_world.hpp`, `physics/BUILD.bazel`: rule in, values still 0. Everything stays green.
2. The three values in `suits.hpp`, with the physics tests they change. The sim, model and page all flip together here, so this commit is the one to bisect.

Requires PLAN-armor-reduction-model. Runs before PLAN-weapon-numbers.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
