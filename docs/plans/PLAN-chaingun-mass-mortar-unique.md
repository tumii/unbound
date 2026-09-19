# PLAN-chaingun-mass-mortar-unique: 0.15 kg chaingun rounds at the same dps; the mortar is a unique weapon on the developer's numbers

Status: ready
High pair: no
Sequence: 12 of 12 from `polishing-and-overcharge.md` (last; after PLAN-hurt-ring).
Backlog source: developer 2026-09-19 in the planning session for docs/backlog/polishing-and-overcharge.md: "chaingun bullet mass shall be more like 0.15kg ... (but keep the dps) and that plan shall also revert the mortar tuning to the developers values -> a mortar is a UNIQUE weapon, like the railgun etc., that does not have to fit the table (iirc the dps was 666 in the end)". Related draft line: "mass seems low, too (easy to shoot it very far away with chain gun even)".
Concept sources: csvs/unbound - numbers - weapons.csv chaingun rows and row "mortar, l, high-arced non-aerodynamic, 250, slow-, high (huge burst), huge, none, heavy armor only, explodes on impact after min 2[s]"; docs/backlog/misc-loadouts-weapons.md rating rule (size × profile dps, landed as `physics/weapon_rating.hpp`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A chaingun round weighs 0.15 kg instead of 0.25 kg, so a stream pushes targets (and a flying flag) 40 % less, while every weapon firing it keeps its damage per shot and dps. The mortar leaves the dps rating table: it is a unique weapon like the railgun and goes back to the developer's hand-tuned 1200 damage at a 1.8 s cooldown (≈ 666.7 hp/s) instead of the 2.1 s the rating band forced on it.

## Scope

- In: `k_chaingun_round` mass 0.15 kg in every place it is authored; `flat_hit_damage` of every `k_weapon_table` row whose projectile is `k_chaingun_round` raised by exactly the kinetic damage lost at muzzle speed; the protector turret inherits through its weapon row; mortar cooldown 1.8 s; `ratingApplies(k_mortar) == false`; comments/docs that state the old reasoning.
- Out: chaingun muzzle speed, fire rate, spread, radius, drag; mortar blast damage/radius/drag (already the developer's: 1200, drag 4.5e-6); making the properties table the single authored source (ISSUES "Two sources for projectile numbers" — stays open, this plan only edits all copies consistently); any other row's tuning.

## Current state

- Mass is authored three times (ISSUES "Two sources for projectile numbers"): `physics/projectile.hpp` L205 `ChaingunRound::k_mass = 0.25 * kg`; `physics/projectile_properties.hpp` table row `{60.0 * mm, 0.25 * kg, 0.0, 5e-8 / mm, true}  // k_chaingun_round`; and literal-pinning tests (`projectile_test` agreement test, per-kind "MatchesChosenConstants"-style tests). All must change together or main goes red.
- Damage: `projectileImpactDamage` (`physics/projectile.cpp` L575-584) = `max(1, llround((k_damage_per_joule * 0.5 * mass * |v_rel|² + flat_hit_damage) * damage_percent / 100))`, `k_damage_per_joule = 5.76e-5` (`physics/constants.hpp`). `physics/weapon_rating.hpp` L67-80 `nominalShotDamage`/`nominalDps` use the same formula at `launch_speed`. At 833 m/s the kinetic part of a 0.25 kg round is ≈ 5.0 hp, so 0.15 kg loses ≈ 2.0 hp per round before `damage_percent`.
- Rows firing `k_chaingun_round` in `physics/weapon_table.hpp`: the three chainguns and the shotgun for certain (ISSUES: "the shotgun row is 6 `k_chaingun_round` pellets at 833 m/s"); find the rest by `ProjectileKind::k_chaingun_round` in the table (pistol if it uses it). `stepProtector` fires a chaingun-S round through that row.
- Mass consumers besides damage: `resolveBodyCollision` knockback on agents (`projectile.cpp` L801-806), `DamageEvent::impactor_mass` -> `applyFlagHits` (PLAN-flag-physics-2 quotes "≈ 2 m/s per round on a flying flag" for 0.25 kg; it becomes ≈ 1.2 m/s — orchestrator updates the STATUS wording).
- Mortar: `weapon_table.hpp` L243-250, cooldown `2'100'000'000 * ns` with a comment explaining it was stretched from 1.8 s to fit `k_rating_tolerance`; `DamageProfile::k_alpha`; blast 1200 (`projectile_properties.hpp`, developer commit `c30b9b6`). `ratingApplies` (`weapon_rating.hpp` L104-144) lists `k_mortar` under true; false today for `k_melee`, `k_ball_launcher`, `k_railgun`, `k_arm_throw`, `k_none`. `weapon_rating_test` iterates rated rows against the ±15 % band.
- PLAN-loadout-screen-v2 (merged before this) shows `nominalDps` for every weapon including unrated ones (the railgun precedent) — the mortar keeps a dps readout.

## Design

Module: `physics` only (`:types` tables + tests). No wire, config or dependency change. `WeaponSpec`/`ProjectileState` layouts unchanged.

- Mass: `0.15 * kg` in `ChaingunRound::k_mass` and the properties table row. Developer number.
- Compensation rule (keeps dps exactly where it is rated, at the muzzle): for each affected row, `flat_hit_damage_new = flat_hit_damage_old + k_damage_per_joule * 0.5 * (0.25 - 0.15) kg * launch_speed²`, written into the table as a literal rounded to two decimals, with a row comment naming this plan and the formula. `nominalShotDamage` of each affected row must equal its pre-change value within 0.5 hp. Consequence, accepted: at lower impact speeds (long range after drag, receding targets) a round now does marginally MORE than before, because a larger share is flat; the difference is under 2 hp per round.
- Mortar: cooldown `1'800'000'000 * ns`; replace the L243-248 comment with: unique weapon, not rated (developer decision 2026-09-19), 1200 / 1.8 s ≈ 666.7 hp/s. `ratingApplies`: move `k_mortar` to the false group and add it to the function's Doxygen list ("a heavy-only unique weapon, its own tier"). `targetDps` is not called for unrated rows by contract; check its `\pre` and any caller that assumed the mortar is rated (the loadout stats readout must not print a target/deviation for it).
- Tests that pin `0.25`, `2.1 s` or the mortar's membership in the rated set are rewritten to read the tables (mass) or to assert the new contract (mortar unrated); do not add new literal pins.

### Public API sketch

```cpp
// physics/weapon_rating.hpp
/// \brief (changed) Whether `t` takes part in the size × profile dps rating. False for `k_melee`
///   (never rated), `k_ball_launcher` (test weapon), `k_railgun` (arm-only unique weapon, its own
///   one-shot tier), `k_mortar` (heavy-only unique weapon, hand-tuned by the developer, its own
///   tier), `k_arm_throw` (the arm's own hand-tuned throw), and `k_none` (an empty slot). True for
///   every other row.
/// \pre `t` is a valid WeaponType (`static_cast<std::size_t>(t) < k_weapon_type_count`).
[[nodiscard]] constexpr bool ratingApplies(WeaponType t);
```

No other signature changes; `nominalShotDamage`/`nominalDps` contracts are unchanged and are the observable the compensation is checked against.

## Acceptance criteria

- `physicsPropertiesForProjectile(k_chaingun_round).mass == ChaingunRound::mass() == 0.15 kg`; no `0.25 * kg` chaingun literal remains in `src/`.
- For every row firing `k_chaingun_round`: `nominalShotDamage` and `nominalDps` differ from their pre-change values by less than 0.5 hp and 0.5 %, and every such rated row is still inside `k_rating_tolerance`.
- `weaponSpec(k_mortar).fire_cooldown == 1.8 s`; `ratingApplies(k_mortar) == false`; `nominalDps(k_mortar)` ≈ 1200 / 1.8.
- The rated-rows band test no longer includes the mortar and is green.
- Knockback: a chaingun direct hit changes a stationary agent's velocity by 0.6 × the old amount (relation via the two masses, not a literal).
- `replay_test` re-recorded if a fixture fires a chaingun-kind round or a mortar; the commit says so. `bazel test //...` green.

## Test contract

- `ratingApplies`: every `WeaponType`; mortar false; the previously false set unchanged; everything else true.
- Compensation: a table-driven test over all rows with `projectile == k_chaingun_round` asserting `flat_hit_damage >= k_damage_per_joule * 0.5 * 0.10 kg * launch_speed²` is NOT wanted (it pins the derivation); instead assert the observable: each rated row within the band, and chaingun S < M < L in `nominalDps` (existing ordering tests stay green).
- `projectileImpactDamage`: chaingun round at muzzle speed vs. at half speed — monotone in speed, at least 1; equality of the muzzle value with `nominalShotDamage` (existing relation).
- Table agreement test (`projectile_test`): still asserts entity class == properties table for every kind.
- Knockback relation: two worlds differing only in reading the mass from the table — assert delta-v ratio equals mass ratio within rounding using `physicsPropertiesForProjectile`, no literal.
- Smoke: scene — heavy with mortar fires twice; the second shot leaves on the first tick at or after 1.8 s, not before.
- Do not test: `0.15`, `1.8 s`, `1200`, `666.7`, the new `flat_hit_damage` literals.

## Playtest steps

1. Chaingun M on a standing light suit at 20 m: time-to-kill unchanged from before; the target is shoved back noticeably less.
2. Chaingun a flag in mid-air (after a throw): a slight nudge only.
3. Heavy with mortar: fires every 1.8 s; the loadout screen shows its dps (~667) without a rating target or deviation. Wrong: a "+18 %" warning or a red test. Over-corrected: the mortar row missing from the screen.
4. Shotgun and the protector turret: damage per volley unchanged.

## Sequencing

1. `ratingApplies` + mortar cooldown + comment + rating tests (green on its own).
2. Chaingun mass in both authored places + affected tests (tests read the table).
3. `flat_hit_damage` compensation per row; band tests; loadout-stats check for unrated mortar.
4. Replay re-record if needed; smoke scene.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief` and the real `\pre`.
- [x] Every number has a source (0.15 kg, 1.8 s / unrated: developer 2026-09-19; 1200: developer commit `c30b9b6`; compensation: formula from `projectileImpactDamage`).
- [x] No dependency change.
- [x] `stepWorld` pure; constants only.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
- Not checked: the full list of rows firing `k_chaingun_round` (pistol?) and their current `flat_hit_damage` values — the rule is per row and mechanical; whether `loadout_stats` prints a rating target line that must be suppressed for unrated rows; whether `replay_test` fixtures fire these weapons.
