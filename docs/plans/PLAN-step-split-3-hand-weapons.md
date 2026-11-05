# PLAN-step-split-3-hand-weapons: slot switch, cooldowns, magazines, fire and melee out of step()

Status: ready (starts after PLAN-step-split-2-drive is merged)
Pair: normal
Backlog source: developer request in planning (split `step()` into phase functions, like the ski extraction); GUIDELINES "Architecture".
Concept sources: none (no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

Plan 3 of 5 (see `PLAN-step-split-1-contacts.md` "Series"). Same guard: a pure move, expressions verbatim and in their order, `kernel_identity_test` passes with the pinned hash, no `*_test.cc` edited in the move commits, bugs go into the hand-off.

## Goal

The hand's weapon rules (which slot is equipped, how slot cooldowns recover and gate a switch, magazines and reloads, the fire decision with spin-up and energy, and the melee swing or deploy) move into `hand_weapons.hpp` and `melee_step.hpp`, with their contract text.
`step()`'s combat half then reads: switch, melee, cooldowns, magazines, fire.

## Scope

- In: new `src/unbound/physics/hand_weapons.{hpp,cpp}` (`SlotsTick`, `takeSlotSwitch`, `decaySlotCooldowns`, `takeMagazines`, `FireTick`, `takeFire`) and `src/unbound/physics/melee_step.{hpp,cpp}` (`MeleeTick`, `takeMelee`); `step()` calls them; the contract text moves.
- Out:
  - `stepMagazine`, `MagazineTick`, `stepArm`, `ArmTick` stay declared in `physics_world.hpp` (tests include them there); moving them is a follow-up listed in `PLAN-step-split-5-action-ledger.md`.
  - The energy pool's regen and drain stay in `step()` until plan 4; this plan passes `new_energy` and `late_energy_spent` by pointer.
  - The arm pouch and railgun ammo decrement stay (plan 4); `takeFire` returns `railgun_rounds_spent`.
  - No folding of the late/in-time pattern (plan 5).

## Current state

At 8041898 (earlier plans shift the lines; the coder finds each block by its content):

- Slot switch (`physics_world.cpp:1409-1445`): `new_current_slot`, `new_switched_at`, `slot_switch_performed`, late and in-time `k_slot_switch` via `slotSwitchGate`, the decided `select_slot`; `slot_switch_triggered`.
- Melee (`1447-1527`): `melee_weapon`, `melee_spec`, `holdsToDeploy`, the decayed swing and cooldown, late/in-time `k_melee_swing` with `late_energy_spent`, the decided `melee_wants_to_swing && meleeGate`, `melee_commits`, `new_melee_deployed`, `melee_locks_other_weapons`, the energy payment loop on `new_energy`.
- Slot cooldowns (`1529-1552`): the passive decay of every slot (equipped full rate, others half) and the switch gate floor.
- Magazines (`1554-1606`): `reload_pressed`, `magazine_ticks` via `stepMagazine`, `manual_reload_started`, late and in-time `k_reload`.
- Fire (`1608-1700`): late `k_fire` (each pays energy, raises the slot cooldown, spends a round and railgun ammo), the `FireGateInputs`, the spin-up (`new_spin`), the in-time or decided fire, `fire_requested`, `fired_weapon`, `railgun_rounds_spent`, `new_magazine_rounds`, `new_magazine_reload_remaining`.
- Read later by `step()`: the slot, `switched_at`, `slot_switch_triggered` (action record), cooldowns, spin, magazine arrays (output); melee fields, `melee_commits`, `melee_locks_other_weapons` (arm); `fire_requested`, `fired_weapon`, `railgun_rounds_spent` (pouch, output); `manual_reload_started` (action record).
- Contract text in `physics_world.hpp` (`step()`'s `\detail`): "Melee commits on `input.melee_pressed` ..." through "... the next deploy needs a new press after the cooldown."; "A fire of a weapon with `weapon::fireEnergyCost > 0` ..." through "... overcharge does not block it."; "Every inventory slot's magazine ..." through "... `slot != prev.live.slots.current)`."; "Weapon switch gate: ..." through "... so they are not switch-gated either."; "Spin-up: ..." through "... (as they are not cooldown-gated)."

## Design

- New files in `:sim`; no new dependency edge (`action_gate.hpp`, `authored_actions.hpp`, `game/loadout.hpp`, `game/speed_lance.hpp`, `common/weapon/*`, `kinematics/weapon.hpp` are already deps).
- `step()` order after the move: `slots = takeSlotSwitch(prev, input, now, authored)` -> `melee = takeMelee(prev, input, held, slots.current, authored, &late_energy_spent, &new_energy)` -> `decaySlotCooldowns(prev, now, &slots)` -> `takeMagazines(prev, input, held, authored, &slots)` -> `fire = takeFire(prev, input, held, overcharged, melee.locks_weapons, &slots, authored, &late_energy_spent, &new_energy)`. The authored kinds keep today's order (slot switch, melee swing, reload, fire).
- `physics_world.hpp`: the moved paragraphs become "Hand weapons: `takeSlotSwitch`, `decaySlotCooldowns`, `takeMagazines`, `takeFire` (hand_weapons.hpp); melee: `takeMelee` (melee_step.hpp)."

### Public API sketch

```cpp
// src/unbound/physics/hand_weapons.hpp
// The hand's weapon slots for one tick, in the order step() runs them: the slot switch, the
// slots' cooldown recovery and switch gate, the magazines and reloads, and the fire decision.

/// \brief The slots' running state within one tick.
struct SlotsTick {
    /// The equipped slot after this tick's switches.
    std::uint8_t current = 0;
    std::optional<TickPoint> switched_at;
    /// A switch was performed this tick (also one away and back).
    bool switch_performed = false;
    /// `current != prev.live.slots.current`.
    bool switch_triggered = false;
    /// Every slot's cooldown: `prev`'s until `decaySlotCooldowns`, then decayed and gated.
    std::array<NanosecondI64, k_inventory_slot_count> cooldowns{};
    /// Every slot's magazine tick, set by `takeMagazines`.
    std::array<MagazineTick, k_inventory_slot_count> magazines{};
    /// A local reload press started the equipped slot's reload this tick.
    bool manual_reload_started = false;
};

/// \brief This tick's slot switches. [The switch half of "Weapon switch gate:" moves here: late
///   then in-time `k_slot_switch` through `slotSwitchGate` on the running slot, or the decided
///   `select_slot`; `switched_at` the latest performed tick (`now` when decided).] `cooldowns`
///   are `prev`'s. Takes and admits on `authored`.
[[nodiscard]] SlotsTick takeSlotSwitch(PlayerState const& prev, PlayerInputState const& input,
                                       TickPoint now, AuthoredActions& authored);

/// \brief Every slot's cooldown after this tick's recovery (the equipped slot one tick, every
///   other half a tick) and, when a switch was performed, the equipped slot raised to the rest of
///   `slotSwitchDuration(suit, weapons, current)` since `switched_at`. [The gate half of "Weapon
///   switch gate:" moves here.]
/// \pre `slots` from `takeSlotSwitch` of this tick. Pure apart from writing `*slots`.
void decaySlotCooldowns(PlayerState const& prev, TickPoint now, SlotsTick* slots);

/// \brief Every slot's magazine after `stepMagazine` from `prev`'s values (swapped in when it is
///   the new current slot and was not the previous), a local reload press (deciding steps only)
///   and the late and in-time `k_reload` actions. [The magazine paragraph moves here.]
/// \pre `slots` after `decaySlotCooldowns`. Takes and admits on `authored`.
void takeMagazines(PlayerState const& prev, PlayerInputState const& input, bool held,
                   AuthoredActions& authored, SlotsTick* slots);

/// \brief The fire decision's outcome.
struct FireTick {
    /// The equipped slot fires this tick (in time or decided).
    bool requested = false;
    /// The last weapon fired this tick (late or in time); `k_none` when none.
    weapon::WeaponType fired_weapon = weapon::WeaponType::k_none;
    /// Railgun rounds fired this tick, each spending one arm-pouch item.
    int railgun_rounds_spent = 0;
    /// The equipped weapon's spin after this tick.
    NanosecondI64 spin{};
    std::array<std::uint8_t, k_inventory_slot_count> magazine_rounds{};
    std::array<NanosecondI64, k_inventory_slot_count> magazine_reload_remaining{};
};

/// \brief Late fires, then the in-time or decided fire of the equipped slot.
/// \pre `slots` after `takeMagazines`.
/// \detail [The fire-energy paragraph and the "Spin-up:" paragraph move here, with the fire-gate
///   inputs: melee lock, arm-slot overcharge block, slot cooldown, railgun ammo, magazine,
///   spin, energy.] Each fire pays `weapon::fireEnergyCost` out of `*energy`, re-clamped to
///   `[0, suit energy]`; late fires also add it to `*late_energy_spent`. Writes the slot
///   cooldowns and late magazine spends into `*slots`. Takes and admits on `authored`.
[[nodiscard]] FireTick takeFire(PlayerState const& prev, PlayerInputState const& input, bool held,
                                bool overcharged, bool melee_locks_weapons, SlotsTick* slots,
                                AuthoredActions& authored, std::int32_t* late_energy_spent,
                                std::int32_t* energy);
```

```cpp
// src/unbound/physics/melee_step.hpp
// The melee weapon for one tick: the swing or the held deploy, its cooldown, latched angles and
// energy.

/// \brief The melee weapon after this tick.
struct MeleeTick {
    NanosecondI64 swing{};
    NanosecondI64 cooldown{};
    std::uint16_t swing_yaw = 0;
    std::int16_t swing_pitch = 0;
    /// Swings committed this tick (late and in time; 0 or 1 when deciding).
    int swings = 0;
    /// `swings > 0`.
    bool commits = false;
    /// The hold-to-deploy weapon is out after this tick.
    bool deployed = false;
    /// A swing is out or the weapon is deployed: the hand's fire and the arm's launch are locked.
    bool locks_weapons = false;
};

/// \brief This tick's melee. [The "Melee commits on ..." paragraph moves here, with the
///   hold-to-deploy rules.] Each committed swing pays `meleeOf(weapon).energy_cost` out of
///   `*energy`, re-clamped to `[0, suit energy]`, after the commit decisions; late swings add
///   the cost to `*late_energy_spent` when admitted. Takes and admits on `authored`.
[[nodiscard]] MeleeTick takeMelee(PlayerState const& prev, PlayerInputState const& input, bool held,
                                  std::uint8_t current_slot, AuthoredActions& authored,
                                  std::int32_t* late_energy_spent, std::int32_t* energy);
```

Bit identity: `tick_dt` and `dt_seconds` are recomputed inside each function from `k_physics_tick_ns` and `k_physics_tick` exactly as `step()` defines them; the cooldown decay keeps `static_cast<std::int64_t>(dt_seconds * 1e9 * reload_rate) * ns`; energy clamps run in today's order (melee payments, then late fires, then the in-time fire).

### Blast radius

| Changed header | Target | Reverse deps (of 1160) |
|---|---|---|
| `physics/hand_weapons.hpp`, `physics/melee_step.hpp` (new) | `//src/unbound/physics:sim` | 203 |
| `physics/physics_world.hpp` (doc only) | `//src/unbound/physics:types` | 210 |

Files: `hand_weapons.hpp/.cpp`, `melee_step.hpp/.cpp`, `physics_world.cpp`, `physics_world.hpp`, `physics/BUILD.bazel` (7), one module. About 70 coder turns.

### Derived data

- Kernel hash unchanged (the acceptance). Snapshot, replay, wire: none.
- The orchestrator updates "Where:" lines of `low-26-09-28-24-firing-follow-ups.md`, `low-26-10-19-13-late-action-back-dating.md` and `low-26-11-03-06-retune-coupled-tests.md` where they name this code in `physics_world.cpp`, and MAP's `:sim` header list.

## Acceptance criteria

1. The body of `step()` (`stepMagazine` itself stays defined in `physics_world.cpp`) no longer calls `slotSwitchGate`, `meleeGate`, `fireGate`, `stepMagazine`, `slotSwitchDuration`, `weaponSpinup`, `firingPropertiesForWeapon` or `holdsToDeploy` (grep).
2. The move commit edits no `*_test.cc`; `kernel_identity_test` and the existing `authored_actions_test.cc` pass unchanged; `tools/run_tests.sh` is green.
3. `hand_weapons.hpp` and `melee_step.hpp` carry the moved contract text; `step()`'s Doxygen names the functions.
4. The three merge-gate scripts pass.

## Test contract

New `hand_weapons_test.cc` and `melee_step_test.cc` (deciding steps through `AuthoredActions(nullptr, now, id)`; apply steps with small action lists):
- `takeSlotSwitch`: no select keeps the slot and `switched_at`; a select of an occupied slot switches and stamps `now`; a select of an empty slot is refused; late then in-time switches chain.
- `decaySlotCooldowns`: the equipped slot recovers twice as fast as the others; never below 0; after a switch the equipped slot's cooldown is at least the switch duration's remainder (relation to `slotSwitchDuration`).
- `takeMagazines`: a non-magazine weapon stays `{0, 0, can_fire}`; an empty magazine starts its reload on the following tick, not the firing one; a reload press on a full magazine starts nothing; a late reload back-dated past the full reload time completes and refills.
- `takeFire`: semi-auto fires on the press edge only, automatic while held; a melee lock, an empty magazine, a running cooldown, a spin below `weaponSpinup` and too little energy each refuse; the arm slot under overcharge refuses; a fire pays its energy cost once.
- `takeMelee`: commit on the melee press or on a fire press with the melee slot equipped; refused while cooling down or short of energy; angles latch on the commit tick; a hold-to-deploy weapon starts no swing and stays deployed while the deploy level holds; a held body never commits.
Must not be tested: tuning values (cooldowns, costs) as literals; derive from the tables.

No smoke scenario: behaviour unchanged; the suite and the kernel hash are the end-to-end check.

## Playtest steps

None: no behaviour change.

## Sequencing

1. Add `hand_weapons.hpp/.cpp` and `melee_step.hpp/.cpp` with the sketch's functions, bodies copied from `step()`; add to `:sim`. Nothing calls them yet. Commit.
2. Switch `step()` to the calls in the Design's order; move the contract text. `kernel_identity_test` must pass unchanged (a failure is fixed in the move, never re-pinned); no test edited. Commit "physics: hand weapons and melee out of step()".

Not in parallel with any plan that edits `physics_world.*` or `physics/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No premise: a pure move.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
