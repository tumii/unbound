# PLAN-weapon-damage-overview: honest damage, DPS and TTK on the info page

Status: ready
Pair: normal
Backlog source: the developer's request in the planning session ("write a plan to investigate (and potentially fix) the damage tables on the homepage. It looks like the same projectile with the same speed has different impulse/damage per bullet. [...] Disk S has no blast damage? Shouldn't the normal disc also have a direct damage field? same for thumper. In general, all those tables should have a DPS in their first column. mortar has no damage at all... => Generate a consistent overview with honest dps and exakt TTK for direct hits on L/M/H per weapon. [...] I want to see hard numbers before we change something."), and `docs/backlog/ZZZ-housekeeping.md` "investigate homepage damage tables".
Concept sources: `guidance/unbound - numbers - weapons.csv` header "name,slot,payload,muzzle velocity [kp/h],rof,dps,splash,magazine,note" and rows "small disc launcher ... medium direct hit dmg, explodes after 5[s] travel time", "small ex-tip impaler ... small direct hit dmg", "small grenade launcher ... miniscule direct hit, explodes on impact after min 2[s]", "mortar,l,... high (huge burst),huge"; `guidance/unbound - weapons - public summary.csv` "(small) all same characterstics (reload-time, projectile behaviour,...) only dps increase with size"; `guidance/unbound - loadout.csv` "The larger versions usually grow in dps". Deviations touching them: `guidance/deviation-mortar-fuse.md` (shell arms at 0.5 s, so a point-blank mortar hit is unarmed; the mortar is analytic-only below), `guidance/deviation-boom-blaster-push-only.md` (no damage, no TTK), `guidance/deviation-shield-regen-slope.md` (regen never starts inside a modelled TTK, see Design).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The info page's weapon tables are the only overview of weapon strength, and today they hide most of the damage: no direct-hit damage, `blast dmg` is only the explosive bonus on top of the push, and nothing is comparable across weapons. This plan adds one pure model of what a weapon really deals on direct hits (per shot, sustained DPS on the sim's tick grid, shots and time to kill a full light, medium and heavy suit), proves it against `stepWorld`, and rebuilds the page's tables from it. The numbers are what the follow-up balance pass will work from. No weapon number changes in this plan.

## Findings that motivate the design (planning-session investigation)

- **Per-bullet damage differs within a family because of the rating rule.** `unbound/game/weapon_rating.hpp` gives every rated row a target DPS (`k_baseline_dps` × size factor × profile factor × payload factor). Each row's `hit_impulse` / `explosive_damage` is fitted so `nominalDps` (over a magazine cycle for magazine rows) lands on that target. Impaler S/M/L have magazine cycles of different lengths, so their per-bolt damage differs (823 / 763.7 / 810.5 N·s). Chaingun fire rate grows faster than the size factor, so per-bullet damage falls with size (33 / 31 / 29.7).
- **Why the page shows no damage for Disc S, mortar, thumper and launchers.** Blast damage is `bluntHitpoints(peak_impulse) + explosive_damage` (`unbound/game/damage.hpp` `blastCentreHitpoints`). The page prints only `explosive_damage`, which is 0 for those rows, so Disc S (500 hp from its push), the mortar, the thumper and the grenade launchers show nothing.
- **What a direct hit deals today.** An exploding round with `hit_impulse == 0` deals the 1-hp floor on impact (`projectileImpactDamage`) plus its blast. That covers disc, thumper, grenade launcher and mortar, against the CSV's "medium direct hit dmg" / "miniscule direct hit". The ex-tip impaler deals its `hit_impulse` on impact and its blast `fuse_after_impact` later. `nominalShotDamage` ignores that impact part, so the ex-tip impaler's real DPS is above its rating.
- **Cooldowns are rounded to the 10 ms tick.** `physics_world.cpp` clamps slot cooldowns at 0 with no carry. A 66.7 ms cooldown fires every 70 ms, so rated DPS overstates some rows.

Planning-session hand computation (expected, not a contract; the coder's sim test is the arbiter): Impaler L about 1490 dps, TTK 0.15 / 0.30 / 0.60 s. Ex-Tip Impaler L about 1380 dps, TTK 0.50 / 0.75 / 1.25 s. Disc L about 1120 dps, TTK 0.67 / 1.34 / 3.35 s. Chaingun L 750 dps, TTK 2.06 / 3.38 / 6.06 s (spin-up included).

## Scope

- In:
  - A pure leaf `unbound/kinematics/weapon_ttk.hpp`: direct-hit damage per shot (impact and blast split), the tick-grid shot schedule, sustained DPS, shots to kill per suit, time to kill per suit.
  - A `stepWorld` cross-check test proving the leaf's TTK and per-hit damage for every slot weapon except the mortar, against each of the three suits.
  - `tools/info_stats` prints the new numbers. `blast_damage` is replaced by the total `blast_hp`.
  - The info page's weapon cards: DPS first, then per-shot damage (impact + blast), TTK L/M/H with shot counts, and knockback (hit + blast push). One explanatory paragraph. The grenade matrix shows total blast damage. The melee card shows per-hit damage and hits to kill.
  - Close ISSUE 26-09-03-05 "Recompute the TTK table from weapon_table.hpp": the table is now generated.
- Out (non-goals and follow-ups):
  - Any change to a weapon, rating, suit, shield or damage number, or to sim behaviour. That is the balance pass.
  - The loadout screen, browser loadout tab and wall signs keep showing `nominalDps`. `//unbound/game` cannot reach the tick in `//unbound/kinematics`; unifying them is a follow-up.
  - TTK for the railgun (pouch-limited), for melee (swing timing not modelled), for the mortar in the sim test, and for arm throwables. Splash or off-centre hits, moving targets, armor packs.

## Current state

- Damage rules: `unbound/game/damage.hpp` (`bluntHitpoints`, `penetratingHitpoints`, `blastCentreHitpoints`, `meleeHitArmorDamage`). Rating: `unbound/game/weapon_rating.hpp` (`nominalShotDamage`, `nominalDps`, `ratingApplies`). Tables: `unbound/common/weapon/weapons.hpp` (`k_weapons`, `firing.hit_impulse`, `firing.pellets`, `cooldown`), `explosion.hpp`, `magazine.hpp`, `spinup.hpp`, `fuse.hpp`. Accessors in `weapon_table.hpp` (`magazineRounds`, `magazineReload`, `weaponSpinup`).
- Sim truth the model must reproduce:
  - `src/unbound/physics/projectile.hpp` `projectileImpactDamage`: `max(1, llround(penetratingHitpoints(|impulse|)))`, impulse linear in relative speed and equal to `hit_impulse` at `launch_speed`.
  - Sticky rounds attach and blast after `Fuse::fuse_after_impact`.
  - `src/unbound/physics/explosion.hpp` `applyExplosionForce`: `llround(f·(bluntHitpoints(peak_impulse) + explosive_damage))`, f measured to the agent's feet point, full out to R/2.
  - `physics_world.hpp` `applyDamage`: shield first, overflow to armor.
  - `stepMagazine`: reload starts on the tick after the emptying shot.
  - The spin-up rule on `AgentSlots::spin_ns`: the first round leaves on the `S / k_physics_tick_ns`-th held tick.
  - Slot cooldown clamps at 0 (`physics_world.cpp` "Passive reload" block).
- Tick: `unbound/kinematics/tuning.hpp` `k_physics_tick_ns` (10 ms). Shield: `unbound/game/shield.hpp` `k_shield_max_hitpoints`, `k_shield_regen_delay`. Suits: `unbound/common/suit/suits.hpp` (`armor`, `height`, `radius`).
- Page: `tools/info_stats/info_stats.cpp` (`printWeapon`), `src/unbound/serve/info_page/make_info_page.py` (`WEAPON_COLUMNS`, `weapon_card`, `render_grenades`), `src/unbound/serve/info_page/info_page.html` (weapons section, markers `WEAPONS_*`, `GRENADES`). Built by `//src/unbound/serve:info_page` (generator run with `--strict`; a missing JSON key fails the build).
- Harness example for the sim test: `src/unbound/physics/hold_fire_smoke_test.cc` (agents on `flatFloor()`, loadout set on `PlayerState`, `stepWorld`).
- Issue closed: `docs/issues/low-26-09-03-05-recompute-ttk-table.md`, linked from `unbound/common/weapon/weapon_table.hpp` (`launchSpeedMmPerSecond`'s `\todo`).

## Design

### Modules and dependencies

- New `unbound/kinematics/weapon_ttk.hpp` + `weapon_ttk.cpp`, target `//unbound/kinematics:weapon_ttk`, deps `:tuning`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:weapon`, `//unbound/common:extension`, `//unbound/game:damage`, `//unbound/game:shield`. The edge `kinematics -> game` is already allowed. It lives in kinematics, not game, because it needs `k_physics_tick_ns`.
- Test `unbound/kinematics/weapon_ttk_test.cc` (`:weapon_ttk_test`).
- Sim test `src/unbound/physics/weapon_ttk_sim_test.cc` (`:weapon_ttk_sim_test`, plain `cc_test` like `hold_fire_smoke_test`, deps `:sim`, `:types`, `//src/unbound/testing:map_fixtures`, `//unbound/kinematics:weapon_ttk` and what the harness reads).
- `tools/info_stats` gains `//unbound/kinematics:weapon_ttk` and `//unbound/game:damage` (allowed: tools reach kinematics already).
- No wire, map, config, key or threading change. `stepWorld` is untouched.

### The model (all in the leaf, every number read from the tables)

Reference conditions, stated once in the header's file comment:
- Shooter and target both at rest, point-blank, so the relative speed equals `launch_speed`.
- Every pellet is a centre-mass direct hit.
- The target spawns with full shield (`k_shield_max_hitpoints`) and full armor.
- The trigger is held from a ready slot (full magazine, spin 0, cooldown 0, no switch).
- Flight time excluded.

**Modelled rows:**
- `directHit` covers every row of category side arm, small, medium or large, except `k_ball_launcher` (bouncing body, mass-dependent blunt damage) and `k_boom_blaster` (push only), plus `k_railgun`.
- The schedule, DPS and TTK functions cover the same set without `k_railgun` ("slot rows").
- `hitsToKill` additionally covers `k_melee`.

**Per-shot damage:**
- `impact_hp = max(1, llround(penetratingHitpoints(firing.hit_impulse)))`. This is `projectileImpactDamage` at relative speed = `launch_speed`; an exploding row with `hit_impulse == 0` gets the 1-hp floor.
- `blast_hp = llround(blastCentreHitpoints(t))` (falloff 1), 0 without `weapon::Explosion`.
- `blast_delay = Fuse::fuse_after_impact` for a sticky row, else 0.
- `shot_hp = pellets · (impact_hp + blast_hp)`.
- Falloff 1 is valid because the contact point of a centre-mass hit lies within R/2 of the feet point for every suit and every modelled exploding row: `sqrt(radius² + (height/2)²) <= explosion radius / 2`. The leaf test checks this inequality, so a retune that breaks it fails loudly.

**Shot schedule, in ticks after the first held tick (index 0):**
- `offset(0) = max(0, ceil(weaponSpinup(t) / tick) - 1)`.
- Between consecutive shots: `ceil(cooldown / tick)`.
- After the shot that empties a magazine (shot index k with `(k+1) % magazineRounds == 0`): `1 + ceil(magazineReload / tick)` instead.

**Sustained DPS:**
- `shot_hp · N / ((offset(N) - offset(0)) · tick)` in seconds, with N = `magazineRounds(t)` for a magazine row and 1 otherwise.
- For a non-magazine row this is `shot_hp / (ceil(cooldown / tick) · tick)`.

**Hits to kill:**
- Slot rows and the railgun: the smallest n with `n · shot_hp >= k_shield_max_hitpoints + armor`.
- `k_melee`: the smallest n with `n · meleeHitArmorDamage(k_melee) >= armor` (melee bypasses the shield).
- Every other row, including `k_shock_lance` (its shock term depends on the target's energy): 0.

**Time to kill:**
- Build the damage events of shots 0, 1, 2, …: `pellets · impact_hp` at `offset(k)`, and `pellets · blast_hp` at `offset(k) + ceil(blast_delay / tick)` when `blast_hp > 0`.
- Accumulate them in tick order. TTK = (first tick whose cumulative damage reaches the pool) · tick.
- Shield regeneration never enters: for every slot row, the longest gap between consecutive damage events is below `k_shield_regen_delay`, and the leaf test checks it.

**Mismatch rule (binding for the coder):** if the sim test disagrees with a schedule or rounding rule above, the sim is the truth.
- Correct the leaf's code and Doxygen to the sim, and say so in the hand-off. Never change the sim in this plan.
- If a row behaves differently in kind (e.g. a round bounces off the target instead of hitting), exclude that row from the sim test by name, with a one-line comment stating the observed behaviour. Keep the leaf's documented model and report the row in the hand-off so the orchestrator files an issue.

### Public API sketch

```cpp
// unbound/kinematics/weapon_ttk.hpp
// What a weapon deals on direct hits under one reference condition: shooter and target at rest,
// point-blank (relative speed = launch_speed), every pellet a centre-mass direct hit, the target
// spawned with full shield and armor, the trigger held from a ready slot (full magazine, spin 0,
// cooldown 0, no switch), flight time excluded. Times are on the sim's tick grid
// (k_physics_tick_ns). Pure functions of the weapon, suit, shield and damage tables; the info page
// reads them through tools/info_stats; weapon_ttk_sim_test proves them against stepWorld.
namespace unbound {

/// \brief What one pellet of a weapon deals on a centre-mass direct hit, split the way the sim
///   applies it.
struct DirectHit {
    std::int32_t impact_hp = 0;  ///< the penetrating hit, applied on the hit tick
    std::int32_t blast_hp = 0;   ///< the blast at falloff 1; 0 for a row without weapon::Explosion
    NanosecondI64 blast_delay = 0 * ns;  ///< hit to blast: Fuse::fuse_after_impact of a sticky row, else 0
    std::uint8_t pellets = 0;            ///< weapon::describe(t).firing.pellets
};

/// \brief Whether `t` is a slot row: category side arm, small, medium or large, and neither
///   `k_ball_launcher` nor `k_boom_blaster`. Pure, constexpr.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] constexpr bool isSlotDamageRow(weapon::WeaponType t);

/// \brief The direct hit of one pellet of `t`; empty unless `isSlotDamageRow(t)` or
///   `t == k_railgun`.
/// \detail `impact_hp = max(1, llround(penetratingHitpoints(describe(t).firing.hit_impulse)))`
///   (projectileImpactDamage at relative speed = launch_speed; an exploding row with
///   hit_impulse 0 gets the 1-hp floor). `blast_hp = llround(blastCentreHitpoints(t))`, 0 without
///   an Explosion. `blast_delay` is `extension<weapon::Fuse>(t)->fuse_after_impact` when
///   `describe(t).behavior == k_sticky` and the row has a Fuse, else 0. Falloff 1 holds because a
///   centre-mass contact point lies within R/2 of the feet point for every suit (the leaf test
///   checks `sqrt(radius^2 + (height/2)^2) <= R/2` for every modelled exploding row and suit). Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] std::optional<DirectHit> directHit(weapon::WeaponType t);

/// \brief `pellets * (impact_hp + blast_hp)` of `directHit(t)`; 0 when that is empty. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] std::int32_t shotHitpoints(weapon::WeaponType t);

/// \brief The tick (counted from the first tick the trigger is held, index 0) on which shot `k`
///   (0-based) of `t` leaves; empty unless `isSlotDamageRow(t)`.
/// \detail `offset(0) = max(0, ceil(weaponSpinup(t) / tick) - 1)`; `offset(k+1) - offset(k)` is
///   `1 + ceil(magazineReload(t) / tick)` when `magazineRounds(t) > 0` and
///   `(k + 1) % magazineRounds(t) == 0` (the shot that empties the magazine; the reload starts on
///   the next tick), else `ceil(describe(t).cooldown / tick)`; tick = k_physics_tick_ns. So the
///   schedule is periodic with period `magazineRounds(t)` shots for a magazine row and evenly
///   spaced otherwise. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] std::optional<std::int64_t> shotTick(weapon::WeaponType t, std::size_t k);

/// \brief `t`'s sustained damage per second on direct hits, reloads included:
///   `shotHitpoints(t) * N / ((shotTick(t, N) - shotTick(t, 0)) * tick in s)` with
///   `N = magazineRounds(t)` for a magazine row, 1 otherwise; 0 unless `isSlotDamageRow(t)`. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] double sustainedDps(weapon::WeaponType t);

/// \brief The number of hits that kill a fresh `suit`.
/// \detail For `isSlotDamageRow(t)` or `t == k_railgun`: the smallest n >= 1 with
///   `n * shotHitpoints(t) >= k_shield_max_hitpoints + suit::describe(suit).armor` (shield first,
///   overflow to armor; a shot counts with all its pellets and its blast). For `k_melee`: the
///   smallest n >= 1 with `n * meleeHitArmorDamage(k_melee) >= suit::describe(suit).armor` (melee
///   bypasses the shield). 0 for every other row, `k_shock_lance` included (its shock term
///   depends on the target's energy). Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::int32_t hitsToKill(weapon::WeaponType t, suit::SuitType suit);

/// \brief Time from the first held tick until a fresh `suit` dies to `t`, flight excluded;
///   empty unless `isSlotDamageRow(t)`.
/// \detail Shot k deals `pellets * impact_hp` on tick `shotTick(t, k)` and, when `blast_hp > 0`,
///   `pellets * blast_hp` on tick `shotTick(t, k) + ceil(blast_delay / tick)`. The result is
///   (first tick on which the cumulative damage reaches `k_shield_max_hitpoints +
///   suit::describe(suit).armor`) * tick. Hence: without a blast delay it equals
///   `shotTick(t, hitsToKill(t, suit) - 1) * tick`; with one it is at most
///   `(shotTick(t, hitsToKill - 1) + ceil(blast_delay / tick)) * tick`, because impacts of later
///   shots can land before earlier blasts. Shield regeneration never enters: for every slot row
///   the longest gap between two consecutive damage events is below `k_shield_regen_delay` (the
///   leaf test checks it). Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::optional<NanosecondI64> timeToKill(weapon::WeaponType t, suit::SuitType suit);

}  // namespace unbound
```

`tools/info_stats/info_stats.cpp`, `printWeapon`'s Doxygen lists the weapon object's keys. Changed keys (every weapon object, `k_weapons` order, suits arrays in `k_suits` order):
- `blast_hp` (int): `llround(blastCentreHitpoints(type))`, 0 without an Explosion. It replaces `blast_damage`, which is removed.
- `blast_push` (number, kg·m/s): the Explosion's `peak_impulse`, 0 without one.
- `impact_hp` (int): `directHit(type)->impact_hp`; for `k_melee` and `k_shock_lance`, `meleeHitArmorDamage(type)`; else 0.
- `blast_delay_s` (number): `directHit(type)->blast_delay` in s, else 0.
- `shot_hp` (int): `shotHitpoints(type)`; for the two melee rows `meleeHitArmorDamage(type)`.
- `dps` (number): `sustainedDps(type)`.
- `to_kill` (array of int, one per suit): `hitsToKill(type, suit)`.
- `ttk_s` (array of number, one per suit): `timeToKill(type, suit)` in s, -1 when empty.

All other keys stay.

### Page (generator and template)

- `WEAPON_COLUMNS` order and cells:
  1. `dps`: integer, blank when 0.
  2. `per shot`:
     - `6 × 42` when pellets > 1;
     - `150 + 600` when `blast_hp > 0`, followed by ` (0.5 s)` when `blast_delay_s > 0`;
     - else `impact_hp`;
     - the shock lance reads `<impact_hp> + shock`.
  3. `TTK L`, `TTK M`, `TTK H`:
     - `<ttk two decimals>&nbsp;s (<to_kill>)` when `ttk_s >= 0`;
     - `(<to_kill>)` when only `to_kill > 0`;
     - else blank.
  4. `slot`, `fire rate`, `velocity`, `magazine`, `spin-up`, `blast` (radius only), as today.
  5. `knockback`: `<hit_impulse> + <blast_push> N·s` when both are > 0, else whichever is > 0.

  Remove the `pellets`, `blast dmg` and `hit impulse` columns. `weapon_card` keeps dropping columns no row of the family fills.
- `render_grenades`: each cell reads `<radius> m · <blast_hp> dmg`, plus ` + shock` for a `shock` payload. Rubber cells stay radius-only.
- Template `info_page.html`, directly after the Weapons `pitch` paragraph, add verbatim:
  `<p class="dim">dps: damage per second of a long burst of direct hits, reloads included. per shot: impact + blast of one direct hit. TTK L / M / H: time from pulling the trigger until a light, medium or heavy suit with full shield and armor dies, point-blank, every shot a direct hit; in brackets the hits it takes. Melee ignores the shield.</p>`
- Layout: the table keeps its `table-wrap` (horizontal scroll inside the card). The page must not overflow at 390 px.

## Acceptance criteria

1. `directHit`, `shotHitpoints`, `shotTick`, `sustainedDps`, `hitsToKill` and `timeToKill` exist in `//unbound/kinematics:weapon_ttk`, with the Doxygen above. Every number they return is derived from the weapon, suit, shield, damage and tick tables; the files contain no literal tuning value.
2. For every slot row except `k_mortar`, and for each of the light, medium and heavy targets, `weapon_ttk_sim_test` passes:
   - the first shot leaves on tick `shotTick(t, 0)` after the first held tick;
   - every non-lethal damage event on the target equals `pellets`-wise `impact_hp` or `blast_hp`;
   - the kill tick minus the first held tick minus the measured flight ticks equals `timeToKill(t, suit)`.
3. For every modelled exploding row and every suit, the leaf test checks the falloff-1 inequality. For every slot row it checks the regen-gap condition.
4. `bazel build //src/unbound/serve:info_page` succeeds.
   - Every weapon card's first column is `dps` for every slot row.
   - Disc S, the thumper, every grenade launcher and the mortar show a non-empty `per shot`.
   - Every slot row shows TTK L, M and H.
   - The railgun shows `per shot` and `(n)` hits.
   - The melee card shows per-hit damage, and hits for the blade.
5. Every non-rubber grenade-matrix cell shows a damage number.
6. `info_stats` JSON has the keys listed above. `blast_damage` appears nowhere in the tree.
7. `docs/issues/low-26-09-03-05-recompute-ttk-table.md` and its `\todo` in `weapon_table.hpp` are gone.
8. No weapon, suit, shield, damage or rating number changed (`git diff` touches no table header under `unbound/common/weapon`, `unbound/common/suit`, `unbound/game` except removing the `\todo` line).
9. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`unbound/kinematics/weapon_ttk_test.cc` (tester, from the header only). Loop over `weapon::k_weapons` and `suit::k_suits`; never hard-code which weapon kills in how many shots.

- `isSlotDamageRow`: true for every side arm, small, medium or large row except `k_ball_launcher` and `k_boom_blaster`. False for `k_none`, both melee rows, `k_railgun`, every arm throwable, grapple, protector, marker and `k_flag_throw`.
- `directHit`:
  - Classes:
    - a penetrating row (blast 0, delay 0, impact equals the formula from `hit_impulse`);
    - an exploding impact row (impact 1 exactly when `hit_impulse` is 0; blast equals `llround(blastCentreHitpoints)`);
    - a sticky exploding row (delay equals its Fuse's `fuse_after_impact`, impact from `hit_impulse`);
    - a bouncy exploding row;
    - a multi-pellet row (pellets equals the table's);
    - `k_railgun` present;
    - every non-modelled row empty.
  - The falloff-1 inequality for every modelled row with an Explosion and every suit.
- `shotHitpoints`: equals `pellets * (impact + blast)` for modelled rows, 0 for every other.
- `shotTick`:
  - empty for non-slot rows;
  - `shotTick(t, 0)` is 0 for every row without spin-up and positive for rows with spin-up;
  - within a magazine, and for non-magazine rows, consecutive differences equal `ceil(cooldown / tick)`;
  - the difference after the emptying shot equals `1 + ceil(reload / tick)`;
  - the schedule is periodic over at least two full magazines.
  - Boundary: k = magazine − 1 and k = magazine.
- `sustainedDps`:
  - 0 for non-slot rows;
  - for non-magazine rows equals `shotHitpoints / interval`;
  - for magazine rows equals the cycle formula and is below `shotHitpoints / interval`;
  - within one family of three sizes, non-decreasing from S to L. This is the CSV's "only dps increase with size"; if it fails, it is a finding for the balance pass, so the tester marks it `DISABLED_` with a comment only if it fails today and names the family.
- `hitsToKill`:
  - for every modelled row and suit, `n * shot >= pool` and `(n - 1) * shot < pool`;
  - non-decreasing light → medium → heavy;
  - `k_melee` uses armor only (pool without shield);
  - `k_shock_lance` and non-modelled rows give 0.
- `timeToKill`:
  - empty for non-slot rows, the railgun and melee;
  - for rows without blast delay, equals `shotTick(t, hitsToKill - 1) * tick`;
  - for sticky rows, it lies within `[shotTick(t, ceil(pool / (pellets*impact + pellets*blast)) - 1) * tick, (shotTick(t, hitsToKill - 1) + ceil(delay/tick)) * tick]`;
  - non-decreasing light → medium → heavy;
  - a one-hit kill without delay gives `shotTick(t, 0) * tick`.
  - Regen gap: for every slot row, every gap between consecutive damage events up to the heavy's kill is below `k_shield_regen_delay`.
- Must not be tested: any specific hitpoint, DPS, TTK or shot count; the table values themselves; the info page's text.

`src/unbound/physics/weapon_ttk_sim_test.cc` (coder writes it; it is the smoke scenario through `stepWorld`):
- Setup: `flatFloor()`. The shooter is a heavy (it carries every class) holding the weapon in a slot that fits it (`game/loadout.hpp`), with full magazines, team 0. The target of each suit stands on the floor along +x, at 3 m for rows without an Explosion and 10 m for rows with one (outside every blast radius around the shooter). Neither agent is spawn-held.
- Each tick: aim at the target's capsule centre (feet + height/2) and hold fire from the first tick. After every `stepWorld`, restore both agents' positions and velocities to their start values (anchored).
- Measure:
  - the first held tick;
  - the tick the shooter's first round spawns;
  - the first tick with a `DamageEvent` on the target;
  - every `DamageEvent`'s hitpoints;
  - the first tick after which the target's armor is 0 or it has left `agents`.
- Assert acceptance criterion 2 for every slot row except `k_mortar` (unarmed at point-blank per `deviation-mortar-fuse.md`) and each suit. A failure message names the weapon, suit, expected and measured ticks.

## Playtest steps

- P-INFO-weapons (orchestrator assigns the number): `bazel build //src/unbound/serve:info_page`, open `bazel-bin/src/unbound/serve/info.html`, Equipment → Weapons, at 1280 px wide and at 390 px (browser responsive mode).
  - Correct:
    - every card's first column is `dps`;
    - Disc S reads `1 + 500`-style per shot;
    - the mortar and every grenade launcher show damage;
    - TTK L ≤ M ≤ H in every row;
    - the grenade matrix shows damage in every non-rubber cell;
    - at 390 px the tables scroll inside their card and the page itself does not scroll sideways.
  - Wrong: empty cells for disc, mortar or launchers; `blast dmg` or `hit impulse` headers still present; page-level horizontal scroll.
  - Over-corrected: TTK columns on arm throwables or the boom blaster; numbers with more than two decimals.
- Read the impaler, ex-tip impaler, disc and chaingun cards and decide the balance-pass targets (developer judgement; feeds the follow-up plan).

## Sequencing

1. Leaf: `unbound/kinematics/weapon_ttk.hpp`/`.cpp`, BUILD target `:weapon_ttk`, a minimal `:weapon_ttk_test` the tester then extends. Builds and tests green on its own.
2. Sim cross-check: `src/unbound/physics/weapon_ttk_sim_test.cc` + BUILD target. Apply the mismatch rule (leaf follows the sim) until green. Depends on 1.
3. `tools/info_stats`: new keys and deps, `blast_damage` removed. In the same commit, `make_info_page.py` reads `blast_hp` instead (the `--strict` genrule otherwise breaks the build). Depends on 1.
4. Page: new `WEAPON_COLUMNS`, `render_grenades`, melee and railgun cells, template paragraph. `bazel build //src/unbound/serve:info_page`. Depends on 3.
5. Close ISSUE 26-09-03-05: delete the issue file and the `\todo` line in `weapon_table.hpp`. Run the four gate scripts.

Steps 2 and 3–4 are independent after 1. File-disjoint from every plan in `docs/plans/` today (`PLAN-packaging.md`, `PLAN-ship-v0.md`) except that any plan touching `make_info_page.py` must be sequenced after this one.

## Out of scope / follow-ups (for the orchestrator to file)

- Balance pass, from these numbers:
  - the ex-tip impaler's rating ignores its direct-hit impact;
  - the ex-tip impaler M breaks the S/L pattern (`hit_impulse` 140 vs 150, `explosive_damage` 497.5 vs 537.5);
  - disc, thumper, launchers and mortar deal only the 1-hp floor on a direct hit, against the CSV's "medium" / "miniscule direct hit dmg";
  - railgun per-shot damage;
  - the housekeeping items "weapon rating shall factor in splash vs non-splash and knockback" and "decide whether direct hit variant shall have higher rof or higher d per hit".
- The loadout screen, browser loadout tab and signs show the same honest DPS (needs the tick reachable from `//unbound/game` or the readout moved).
- Mortar TTK sim-checked at arming range. Melee TTK with swing timing. Railgun TTK with pouch and refill.
- The developer removes "investigate homepage damage tables" from `docs/backlog/ZZZ-housekeeping.md` once this lands (agents never write the backlog).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (tables, tick, shield; no new constants).
- [x] No new dependency edge violates MAP.md; no include cycle (`kinematics -> game`, `tools -> kinematics` exist).
- [x] Simulation invariants hold (no sim change; the leaf is pure and outside `stepWorld`).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
