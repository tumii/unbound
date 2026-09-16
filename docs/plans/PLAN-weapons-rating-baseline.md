# PLAN-weapons-rating-baseline: size and damage-profile rating, retuned to the disc launcher

Status: ready
High pair: no
Sequence: 2 of 8 from `misc-loadouts-weapons.md` (after PLAN-scene-trajectories; before the shuriken and impaler plans, whose numbers derive from this rating).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("weapons balance theoretical baselining ... baseline for dps is the disc launcher (500 dmg light explosive disc damage) ... weight dps: sa 75%, small 100%, medium 125%, large 150% ... kind-of dps: explosive 100%, direct-impact 133%, sustained 66%, alpha striker 50%")
Concept sources: csvs/unbound - numbers - weapons.csv rows "small disc launcher,s,...,medium,medium+,medium" / "medium disc launcher ... high-" / "large disc launcher ... high"; "shotgun,sa,...,slow,low (high burst)"; "mortar,l,...,slow-,high (huge burst)"; "small/medium/large chaingun ... fast/faster/fastest"; csvs/unbound - weapons - public summary.csv "grenade launcher ... single-shot; rapid reload; best at denial of area", "chaingun ... best at continuous damage", "shotgun ... singleshot".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every weapon's nominal damage per second is derived from one rule -- the disc launcher S is the 100 % baseline, a size factor and a damage-profile factor rate everything else -- and a test pins each catalogue row to that rule within a tolerance. New weapons (shuriken, impaler) are then seeded from the rule instead of guessed, and the loadout screen's dps readout reads the same function. TARGET.md "suit/weapon stats shown in the UI pulled from the game's own data tables".

## Scope

- In: `physics/weapon_rating.hpp` (data leaf): `DamageProfile`, size/profile factors, `targetDps`, `nominalShotDamage`, `nominalDps`, `ratingApplies`; `WeaponSpec::profile`; `k_damage_per_joule` moved to `physics/constants.hpp`; retuned rows of `k_weapon_table` (numbers below); `app/loadout_stats` reads `nominalDps`; one rating test.
- Out: any new weapon (next plans); magazine weapons' cycle formula (PLAN-impaler extends `nominalDps`); grenade/mortar splash radii; the TTK table follow-up in ISSUES "Damage balance pass"; the railgun and the tutorial's ball launcher (exempt, see `ratingApplies`); melee (not a projectile weapon).

## Current state

- `physics/weapon_table.hpp`: `WeaponSpec{type, name, slot, kind, fire_cooldown, launch_speed_mm_per_second, automatic, damage_percent, pellets, flat_hit_damage, arm_only}` and `k_weapon_table` (18 rows). Today's dps (per the rows' own comments): pistol 105, shotgun 107, thumper 150, chaingun S/M/L 525/656/787, disc S/M/L 750/937/1125, grenade launcher S/M/L 450/562/675, mortar 667, railgun 168.
- `physics/projectile.cpp:58` `constexpr double k_damage_per_joule = 5.76e-5;` (file-local) -- the direct-hit formula `projectileImpactDamage` = `(k_damage_per_joule * 0.5 * mass * |v|^2 + flat_hit_damage) * damage_percent / 100`.
- `physics/projectile_properties.hpp`: `yieldPropertiesForProjectile(kind).explosion_peak_damage` (disc 500, grenade 300, mortar 1000), `physicsPropertiesForProjectile(kind).mass`.
- `app/loadout_stats.hpp`: `dps_estimate = damage_percent/100 * pellets * 1e9/fire_cooldown_ns` (a count of "unit shots", not hitpoints -- to be replaced).
- STATUS "Weapons balance: bullet yield, +50 % radii, thumper, modular grenades"; ISSUES "Damage balance pass -- first cut CLOSED" (TTK follow-up stays open), "Weapons-balance follow-ups".

## Design

Modules: `physics` (`:types` headers only: `weapon_rating.hpp` new, `weapon_table.hpp`, `constants.hpp`), `physics/projectile.cpp` (drop the local constant), `app/loadout_stats.cpp`, tests. No new dependency edge (`weapon_rating.hpp` includes `weapon_table.hpp`, `projectile_properties.hpp`, `constants.hpp`, `slot.hpp`).

Numbers (source: the draft's percentages applied to `k_baseline_dps`):

- `k_baseline_dps = 750.0` = disc S 500 hp / 0.6667 s (draft "500 dmg light explosive disc").
- Size factor by `SlotCategory`: sidearm 75, small 100, medium 125, large 150 (draft). Melee: 0 (never rated).
- Profile factor: explosive 100, direct impact 133, sustained 66, alpha 50 (draft).
- Profile per row (engineering classification from the CSV tags in "Concept sources"): pistol sustained; shotgun alpha; thumper explosive; ball launcher exempt; chaingun S/M/L sustained; disc S/M/L explosive; grenade launcher S/M/L explosive; mortar alpha ("huge burst"); railgun direct impact but exempt (arm pouch of 3 shots, ISSUES-tracked one-shot tier); melee/arm_throw/none: profile `k_explosive` as inert filler, exempt.
- Targets (hp/s): pistol 371; shotgun 281; thumper 562; chaingun S/M/L 495/619/743; disc S/M/L 750/937/1125; grenade launcher S/M/L 750/937/1125; mortar 562.
- Retuned rows (kinetic term: a chaingun round at 833.3 m/s, 0.25 kg carries `5.76e-5 * 0.5 * 0.25 * 833333^2 / 1e6` ~= 5.0 hp; the coder recomputes with the real constant and adjusts `flat_hit_damage` so the test passes -- the values below are the seeds):
  - pistol: `flat_hit_damage 88`, damage_percent 60, cooldown 150 ms -> (5 + 88) * 0.6 * 6.67 ~= 372.
  - shotgun: `flat_hit_damage 79`, damage_percent 50, 6 pellets, 900 ms -> 6 * 0.5 * 84 / 0.9 = 280.
  - thumper: cooldown `800'000'000 ns`, damage_percent 150 -> 300 * 1.5 / 0.8 = 562 (CSV "slow" is kept relative to the launchers below: 0.8 s vs 0.4 s).
  - chaingun S/M/L: `flat_hit_damage 28 / 26 / 24.7` at 66.67 / 50 / 40 ms -> 495 / 620 / 742.
  - disc S/M/L: unchanged (already 750/937/1125).
  - grenade launcher S/M/L: cooldown `400'000'000 ns` (public summary "rapid reload"), damage_percent 100/125/150 unchanged -> 750/937/1125.
  - mortar: cooldown `1'800'000'000 ns` -> 1000 / 1.8 = 556.
  - railgun, ball launcher, melee, arm_throw, none: unchanged.
- Tolerance `k_rating_tolerance = 0.15` (draft "rough values").

### Public API sketch

```cpp
// physics/constants.hpp (moved from projectile.cpp, same value)
/// \brief Hitpoints per joule of a direct hit's kinetic energy (`projectileImpactDamage`).
inline constexpr double k_damage_per_joule = 5.76e-5;

// physics/weapon_rating.hpp (new, :types)

/// \brief How a weapon delivers its damage, for the rating rule: `k_explosive` (splash-driven,
///   the disc/grenade family), `k_direct_impact` (no splash, all damage on the hit), `k_sustained`
///   (many small hits, chaingun-like), `k_alpha` (a big single burst with a long gap, shotgun/
///   mortar).
enum class DamageProfile : std::uint8_t { k_explosive, k_direct_impact, k_sustained, k_alpha };

/// \brief The disc launcher S's nominal dps, the 100 % reference (500 hp per 0.6667 s).
inline constexpr double k_baseline_dps = 750.0;
/// \brief Allowed relative deviation of a rated row's `nominalDps` from `targetDps`.
inline constexpr double k_rating_tolerance = 0.15;

/// \brief Size factor in percent: sidearm 75, small 100, medium 125, large 150, melee 0.
[[nodiscard]] constexpr int sizeFactorPercent(SlotCategory category);
/// \brief Profile factor in percent: explosive 100, direct impact 133, sustained 66, alpha 50.
[[nodiscard]] constexpr int profileFactorPercent(DamageProfile profile);
/// \brief `k_baseline_dps * sizeFactorPercent / 100 * profileFactorPercent / 100`; 0 for melee.
[[nodiscard]] constexpr double targetDps(SlotCategory category, DamageProfile profile);

/// \brief The hitpoints ONE projectile of `t` nominally deals: for an exploding kind
///   (`yieldPropertiesForProjectile(kind).has_explosion`) the blast's `explosion_peak_damage *
///   damage_percent / 100` (direct-hit extras are ignored -- the splash is the weapon's yield);
///   otherwise the direct hit at muzzle speed, `(k_damage_per_joule * 0.5 * mass *
///   launch_speed^2 + flat_hit_damage) * damage_percent / 100` with `mass` from
///   `physicsPropertiesForProjectile(kind)` and the speed in m/s. 0 for a row with `pellets == 0`.
/// \pre `t` is a valid WeaponType.
[[nodiscard]] constexpr double nominalShotDamage(WeaponType t);

/// \brief `pellets * nominalShotDamage(t) * 1e9 / fire_cooldown_ns`; 0 when `pellets == 0` or
///   `fire_cooldown == 0`. (PLAN-impaler extends this with the magazine cycle.)
/// \pre `t` is a valid WeaponType.
[[nodiscard]] constexpr double nominalDps(WeaponType t);

/// \brief Whether the rating test holds `t` to `targetDps`: false for `k_melee`, `k_ball_launcher`
///   (tutorial teaching weapon), `k_railgun` (pouch-limited arm weapon), `k_arm_throw`, `k_none`;
///   true for every other row.
[[nodiscard]] constexpr bool ratingApplies(WeaponType t);

// physics/weapon_table.hpp: WeaponSpec gains, after `arm_only`:
//   DamageProfile profile = DamageProfile::k_explosive;
// (weapon_rating.hpp includes weapon_table.hpp; the enum therefore lives in weapon_table.hpp or a
//  tiny `damage_profile.hpp` leaf -- put the enum in weapon_table.hpp next to WeaponSpec.)
```

`app/loadout_stats.hpp`: `dps_estimate[i] = nominalDps(w)` (doc updated: "hitpoints per second, `nominalDps`"), everything else unchanged.

## Acceptance criteria

- `k_damage_per_joule` is defined once, in `physics/constants.hpp`; `projectile.cpp` uses it; `projectileImpactDamage`'s results are unchanged (existing tests stay green).
- `WeaponSpec::profile` is set on every row as classified above.
- For every `t` with `ratingApplies(t)`: `|nominalDps(t) - targetDps(weaponSpec(t).slot, weaponSpec(t).profile)| <= k_rating_tolerance * targetDps` (the rating test).
- `nominalDps(k_disc_launcher_s) == k_baseline_dps` within 1 hp/s.
- `loadoutStats(...).dps_estimate` equals `nominalDps` per slot.
- The retuned rows' comments cite this plan's target numbers, not the old PLAN-weapons-balance figures.
- `replay_test` is updated where a pinned trajectory changes because a cooldown changed (grenade launcher, thumper, mortar); no other sim behaviour changes.

## Test contract

- `sizeFactorPercent`/`profileFactorPercent`/`targetDps`: the eight factor values and `targetDps(k_small, k_explosive) == k_baseline_dps`; `targetDps(k_melee, any) == 0`. (These ARE the contract, so pinning them is allowed.)
- `nominalShotDamage`: exploding kind uses the blast peak (disc S == 500, disc M == 625); bullet kind uses flat + kinetic (chaingun S is `> flat_hit_damage` and `< flat_hit_damage + 10`); `pellets == 0` -> 0.
- `nominalDps`: shotgun counts 6 pellets (`== 6 * nominalShotDamage / 0.9` within 1e-6); `k_none` -> 0.
- `ratingApplies`: the five exempt rows false, disc S true.
- Rating test: loop over all `k_weapon_type_count` rows (the acceptance criterion above).
- `loadoutStats`: `dps_estimate` of a light default loadout equals `nominalDps` of pistol and disc S.
- Must NOT be tested: the exact retuned `flat_hit_damage`/cooldown literals (only the relation), the mass/speed literals, kill times.

## Playtest steps

PLAYTEST section "Rating baseline": `./play` local, `roam`, `rolling_hills_1600x1600`, loadout 3 (heavy). Confirm: (1) grenade launcher fires every ~0.4 s (feels "rapid"), mortar every ~1.8 s; (2) pistol kills a standing light bot in about 3 s of hits (1000 hp at 371 hp/s), chaingun S in about 2 s; (3) shotgun at point blank takes ~4 volleys on a light. Wrong: a weapon killing a full light in one hit (none may); over-corrected: pistol out-damaging chaingun S.

## Sequencing

1. Move `k_damage_per_joule` to `constants.hpp` (projectile.cpp includes it). Build + tests green.
2. Add `DamageProfile` + `WeaponSpec::profile` with today's numbers; add `weapon_rating.hpp` + `weapon_rating_test` (rating test initially expected to FAIL for the untuned rows -- write it, then step 3 makes it pass; do not commit a red tree: land steps 2+3 in one commit).
3. Retune the rows; update `replay_test` expectations that changed only because of cooldowns (state which in the commit message); `loadout_stats` reads `nominalDps`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (draft percentages; the CSV tags for profiles; tolerance = draft "rough").
- [x] No new dependency edge.
- [x] Simulation invariants hold (constants only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
