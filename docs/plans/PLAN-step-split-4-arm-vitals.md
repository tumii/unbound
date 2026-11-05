# PLAN-step-split-4-arm-vitals: energy, shield, overcharge, arm pouch and arm out of step()

Status: ready (starts after PLAN-step-split-3-hand-weapons is merged)
Pair: normal
Backlog source: developer request in planning (split `step()` into phase functions, like the ski extraction); GUIDELINES "Architecture".
Concept sources: none (no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

Plan 4 of 5 (see `PLAN-step-split-1-contacts.md` "Series"). Same guard: a pure move, expressions verbatim and in their order, `kernel_identity_test` passes with the pinned hash, no `*_test.cc` edited in the move commits, bugs go into the hand-off. After this plan `step()` holds only the phase order, the held-body override, the output assembly, the debug and presentation samples and the action record.

## Goal

The agent's vitals (energy pool with jet and lock drain and regen, shield regen, overcharge) and its arm (pouch refill, charge, launch, grapple cast and cut, throw, the overcharge refund, the grapple's carried state) move into `vitals_step.hpp` and `arm_step.hpp`, with their contract text.

## Scope

- In: new `src/unbound/physics/vitals_step.{hpp,cpp}` (`EnergyTick`, `stepEnergy`, `stepShield`, `overchargeAfter`) and `src/unbound/physics/arm_step.{hpp,cpp}` (`PouchTick`, `refillPouch`, `ArmStep`, `takeArm`, `carriedGrapple`); `step()` calls them; the contract text moves.
- Out:
  - `stepArm`/`ArmTick` and `shieldRegenRateHpPerSecond` stay declared in `physics_world.hpp` (tests include them there); follow-up in plan 5's list.
  - The output assembly, the held override, the debug and presentation samples and the action record stay in `step()`.
  - No folding of the late/in-time pattern (plan 5).

## Current state

At 8041898 (earlier plans shift the lines; the coder finds each block by its content):

- Energy (`physics_world.cpp:1337-1371`): `new_energy` from `prev`, minus `dash_energy_cost * dashes.size()`; jetting: the jet milli-accumulator `jet_drain_millis`; not jetting: `lock_millis_for(lock_assist_applied)`, `lock_assist_engaged = lock_millis_for(lock_assist_wanted) > 0`, regen unless `isOvercharged(prev)` or the assist is engaged, the lock milli-accumulator `ski_lock_drain_millis`; clamp to `[0, suit energy]`. After the ski plans the two assist speeds come from `SkiHold`.
- Shield (`1373-1407`): the regen gate on `last_damage`, `shieldRegenRateHpPerSecond`, clamp, `new_shield`.
- Pouch (`1702-1735`): `full_capacity`, `pouch_tied_to_placed`, `refill_capacity` with `live_owned_placed_count`, the sequential refill, the railgun decrement by `railgun_rounds_spent`.
- Arm (`1737-1855`): `grapple_out`, cut requests (late/in-time `k_grapple_cut`, `cut_lag`), `grapple_cut`, `release_kind`, the late arm sequence (`k_arm_commit` with the release kind), in-time commit and release, `stepArm`, `arm_committed`, `in_time_launch`, `arm_launched`, `arm_launches_grapple`, `throw_refunded` (`armThrowRefunded`), `arm_releases_this_tick` with late and in-time `k_arm_throw` (`// ISSUE 26-11-03-22`).
- Output (`1937-1967`): the arm's charge and cooldown (refund, cut floor), the overcharge decay with dashes, `arm.items_ready` with the refund, the grapple carry (`remaining_ns` decay, cut or finished retract clears it, `anchor` kept).
- Contract text in `physics_world.hpp`: "Shield regen (shieldRegenRateHpPerSecond) gates on ..." through "... at whatever value it started at."; "With `prev.live.arm.item == k_grapple` and `prev.live.grapple.phase` ..." through "... (its fields cleared as for a cut, `anchor` kept)."; "Every overcharge gate below reads `isOvercharged(prev)` ..." through "... one tick sooner than these prev-based gates."; "A triggered dash (`dash_triggered`, ..." through "... never shortens a longer overcharge already running."; rule 13 "Energy: ..." of the ski-and-movement list; the `live_owned_placed_count` paragraph of the eight-argument overload.

## Design

- New files in `:sim`; no new dependency edge.
- `step()` order after the move: (after the ski end) `energy = stepEnergy(prev, dashes.size(), jetting, ski_hold.assist_applied, ski_hold.assist_wanted)`, `new_energy = energy.energy` -> `new_shield = stepShield(prev, now)` -> plan 3's switch, melee, cooldowns, magazines, fire (mutating `new_energy`) -> `pouch = refillPouch(prev, live_owned_placed_count, fire.railgun_rounds_spent)` -> `arm = takeArm(prev, input, held, overcharged, melee.locks_weapons, pouch, authored)` -> output: `out.live.arm.charge_ns = arm.charge`, `cooldown_remaining = arm.cooldown`, `items_ready = arm.items_ready`, `refill_remaining_ns = pouch.refill_remaining`, `overcharge_remaining_ns = overchargeAfter(prev, dashes, authored)`, `out.live.grapple = carriedGrapple(prev, arm.grapple_cut)`. The authored kinds keep today's order (grapple cut, the arm sequence, arm throw, all after fire).
- `physics_world.hpp`: the moved paragraphs become "Energy and shield: `stepEnergy`, `stepShield`, `overchargeAfter` (vitals_step.hpp). Arm and grapple: `refillPouch`, `takeArm`, `carriedGrapple` (arm_step.hpp). Every overcharge gate reads `isOvercharged(prev)`, so a tick is wholly overcharged or not."

### Public API sketch

```cpp
// src/unbound/physics/vitals_step.hpp
// An agent's vitals for one tick: the energy pool (dash cost, jet drain, lock drain, regen), the
// shield's regen and the overcharge timer.

/// \brief The energy pool and its milli-energy remainders after this tick's drain and regen.
struct EnergyTick {
    std::int32_t energy = 0;
    std::int32_t jet_drain_millis = 0;
    std::int32_t ski_lock_drain_millis = 0;
};

/// \brief The pool after the dash costs, the jet or lock drain and the regen. [Rule 13 and the
///   dash-cost half of "A triggered dash ..." move here.] Regen runs only on a tick that is not
///   jetting, whose `prev` is not overcharged and on which the lock assist is not wanted (its
///   fully funded share would cost energy). Clamped to `[0, suit energy]`. Later phases of the
///   same tick (melee, fire) pay out of the returned pool. Pure.
[[nodiscard]] EnergyTick stepEnergy(PlayerState const& prev, std::size_t dash_count, bool jetting,
                                    Speed lock_assist_applied, Speed lock_assist_wanted);

/// \brief The shield after this tick's regen. [The "Shield regen ..." paragraph moves here: the
///   gate measures `now - 1 tick` against `last_damage`, a never-damaged agent's gate is open
///   since tick 0.] Clamped to `[0, k_shield_max_hitpoints]`, truncated to whole hitpoints. Pure.
[[nodiscard]] std::int32_t stepShield(PlayerState const& prev, TickPoint now);

/// \brief The overcharge timer after this tick: `prev`'s decayed by one tick (floored at 0),
///   raised by each dash to `dashOverchargeNs(suit) - lag` (`authored.lagOf`, 0 for a decided
///   dash); a dash never shortens a longer overcharge already running. Pure.
[[nodiscard]] NanosecondI64 overchargeAfter(PlayerState const& prev,
                                            std::span<AgentAction const> dashes,
                                            AuthoredActions const& authored);
```

```cpp
// src/unbound/physics/arm_step.hpp
// The arm for one tick: the pouch refill, the charge and launch through stepArm, the grapple's
// cast and cut, the throw release and its overcharge refund, and the grapple's carried state.

/// \brief The pouch after this tick's refill and railgun spend.
struct PouchTick {
    std::uint8_t items_ready = 0;
    NanosecondI64 refill_remaining{};
    /// `armCapacity(suit, prev arm item)`.
    std::uint8_t full_capacity = 0;
};

/// \brief One sequential refill step toward the capacity, then one item spent per railgun round.
///   [The pouch comment's rule and the `live_owned_placed_count` paragraph move here: a pouch
///   tied to placed items (mines, marker turrets) refills toward `full_capacity -
///   live_owned_placed_count`, floored at 0.] Pure.
[[nodiscard]] PouchTick refillPouch(PlayerState const& prev, std::uint8_t live_owned_placed_count,
                                    int railgun_rounds_spent);

/// \brief The arm's outcome this tick.
struct ArmStep {
    /// `grappleCutGate(prev)`: a grapple is flying or attached.
    bool grapple_out = false;
    bool grapple_cut = false;
    NanosecondI64 cut_lag{};
    /// `stepArm`'s result on the running arm state.
    ArmTick tick;
    /// The in-time commit started a charge.
    bool committed = false;
    /// A launch happened (late or in time).
    bool launched = false;
    /// The launch casts the grapple.
    bool launches_grapple = false;
    bool throw_refunded = false;
    /// The thrown object leaves the hand this tick.
    bool releases = false;
    /// The arm's stored fields for this tick's output.
    NanosecondI64 charge{};
    NanosecondI64 cooldown{};
    std::uint8_t items_ready = 0;
};

/// \brief This tick's arm. [The grapple-cut paragraph and the arm half of the overcharge
///   paragraph move here, with the in-code rules: the late arm sequence before `stepArm`, the cut
///   consuming the throw key, the release on the throw swing's crossing, the refund.] `charge` is
///   0 on a cut tick; `cooldown` is 0 on a refund tick and `max(stepped, grapple cooldown -
///   cut_lag)` on a cut tick; `items_ready` gains the refunded item, capped at `full_capacity`.
///   Takes and admits on `authored`.
[[nodiscard]] ArmStep takeArm(PlayerState const& prev, PlayerInputState const& input, bool held,
                              bool overcharged, bool melee_locks_weapons, PouchTick const& pouch,
                              AuthoredActions& authored);

/// \brief The grapple carried into this tick's output: `prev`'s, with `remaining_ns` decayed by a
///   tick (floored at 0) while flying or retracting; cleared (`AgentGrapple{}`, `anchor` kept) on
///   a cut or when a retract reaches 0. Pure.
[[nodiscard]] AgentGrapple carriedGrapple(PlayerState const& prev, bool grapple_cut);
```

Bit identity: `stepEnergy` keeps `lock_millis_for` and the `llround` expressions verbatim with `dt_seconds = k_physics_tick.numerical_value_in(s)`; `takeArm` evaluates `takeLate(k_arm_commit, release_kind)` before the two `takeInTime` calls, as today.

### Blast radius

| Changed header | Target | Reverse deps (of 1160) |
|---|---|---|
| `physics/vitals_step.hpp`, `physics/arm_step.hpp` (new) | `//src/unbound/physics:sim` | 203 |
| `physics/physics_world.hpp` (doc only) | `//src/unbound/physics:types` | 210 |

Files: `vitals_step.hpp/.cpp`, `arm_step.hpp/.cpp`, `physics_world.cpp`, `physics_world.hpp`, `physics/BUILD.bazel` (7), one module. About 70 coder turns.

### Derived data

- Kernel hash unchanged (the acceptance). Snapshot, replay, wire: none.
- `// ISSUE 26-11-03-22` moves into `arm_step.cpp`. The orchestrator updates "Where:" lines of `nit-26-11-03-22-overcharge-refund-leftovers.md`, `low-26-09-04-00-arm-row-and-pip-rows.md` and `nit-26-09-15-09-carrier-gripper-arm-nits.md` where they name this code in `physics_world.cpp`, and MAP's `:sim` header list.

## Acceptance criteria

1. The body of `step()` (`stepArm` and `shieldRegenRateHpPerSecond` themselves stay defined in `physics_world.cpp`) no longer calls `shieldRegenRateHpPerSecond`, `stepArm`, `grappleCutGate`, `armThrowGate`, `armThrowRefunded`, `armCapacity`, `armReloadNs`, `armSpinupNs`, `armFireCooldownNs` or `dashOverchargeNs`, and holds no milli-energy accumulator arithmetic (grep).
2. The move commit edits no `*_test.cc`; `kernel_identity_test` and `authored_actions_test.cc` pass unchanged; `tools/run_tests.sh` is green.
3. `vitals_step.hpp` and `arm_step.hpp` carry the moved contract text; `step()`'s Doxygen names the functions and keeps the one overcharge sentence.
4. `step()`'s body consists of the phase calls, the held override, the output assembly, the debug and presentation samples and the action record (reviewer reads it).
5. The three merge-gate scripts pass.

## Test contract

New `vitals_step_test.cc` and `arm_step_test.cc`:
- `stepEnergy`: a jetting tick drains and never regenerates; an idle tick regenerates; an overcharged `prev` does not regenerate; a wanted lock assist blocks regen even when unfunded; the result stays in `[0, suit energy]`; the milli remainders stay in `[0, 1000)`; each dash costs `dash_energy_cost`.
- `stepShield`: never damaged regenerates from tick 0; within `k_shield_regen_delay` of the last damage nothing; after it, positive; capped at `k_shield_max_hitpoints`.
- `overchargeAfter`: no dash decays by one tick to 0; a dash raises to `dashOverchargeNs`; a longer running overcharge is kept.
- `refillPouch`: a full pouch has no refill running; a short one starts a countdown, then gains one item when it runs out; a tied pouch counts placed items against the capacity; railgun rounds spend items, never below 0.
- `takeArm`: a throw-key press on an idle arm with an item commits; an empty pouch never commits; overcharge forces no commit and cancels a running charge; a throw key with a grapple out cuts (charge 0, cooldown at least the grapple cooldown) and does not commit; the refund tick returns the item and clears the cooldown.
- `carriedGrapple`: an idle grapple carries unchanged; flying decays `remaining_ns`; a cut clears all but `anchor`.
Must not be tested: tuning values as literals.

No smoke scenario: behaviour unchanged; the suite and the kernel hash are the end-to-end check.

## Playtest steps

None: no behaviour change.

## Sequencing

1. Add `vitals_step.hpp/.cpp` and `arm_step.hpp/.cpp` with the sketch's functions, bodies copied from `step()`; add to `:sim`. Nothing calls them yet. Commit.
2. Switch `step()` to the calls in the Design's order; move the contract text and the issue link. `kernel_identity_test` must pass unchanged (a failure is fixed in the move, never re-pinned); no test edited. Commit "physics: vitals and arm out of step()".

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
