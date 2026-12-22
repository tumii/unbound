# PLAN-energy-remainder: the medium suit regenerates its full 750 per second

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; `docs/reports/2026-12-22-physics-review.md` E5, piece PX-2 of `PLAN-RUNWAY-physics-exact.md`
Concept sources: `guidance/unbound - numbers - armors.csv` row "energy-regen [per s],500,750,1000"; `guidance/deviation-shield-regen-slope.md` (the shield stays as it is)
Owner of the plan: planner + developer.

## Goal

750 energy per second is 7.5 per tick, and `stepEnergy` cuts it to 7, so the medium suit regenerates 700.
After this plan it regenerates 750. Light and heavy, whose per-tick gain is whole, stay bit-identical.
The shield loses fractions the same way, but was tuned by feel: it keeps its behaviour and the code says so.

## Scope

- In: the regeneration branch of `stepEnergy`; the meaning of `jet_drain_millis`; comments on the shield.
- Out: the shield's behaviour, the deployables' shield, `ski_lock_drain_millis`, the suit rows, `guidance/` (human-owned).

## Current state

- `src/unbound/physics/vitals_step.cpp` `stepEnergy`: when not jetting, `new_energy += static_cast<std::int32_t>(row.energy_regen_per_second * dt_seconds)`, unless overcharged, buckler up, or a lock assist is wanted.
- `BodyState::jet_drain_millis` (`unbound/state/agent.hpp:106`) carries the jet drain's sub-unit remainder in thousandths, in [0, 1000). It is energy already owed: the true pool is `energy - jet_drain_millis / 1000`. It is serialized for the owner and zeroed for other viewers (`publicAgentView`).
- `stepShield` truncates the shield to whole hitpoints every tick. Rates below 100 hp/s add nothing, so an empty shield starts to rise about 2.4 s after the 3 s delay and is full about 3.9 s after it. `shieldRegenRateHpPerSecond` (`physics_world.hpp:337`) says "refills in ~3.5s".

## Design

Regeneration pays the debt in `jet_drain_millis` first. In the not-jetting branch, when regeneration is allowed:

```
gain_millis = llround(row.energy_regen_per_second * dt_seconds * 1000)     // 5000, 7500, 10000
owed        = jet_drain_millis - gain_millis
if owed < 0:
    whole       = (-owed + 999) / 1000                                     // integer division
    new_energy += whole
    owed       += whole * 1000                                             // back in [0, 1000)
if new_energy > row.energy:  new_jet_drain_millis = the value before this tick
else:                        new_jet_drain_millis = owed
```

- The last rule keeps a full pool still: without it an idle medium at full energy would flip the field every tick and send it in every snapshot delta.
- With a whole per-tick gain, `owed` returns to the value it had, so light and heavy get exactly today's numbers.
- The dash cost is taken before and the lock drain after, as today. The final clamp to [0, row.energy] stays.
- Checked by a standalone model: from empty, 100 ticks give 500, 750 and 1000; the medium fills in 267 ticks instead of 286.

No new field, no wire layout change, no snapshot version bump.

### Public API sketch

`stepEnergy`, step 3 of its `\detail`, the regeneration sentence becomes:

```cpp
///   Regen, `llround(row.energy_regen_per_second * tick * 1000)` milli-energy, is added unless
///   `isOvercharged(prev)`, `bucklerUp(prev)` (...unchanged...) or the lock cost of
///   `lock_assist_wanted` is positive (...unchanged...). It first pays what `jet_drain_millis` owes;
///   the pool then gains whole units, rounded up, and `jet_drain_millis` holds what that rounding
///   advanced, so over any run of regenerating ticks the pool gains the suit's rate exactly. When
///   the tick's gain would lift the pool above `row.energy`, `jet_drain_millis` keeps `prev`'s
///   value. When regen does not run, `jet_drain_millis` carries unchanged.
```

`EnergyTick::jet_drain_millis` keeps its text. `BodyState::jet_drain_millis` in `unbound/state/agent.hpp`:

```cpp
/// Energy the pool still owes, in thousandths of a unit ([0,1000)): the remainder of the jet drain
/// and of a fractional per-tick regen (`stepEnergy`, physics/vitals_step.hpp). Its own accumulator
/// beside `ski_lock_drain_millis`, so the pool reaches exactly 0 -- the zero the
/// initiate/continue split of `jetEngaged` (physics/agent_drive.hpp) relies on.
```

`stepShield`, added to `\detail`:

```cpp
///   The truncation runs every tick and nothing carries it, on purpose (the pace is tuned by
///   feel): a rate under 100 hp/s adds nothing, so an empty shield starts to rise about 2.4 s
///   after the gate opens and is full about 3.9 s after it.
```

`shieldRegenRateHpPerSecond`: replace "an empty shield refills in ~3.5s" by "integrated exactly an empty shield would refill in about 3.75 s; `stepShield` and `stepDeployableShield` cut each tick's gain to whole hitpoints, which makes it about 3.9 s".

### Blast radius

`unbound/state/agent.hpp` (966 dependents) changes in a comment only: its own commit. `physics:sim` 432 dependents.
Four files plus the kernel hash; one module; roughly 25 coder turns.

### Derived data

- Kernel hashes: both scenarios carry medium suits, so `k_kernel_identity_hash` and `k_ski_lock_identity_hash` move when one of them regenerates below its cap. Re-pin only what moved and name the cause in the commit message.
- Snapshot version: unchanged. Recorded routes (`routes/`): all light, unchanged. Replays with a medium suit: a new game version is cut at the branch end.
- `docs/STATUS.md`'s hash lines: the orchestrator, at the merge.

## Acceptance criteria

- From an empty pool, 100 idle ticks give every suit exactly `min(row.energy, row.energy_regen_per_second)`.
- For a suit whose regeneration per tick is whole, an idle tick leaves `jet_drain_millis` unchanged and adds that whole amount.
- A full idle pool stays at `row.energy` with an unchanged `jet_drain_millis`.
- `jet_drain_millis` stays in [0, 1000) for every input that starts there.
- `stepShield`'s code is unchanged; the comments above are in place.
- The commit that re-pins a hash names this change as its cause.

## Test contract

`stepEnergy`, for every suit row, relations only (never 750 or 7.5 as literals):
- A second of idle ticks from 0 gains the row's rate, capped at the row's energy; the same from a start remainder of 1, 500 and 999, to within one unit.
- Conservation: over N regenerating ticks below the cap, `energy * 1000 - jet_drain_millis` grows by exactly N times the milli gain.
- Alternating jet and idle ticks keep `energy * 1000 - jet_drain_millis` equal to the sum of gains and drains while the pool stays inside (0, row.energy).
- At the cap: pool and remainder unchanged over many ticks, for start remainders 0 and 500.
- Blocked regeneration (overcharged, buckler up, lock assist wanted): pool and remainder unchanged.
- An empty pool while jetting still reaches exactly 0.

`vitals_step_test.cc` runs on the light suit (`k_suit`), so its existing cases pass unchanged; the new cases loop over every suit. Two tests compute a truncated per-tick gain for every suit and may need one unit more for the medium: `physics_world_test.cc:3713` and `authored_actions_test.cc:724`.
Smoke: a medium agent through `stepWorld` on a flat floor, idle from an empty pool for one second, ends with the row's rate.
Do not test: the shield's exact timing beyond what the existing tests assert.

## Playtest steps

None: the rate is asserted by tests, and 7 % more regeneration on one suit is not something a step can judge.

## Sequencing

1. The comment in `unbound/state/agent.hpp`.
2. `stepEnergy` with its Doxygen, and the re-pinned hash in the same commit if it moved.
3. The shield comments.

## Open questions

None.
