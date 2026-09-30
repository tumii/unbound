# PLAN-flag-unearth-cost: a blast nudges a planted flag instead of catapulting it

Status: ready
High pair: no
Backlog source: none; developer request in the planning session 2026-09-30: "flag unearthing now works but it still does not subtract the unearthing force from the vertical momentum (you shoot it with the disclauncher S and it flies high up -> should only move up a bit." Decision in the same session: "Threshold 15 and launch at 25% excess".
Concept sources: csvs/unbound - gametypes.csv (ctf rows; no number for unearthing, all values here are developer decisions).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Since `33a6adf` the unearth threshold is deducted from the push, but the threshold is 3 m/s against a disc push of about 31 m/s at 1 m, so the flag still leaves at about 28 m/s and rises about 20 m. The threshold becomes a real cost (15 m/s) and only a quarter of the excess launches the flag: a disc 1 m beside the pole gives about 4 m/s, a hop of under a metre.

## Scope

- In: `k_flag_unearth_min_delta_mm_s` 3000 -> 15000 mm/s.
- In: new `k_flag_unearth_excess_scale = 0.25`; the launch velocity is `sum * ((m - T) * scale / m)`.
- In: Doxygen of `unearthPlantedFlags`, `plantedFlagBlastVelocityDelta` and the two constants.
- Out: the lift gate (`k_flag_unearth_min_lift_mm_s`, 2 m/s on the raw sum, not deducted), `k_flag_impulse_scale`, the push on a flying flag, flag mass or drag, a speed cap.

## Current state

- `unbound/game/flag.hpp`: `k_flag_unearth_min_delta_mm_s = 3000 mm/s`, `k_flag_unearth_min_lift_mm_s = 2000 mm/s`, `k_flag_impulse_scale = 0.1`, `k_flag_com_height_mm`.
- `src/unbound/physics/flag_step.cpp` `unearthPlantedFlags`: launches with `sum * (m - T) / m` when `m > T` and `sum.z >= lift`. Contract in `flag_step.hpp`.
- Push magnitudes (peak impulse x push% / 10 kg x 0.1, `unbound/common/weapon/explosion.hpp`): disc 40 m/s at the centre, 31.5 m/s at 1 m; grenade 8 m/s (impulse payload 16 m/s); ex-tip impaler 5 m/s; mortar 120 m/s.
- ISSUES: "Planted flag still not unearthed by a floor blast" (the threshold-subtracting request), "Numpad-loadouts-and-flag-unearth leftovers" (d).

## Design

- Files: `unbound/game/flag.hpp`, `src/unbound/physics/flag_step.cpp`, `flag_step.hpp`, `flag_hit_volume.hpp` (wording only).
- Rule, with `m = |sum|`, `T = k_flag_unearth_min_delta_mm_s`, `k = k_flag_unearth_excess_scale`: unearth iff `m > T` and `sum.z >= k_flag_unearth_min_lift_mm_s`; launch velocity `sum * ((m - T) * k / m)`, each component rounded to mm/s as today.
- Consequences to state in the Doxygen: a weapon whose peak push (`peak_impulse * push / 100 / flag mass * k_flag_impulse_scale`) is at or below `T` never unearths a flag on its own, wherever it explodes (today: every explosive- and shock-payload grenade and mine at 8 and 4 m/s, the ex-tip bolt at 5 m/s); the impulse-payload rows (thumper, grenade launchers, impulse grenades and mines, 16 m/s) exceed `T` only within about 0.37 m of the hit volume and then launch at under 0.25 m/s, a twitch; a disc unearths within about 2.8 m of the hit volume (`40 * (1 - d / 4.5) > 15`); the documented band "every disc blast within 1 m horizontally of the pole axis and between the base and 0.5 m above it unearths on its own" still holds.
- Numbers: `T = 15 m/s` and `k = 0.25`, developer decision 2026-09-30.
- Simulation: pure, same inputs; behaviour change is intended. `kernel_identity_test` exercises no unearth (ISSUES), so its hash should not move; if it does, re-pin `k_kernel_identity_hash` and name this plan in the commit message.

### Public API sketch

```cpp
// unbound/game/flag.hpp
/// \brief The magnitude the summed blast push of one tick must exceed to unearth a planted
///   (`k_dropped`) flag (`unearthPlantedFlags`), and which the push then spends. Developer
///   decision 2026-09-30 (15 m/s: a disc beside the pole unearths, a single grenade does not).
inline constexpr Speed k_flag_unearth_min_delta_mm_s = 15000.0 * mm / s;

/// \brief The fraction of the push's excess over `k_flag_unearth_min_delta_mm_s` an unearthed flag
///   leaves with (developer decision 2026-09-30, "launch at 25% excess"). In (0, 1].
inline constexpr double k_flag_unearth_excess_scale = 0.25;

// src/unbound/physics/flag_step.hpp
/// \brief Unearths planted (`k_dropped`) flags pushed by this tick's blasts.
/// \pre `next->flags.size() < 2^30`.
/// \detail Per `k_dropped` flag the push `sum` is built exactly as before (every event whose
///   weapon has a `weapon::Explosion` with `radius > 0` and whose centre lies strictly within that
///   radius of `nearestFlagPoint(base, centre)` adds `plantedFlagBlastVelocityDelta(explosion,
///   peak_impulse * push / 100, base)`). With `m = |sum|`, `T = k_flag_unearth_min_delta_mm_s`
///   and `k = k_flag_unearth_excess_scale`: when `m > T` (strictly) and `sum.z >=
///   k_flag_unearth_min_lift_mm_s`, the flag is launched through `launchFlagProjectile` at its
///   `position` with velocity `sum * ((m - T) * k / m)` (the sum's direction, magnitude `(m - T) *
///   k`; each component rounded to mm/s), owner the first contributing event's `owner`, keeping
///   the return timer. Otherwise the flag is untouched. The lift threshold gates the raw sum's z
///   and is neither deducted nor scaled. No event is emitted. Pure over its inputs; no flags or
///   no explosions is a no-op. Two blasts in one tick add before the threshold is applied, so two
///   pushes that each stay below `T` can unearth together. A single blast of a weapon whose peak
///   push (`peak_impulse * push / 100 / m_flag * k_flag_impulse_scale`, `m_flag` the `k_flag`
///   body mass) is `<= T` never unearths a flag, wherever it explodes. Every
///   `disc_launcher_s`/`_m`/`_l` blast whose centre is within 1 m horizontally of the pole axis
///   and between the pole base and 0.5 m above it unearths the flag on its own. A blast level
///   with or above the centre of mass never unearths it on its own.
void unearthPlantedFlags(WorldState* next, std::vector<ExplosionEvent> const& explosions);
```

## Acceptance criteria

1. A push with `m <= T` or `sum.z` below the lift gate leaves the flag `k_dropped` and unchanged.
2. A push with `m > T` and enough lift launches the flag with speed `(m - T) * k` along `sum` (within the mm/s rounding).
3. A disc-launcher blast (each of s, m, l) on the floor 1 m from the pole axis unearths the flag, and the launch speed is below a quarter of the raw push magnitude.
4. A single blast of any weapon whose peak push is at or below `T` (computed from its `weapon::Explosion` row, the flag mass and `k_flag_impulse_scale`) does not unearth the flag at any position, the pole base included.
5. Two simultaneous blasts whose summed push exceeds `T` unearth it although neither does alone.
6. The return timer, owner rule and "no event" behaviour are unchanged.
7. `tools/run_tests.sh` green; `kernel_identity_test` unchanged or re-pinned with the reason in the commit.

## Test contract

`unearthPlantedFlags` (`physics/flag_step_test.cc`), all expected values computed from the header's constants and `plantedFlagBlastVelocityDelta`, never literals:
- Classes: no explosions; no planted flag (flying, held, home); push below `T`; push exactly `T` (not unearthed, strict); push above `T` with lift; push above `T` without lift; weapon without `weapon::Explosion`; blast outside the radius.
- Launch velocity: direction equal to the summed push's, magnitude `(m - T) * k`, within 1 mm/s per axis.
- Relations: launch speed strictly increases with the push above `T`; launch speed `< m - T` (the scale is below 1).
- Per weapon: disc s/m/l at 1 m unearth. Over every weapon with a `weapon::Explosion`: when its peak push (from the row) is `<= T`, a blast at the pole base does not unearth (criterion 4); the test derives the set from the table and asserts it is not empty. Two blasts of such a weapon whose pushes sum above `T` do unearth.
- Smoke: a `stepWorld` run in which a disc lands 1 m beside a planted flag; the flag becomes `k_flying`, and its highest point over the following ticks stays below the pole height (`k_flag_pole_height_mm`) above its start.
- Do not test: the values 15000 and 0.25, the exact hop height, internal summation order.

## Playtest steps

1. ctf, drop the enemy flag on flat ground, step back 10 m, disc launcher S at the ground 1 m beside the pole. Correct: the flag hops less than a body height and lands within a few metres. Wrong: it flies above head height (old behaviour) or does not move. Over-corrected: even a disc at the pole base does not free it.
2. Same with one explosive arm grenade at the base: the flag stays planted. A thumper round touching the pole may make it twitch; anywhere else it stays planted.
3. Mortar beside the pole: the flag is thrown clearly farther than by a disc but no longer out of sight (about 26 m/s at the centre); report if that is still too much (a cap is the follow-up).

## Sequencing

1. `flag.hpp` constants and Doxygen. Builds; `flag_step_test` cases that compute from the constants stay green or fail only on the launch relation.
2. `flag_step.cpp` launch scale, `flag_step.hpp` and `flag_hit_volume.hpp` Doxygen. Green tree.

Disjoint from the other 2026-09-30 plans except for the one line `k_kernel_identity_hash`, which PLAN-marker-compact and PLAN-laser-ballistic-aim also change: merge them one at a time and re-pin after each rebase.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
