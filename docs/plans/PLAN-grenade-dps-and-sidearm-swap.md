# PLAN-grenade-dps-and-sidearm-swap: grenade weapons rated at half their class's dps; a side-arm draw in a tenth of the switch time

Status: ready
High pair: no
Backlog source: docs/backlog/side-fixes.md:
> * easy balance fixes: grenade based weapons (thumper, launchers) are currently rated wrongly, their impulse factors into the dps. make sure the dps of these weapons is HALF as much as the default in their category (i.e., grenlauncher L has half the dps of disc l, etc) => this should lead to drastically reduced fire intervals
> * weapon swap time to sidearm shall be roughly 10% of every other swap time (i.e., right now that is 2 ticks rather than 15)

Concept sources: `csvs/unbound - numbers - weapons.csv` / `unbound/game/weapon_rating.hpp` (the size × profile rating, `k_baseline_dps` = disc launcher S); `csvs/unbound - gunplay.csv` "time-to-switch-weapons, really short" (`slot_switch_duration` 150 ms, every suit).
Owner of the plan: planner + developer.

Scheduling: independent of the main line except `pose/weapon_progress.hpp` (`slotSwitchProgress`), which PLAN-weapon-stow-and-equip reads. Run in parallel with PLAN-dev-time-scale, PLAN-suit-pack-and-arms and PLAN-weapon-models; merge before PLAN-weapon-stow-and-equip starts.

## Goal

Grenade weapons knock people around (impulse payload), so their damage output is set to half that of their class's standard weapon. The side arm becomes the fast draw it is meant to be.

Reading of the draft: every rated grenade weapon today sits exactly at its class target (grenade launcher L 225 hp / 0.2 s = 1125 dps = disc launcher L's), because the rating has no term for the payload. Halving the dps with the same per-shot damage doubles the fire interval (grenade launchers 200 → 400 ms, thumper 400 → 800 ms). Developer 2026-09-29: half the fire rate is the starting point; the numbers get balanced after playtesting.

## Scope

- In:
  1. A payload factor in the rating rule: impulse 50 %, every other payload 100 %; `targetDps(category, profile, payload)`.
  2. Cooldowns of the thumper and grenade launchers S/M/L re-set so each `nominalDps` meets its new target (within `k_rating_tolerance`), whole ticks.
  3. `slotSwitchDuration(suit, weapons, slot)`: a tenth of the suit's switch duration, rounded up to whole ticks, when switching to the slot the side-arm carrier holds; the suit's duration otherwise. It depends on the slot's carrier, never on the weapon's class (developer 2026-09-29: "only the sidearm slot shall be so fast, a sidearm in a medium's slot is not faster"). Read by the sim's switch gate and by `slotSwitchProgress`.
- Out: per-shot damage, radius or impulse of any weapon; other payloads; arm throwables; switching away from a side arm (the duration is the destination's); melee.

## Current state

- `unbound/game/weapon_rating.hpp`: `k_baseline_dps = 750`, `sizeFactorPercent` (side arm 75, small 100, medium 125, large 150), `profileFactorPercent`, `targetDps(category, profile)`, `nominalShotDamage` (explosive kinds: `peak_damage * damage%`), `nominalDps`, `ratingApplies` (true for thumper and the grenade launchers), `k_rating_tolerance = 0.15`. The rating test holds every rated row to its target.
- `unbound/common/weapon/weapons.hpp`: thumper (side arm, grenade, impulse, 400 ms, 75 %), grenade launchers S/M/L (impulse, 200 ms, 50/62/75 %); `explosion.hpp`: their `peak_damage` 300.
- `unbound/common/suit/suits.hpp` `slot_switch_duration = 150 ms` on every suit; read by `physics/physics_world.cpp` ~1796 (the switch gate raising the new slot's cooldown), documented on `AgentSlots::cooldown_remaining` (`physics/state.hpp` ~171) and `step()` (`physics_world.hpp` ~244), and by `pose/weapon_progress.hpp` `slotSwitchProgress`.
- `unbound/game/loadout.hpp` `carrierClass(suit, weapons, slot)`.

## Design

### Rating

- `payloadFactorPercent(weapon::PayloadType)`: `k_impulse` → 50 (developer "HALF"), every other → 100.
- `targetDps(category, profile, payload) = k_baseline_dps * size% * profile% * payload% / 1e6`. The two-argument form is removed; every caller passes `weapon::describe(t).payload`.
- New cooldowns (per-shot damage unchanged; `cooldown = shot / (target / 2)`, rounded to 10 ms):

| weapon | shot (hp) | new target (dps) | cooldown | today |
|---|---|---|---|---|
| thumper | 225 | 281.25 | 800 ms | 400 ms |
| grenade launcher S | 150 | 375 | 400 ms | 200 ms |
| grenade launcher M | 186 | 468.75 | 400 ms (465 dps, within 1 %) | 200 ms |
| grenade launcher L | 225 | 562.5 | 400 ms | 200 ms |

Each row keeps its comment on the source, now "PLAN-grenade-dps-and-sidearm-swap: impulse payload rated at 50 %".

### Side-arm draw

- `unbound/game/loadout.hpp`: `slotSwitchDuration(suit, weapons, slot)` as sketched; `k_sidearm_switch_divisor = 10` (draft "roughly 10 %"), rounded up to whole ticks (`k_physics_tick_ns` lives in physics; the rule rounds up to 10 ms, and a static_assert in physics pins that 10 ms equals `k_physics_tick_ns`): 150 ms → 20 ms (2 ticks, the draft's number).
- Physics: the switch gate uses `slotSwitchDuration(prev.suit_type, weapons, new_current_slot)` instead of `suit_row.slot_switch_duration`; the two Doxygen paragraphs say so.
- Pose: `slotSwitchProgress(state, now)` divides by `slotSwitchDuration(suit, weapons, current)`. Consequence (documented there): the previous slot's put-away runs on the same progress, so switching from a pair-carried gun to the side arm puts the gun away in 20 ms.
- Kernel hash: re-pin (switch timing and the grenade cooldowns change sim behaviour), reason named.

### Public API sketch

```cpp
/// \brief Payload factor in percent: `k_impulse` 50 (impulse weapons trade damage for knockback),
///   every other payload 100.
[[nodiscard]] constexpr int payloadFactorPercent(weapon::PayloadType payload);

/// \brief (changed) ... `* payloadFactorPercent(payload) / 100`.
[[nodiscard]] constexpr double targetDps(weapon::WeaponCategoryType category,
                                         weapon::DamageProfile profile,
                                         weapon::PayloadType payload);

/// \brief The time a switch to `slot` takes: when `carrierClass(suit, weapons, slot)` is
///   `k_side_arm`, `suit::describe(suit).slot_switch_duration / k_sidearm_switch_divisor` rounded
///   up to a whole 10 ms; otherwise `suit::describe(suit).slot_switch_duration`. Always > 0. Pure.
/// \pre `suit` valid; `slot < k_inventory_slot_count`.
[[nodiscard]] constexpr NanosecondI64 slotSwitchDuration(suit::SuitType suit,
                                                         SlotWeapons const& weapons,
                                                         InventorySlot slot);
```

## Acceptance criteria

1. For every rated weapon, `nominalDps` is within `k_rating_tolerance` of the new `targetDps`; the thumper and grenade launchers are at about half of the unmodified target of their class (e.g. grenade launcher L at half of disc launcher L's `nominalDps`).
2. No per-shot damage, radius, impulse or speed changed.
3. `slotSwitchDuration` is 20 ms for a side-arm-carried slot and 150 ms otherwise, on every suit and default loadout.
4. A switch to the side arm admits a fire of it on the first tick at or after 20 ms; a switch to any other slot at 150 ms; `slotSwitchProgress` reaches 1 at the same tick.
5. `bazel test //...` green; kernel hash re-pinned once with the reason.

## Test contract

`payloadFactorPercent`: every payload value. `targetDps`: the product rule for a few (category, profile, payload) triples. Rating test: every rated row within tolerance (existing test, now with payload); a relation test: for each size, the grenade launcher's `nominalDps` is `0.5 ± tolerance` of the disc launcher's.

`slotSwitchDuration`: side-arm carrier → tenth rounded up to 10 ms (check the rounding with the suit duration read from `describe`); small, medium, large, arm, melee carriers → the suit duration; a pistol that `carrierClass` puts on a small carrier → the suit duration (the carrier decides).

Physics (`step` through the public API): the gate timing of criterion 4 for a side arm and for a small weapon. Pose: `slotSwitchProgress` reaches 1 exactly at the gate's tick for both.

Do not test: the cooldown literals (the rating relation is the contract).

## Playtest steps

`./play`, local, 3D.
1. Medium with a pistol: from the small gun press the pistol's key and fire at once. Correct: the pistol fires almost instantly (about 0.02 s). Back to the small gun: the usual short delay.
2. A heavy with a grenade launcher L: hold fire. Correct: about 2.5 shots per second (was 5). Watch the knockback still being useful.
3. Thumper: about 1.25 shots per second (was 2.5).

## Sequencing

1. Rating: payload factor, `targetDps` signature, cooldown rows, rating tests; kernel hash re-pin.
2. `slotSwitchDuration` + tests; physics gate and docs; `slotSwitchProgress`; physics and pose tests; kernel hash re-pin (or once for both if landed together).

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` present.
- [x] Every number has a source (draft half, the rating rule, the draft's 10 % / 2 ticks).
- [x] No new edge (physics and pose already depend on `game`).
- [x] Deliberate sim change, hash re-pin named; `stepWorld` stays pure.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
