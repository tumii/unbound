# PLAN-flag-physics-2: the flag sticks its landing, ignores bullets when planted, flies like 10 kg of cloth

Status: ready
High pair: no
Sequence: 5 of 12 from `polishing-and-overcharge.md` (after PLAN-mine-nearest-surface).
Backlog source: docs/backlog/polishing-and-overcharge.md ("Bugfix flag physics: friction seems really low, flag should not have any bounce, but rather stick the landing (...), though an explosion can unearth it, lift it and move it; mass seems low, too (easy to shoot it very far away with chain gun even); throwing distance also seems rather far: check if t is modelled correctly like 10kg, work high wind resistance (should not fly as far as a grenade ..)")
Concept sources: csvs/unbound - gametypes.csv ctf row (flag as a carried, throwable objective); no CSV row gives flag mass/drag — ISSUES "Debt critic" run 2026-09-15 (d) records that gap; the numbers below are developer decisions of 2026-09-19 and engineering values, each marked.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A thrown or dropped flag should behave like a heavy pole with a big cloth: a short arc, a dead stop where it lands, and no skating away under chaingun fire. Only a real explosion digs it out. This makes flag position a tactical fact instead of a pinball.

## Scope

- In (developer decisions 2026-09-19): (1) landing sticks — all velocity zeroed, no slide; (2) a planted (`k_dropped`) flag ignores direct projectile hits (the round is still consumed); (3) a planted flag is unearthed only by an explosion whose own push reaches a threshold; (4) a flying flag takes direct hits at one tenth of the momentum share; (5) the throw uses the arm's grenade throw ENERGY on the flag's 10 kg; (6) higher air drag.
- Out: the carrier's load (PLAN-flag-carrier-load, next), sticking at an angle / flight animation (draft: "not now"), mass change (stays 10 kg), re-grab lockout (ISSUES "Shock-payload leftovers" (d)), grapple interaction, conc-drop speed.

## Current state

- `physics/flag.hpp` constants: `k_flag_mass_kg = 10 kg`, `k_flag_air_drag_coeff = 3e-6/mm`, `k_flag_ground_friction_decel = 5000 mm/s²`, `k_flag_hit_max_delta_mm_s = 20 m/s`, `k_flag_explosion_impulse_scale = 0.1`, `k_flag_com_height_mm`.
- `physics/flag_step.hpp/.cpp`: `advanceFlags` (flight: gravity + quadratic drag; landing keeps `vx`/`vy` and the `k_dropped` branch slides with friction + stiction, L~126-140 of the .cpp), `launchFlag` (speed = `weaponSpec(k_arm_throw).launch_speed_mm_per_second` = 41 666.67 mm/s + carrier velocity), `resolveProjectileFlagHits` (consumes rounds on `k_flying`/`k_dropped` flags), `applyFlagHits` (direct: `event.velocity * m/(m + k_flag_mass_kg)`; a 0.25 kg chaingun round at 833 m/s = 19.5 m/s per hit — the reported bug; explosions: `peak_impulse * 0.1 * falloff * impulse_percent / mass`), `applyForcedFlagDrops`.
- Grenade mass 1.2 kg: `physicsPropertiesForProjectile(k_grenade).mass` (`physics/projectile_properties.hpp`).
- STATUS section "Flag physics"; ISSUES "Flag-physics leftovers" (h) (tests pin `10.0`/`20000` literally — fix while touching them), "Shock-payload leftovers" (c) (in-place drop moves ~64 mm; becomes ~6 mm, note it).

## Design

Module: `physics` only (`flag.hpp` `:types`, `flag_step.cpp` `:sim`). No wire change (`FlagState` unchanged), no config.

- Landing: the tick the pole base reaches ground: `z = ground`, velocity = 0 (all axes), `k_dropped`. The `k_dropped` branch no longer moves the flag: position fixed, z NOT re-probed (it is planted), only `return_remaining_ns` decays. Delete `k_flag_ground_friction_decel` and the stiction use in `flag_step.cpp`.
- `applyFlagHits`, direct hits: `k_dropped` -> no contribution. `k_flying` -> `event.velocity * (m / (m + k_flag_mass_kg)) * k_flag_direct_hit_scale`, clamped as today.
- `applyFlagHits`, explosions: contribution computed as today; for a `k_dropped` flag it is applied only when its magnitude `>= k_flag_unearth_min_delta_mm_s`, and when applied the flag becomes `k_flying` and its z velocity is raised to at least `k_flag_unearth_min_lift_mm_s` (so a blast level with the COM still lifts it off the ground instead of re-planting it next tick). Several sub-threshold blasts in one tick do not add up (each is tested alone). `k_flying` flags take every blast as today.
- `launchFlag`: speed = `flagThrowSpeed()` + carrier velocity.
- Numbers (all in `physics/flag.hpp`):
  - `k_flag_direct_hit_scale = 0.1` — same factor as `k_flag_explosion_impulse_scale`; chaingun round on a flying flag ≈ 2 m/s. Engineering.
  - `k_flag_unearth_min_delta_mm_s = 3000 mm/s` — a disc (≈20 m/s at centre) unearths within ~85 % of its radius, a grenade (≈8 m/s) within ~60 %. Engineering.
  - `k_flag_unearth_min_lift_mm_s = 2000 mm/s`. Engineering.
  - `k_flag_air_drag_coeff = 1e-5 / mm` — terminal speed ≈ 31 m/s (was 57), 10x the grenade's 1e-6. Engineering from the draft's "high wind resistance".
  - `flagThrowSpeed()` = `launch_speed(k_arm_throw) * sqrt(m_grenade / k_flag_mass_kg)` ≈ 14.4 m/s — developer decision "same arm energy". Computed from the two tables, never a literal; standing 45° throw lands ≈ 16 m out.

### Public API sketch

```cpp
// physics/flag.hpp
/// \brief Launch speed of a thrown flag: the arm does the same work as on a grenade, so
///   `weaponSpec(k_arm_throw).launch_speed * sqrt(physicsPropertiesForProjectile(k_grenade).mass /
///   k_flag_mass_kg)`.
[[nodiscard]] Speed flagThrowSpeed();

// physics/flag_step.hpp (changed contracts)
/// \brief advanceFlags ... `k_flying`: the first tick the pole base is at or below the ground it
///   lands: `z = ground`, velocity = (0, 0, 0), phase `k_dropped`. `k_dropped`: position and
///   velocity never change here (the flag is planted; no slide, no ground re-probe); only
///   `return_remaining_ns` decays. Everything else as before.
/// \brief applyFlagHits ... (a) a `DamageEvent` contributes only to a `k_flying` flag:
///   `event.velocity * (m / (m + k_flag_mass_kg)) * k_flag_direct_hit_scale`; a `k_dropped` flag
///   gains nothing from direct hits. (b) an `ExplosionEvent`'s contribution (formula unchanged) is
///   added to a `k_flying` flag always, and to a `k_dropped` flag only when its magnitude is `>=
///   k_flag_unearth_min_delta_mm_s`; an unearthed flag becomes `k_flying` with `velocity.z =
///   max(velocity.z, k_flag_unearth_min_lift_mm_s)`. Sub-threshold blasts are tested one by one
///   and never accumulate. The `k_in_place` exemption and the per-contribution clamp are unchanged.
/// \brief launchFlag ... at `flagThrowSpeed()` plus `agent.velocity` ...
```

## Acceptance criteria

- A flag landing with any horizontal speed is at rest the same tick and stays at that x/y/z for every later tick without events.
- 100 chaingun-round `DamageEvent`s on a planted flag: position and phase unchanged; each round still consumed by `resolveProjectileFlagHits`.
- A disc explosion at the flag's foot unearths it (phase `k_flying`, `velocity.z > 0`); a grenade blast at 90 % of its radius does not.
- Standing level-ground throw at 45° lands nearer than a grenade thrown the same way and between 10 m and 20 m.
- `k_flag_ground_friction_decel` no longer exists; no test pins `10.0`, `20000` or other literals that have a named constant.
- `replay_test` green (re-record only if a fixture contains a flag; say so in the commit).

## Test contract

- `flagThrowSpeed`: equals the formula from the two tables; is below the grenade launch speed.
- `advanceFlags`: landing classes — vertical drop, fast horizontal flight onto flat ground, onto a slope (no slide afterwards); planted flag over N ticks unchanged while the return timer decays and returns home at 0; no ground within probe range keeps flying (unchanged).
- `applyFlagHits`: direct hit × {`k_home`, `k_carried`, `k_dropped`} -> no change; × `k_flying` -> scaled share; explosion × planted × {just below threshold, exactly at threshold, above}; two sub-threshold blasts same tick -> still planted; unearth lift floor; flying flag takes sub-threshold blasts; clamp still applies; `k_in_place` exemption test stays green.
- Smoke (through `stepWorld`): carrier throws, flag lands and stays; enemy chainguns it for 2 s — no movement; disc at its foot — it flies, lands, stays.
- Do not test: the literal 3000/2000/1e-5/0.1; exact landing distance; terminal speed.

## Playtest steps

1. ctf on `dangerous_crossing_t2`, grab and throw at 45° from standing: lands ~15 m away, thuds, no slide even on a slope. Wrong: skates/bounces (today). Over-corrected: drops at your feet (< 5 m).
2. Chaingun a planted flag: tracers vanish into it, it does not move. Shoot it in mid-air: a slight nudge.
3. Disc at its base: it hops a few metres and plants again. Grenade 3 m away: nothing.
4. Throw while skiing at 40 m/s: it carries forward with you, then brakes hard in the air.

## Sequencing

1. `flag.hpp`: new constants, `flagThrowSpeed`, new drag value; tests.
2. `advanceFlags` stick + planted branch; remove friction constant; tests.
3. `applyFlagHits` rules; tests (replace literal pins, ISSUES (h)).
4. `launchFlag`; smoke test; replay check.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`; preconditions unchanged from the landed header.
- [x] Every number has a source (developer decision or engineering, marked).
- [x] No dependency change.
- [x] `stepWorld` pure; flag state stays fixed-point (`FlagState` untouched).
- [x] Criteria and tests cover the six "In" items.
- [x] Open questions empty.
- Not checked: whether `replay_test` fixtures contain a flag; the 16 m estimate is analytic, not simulated.
