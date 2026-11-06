# PLAN-damage-model-1-blasts: one blunt constant, every blast = push part + yield

Status: ready
Pair: normal (sim rules and balance data in three modules; mostly data, but many tests pin old values)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning":
> - impulse grenades flag drop leaves flag so close to player that it is instantly picked => maybe we can increase the impulse of it in general? => re-iterate on the impulse from damage formula and the base idea: if explosive has impulse to damage 1:1, then impulse has 2:1 -> maybe we go 3:1 (affects gren launcher etc. aswell) (name constant in plan for fast iterations in playtesting)

Developer decisions (planning session), the damage model this series builds:
- Every weapon damage is a **push part** (the blunt constant κ times the momentum the target actually receives) plus a **yield** (flat hitpoints: explosive yield, kinetic yield, or the shock's energy share). One κ for everything blunt: blasts, collisions, landings.
- Cornerstones: **disc launcher S**: push 4000 N·s, centre 500 hp. **Impulse grenade**: push 2000 N·s, centre 125 hp. κ is raised as far as both allow: `κ * 2000 N·s <= 125 hp` gives **κ = 1/16 hp per N·s**. At that value the impulse payload is pure push (yield 0) and the disc S is half push, half yield (250 + 250).
- Explosive grenade family: push 1000 N·s, centre damage stays 300.
- Disc M and L: push rises in proportion to their centre damage (8 N·s per hp, as the S).
- Grenade launchers and thumper sit next to the impulse grenade (their niche): grenade launcher S = the impulse grenade, M and L keep today's push ratios to S, the thumper equals the grenade launcher L.
- Shock payload pushes half the explosive payload of the same chassis (today's relation).
- Boom blaster loses its 10 % damage rule: every shockwave part deals its full push damage. Playtest found it too weak; it is a large-slot weapon.
- This plan is part 1 of 4 (see "Out of scope / follow-ups"). It leaves direct hits, crashes and landings on their current rules, so they change only through κ here.

Concept sources:
- `guidance/unbound - weapons - public summary.csv` rows `,,(default),does damage`, `,,(kinetic),"half damage, same knockback; can force flagdrop on direct hit (flies away (conced..))"`, `,,(shock),overcharge enemy (see melee); can force flagdrop on direct hit (drop without extra impuls)`, `,grenade launcher,"grenade projectile (high arc, medium- velocity); large splash, miniscule direct-hit extra damage; single-shot; rapid reload; best at denial of area"`.
- The "(kinetic)" row says "half damage, same knockback". Today the code already pushes 2x at half damage with no deviation file. After this plan the impulse grenade deals 125 of the explosive grenade's 300 and pushes 2x. The developer writes `guidance/deviation-impulse-payload.md` (human-owned; not the coder).
- `guidance/unbound - movement.csv` row `,general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"` (one constant, no per-weapon damage share).

## Goal

A blast's damage becomes readable as "what its push does plus what its charge adds", with one blunt constant shared by every push. The impulse payload becomes pure push, and the boom blaster's special damage share goes. Impulse weapons knock harder (1.67x), and the explosive grenade pushes 1.67x as far at the same damage. This is the base the next three plans move direct hits, collisions and landings onto.

## Scope

- In:
  1. `k_hitpoints_per_newton_second` 0.125 -> 0.0625 (`unbound/game/damage.hpp`).
  2. `k_penetration_factor` 8 -> 16, so a penetrating hit stays at 1 hp per N·s (rounds and melee unchanged until part 3).
  3. Every exploding row's `peak_impulse` and `explosive_damage` in `unbound/common/weapon/explosion.hpp` per the table below, and the table's Doxygen rewritten to the model.
  4. `weapon::Shockwave::damage_percent` deleted; a shockwave part deals `llround(bluntHitpoints(J))`.
  5. `payloadFactorPercent(k_impulse)` 50 -> 42 (`unbound/game/weapon_rating.hpp`), so the rated impulse rows stay inside the rating tolerance.
  6. The explosion constants of `DiscProjectile`, `GrenadeProjectile`, `MortarShell` (`src/unbound/physics/projectile.hpp`) read the explosion table instead of copying it (issue `low-26-09-19-14` item (b)).
- Out:
  - Direct hits (piercing factor, blunt direct hits, round masses, yields per round), crashes, landings, the ski turn: parts 2 to 4.
  - Melee and the speed lance (keep `penetratingHitpoints` through the factor 16).
  - Renaming `explosive_damage` to `yield` (follow-up; the Doxygen names it the yield).
  - `k_flag_conc_speed_mm_s`, flag push shares (`unbound/game/flag.hpp`, 0.1 flying / 0.05 planted, under tuning; no special handling here).
  - Explosion radii, fuses, cooldowns, the shock energy share.

## Current state

- `unbound/game/damage.hpp` (`//unbound/game:damage`, 372 of 1208 dependents):
  - `k_hitpoints_per_newton_second = 0.125`, anchored on "the disc launcher S, whose 4000 N·s blast-centre push deals its 500 hp".
  - `k_penetration_factor = 8.0`; `penetratingHitpoints(J) = 8 * bluntHitpoints(J)` = 1 hp per N·s.
  - `blastCentreHitpoints(w) = bluntHitpoints(peak_impulse) + explosive_damage`.
  - `meleeHitArmorDamage` reads `penetratingHitpoints`.
- `bluntHitpoints` readers (each changes with κ):
  - `physics/explosion.cpp` `applyExplosionForce`: agents `f * (bluntHitpoints(J) + Y)`; shock `f * bluntHitpoints(J) + shockHitpoints`; deployables.
  - `physics/shockwave.cpp:146-152`: the boom blaster part, `damage_percent / 100 * bluntHitpoints(J)`.
  - `physics/impact_damage.hpp` `impactHitpoints`: crashes, `floor(bluntHitpoints(J - m * 15 m/s))`.
  - `physics/projectile.cpp:913`: a bouncing contact, `llround(bluntHitpoints(agent mass * |Δv|))`.
  - `game/direct_hit.hpp` `directImpactHitpoints`: the blunt branch, body mass * relative speed, for rows without `hit_impulse`.
- `penetratingHitpoints` readers:
  - `game/direct_hit.hpp` (rows with `hit_impulse`);
  - `damage.hpp` `meleeHitArmorDamage`;
  - `physics_world.hpp:488-490` (melee);
  - `game/weapon_rating.hpp` `nominalShotDamage`.
- `unbound/common/weapon/explosion.hpp` (`//unbound/common:weapon`, 890 dependents): `weapon::Explosion {radius, peak_impulse, explosive_damage}`. Rows today: thumper 1.8e6 kg·mm/s; disc S/M/L 4e6 with Y 0/125/250; ex-tip crossbow and impalers 5e5, Y 237.5; grenade launcher S/M/L 1.2e6/1.488e6/1.8e6; mortar 9.6e6; explosive grenade (impact, bouncy, sticky), mine, ground mine 6e5, Y 225; impulse family 1.2e6; shock family 3e5; rubber family 0. The table Doxygen says "every row keeps its blast-centre damage and its push follows from the blunt constant; the arm impulse rows push twice and deal half the explosive rows', the arm shock rows push half". static_asserts:
  - exactly the exploding payloads have a row;
  - rubber rows are 0, the others have J > 0 and Y >= 0;
  - Y > 0 only on `k_explosive` payloads;
  - only the ex-tip rows also have `hit_impulse`.
- `unbound/common/weapon/shockwave.hpp`: `Shockwave::damage_percent` ("Share (0..100) of `bluntHitpoints(push impulse)` each push deals"), the boom blaster row `peak_impulse = 8e6`, `damage_percent = 10`, invariant `damage_percent <= 100` in `everyShockwaveRowIsConsistent`. `kinematics/projectile.hpp:116`: part impulse `peak_impulse / pellets * max(0, 1 - fraction)`.
- `src/unbound/physics/shockwave.hpp:89-90` documents the `damage_percent` rule.
- `unbound/game/weapon_rating.hpp` (131 dependents):
  - `k_baseline_dps = 750` (disc S: 500 hp per 0.6667 s);
  - `payloadFactorPercent(k_impulse) = 50`;
  - `k_rating_tolerance = 0.15`.
  - Rated impulse rows today sit exactly on target: grenade launcher S 150 / 0.4 s = 375 = 750 * 1.00 * 1.00 * 0.50; M 186 / 0.4 = 465 vs 468.75; L 225 / 0.4 = 562.5; thumper (side arm, 75 %) 225 / 0.8 = 281.25.
  - `ratingApplies` Doxygen calls the boom blaster "a heavy-only push weapon: no damage by default, nothing to rate".
- `src/unbound/physics/projectile.hpp` (`//src/unbound/physics:types`, 233 dependents): `DiscProjectile::k_explosion_peak_impulse = 4e6`, `k_explosion_explosive_damage = 0`; `GrenadeProjectile` 6e5 / 225; `MortarShell` 9.6e6 / 0. Only tests read them (`projectile_test.cc`). Issue `low-26-09-19-14-projectile-single-source.md` item (b) asks to derive them.
- Readers that follow by themselves: `game/loadout_stats.cpp:261-264` ("Blast <hp> ..., knockback <N·s>"), `tools/info_stats` (blast hp, push), `game/weapon_ttk.cpp:82`, `audio/sound_cues.cpp:230` (blast loudness from `blastCentreHitpoints`).
- Landings (`landingHitpoints`, quartic in removed speed, armor-relative) do not read κ.
- Tests reading these values (the coder runs them; retargets the ones that pinned numbers): `src/unbound/audio/sound_cues_test.cc`; in `src/unbound/physics/`: `boom_blaster_smoke_test.cc`, `explosion_test.cc`, `flag_hit_volume_test.cc`, `flag_step_test.cc`, `impact_damage_test.cc`, `physics_world_test.cc`, `projectile_contact_test.cc`, `projectile_test.cc`, `shockwave_test.cc`, `weapon_test.cc`; `src/unbound/serve/config_server_test.cc`; in `unbound/common/weapon/`: `arm_weapons_test.cc`, `shockwave_test.cc`, `weapons.test.cpp`; in `unbound/game/`: `damage_test.cc`, `direct_hit_test.cc`, `loadout_stats_test.cc`, `rubber_payload_test.cc`, `weapon_family_test.cc`, `weapon_rating_test.cc`, `weapon_ttk_test.cc`; `unbound/kinematics/shockwave_test.cc`. Issue `low-26-11-03-06-retune-coupled-tests` lists 13 targets that broke on a push-only retune.

## Design

No new file, no new dependency edge, no wire or snapshot-layout change (all values are compiled tables).

### Numbers

κ = `k_hitpoints_per_newton_second` = 0.0625 hp per N·s (`unbound/game/damage.hpp`). Source: the two cornerstones; it is the largest κ that leaves the impulse grenade's yield non-negative. Push damage as a share of armor is Δv / 80 m/s for every suit (5 armor hp per kg, all suits).

Rows of `k_explosion_extensions` (J = `peak_impulse` in N·s, Y = `explosive_damage`; centre = κ·J + Y):

| Rows | J old -> new | Push hp | Y old -> new | Centre old -> new | Light / medium / heavy Δv new (m/s) |
|---|---|---|---|---|---|
| `k_disc_launcher_s` | 4000 | 250 | 0 -> 250 | 500 | 40 / 13.3 / 5.7 |
| `k_disc_launcher_m` | 4000 -> 5000 | 312.5 | 125 -> 312.5 | 625 | 50 / 16.7 / 7.1 |
| `k_disc_launcher_l` | 4000 -> 6000 | 375 | 250 -> 375 | 750 | 60 / 20 / 8.6 |
| `k_mortar` | 9600 | 600 | 0 -> 600 | 1200 | 96 / 32 / 13.7 |
| `k_wrist_crossbow_ex`, `k_impaler_ex_s/m/l` | 500 | 31.25 | 237.5 -> 268.75 | 300 | 5 / 1.7 / 0.7 |
| explosive: `k_grenade_{impact,bouncy,sticky}_explosive`, `k_mine_explosive`, `k_ground_mine_explosive` | 600 -> 1000 | 62.5 | 225 -> 237.5 | 300 | 10 / 3.3 / 1.4 |
| impulse: the five `*_impulse` rows | 1200 -> 2000 | 125 | 0 | 150 -> 125 | 20 / 6.7 / 2.9 |
| shock: the five `*_shock` rows | 300 -> 500 | 31.25 | 0 | 37.5 -> 31.25 (+ shock) | 5 / 1.7 / 0.7 |
| `k_grenade_launcher_s` | 1200 -> 2000 | 125 | 0 | 150 -> 125 | 20 / 6.7 / 2.9 |
| `k_grenade_launcher_m` | 1488 -> 2480 | 155 | 0 | 186 -> 155 | 24.8 / 8.3 / 3.5 |
| `k_grenade_launcher_l` | 1800 -> 3000 | 187.5 | 0 | 225 -> 187.5 | 30 / 10 / 4.3 |
| `k_thumper` | 1800 -> 3000 | 187.5 | 0 | 225 -> 187.5 | 30 / 10 / 4.3 |
| rubber: the five `*_rubber` rows | 0 | 0 | 0 | 0 | 0 |

In kg·mm/s as written in the table: 2'000'000, 2'480'000, 3'000'000, 5'000'000, 6'000'000, 1'000'000, 500'000; the others are unchanged.

Relations the rows satisfy (the table Doxygen states them; the tester asserts them):
- Disc rows: κ·J = Y (half push, half yield), and J / centre is the same for S, M, L (8 N·s per hp).
- Impulse payload rows (`*_impulse`, grenade launchers, thumper): Y = 0; centre = κ·J.
- Every `*_impulse` arm row and `k_grenade_launcher_s` have equal J. `k_grenade_launcher_m` / `_s` = 1.24 and `_l` / `_s` = 1.5 (today's ratios). `k_thumper` = `k_grenade_launcher_l`.
- Every `*_shock` row's J is half the `*_explosive` row's J of the same chassis.
- Explosive arm rows and the ex-tip rows: centre unchanged.

Other constants:
- `k_penetration_factor` 8 -> 16: `penetratingHitpoints(J)` stays exactly 1 hp per N·s. Engineering choice: rounds and melee keep their numbers until part 3 replaces the factor.
- `payloadFactorPercent(k_impulse)` 50 -> 42. Source: the impulse rows' damage is 5/6 of before, and 50 * 5/6 = 41.7. New nominal vs target (target = 750 * size * profile * 0.42):

| Row | Nominal dps | Target | Deviation |
|---|---|---|---|
| grenade launcher S | 125 / 0.4 s = 312.5 | 315 | -0.8 % |
| grenade launcher M | 155 / 0.4 = 387.5 | 393.75 | -1.6 % |
| grenade launcher L | 187.5 / 0.4 = 468.75 | 472.5 | -0.8 % |
| thumper | 187.5 / 0.8 = 234.4 | 236.25 | -0.8 % |

- Boom blaster: a part at flown fraction `x` pushes `8000 / 7 * (1 - x)` N·s and now deals `llround(κ * that)`: 71 hp point blank per part (was 14), up to about 500 when all seven parts hit at once. The owner takes it on a boom jump (self damage always lands).

Consequences elsewhere, interim until parts 3 and 4 (every rule that reads κ follows it; nothing else changes):
- Crash (`impactHitpoints`): armor share `0.0125 * (Δv - 15 m/s)` instead of `0.025 * (...)`; lethal Δv 95 m/s instead of 55.
- Bouncing contact (ball, unarmed round): halves.
- Blunt direct hit (`directImpactHitpoints` rows without `hit_impulse`: discs, grenades, mortar shell): halves (a disc's direct part 104 -> 52 hp, its blast unchanged).
- Penetrating rounds and melee: unchanged (factor 16).
- Landings: unchanged (they do not read κ).
- Flags: blast pushes on flags rise with J (explosive and impulse families, grenade launchers, thumper 1.67x; disc M 1.25x, L 1.5x).

### Public API sketch

`unbound/game/damage.hpp`:

```cpp
/// \brief Hitpoints per N·s of momentum a blunt push delivers (κ): the push part of every blast,
///   shockwave part, crash, surface impact and bouncing round. 1/16.
/// \detail Fixed by the two cornerstone rows: the disc launcher S's 4000 N·s blast-centre push
///   deals 250 hp, half of its 500 (its yield is the other half), and the impulse grenade's
///   2000 N·s push deals its whole 125 hp (yield 0). It is the largest κ that keeps the impulse
///   grenade's yield non-negative. With every suit at 5 armor hp per kg, a push that changes a
///   suit's velocity by Δv removes Δv·κ/5 of its full armor, the same share for every suit.
inline constexpr double k_hitpoints_per_newton_second = 0.0625;

/// \brief How many times more hitpoints a penetrating hit (a round of a row with a `hit_impulse`, a
///   melee swing) deals per N·s than a blunt push: 16, so a penetrating hit deals exactly 1 hp
///   per N·s.
inline constexpr double k_penetration_factor = 16.0;
```

`bluntHitpoints`, `penetratingHitpoints`, `blastCentreHitpoints`: signatures and formulas unchanged. `blastCentreHitpoints`'s `\brief` gains: "the push part `bluntHitpoints(explosion.peak_impulse)` plus the yield `explosion.explosive_damage`".

`unbound/common/weapon/explosion.hpp`:

```cpp
/// @brief Splash of an exploding payload: a push part and a yield
struct Explosion {
    MilliMeterF64 radius = 0.0 * mm;
    /// @brief Push at the centre; full out to half the radius, then linear to 0 at the radius. Its
    ///        damage (the push part) is `bluntHitpoints(peak_impulse)` (unbound/game/damage.hpp)
    MomentumF64 peak_impulse = 0.0 * kg * mm / s;
    /// @brief The yield: hitpoints at the centre on top of the push part (same falloff); > 0 only
    ///        for the explosive payload
    double explosive_damage = 0.0;
};

/// @brief \ref Explosion of every weapon whose payload explodes
/// @details A row's centre damage is its push part plus its yield. The impulse payload (arm
///          impulse rows, grenade launchers, thumper) is pure push (yield 0); the arm impulse
///          rows and the grenade launcher S push alike, the launcher M and L push 1.24 and 1.5
///          times the S, the thumper as the L. The disc rows push in proportion to their centre
///          damage and split it half push, half yield. The arm shock rows push half the arm
///          explosive rows of the same chassis. Mines explode like grenades. The rubber rows
///          neither push nor damage; their radius is the rubber patch's.
inline constexpr std::array k_explosion_extensions = /* rows per the table */;
```

`unbound/common/weapon/shockwave.hpp`: `Shockwave` loses `damage_percent`; the `k_shockwave_extensions` `@details` becomes "Every push deals its blunt push damage (`bluntHitpoints`); the wave grows fast with the distance flown." `everyShockwaveRowIsConsistent` drops the `damage_percent <= 100` term.

`src/unbound/physics/shockwave.hpp` (`applyShockwavePushes` Doxygen), the agent paragraph becomes:

```cpp
///   ... rounded to whole mm/s, and its id is recorded. The push also deals
///   `llround(bluntHitpoints(J))` hitpoints through `applyDamage` (shield first, at `now`) where
///   `damageLands(p.spawn.owner, p.spawn.owner_team, agent, rules.friendly_fire)` (self always
///   lands); when hitpoints are removed `damage_out` gets a `DamageEvent` {...unchanged...}. At 0
///   no hitpoints, no `DamageEvent`. A push never forces a flag drop.
```

`unbound/game/weapon_rating.hpp`:

```cpp
/// \brief Payload factor in percent: `weapon::PayloadType::k_impulse` 42 (an impulse weapon is
///   pure push: its centre damage is its push part alone), every other payload (including
///   `k_none` and `k_count`) 100.
[[nodiscard]] constexpr int payloadFactorPercent(weapon::PayloadType payload);
```

`ratingApplies`'s Doxygen: the boom blaster's reason becomes "(a heavy-only push weapon whose damage is its push part, hand-tuned, not rated)"; the list of rated rows is unchanged.

`src/unbound/physics/projectile.hpp`: `DiscProjectile`, `GrenadeProjectile`, `MortarShell` keep `explosionPeakImpulse()` / `explosionExplosiveDamage()` (signatures unchanged). Their values come from `weapon::extension<weapon::Explosion>` of `k_disc_launcher_s`, `k_grenade_impact_explosive` and `k_mortar`; the `k_explosion_peak_impulse` / `k_explosion_explosive_damage` literal members are deleted.

### Blast radius

| Header | Target | Dependents (of 1208) | Step |
|---|---|---|---|
| `unbound/common/weapon/shockwave.hpp` | `//unbound/common:weapon` | 890 | 1 |
| `src/unbound/physics/shockwave.hpp` / `.cpp` | `//src/unbound/physics:sim` | 225 | 1 |
| `unbound/game/weapon_rating.hpp` (doc in step 1, value in step 3) | `//unbound/game:weapon_rating` | 131 | 1, 3 |
| `src/unbound/physics/projectile.hpp` | `//src/unbound/physics:types` | 233 | 2 |
| `unbound/game/damage.hpp` | `//unbound/game:damage` | 372 | 3 |
| `unbound/common/weapon/explosion.hpp` | `//unbound/common:weapon` | 890 | 3 |

`//unbound/common:weapon` is included by most of the tree. Its two edits are value and Doxygen changes plus one field deletion whose only readers are in physics and tests, so the API stays stable for every other dependent. Expected size: 7 production files, about 12 test files retargeted, 3 modules (`common`, `game`, `physics`), about 80 coder turns (three full rebuilds, test retargeting dominates).

### Derived data

- Kernel identity hash (`physics/kernel_identity_test.cc`): changes in step 1 if the scenario fires the boom blaster, and in step 3 (κ, rows). Re-pin per failing step; commit messages name the rule. The orchestrator copies the final hash into STATUS's version block.
- Snapshot version: unchanged (no serialized field). Replays recorded before replay differently (dev only).
- Info page (`tools/info_stats`, `info_stats_reference`): regenerated from the tables; `info_stats_test` compares two readers of the same headers.
- Weapon rating: `weapon_rating_test` must stay green with the 42 % factor (margins above).
- TTK model (`weapon_ttk`), loadout panel text ("Blast ..., knockback ..."), sound loudness: follow the tables.
- Interim crash, bounce and blunt direct-hit damage halve (above), until parts 3 and 4.

## Acceptance criteria

1. `unbound/game/damage.hpp`: `k_hitpoints_per_newton_second == 0.0625`, `k_penetration_factor == 16.0`, Doxygen as sketched.
2. `unbound/common/weapon/explosion.hpp`: every row's `peak_impulse` and `explosive_damage` equals the Numbers table; the table `@details` states the relations above.
3. `grep -rn damage_percent src unbound tools` finds no `Shockwave::damage_percent` (only `shock_damage_percent` / `k_shock_damage_percent_of_energy`, which are the shock payload's).
4. `src/unbound/physics/shockwave.cpp` deals `llround(bluntHitpoints(sweep.impulse))` per agent push.
5. `payloadFactorPercent(k_impulse) == 42`; `weapon_rating_test` green.
6. `src/unbound/physics/projectile.hpp` has no `k_explosion_peak_impulse` / `k_explosion_explosive_damage` literals; the three classes read the table. Item (b) is removed from `docs/issues/low-26-09-19-14-projectile-single-source.md` and the issue's other items remain.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` green.
8. `kernel_identity_test` re-pinned in the commits that change the sim; their messages name the change.
9. Retargeted tests assert relations to the named constants or table fields, not the literals 0.0625, 16, 42, 2000, 1000, 5000, 6000, 125 or 237.5.

## Test contract

- `bluntHitpoints(J)` (contract unchanged): 0 for J <= 0, linear, additive; `bluntHitpoints(J) == k_hitpoints_per_newton_second * J[N·s]`. Boundary: J = 0 and J = 1e-9 N·s (just above).
- `penetratingHitpoints(J) == k_penetration_factor * bluntHitpoints(J)`, and equals J in N·s within 1e-12 relative (the "1 hp per N·s" promise, a documented contract).
- `blastCentreHitpoints(w)` for every row of `k_explosion_extensions`: `bluntHitpoints(peak_impulse) + explosive_damage`; 0 for a weapon without a row.
- Table relations, for every row in its class (Numbers > Relations): disc rows `bluntHitpoints(J) == Y` and equal `J / blastCentreHitpoints` across S, M, L; impulse-payload rows Y == 0; equal J across the arm impulse rows and `k_grenade_launcher_s`; the launcher M/L ratios 1.24 and 1.5 to S within 1e-9; thumper J == launcher L J; shock J == half of the explosive J per chassis (impact, bouncy, sticky, mine, ground mine); the explosive arm rows' centre equals the ex-tip rows' centre.
- Cornerstones (relations, not literals): the disc S's push part equals its yield; the impulse grenade's centre damage equals its push part.
- `applyExplosionForce`: an agent at the centre of a non-shock blast takes `llround(bluntHitpoints(J) + Y)` (minus armor reduction where it reaches armor) and gains `J / suit mass`. A shock blast deals `llround(bluntHitpoints(J) + shockHitpoints(energy, 1))`. At the edge (falloff 0): nothing. One unit inside the half radius: still full falloff (existing classes; the values follow the table).
- `applyShockwavePushes`: an agent touched by a part takes exactly `llround(bluntHitpoints(J_part))` from `applyDamage` and a `DamageEvent` when removed > 0. A part whose push rounds to 0 hp deals nothing and emits no event. A boom jump (owner, `bounces >= 1`) damages the owner by the same rule.
- `payloadFactorPercent`: `k_impulse` < every other payload's 100; every rated row within `k_rating_tolerance` of `targetDps` (existing test).
- `DiscProjectile` / `GrenadeProjectile` / `MortarShell`: `explosionPeakImpulse()` and `explosionExplosiveDamage()` equal their rows (`k_disc_launcher_s`, `k_grenade_impact_explosive`, `k_mortar`).
- Smoke (through `stepWorld`): an impact-chassis impulse grenade lands on flat ground 1 m from a standing light (inside half the blast radius, so falloff 1, and no direct hit). The light loses `llround(bluntHitpoints(J))` hitpoints in total (shield first, then armor minus its reduction) and its velocity changes by `J / mass` along the blast direction, within one tick of gravity. The same at a heavy removes the same hitpoints and gives `J / heavy mass`.
- Must not be tested: the literal κ, factor, rating percent, row J or Y values; light/medium/heavy launch speeds; how far a flag flies.

## Playtest steps

Next free IDs: `P-WPN-63`, `P-MOV-24`.

- P-WPN-63 Blast model (`testbed`, `bots 3`, tdm, a light, a medium and a heavy bot standing still; 3D, then 2D):
  - Disc S at a light's feet: same damage and launch as before. Disc M and L disc jumps (medium with M, heavy with L): visibly higher than before (M 1.25x, L 1.5x the push).
  - Explosive grenade at a light's feet: same damage, the light flies clearly further (10 m/s instead of 6).
  - Impulse grenade at a light's feet: less damage than before (125 vs 150), launch clearly stronger (20 m/s instead of 12). The grenade launchers and the thumper the same (1.67x push, 5/6 damage).
  - Boom blaster point blank on a light bot: real damage now (a full hexagon hit takes most of a fresh light's shield and armor); a boom jump costs the heavy some health. Over: one boom shot kills a fresh medium from across a room.
  - Crash a light into a heavy at about 40 m/s: less armor lost than before (interim, until part 4). Wrong: more.
  - Correct overall: discs feel unchanged, impulse weapons knock harder and hurt slightly less. Wrong: disc S damage or push changed.
- P-MOV-24 Explosive jumps: a medium disc-jumps with disc M and a heavy with disc L from flat ground; a light jumps with an impulse grenade at its feet. Correct: all clearly higher than before, no suit loses noticeably more health than before.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own and is one commit.

1. Boom blaster rule: delete `Shockwave::damage_percent`, its invariant term and the row value in `unbound/common/weapon/shockwave.hpp`; `src/unbound/physics/shockwave.cpp` deals `llround(bluntHitpoints(sweep.impulse))`; `src/unbound/physics/shockwave.hpp` Doxygen; `ratingApplies` Doxygen in `weapon_rating.hpp`. Retarget `shockwave_test.cc` and `boom_blaster_smoke_test.cc` (they read `damage_percent`). Re-pin the hash if it fails. Commit "boom blaster: every part deals its push damage".
2. `src/unbound/physics/projectile.hpp`: the three classes read the explosion table; delete the literal members. Fix `projectile_test.cc` / `MortarShellTest.MatchesChosenConstants` only where they named the deleted members. Edit `docs/issues/low-26-09-19-14-projectile-single-source.md`: delete item (b). No behaviour change, hash unchanged. Commit "projectile classes read the explosion table".
3. Model values: `damage.hpp` (κ, factor, Doxygen), `explosion.hpp` (rows, Doxygen), `weapon_rating.hpp` (42). These are coupled: the bands hold only when all three change together, so they are one commit. Run `tools/run_tests.sh`; retarget every failing test that pinned an old value as a relation (Test contract), listing them in the hand-off. Re-pin the hash. Commit "damage model: κ 1/16, blasts as push plus yield".

Shares no file with `PLAN-runway.md` or `PLAN-stress-host-profile.md` except possibly `physics/kernel_identity_test.cc` (hash); do not run it in parallel with another plan that re-pins the hash.

## Out of scope / follow-ups

The series, each a plan of its own, in this order (decided with the developer; numbers below are decisions, to be re-verified against the code when each plan is written):

- **Part 2, round masses** (data and one helper): round mass per weapon, not per shared body.
  - Bullet body (`k_bullet_light`) 0.15 -> 0.04 kg (the projectile, not the cartridge); rail slug stays 0.1 kg.
  - Disc launcher and shuriken rounds by size: S 4, M 5, L 6 kg. `k_disc` is shared by six rows and read by render, audio and modelling switches, so prefer a per-weapon mass extension read through one `roundMass` helper over three new `ProjectileType`s.
  - Round drag is a deceleration coefficient (`air_drag` per mm, mass-free), so flight is unchanged. Blast pushes on flying rounds and the round pair pass change with mass.
- **Part 3, direct hits through the collision rule.** One contact function in `game/`, `J = μ (1 + e) w`, damage `κ μ (1 + e) max(0, w - w_safe)` + the row's yield, with:
  - μ the reduced mass, w the normal closing speed, e = 0 for a round that ends its flight on the target (despawn, stick, explode) and the body's restitution for a bouncing one;
  - w_safe = 15 m/s; push = J.
  It replaces `k_penetration_factor` and `hit_impulse` for rounds, the blunt direct-hit branch (which today damages without pushing) and the bouncing-contact rule. The closing-speed scaling of piercing damage goes (only the push part scales). Yields per hit:

  | Row | Yield |
  |---|---|
  | chaingun S/M/L, shotgun pellet | 31 |
  | pistol | 53 |
  | rail | 250 (total ~281 on a light at launch speed; the developer accepts the small dps rise) |
  | crossbow, impalers | 400 (+~2 push) |
  | ex-tip direct hit | 50 (+~2 push) |
  | shuriken S / M / L | 635 / 795 / 950 |

  The shuriken L at 950 + 0.354 * (w - 15) one-shots a fresh light (needs 1001) only from w >= 158 m/s; the developer requires no one-shot below 150 m/s. This closes issue `high-26-11-03-02`. Rating `nominalShotDamage` needs a nominal target for the push part (a light at rest at launch speed).
- **Part 4, body contacts and the ski turn.**
  - Crashes and landings use the part 3 contact function. Terrain is infinite mass and e = 0.05 for agents.
  - Head-on armor share = `0.013125 * (w - 15)`: 0 at a 10 m/s run (fixes "a heavy running into a wall gets damaged"), 50 % at 53 m/s, lethal at 91 m/s.
  - `landingHitpoints`, `landingKeptEnergyFraction` and the energy-keeping `resolveLandingVelocity` go: the contact removes the normal speed, except the 5 % bounce.
  - While ski is engaged, the ski field rotates the velocity toward the surface plane by at most `θ_ski` per tick (start 30 degrees, named constant), keeping its speed, every tick it approaches, with no speed gate. With no tangent it turns toward the ski heading. The part it does not turn hits as usual.
  - Needs a scripted probe (downhill skiing, half pipe, the tutorial courses, landings at 20 to 60 m/s) before it is ready.
- **Melee** onto push part + yield (blade 200 N·s push -> `κ * 200` + yield), so `k_penetration_factor` can go entirely (after part 3).
- Rename `Explosion::explosive_damage` to `yield` (with `applyExplosionForce`'s parameter and `ProjectileYieldProperties::explosion_explosive_damage`).
- Developer: `guidance/deviation-impulse-payload.md` for the "(kinetic) half damage, same knockback" row.
- Conc'd flag landing next to its carrier (open; a backlog item for the developer).
  - `applyForcedFlagDrops` runs after the blast passes and gives the flag the carrier's post-blast velocity plus a fixed `k_flag_conc_speed_mm_s` (8 m/s) along the round's velocity. A stronger blast moves the carrier, not the gap.
  - A thrown grenade usually hits while descending, so that direction often points into the ground and the flag plants at the carrier's feet. The 250 ms owner grace covers only a flying flag.
  - With the flying share at 0.1, a 10 kg flag gets the same blast Δv per N·s as a 100 kg light, so physics alone never separates them.
  - Candidates: raise the conc speed, put an upward floor on its direction, or extend the grace to a force-dropped flag in any state.
