# PLAN-hand-slot-2-switch-back: no draw time back from the arm weapon to the hand gun

Status: ready
Pair: normal
Backlog source: none; the developer's request in the planning session, verbatim: "While any arm weapon (heavy weapons and utility-arm mounted weapons) like rail is used, the last used in-hand weapon stays in hand and there is no weapon switch time from the arm weapon to the last weapon. If the player switches to another weapon, the usual weapon switch animation (and time)". Decisions taken with the developer:
- The hand slot at spawn (no switch yet) is the best-ranked hand-held numbered slot, else melee.
- The hand gun keeps the off-hand half-speed reload while an arm weapon is current.
- The melee slot counts as an in-hand slot.
Concept sources:
- guidance/unbound - gunplay.csv rows "time-to-switch-weapons,really short", "what for?,weapon-switching will be really fast, so a skilled player can utilize more than one weapon at the same time" and "off-hand reload,weapons you are not currently holding are reloaded at half-speed (or less if more than one weapon is passively reloading)".
- guidance/unbound - loadout.csv rows "heavy,...comes with a medium and a large slot..." and "arm-slot,all armors; usually grenades ... but also unique choices for replacing the arm are available".
- guidance/unbound - numbers - weapons.csv row 6 "...Weapon switching will be almost instantaneously...".
- No deviation or under-playtest file touches these rows. The "off-hand reload" row says "not currently holding". Under this plan the hand gun is held but not in use, and the developer decided it reloads at the off-hand rate.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of 3: 1 wire (`PLAN-hand-slot-1-wire`, **must be merged first**: this plan reads `AgentSlots::hand_slot`, `draw_skipped` and the `SlotsTick` copies) -> **2 switch-back** (this: the rule) -> 3 hand pose (presentation; planned after this lands).

## Goal

A player who fires the railgun (or any arm-slot weapon, or the heavy's large-carrier gun) and switches back to the gun the hands held before can fire it on the same tick, with no draw. Any other switch keeps its usual time. This makes the arm weapon a quick interjection between hand shots, which is the "use more than one weapon at the same time" goal of the gunplay rows. The rule lives in the sim, so server, client prediction and the laser gate agree.

## Scope

- In:
  - A new leaf `unbound/kinematics/hand_slot.hpp`: what counts as robot-carried and in-hand, the hand slot of a state with its fallback, what a switch records, and the current slot's draw duration.
  - `takeSlotSwitch` writes `hand_slot` and `draw_skipped` per admitted switch.
  - `decaySlotCooldowns` gates on the skipped draw.
  - The three readers of the current draw honour a skipped draw: `slotSwitchInProgress` (kinematics/left_hand.hpp), `slotSwitchProgress` (animation/weapon_progress.hpp) and `tubeIncomingProgress` (animation/tube_switch.cpp).
- Out:
  - Posing the hand gun in the hands while the arm weapon is current, and the hand gun's put-away on a switch from the arm weapon to another hand slot. That is part 3. Until then, the hand gun stows on the arm draw as today and appears in the hand at once on the switch back (Playtest).
  - A change to the spin-up rule: a switch back still restarts a chaingun's spin from 0, as every switch does (`AgentSlots::spin_ns`).
  - The magazine swap-in rule: `stepMagazine`'s `swapped_in` still cancels a running reload with rounds left on the switch back.
  - The off-hand reload rate.
  - The draw time of a switch to the arm or large slot: `k_robot_arm_draw_duration`, unchanged.
  - The HUD and bots.
  - Moving the duplicated robot-carried predicate in `slotSwitchDuration` and `slotStowProgress` onto the new one (follow-up).

## Current state

- From part 1: `AgentSlots::hand_slot` (`std::optional<std::uint8_t>`) and `draw_skipped` (`bool`). `SlotsTick` carries both from `prev`; `physics_world.cpp` writes them from `SlotsTick`. They are encoded in every agent record. `GameServer::setAgentWeapons`/`setAgentSuit` clear them; a fresh body has them empty and false. The `agent.hpp` docs already hand the rule over to `takeSlotSwitch`, and the duration to `decaySlotCooldowns`, so this plan does not edit `agent.hpp`.
- `unbound/game/loadout.hpp`:
  - `InventorySlot` (`:31-38`): melee, `k_weapon_1..4`, `k_arm`.
  - `carrierClass` (`:150-195`): `k_arm` for an occupied arm slot, `k_large` for the numbered position the heavy's large carrier takes (a medium rides it when two mediums are carried), `k_none` for an empty slot.
  - `slotSwitchDuration(suit, weapons, slot)` (`:235-247`) gives the destination's draw:
    - `k_robot_arm_draw_duration` (`:228`) for `k_arm`/`k_large`;
    - the suit's `slot_switch_duration / 10`, rounded up to 10 ms, for the side-arm carrier;
    - the suit's `slot_switch_duration` otherwise.
  - `defaultSpawnSlot(weapons)` (`:608-629`) picks the numbered position of the highest own category (arm category ranked as melee; ties go to the later position), else melee. So a heavy with a large weapon spawns with the large-carrier slot current.
  - `rules/spawn_state.cpp:32` sets `current = defaultSpawnSlot(...)`.
- Suit capacities (`common/suit/suits.hpp:45,65,85`): light 1 side arm + 1 small; medium adds 1 medium; heavy adds 1 large.
- `src/unbound/physics/hand_weapons.cpp:15-48` `takeSlotSwitch`:
  - Deciding step: one `select_slot` gated by `slotSwitchGate` (`action_gate.hpp:44-46`: an occupied slot other than `current`).
  - Applied step: late then in-time `k_slot_switch` actions are chained through a `switching` copy of `prev`, each stamping `switched_at` with its own tick.
- `decaySlotCooldowns` (`:50-67`): on `switch_performed`, raises the current slot's cooldown to `max(0, slotSwitchDuration(prev suit, prev weapons, current) - (now - switched_at))`. It is called in `physics_world.cpp:622`, after `takeMelee` and before `takeMagazines`/`takeFire`.
- Readers of the current slot's draw (each recomputes `slotSwitchDuration(..., current)` from `switched_at`):
  - `unbound/kinematics/left_hand.hpp:24-40` `slotSwitchInProgress`. It feeds `leftHandReloading`, `leftHandBusy`, the laser (`kinematics/wrist_laser.hpp`, sim-visible) and the buckler's retraction in `step()`.
  - `src/unbound/animation/weapon_progress.hpp:24-47` `slotSwitchProgress`, documented as reaching 1 on the tick the switch gate lifts.
  - `src/unbound/animation/tube_switch.cpp:311-318` `tubeIncomingProgress`, documented (`tube_switch.hpp:101-106`) as equal to `slotSwitchProgress`.
  - `render/hud_bar_values.cpp:138-153` `armRowReadiness` reads `switched_at` for the arm slot's draw only. A robot-carried draw is never skipped under this plan, so it stays correct untouched.
- The previous slot's put-away (`slotStowProgress`, `tubeOutgoingProgress`) runs from `switched_at` on the previous slot's own duration. It is untouched.
- Existing tests that switch slots: `physics_world_test.cc`, `authored_actions_test.cc` (`SwitchGateTest`, `:1662-1720`, arm-slot draw), `hand_weapons_test.cc`, `game_server_test.cc`, `replay_test.cc` and others. None was found pinning a delay on a switch from the arm or large slot back to the slot current before it. The coder runs the suite to confirm (Sequencing step 4).

## Design

### The rule (pure, in `unbound/kinematics/hand_slot.hpp`)

Terms:
- **Robot-carried slot**: `carrierClass` is `k_arm` or `k_large`.
- **In-hand slot**: occupied and not robot-carried. That is the melee slot and every side-arm, small or medium carrier's position.

The rule:
1. **The hands' slot** of a state is `current` when `current` is in-hand. Otherwise it is the recorded `hand_slot` when that is an in-hand slot of the loadout. Otherwise it is `fallbackHandSlot`: `defaultSpawnSlot` of the loadout with every robot-carried numbered position read as empty. That is the best-ranked in-hand numbered position, else melee.
2. **A switch** from `from` to `to`, with `h` the hands' slot before it:
   - `draw_skipped = robotCarried(from) && to == h`.
   - `hand_slot = to` when `to` is in-hand, else `h`.
   So a switch to an arm or large slot keeps the hands' slot. A switch back to it skips the draw. A switch to any other in-hand slot records the new one and draws as usual. A switch between two robot-carried slots (the heavy's arm and large guns) keeps `h` and draws as usual.
3. **The current slot's draw** takes `0` when `draw_skipped`, else `slotSwitchDuration(suit, weapons, current)`.

Every reader of the draw (the fire gate, the left hand, both draw-progress functions) uses rule 3. The skip is literal: the switch back takes no time even when the hand slot's own earlier draw was cut short by the switch to the arm weapon.

### Where it sits

- New target `//unbound/kinematics:hand_slot`.
  - Header-only: `hand_slot.hpp`.
  - Deps: `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:weapon`, `//unbound/game:loadout`, `//unbound/state:agent`.
  - Allowed edges: kinematics -> common, game, state.
- `//unbound/kinematics:left_hand` gains `:hand_slot`.
- `//src/unbound/physics:sim` gains `//unbound/kinematics:hand_slot`.
- `//src/unbound/animation:weapon_progress` and `:tube_switch` gain `//unbound/kinematics:hand_slot`. Drop `//unbound/game:loadout` from either only if `unused_deps.py` reports it.
- No new package edge; no cycle (`hand_slot` reads only `game`, `common` and `state`).
- Threads, wire, config, keys, map format: none. The wire already carries both fields (part 1).
- Numbers: none new. The skipped draw is 0 by the request ("no weapon switch time"). Every other duration stays `slotSwitchDuration`'s.

### Public API sketch

`unbound/kinematics/hand_slot.hpp` (new):

```cpp
#pragma once
// Which slot the hands hold while the utility arm's or the large arm's gun is current, what a
// slot switch records, and how long the current slot's draw takes. Pure functions of the
// loadout tables and the slots datum; the sim's switch gate, the left hand and the drawn draw
// read them.
namespace unbound {

/// \brief Whether `slot` is carried by a robot arm: `carrierClass(suit, weapons, slot)` is
///   `k_arm` (the occupied arm slot) or `k_large` (the heavy's large carrier, also when it carries
///   a medium).
/// \detail False for an empty slot (`k_none`), the melee slot and every side-arm, small or medium
///   carrier's position. Pure, constexpr.
/// \pre `suit` valid; `slot < k_inventory_slot_count`; every entry of `weapons` a valid
///   `weapon::WeaponType`.
[[nodiscard]] constexpr bool robotCarried(suit::SuitType suit, SlotWeapons const& weapons,
                                          InventorySlot slot);

/// \brief Whether `slot` is an in-hand slot: `weapons[slot] != k_none` and
///   `!robotCarried(suit, weapons, slot)`.
/// \detail True for an occupied melee slot and every occupied side-arm, small or medium
///   carrier's position; never for `InventorySlot::k_arm`. Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr bool isHandSlot(suit::SuitType suit, SlotWeapons const& weapons,
                                        InventorySlot slot);

/// \brief The hands' slot when none is recorded: `defaultSpawnSlot(masked)`, where `masked` is
///   `weapons` with every numbered position (`k_weapon_1..4`) that `robotCarried(suit, weapons,
///   .)` reports replaced by `k_none` (robot-carried is judged on `weapons` as given).
/// \detail The best-ranked in-hand numbered position by `defaultSpawnSlot`'s ranking; the melee
///   slot's index when no numbered position is in-hand. Equals `defaultSpawnSlot(weapons)`
///   whenever that slot is in-hand (every light and medium loadout, and a heavy loadout without
///   a large-carried weapon in the winning position). Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr std::uint8_t fallbackHandSlot(suit::SuitType suit,
                                                      SlotWeapons const& weapons);

/// \brief The slot the hands hold: `current` when `isHandSlot(current)`; else `*stored` when
///   engaged and `isHandSlot(*stored)`; else `fallbackHandSlot(suit, weapons)`.
/// \detail Never a robot-carried slot. A recorded slot that is empty or robot-carried under
///   `weapons` (a loadout changed under it) is ignored. Pure, constexpr.
/// \pre as `robotCarried`; `current < k_inventory_slot_count`; `*stored <
///   k_inventory_slot_count` when engaged.
[[nodiscard]] constexpr std::uint8_t handSlotOf(suit::SuitType suit, SlotWeapons const& weapons,
                                                std::uint8_t current,
                                                std::optional<std::uint8_t> stored);

/// \brief `handSlotOf(state.spawn.suit_type, state.spawn.loadout.weapons,
///   state.live.slots.current, state.live.slots.hand_slot)`.
/// \pre as `handSlotOf` for those fields.
[[nodiscard]] inline std::uint8_t handSlot(PlayerState const& state);

/// \brief What one admitted slot switch records (`AgentSlots::hand_slot`, `draw_skipped`).
struct SlotSwitchOutcome {
    std::uint8_t hand_slot = 0;  ///< the hands' slot after the switch
    bool draw_skipped = false;   ///< the switched-to slot's draw takes no time
};

/// \brief The record of a switch from `from` to `to` with `stored_hand` recorded before it.
/// \detail With `h = handSlotOf(suit, weapons, from, stored_hand)`: `draw_skipped =
///   robotCarried(from) && to == h` (back from the arm slot or the large carrier's slot to the
///   slot the hands still hold); `hand_slot = to` when `isHandSlot(to)`, else `h`. Classes:
///   in-hand -> robot-carried: `{from, false}`; robot-carried -> `h`: `{h, true}`;
///   robot-carried -> another in-hand slot: `{to, false}`; robot-carried -> robot-carried:
///   `{h, false}`; in-hand -> in-hand: `{to, false}`. Does not check the switch gate (`to`
///   occupied and `!= from`); `takeSlotSwitch` calls it only for admitted switches. Pure,
///   constexpr.
/// \pre as `handSlotOf` with `current = from`; `to < k_inventory_slot_count`.
[[nodiscard]] constexpr SlotSwitchOutcome slotSwitchOutcome(suit::SuitType suit,
                                                            SlotWeapons const& weapons,
                                                            std::uint8_t from,
                                                            std::optional<std::uint8_t> stored_hand,
                                                            std::uint8_t to);

/// \brief How long the draw of `current` takes: `0 * ns` when `draw_skipped`, else
///   `slotSwitchDuration(suit, weapons, current)` (game/loadout.hpp; always > 0).
/// \pre `suit` valid; `current < k_inventory_slot_count`.
[[nodiscard]] constexpr NanosecondI64 drawDuration(suit::SuitType suit,
                                                   SlotWeapons const& weapons,
                                                   std::uint8_t current, bool draw_skipped);

/// \brief `drawDuration(state.spawn.suit_type, state.spawn.loadout.weapons,
///   state.live.slots.current, state.live.slots.draw_skipped)`.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline NanosecondI64 currentDrawDuration(PlayerState const& state);

}  // namespace unbound
```

`src/unbound/physics/hand_weapons.hpp` (changed docs; signatures unchanged):

```cpp
struct SlotsTick {
    // ...
    /// The hand record after this tick's switches (`AgentSlots::hand_slot`): `prev`'s, then for
    /// each admitted switch `slotSwitchOutcome(...).hand_slot` (kinematics/hand_slot.hpp).
    std::optional<std::uint8_t> hand_slot;
    /// The current slot's draw takes no time (`AgentSlots::draw_skipped`): `prev`'s, then for
    /// each admitted switch `slotSwitchOutcome(...).draw_skipped`.
    bool draw_skipped = false;
};

/// \brief This tick's slot switches.
/// \detail (existing text, plus:) Every admitted switch, on either step and in admission order,
///   from the slot `current` held before it to its slot `s`, sets `hand_slot` and `draw_skipped`
///   to `slotSwitchOutcome(prev.spawn.suit_type, prev.spawn.loadout.weapons, from, hand_slot
///   before it, s)`. Chained switches thread both through, so late switches arm -> hand gun ->
///   arm -> hand gun in one tick end with `draw_skipped` true. With no admitted switch both are
///   `prev.live.slots`'s.
[[nodiscard]] SlotsTick takeSlotSwitch(PlayerState const& prev, PlayerInputState const& input,
                                       TickPoint now, AuthoredActions& authored);

/// \brief (existing brief, with the duration now:) ... raised to the rest of
///   `drawDuration(suit, weapons, current, slots->draw_skipped)` since `switched_at`.
/// \detail Weapon switch gate: when `slots->switch_performed`, the current slot's cooldown is
///   exactly the larger of its cooldown after recovery and `max(0, drawDuration(...) - (now -
///   switched_at))`. A switch stamped at tick T admits no local or in-time authored fire of
///   that slot before the first tick at or after `T + drawDuration(...)`:
///   - 0 for a switch back from the arm slot or the large carrier's slot to the hands' slot
///     (`slotSwitchOutcome`), so that slot fires on the switch tick itself when nothing else
///     gates it;
///   - otherwise the short side-arm duration for the side-arm carrier's slot,
///     `k_robot_arm_draw_duration` for the occupied arm slot and the large carrier's slot, and
///     the suit's `slot_switch_duration` otherwise.
///   (rest of the existing text unchanged)
void decaySlotCooldowns(PlayerState const& prev, TickPoint now, SlotsTick* slots);
```

`unbound/kinematics/left_hand.hpp`, `slotSwitchInProgress`: `d = currentDrawDuration(state)` replaces `slotSwitchDuration(...)` in brief and code. Added to `\detail`: "A skipped draw (`draw_skipped`, d = 0) is never in progress at `now >= *switched_at`."

`src/unbound/animation/weapon_progress.hpp`, `slotSwitchProgress`: `d = currentDrawDuration(state)`. The new first clause of the brief: "1 when `switched_at` is empty or `d == 0` (a skipped draw: the switch back to the hands' slot from the arm or large slot, kinematics/hand_slot.hpp)". The rest is unchanged, and the "reaches 1 on the tick the gate lifts" statement now holds for the skipped draw too.

`src/unbound/animation/tube_switch.hpp`, `tubeIncomingProgress`: the same change (`D = currentDrawDuration(state)`, 1 when `D == 0`). It still "Equals `slotSwitchProgress(state, now)`".

### Blast radius

| Changed header | Target | rdeps (of 1236) |
|---|---|---|
| `unbound/kinematics/hand_slot.hpp` (new) | `//unbound/kinematics:hand_slot` | new; reaches the rdeps below |
| `unbound/kinematics/left_hand.hpp` | `//unbound/kinematics:left_hand` | 336 |
| `src/unbound/physics/hand_weapons.hpp` (docs) | `//src/unbound/physics:sim` | 238 |
| `src/unbound/animation/weapon_progress.hpp` | `//src/unbound/animation:weapon_progress` | 135 |
| `src/unbound/animation/tube_switch.hpp` (doc) | `//src/unbound/animation:tube_switch` | 133 |

`agent.hpp` (591) and `loadout.hpp` (715) are not touched. The new code sits in a new leaf header.

Files:
- `hand_slot.hpp` (new);
- `kinematics/BUILD.bazel`, `left_hand.hpp`;
- `hand_weapons.hpp`, `hand_weapons.cpp`, `physics/BUILD.bazel`;
- `weapon_progress.hpp`, `tube_switch.hpp`, `tube_switch.cpp`, `animation/BUILD.bazel`;
- possibly `kernel_identity_test.cc`.

That is 10-11 files in 3 modules (kinematics, physics, animation), about 60 coder turns.

The `animation` edits are two call swaps and their docs. They stay in this plan because otherwise `slotSwitchProgress`'s documented "reaches 1 when the gate lifts" would be false on `main` between two merges.

### Derived data

- Kernel identity hash: the scenario's slot switches now write `hand_slot` (engaged after any switch), so the hashed bytes probably change. Run `kernel_identity_test`. If it fails, rewrite the constant in the same commit as the rule (Sequencing step 4) and name the cause in the message ("slot switches record the hand slot"). If it passes, leave it.
- Snapshot version: unchanged (part 1 added the fields; no layout or range change here).
- Replays: the replay test compares two runs, not a golden, so nothing to update.
- Hold tables, layouts, baked maps, relation tests: none (no geometry, no pose change).

## Acceptance criteria

Quantified over: every suit (light, medium, heavy); every in-hand class the suit offers as the hands' slot X (melee, side arm, small, and medium on medium and heavy); every robot-carried slot R the suit can hold (the arm slot with `k_railgun`, the arm slot with a small weapon, and for the heavy the large carrier's slot).

1. `unbound/kinematics/hand_slot.hpp` exists with the declarations and docs of the sketch, in target `//unbound/kinematics:hand_slot`.
2. Switch back:
   - After X -> R (any number of ticks later, during R's draw or after it), a switch R -> X gives `draw_skipped` true and `handSlot` X.
   - When X's weapon fires rounds, has no spin-up, and its cooldown after the tick's recovery is 0 with a round ready, a fire request on the switch tick is admitted on that tick itself. A request is `fire_held` for an automatic weapon and `fire_pressed` otherwise, on the deciding step, or an in-time authored `k_fire` of X.
   - The same holds for X -> R -> R' -> X on the heavy with both the arm-slot gun and the large carrier (R, R' the two robot-carried slots).
3. Other switches keep their time:
   - R -> Y, with Y an in-hand slot other than the hands' slot, its cooldown 0 and fire requested on every tick: Y's first fire is at the first tick at or after `switched_at + slotSwitchDuration(suit, weapons, Y)`, and `draw_skipped` is false.
   - X -> R: R's first fire stays at `switched_at + k_robot_arm_draw_duration`.
   - Every in-hand -> in-hand switch is as before.
4. Spawn: a heavy body from `makeSpawnState` whose current slot is the large carrier's has `hand_slot` empty. Its first switch to `fallbackHandSlot` skips the draw. Its first switch to any other in-hand slot does not.
5. Chained late switches in one applied step (X -> R -> X) end with `draw_skipped` true, and X fires as in 2. The in-time authored path agrees with the deciding path (no correction in the prediction smoke).
6. On the switch-back tick: `slotSwitchInProgress`, `leftHandBusy` (unless another clause holds) and the switch part of the fire gate are false; `slotSwitchProgress` and `tubeIncomingProgress` are 1.
7. On every other switch, `slotSwitchProgress`, `tubeIncomingProgress` and `slotSwitchInProgress` give the same values as before this plan. Existing animation and kinematics tests pass unchanged.
8. Spin-up and magazines are unchanged: a chaingun as X restarts its spin from 0 on the switch back; a pistol as X with a passive reload running and rounds left has the reload cancelled on the switch back (`swapped_in`). Both are existing rules, stated here so a reviewer does not read them as defects.
9. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass. Any existing test whose expectation changed is listed in the coder's report under "Tests I rewrote or deleted".

## Test contract

`unbound/kinematics/hand_slot.hpp`. Run every function over every suit with loadouts that `validateLoadout` accepts:

- `robotCarried`, `isHandSlot`:
  - True for `robotCarried` (and false for `isHandSlot`): the occupied arm slot; the heavy's large-carried position, including a medium on the large carrier, i.e. the position `carrierClass` reports `k_large` for (heavy with two mediums).
  - True for `isHandSlot` (and false for `robotCarried`): a medium on the medium carrier, a small, a side arm, an occupied melee slot.
  - False for both: an empty numbered position, and an empty arm slot (a grenade or grapple loadout leaves `weapons[k_arm]` `k_none`).
  - Relation: for an occupied slot, exactly one of the two is true.
- `fallbackHandSlot`:
  - For every light and medium loadout it equals `defaultSpawnSlot(weapons)`.
  - Heavy with a large weapon and an in-hand position: the in-hand position `defaultSpawnSlot` ranks best among the in-hand ones.
  - Heavy whose only numbered weapon is large-carried: the melee index.
  - Heavy with two mediums: the one on the medium carrier.
  - The result is always in-hand or the melee index.
- `handSlotOf`:
  - Current in-hand: returns current, whatever is stored (empty, the same slot, another in-hand slot, a robot slot).
  - Current robot-carried with stored an in-hand slot: returns stored.
  - Current robot-carried with stored empty, stored robot-carried, or stored an empty position: returns `fallbackHandSlot`.
  - Boundaries: stored `0` (melee) and stored `k_inventory_slot_count - 1` (the arm slot, never in-hand, so fallback).
  - `handSlot(state)` equals `handSlotOf` of its fields.
- `slotSwitchOutcome`: the five classes of its `\detail`, each for every suit and every R. Also robot -> `h` where `h` comes from the fallback (stored empty) gives `{fallback, true}`. The precondition violation `to == from` is not exercised: the gate refuses it before the call.
- `drawDuration`, `currentDrawDuration`: `draw_skipped` true gives `0 * ns` for every slot. False gives `slotSwitchDuration` for every slot (a relation; do not pin its values).

Physics, through `stepWorld` and `takeSlotSwitch`/`decaySlotCooldowns` (`hand_weapons.hpp`):

- Criteria 2-5. For each: the tick of the first admitted fire with `fire_held` and `fire_pressed` both set on every tick (the existing `SwitchGateTest` pattern), relative to the switch tick, and `out.live.slots.hand_slot`/`draw_skipped` after each switch.
- Deciding step and applied step (late and in-time `k_slot_switch`), including the chain of criterion 5.
- A switch R -> X where X's own fire cooldown is still running (X fired just before X -> R): X's fire waits for that cooldown, at half rate while R was current. The skip removes only the draw.

Kinematics and animation readers:
- `slotSwitchInProgress`, `slotSwitchProgress`, `tubeIncomingProgress` on a state with `draw_skipped` true at `now == *switched_at` and later: false / 1 / 1.
- The same state with `draw_skipped` false keeps the values of the existing tests.
- Boundaries: `now == *switched_at` and `now == *switched_at + slotSwitchDuration(...) - 1 tick` for the unskipped draw.
- `leftHandBusy` is false on the switch-back tick when no other clause holds.

Smoke (the app's entry points): an in-process host and joiner (the `net_session_test` or `client_session_test` pattern).
- The joiner is a light with a small gun in position 1 and `k_railgun` in the arm slot.
- It selects the arm slot, fires one rail round after the draw, then selects position 1 with fire held and pressed on that tick.
- The host spawns the small gun's round on the switch-back tick. The joiner's predicted round matches it: same tick, no reconciliation correction of the joiner's agent.

Do not test: the values of `k_robot_arm_draw_duration`, `slot_switch_duration` or the side-arm divisor; the kernel hash value; internal `SlotsTick` sequencing beyond the documented outcome; any pose or drawn box (part 3).

## Playtest steps

P-WPN-72 Switch back from the arm weapon (`./play`, `testbed`, `bots 1`, tdm, 3D, 1280x720; bind `bind_weapon_slot_arm` or use the throw key F, which selects the arm slot on a weapon arm).

Loadouts:
- (a) light: weapon 1 a small disc launcher, side arm pistol, arm railgun;
- (b) heavy: a large weapon, a medium weapon, arm railgun.

For each loadout:
1. Fire weapon 1 (b: the medium), switch to the rail, fire it once, switch back to the same weapon and press fire right after the key.
2. Repeat, switching back during the rail's draw.
3. Switch from the rail to the other weapon (a: pistol; b: the large weapon).

- Correct:
  - Step 1 and 2: the hand weapon fires on the first fire press after the switch back, with no delay.
  - Step 3: the usual delay (pistol short, large weapon about 0.4 s).
  - On the heavy, switching large -> rail -> medium is instant when the medium was the last hand weapon.
- Wrong:
  - Any delay on the switch back.
  - An instant switch to a weapon that was not the last hand weapon.
  - The laser or buckler staying blocked after the switch back.
  - A correction stutter on a connected client (`./play --host` plus `./play --connect 127.0.0.1`).
- Expected for now (part 3): the hand weapon visibly stows while the rail draws and appears in the hand at once on the switch back; the rail arm retracts over its usual time.

## Sequencing

1. `unbound/kinematics/hand_slot.hpp` and its `cc_library` in `unbound/kinematics/BUILD.bazel` (deps of the Design). Builds alone; nothing uses it. Commit.
2. Readers:
   - `unbound/kinematics/left_hand.hpp` reads `currentDrawDuration` (dep `:hand_slot`).
   - `src/unbound/animation/weapon_progress.hpp` and `tube_switch.{hpp,cpp}` read `currentDrawDuration`, returning 1 for a zero duration (deps `//unbound/kinematics:hand_slot`).
   - Docs as in the sketch.
   - The tree stays green and behaviour is unchanged: `draw_skipped` is never true yet.
   - Commit.
3. `src/unbound/physics/hand_weapons.cpp`:
   - In `takeSlotSwitch`, compute `slotSwitchOutcome` for each admitted switch. In the applied branch, thread `switching.live.slots.hand_slot`/`draw_skipped` through the chain; in the deciding branch, compute from `prev`. Store both in `SlotsTick`.
   - In `decaySlotCooldowns`, use `drawDuration(prev.spawn.suit_type, prev.spawn.loadout.weapons, slots->current, slots->draw_skipped)`.
   - Docs in `hand_weapons.hpp` as in the sketch.
   - `physics/BUILD.bazel`: `:sim` gains `//unbound/kinematics:hand_slot`.
   - Commit.
4. Run `tools/run_tests.sh`.
   - Fix existing tests whose expectation pinned a draw on a switch back to the hands' slot, keeping their intent, and list them in the report.
   - If `kernel_identity_test` fails, rewrite its constant with the message of Derived data.
   - Run the three merge-gate scripts.
   - Commit.

Each step leaves a green tree. Not parallel with a plan that edits `hand_weapons.*`, `left_hand.hpp`, `weapon_progress.hpp`, `tube_switch.*` or the kernel hash.

## Open questions

None.

## Out of scope / follow-ups

- **Part 3, hand pose** (to plan once this lands; presentation only).
  - Add `AgentPresentation::previous_hand_slot`, folded from `handSlot(before)` on each slot change.
  - While a robot-carried slot is current, `weaponBoxPoses`, `humanArmPoses` and `tubeSwitchPoses` pose `handSlot(state)` as held: its draw from the hands' last change, the right grip, and the left hand on the laser for the arm slot as today.
  - The hand gun's put-away keys on `previous_hand_slot` differing from `handSlot`, not on `previous_slot`.
  - It needs a probe of the clearance between the held hand gun and each settled robot-carried gun (rail on the utility arm, the large arm) for every suit and hand carrier.
- Spin keeps running for a chaingun the hands still hold (would change `spin_ns`'s "a switch restarts from 0").
- A robot-carried predicate shared by `slotSwitchDuration`, `slotStowProgress` and `hand_slot.hpp` (today it is written out in each).
- Guidance: if the "off-hand reload" row should read "not in use" rather than "not currently holding", a `guidance/deviation-*.md` note is the developer's to write.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (0 for the skip from the request; every other duration `slotSwitchDuration`'s); criteria recomputed against the suit capacities (light has no medium, only heavy has a large carrier).
- [x] Every "Current state" claim cited from code read for this plan.
- [x] No geometric premise (no pose change); derived data listed (kernel hash; snapshot and replays unchanged).
- [x] P-WPN-72 is the next free ID; no issue IDs named; no "with tests" in coder steps.
- [x] No new package edge; `hand_slot` reads only common, game and state.
- [x] Blast radius filled; `agent.hpp` and `loadout.hpp` untouched; 10-11 files in 3 modules, with the reason the animation call swaps stay.
- [x] Simulation invariants hold (pure, integer ns durations, affine time).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
