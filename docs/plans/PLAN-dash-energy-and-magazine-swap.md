# PLAN-dash-energy-and-magazine-swap: dash priced like jetting, and a swap-in cancels a partial reload

Status: ready
High pair: no
Backlog source: docs/backlog/NOW--list-of-minor-findings.md (items "dash balance" and "for magazine-based weapons: disrupt off-hand reload")
Concept sources: csvs/unbound - numbers - armors.csv rows ",energy,1000,2000,4000", ",energy-regen [per s],500,750,1000", ",energy/dash,300,800,3200"; csvs/unbound - movement.csv row ",direction + 2x jet,"dash in that direction (short burst, less energy-efficient but more punch)""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Two physics fixes from playtesting.

1. **Dash balance.** A dash costs its CSV energy and adds only a fixed fraction (0.9) of what jetting that much energy would add. It then pauses energy regen for as long as regen needs to earn that energy back. That makes the dash a short burst for course correction and dodging, never a cheaper way to move than jetting (movement.csv: "less energy-efficient but more punch").
2. **Magazine swap.** Switching back to a magazine weapon whose off-hand passive reload is running cancels that reload when rounds are left, so the player can fire at once. An empty magazine keeps reloading.

## Scope

- In:
  - `SuitEntity::dashImpulse()` becomes `k_dash_jet_efficiency * thrustAccel() * (dashEnergyCost() / energyDrainPerSecond()) s`.
  - New `SuitEntity::dashOverchargeNs()` = the time `energyRegenPerSecond()` needs to earn back `dashEnergyCost()`.
  - A dash sets the dasher's overcharge to `max(decayed remaining, dashOverchargeNs())`. The flat `k_overcharge_ns` no longer applies to dashes.
  - `stepMagazine` gains a `swapped_in` input. A swap-in with rounds left cancels a running reload that does not finish on this tick.
  - Doc and comment updates wherever the old dash numbers or "a dash sets `k_overcharge_ns`" are stated.
- Out:
  - Any change to the CSV dash costs, energy pools, regen or jet drain.
  - Any change to the shock-hit overcharge (`k_overcharge_ns` stays 1 s for shock hits and the shock lance).
  - A separate regen-pause timer (developer: "follow the general rule without bandaids"; overcharge IS the regen pause).
  - Bots dashing.
  - Cancelling the non-magazine per-slot cooldown (`slot_cooldown_remaining`) on swap.
  - Editing `maps/tutorial_source/tutorial.json` (human-edited in the map editor; see Playtest step 3).

## Current state

- `src/unbound/physics/suit.hpp`:
  - `SuitEntity::dashImpulse()` = `thrustAccel() * 1 s`: light 19.5, medium 13.0, heavy 11.1 m/s (PLAN-overcharge-state).
  - `energyDrainPerSecond()` = `k_shared_energy_drain_per_second` = 1000 for every suit.
  - Per-suit `dashEnergyCost()` 300/800/3200, `energyMax()` 1000/2000/4000, `energyRegenPerSecond()` 500/750/1000, all CSV.
- `src/unbound/physics/physics_world.cpp` `step()`:
  - `dash_triggered` (~l.712) requires `input.dash_pressed`, a held direction and `prev.energy >= suit.dashEnergyCost()`.
  - The impulse is applied at ~l.1003 and the cost deducted at ~l.1343.
  - Regen is skipped while `isOvercharged(prev)` (~l.1370).
  - `out.overcharge_remaining_ns = dash_triggered ? k_overcharge_ns : max(0, prev - tick_dt)` (~l.1722).
- `src/unbound/physics/shock.hpp` `k_overcharge_ns` = 1 s, documented as "from any source (a landing shock hit, or the dasher's own dash)".
- `src/unbound/physics/physics_world.hpp`:
  - `stepMagazine(spec, rounds, reload_remaining, equipped, reload_pressed, dt)` (~l.470), implemented at `physics_world.cpp` ~l.505.
  - Called per slot at ~l.1513 with `equipped = (i == new_current_slot)`.
  - An off-hand slot with `rounds < magazine` starts a reload that decays at half rate. Once equipped again, `can_fire` stays false until that reload finishes.
- Tests that pin the old dash behaviour:
  - `physics_world_test.cc` ~l.2934 and ~l.2969 expect `k_overcharge_ns` after a dash.
  - `replay_test.cc` `WallRideWorldReSimulatesIdentically` starts 3.4 m off-centre "so the stronger dash still reaches the wall" (ISSUES "Overcharge-state leftovers" (e)).
  - Tests comparing velocity against `LightSuit::dashImpulse() * 0.9` / `* 0.5` are relative and keep working.
- ISSUES touched: "Overcharge-state leftovers" (d) (light dash equals a disc jump) and (e) (replay test offset). Both are re-judged by this plan (see Sequencing step 4).

## Design

Modules: `physics` only (`:types` for `suit.hpp`, `:sim` for `physics_world.*`). No new files, no new BUILD edges, no wire change: `overcharge_remaining_ns` and `magazine_reload_remaining` already ride the wire.

### Dash numbers

- `k_dash_jet_efficiency = 0.9` in `suit.hpp`, next to the other `k_shared_*` constants. Developer decision 2026-09-22: it is the one knob to tune after playtest. Both formulas stay as they are.
- `dashImpulse()`:
  - Formula: `thrustAccel() * (k_dash_jet_efficiency * Derived::dashEnergyCost() / energyDrainPerSecond()) * s`.
  - Resulting values: light 0.9 × 19.5 × 0.3 = 5.27 m/s; medium 0.9 × 13.0 × 0.8 = 9.36 m/s; heavy 0.9 × 11.14 × 3.2 = 32.1 m/s. These are consequences, not test literals.
  - Remains `constexpr`.
- `dashOverchargeNs()`:
  - Formula: `(Derived::dashEnergyCost() * 1'000'000'000LL / Derived::energyRegenPerSecond()) * ns`, integer division (floor to the ns).
  - Values: light 0.6 s, medium 1.0667 s, heavy 3.2 s.
  - Add a `static_assert` in each concrete suit (or once in `SuitEntity` via a helper) that `energyRegenPerSecond() > 0`.
- Pool arithmetic, as a consequence: light affords 3 dashes from full (1000/300), medium 2 (2000/800), heavy 1 (4000/3200). Unchanged.

### `step()` changes (`physics_world.cpp`)

- The impulse line stays `new_v + dash_dir * suit.dashImpulse()`. Only the value changes.
- Overcharge:
  - Compute `decayed = max(0, prev.overcharge_remaining_ns - tick_dt)`.
  - Then `out.overcharge_remaining_ns = dash_triggered ? max(decayed, suit.dashOverchargeNs()) : decayed`.
  - A dash never shortens a longer overcharge that is already running. This replaces the old unconditional restart at `k_overcharge_ns`.
- Everything that reads `isOvercharged` is unchanged: regen skip, dead arm, refused arm-slot fire, flag drop. They now see a suit-dependent duration after a dash. The heavy's arm is inert for 3.2 s after a dash; that is intended (developer), and a playtest item.

### `stepMagazine` changes

- New parameter `bool swapped_in` after `equipped`.
- The step() call site passes `swapped_in = (i == new_current_slot) && (i != prev.current_slot)`.
- Order inside the function:
  1. Decay as today (rate 1.0 when equipped).
  2. A reload that reaches 0 this tick refills as today.
  3. If `swapped_in && next_rounds > 0 && decayed_reload > 0`, the reload is cancelled: `next_reload = 0`, rounds unchanged.
  4. The existing start rules run on the result. So a `reload_pressed` on the swap-in tick with a partial magazine starts a fresh full reload, exactly like a press with no reload running.
- `swapped_in` with `rounds == 0` changes nothing: the reload keeps running at the equipped rate.

### Public API sketch

```cpp
// src/unbound/physics/suit.hpp

/// \brief Fraction of the velocity change jetting the same energy would add that a dash adds
///   (developer decision 2026-09-22, the single tuning knob of the dash balance). Below 1, so a
///   dash is never more energy-efficient than jetting (csvs/unbound - movement.csv: "less
///   energy-efficient but more punch").
inline constexpr double k_dash_jet_efficiency = 0.9;

// in SuitEntity<Derived>:

/// \brief The dash's instant velocity change: `k_dash_jet_efficiency` times what jetting for
///   `dashEnergyCost()` energy would add, i.e. `thrustAccel() * (k_dash_jet_efficiency *
///   dashEnergyCost() / energyDrainPerSecond()) s`.
/// \detail Jetting drains `energyDrainPerSecond()` per second at `thrustAccel()`, so
///   `dashEnergyCost() / energyDrainPerSecond()` seconds of jetting cost exactly one dash's energy;
///   the dash delivers that velocity change instantly, scaled down by the efficiency. Strictly
///   increasing in `dashEnergyCost()` and in `thrustAccel()`.
static constexpr Speed dashImpulse();

/// \brief How long a dash overcharges its own agent: the time `energyRegenPerSecond()` needs to
///   regenerate `dashEnergyCost()`, `dashEnergyCost() * 1e9 / energyRegenPerSecond()` ns, floored
///   to the nanosecond.
/// \pre `Derived::energyRegenPerSecond() > 0` (static_assert).
/// \detail Overcharge suspends regen (see `PlayerState::overcharge_remaining_ns`), so a dash's
///   full price is its cost plus the regen it forgoes for this long.
static constexpr NanosecondI64 dashOverchargeNs();
```

```cpp
// src/unbound/physics/physics_world.hpp

/// \brief One slot's magazine tick (pure, PLAN-impaler): the decayed reload timer (rate 1.0 when
///   `equipped`, 0.5 otherwise), the refilled rounds when it reaches 0, and a fresh
///   `spec.magazine_reload` when a reload starts: `rounds == 0`, or `!equipped && rounds <
///   spec.magazine`, or `equipped && reload_pressed && rounds < spec.magazine` -- only while no
///   reload is running. `can_fire` is `rounds > 0 && reload_remaining == 0` AFTER those updates. A
///   row with `spec.magazine == 0` returns `{0, 0 * ns, true}` regardless of the other inputs.
/// \detail `swapped_in` (the slot became the equipped one this tick): a reload still running
///   after this tick's decay is CANCELLED when rounds are left (`rounds > 0`): the timer drops
///   to 0, the rounds stay as they are, and `can_fire` is true unless the start rules above then
///   start a fresh reload (`reload_pressed` on this same tick with a partial magazine does). An
///   empty magazine (`rounds == 0`) keeps reloading, now at the equipped rate. A reload that
///   reaches 0 on the swap-in tick itself completes and refills as usual. `swapped_in` with no
///   reload running changes nothing.
/// \pre `dt > 0`; `reload_remaining >= 0`; `rounds <= spec.magazine`; `swapped_in` implies
///   `equipped`.
[[nodiscard]] MagazineTick stepMagazine(WeaponSpec const& spec, std::uint8_t rounds,
                                        NanosecondI64 reload_remaining, bool equipped,
                                        bool swapped_in, bool reload_pressed, NanosecondI64 dt);
```

`step()` Doxygen (`physics_world.hpp` ~l.127-130): replace the dash sentence with "A triggered dash sets this tick's own `out.overcharge_remaining_ns` to the larger of the decayed remaining time and `suit.dashOverchargeNs()` -- a dash never shortens a longer overcharge already running." Add one sentence: "The magazine tick receives `swapped_in = (slot == new_current_slot && slot != prev.current_slot)`."

`PlayerState::overcharge_remaining_ns` doc (`state.hpp` ~l.370): the dash branch reads "or the agent's OWN dash, which raises it to at least the suit's `dashOverchargeNs()` (never lowering it)". `shock.hpp` `k_overcharge_ns`: "How long a shock hit (grenade payload or shock lance) overcharges its target"; drop "or the dasher's own dash".

## Acceptance criteria

1. For each of the three suits, `dashImpulse() == k_dash_jet_efficiency * thrustAccel() * dashEnergyCost() / energyDrainPerSecond() s`.
2. For each suit, `dashImpulse()` is strictly less than `thrustAccel() * (dashEnergyCost() / energyDrainPerSecond()) s`, the velocity change jetting the same energy adds.
3. For each suit, `dashOverchargeNs() * energyRegenPerSecond()` equals `dashEnergyCost() * 1 s`, within 1 ns per unit of regen from the floor.
4. For each suit: a dash from rest, in the air, with full energy, raises horizontal speed by `dashImpulse()` within the existing tolerance; costs exactly `dashEnergyCost()`; and leaves `overcharge_remaining_ns == dashOverchargeNs()`.
5. For each suit, no energy regenerates while that overcharge runs out. Regen resumes on the first tick whose `prev` is no longer overcharged.
6. A dash while a longer overcharge is running leaves the decayed longer value, not the dash's.
7. A shock hit still sets `max(remaining, k_overcharge_ns)`. The shock tests stay green unchanged.
8. `stepMagazine` with `swapped_in`, `rounds > 0` and a reload that does not finish this tick returns `{rounds, 0, true}`. With `rounds == 0` it keeps reloading at the equipped rate. A reload finishing on the swap-in tick refills.
9. In `step()`, switching back to a partially spent magazine weapon (impaler and pistol rows) whose passive reload is running no longer blocks firing on the magazine: the next fire press fires as soon as the unchanged slot-cooldown and swap rules allow it, without waiting for the passive reload to finish.
10. Staying on the same slot never cancels a running reload, including a manual (R) reload.
11. `bazel test //...` is green. `replay_test` still pins determinism: the wall-ride scene may change its start offset but must still reach the wall.
12. No stale "1 s of jetting", "19.5 m/s" or "a dash sets k_overcharge_ns" statement remains in `physics/` headers or comments. Check with `grep -rn "k_overcharge_ns\|dashImpulse" src/unbound/physics`.

## Test contract

- `dashImpulse()` / `dashOverchargeNs()` (`suit_test.cc`), for each suit:
  - Assert the two relations in criteria 1 to 3.
  - Assert monotonicity across suits only where it follows from the formula: a larger `dashEnergyCost / energyRegenPerSecond` gives a larger `dashOverchargeNs`.
  - Do not pin 5.27/9.36/32.1 m/s, 0.6/1.07/3.2 s or the value of `k_dash_jet_efficiency`. Express expectations through the accessors and the constant.
- `step()` dash (`physics_world_test.cc`):
  - Per suit (typed or looped over the three), cover criteria 4 to 6: energy delta, overcharge value, no regen for `dashOverchargeNs()` worth of ticks, regen on the tick after.
  - Boundary: the last overcharged tick versus the first free tick, via `dashOverchargeNs() / k_physics_tick_ns`.
  - Precondition class: a dash request with energy below `dashEnergyCost()` does nothing. This already exists; keep it.
  - Update the two tests that expect `k_overcharge_ns` after a dash to expect `suit.dashOverchargeNs()`.
- `stepMagazine` classes (`physics_world_test.cc`, `StepMagazineTest`):
  - (a) `swapped_in`, partial rounds, reload running, not finishing → cancelled, can fire.
  - (b) `swapped_in`, `rounds == 0` → reload continues at rate 1.0.
  - (c) `swapped_in`, reload reaches 0 this tick → refilled to `spec.magazine`.
  - (d) `swapped_in`, no reload running → identical to `swapped_in = false`.
  - (e) `swapped_in` + `reload_pressed`, partial → fresh `spec.magazine_reload`.
  - (f) `spec.magazine == 0` → `{0, 0, true}` regardless.
  - Undefined: `swapped_in && !equipped` (\pre). Do not test.
  - Existing tests get `swapped_in = false` and must otherwise stay unchanged.
- Integration (`StepMagazineIntegrationTest`):
  - Criterion 9 for the impaler and the pistol: fire part of a magazine, switch away until the passive reload is running, switch back, fire.
  - Criterion 10: an R reload on the equipped slot runs to completion.
- Smoke:
  - Light suit in air, full energy. Dash three times with enough ticks between them for the edges.
  - The fourth request fails (energy below cost, regen suppressed).
  - After the overcharge expires, energy starts rising.
- Must not be tested: the literal efficiency, literal m/s or seconds, the heavy's arm-inert duration as a number.

## Playtest steps

1. **Dash feel, each suit** (`./play`, testbed, first person, roam). Light: dash three times in a row from full energy; the fourth does not fire. Medium: two. Heavy: one.
   - Correct: each dash is a short, clearly weaker burst than before (light ~5 m/s), useful for a dodge. Energy does not start refilling until roughly 0.6 s (light) / 1.1 s (medium) / 3.2 s (heavy) after the dash. The HUD energy bar holds flat for that time.
   - Wrong: a dash still out-launches a disc jump (light), or energy refills right after a dash.
   - Over-corrected: the light dash is too weak to sidestep a disc at 20 m. Judge only the knob `k_dash_jet_efficiency`.
2. **Heavy dash** (heavy, open ground, dash forward and dash up).
   - Correct: a big one-shot lunge (~32 m/s) that drag bleeds off within a second or two. The arm stays dead for about 3 s: no grenade throw, and a carried flag drops.
   - Judge whether the speed and the dead time are acceptable. The developer tunes only `k_dash_jet_efficiency`, not the formulas.
3. **Tutorial dash wall** (`./play` into the tutorial; the course uses the light suit). At phase `p_dash` ("Dash over the wall"), clear the wall with a dash (upward or forward + up, jump first if needed).
   - If the weaker light dash can no longer clear it, the map needs a lower wall. That is a map-editor change for the developer, filed as an ISSUES entry, not a code change.
4. **Magazine swap-in** (light, loadout with pistol in position 1 and impaler S in position 2).
   - Fire 3 pistol rounds. Switch to the impaler for ~0.3 s (the pistol's passive reload starts). Switch back and fire at once. Correct: it fires, and the HUD pips show 9 of 12.
   - Empty the pistol, switch away and back. Correct: it is still reloading and fires only once the reload bar completes.
   - Wrong: a reload bar blocks the partial magazine after the swap-back.

## Sequencing

Each step builds and tests green on its own.

1. `suit.hpp`: add `k_dash_jet_efficiency`, change `dashImpulse()`, add `dashOverchargeNs()` + static_assert, update Doxygen. Adjust `suit_test.cc`. Build and test: dash-velocity tests in `physics_world_test` stay green (relative tolerances). Fix `replay_test` WallRide's start offset if it no longer reaches the wall, keeping its assertion.
2. `physics_world.cpp`: dash overcharge rule. Update `physics_world.hpp`, `state.hpp` and `shock.hpp` docs. Update the two `k_overcharge_ns`-after-dash tests. Add the per-suit tests.
3. `stepMagazine`: new parameter, logic, call site, Doxygen. Existing tests get `false`. Add the new classes and integration tests.
4. Comment sweep (criterion 12): `projectile.hpp` ~l.246-250 (dash numbers in the knockback note), `suit.hpp`, `physics_world.cpp`. In the report, state whether ISSUES "Overcharge-state leftovers" (d) (light dash ≈ disc jump) and (e) (replay offset) are now resolved. The orchestrator edits ISSUES.

No parallel constraint (plans run consecutively tonight). Run this plan before PLAN-hud-overcharge-ring-and-minimap-fov, whose ring makes the new overcharge durations visible.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (CSV rows, developer decision 2026-09-22 for 0.9 and the regen-pause rule).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold: `stepWorld` stays pure. The dash duration is integer ns from integer CSV values, and time stays affine (a duration is added to a duration, never to a timestamp).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
