# PLAN-weapon-numbers: same projectile, same damage

Status: ready
Pair: normal
Backlog source: docs/backlog/weapon-balancing.md ("all same projectiles must have the same dpp", "chaingun/pistol/shotgun: 30", "impaler: 400 direct hit", "impaler ex: 50 direct hit + 300 explosion", "shuriken: same rof as disc, more direct hit damage per projectile"), with the developer's session decisions: bullets 33, pistol 55 as an exception, shotgun keeps 0.9 s with pellets adapted and a symmetric spread, impaler reloads evenly spaced, crossbows keep 1 s reload and rate about 300-400 DPS, shuriken S/M/L keep different damage. docs/backlog/weapon-balance-pass.md.
Concept sources: guidance/unbound - numbers - weapons.csv rows "pistol ... fast, low", "shotgun ... slow, low (high burst) ... fixed spread pattern", "small impaler ... medium+ ... 2", "small disc launcher ... medium+ ... medium direct hit dmg", "small shuriken launcher ... medium, high-".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Fourth of eight plans, after PLAN-armor-reduction-sim.

## Goal

A player can learn what a projectile does: one bullet, one bolt and one ex-tip bolt deal one number, and sizes differ by how fast or how much they fire. Impalers stop killing a heavy in one magazine. This closes the direct-hit question and replaces the rows fitted one by one.

## Scope

- In: the table below; the shotgun's 8-pellet pattern; both crossbows leave the rating; rating docs; a test that holds the family rule.
- Out: thumper, grenade launchers, discs, mortar, railgun, melee, thrown grenades (unchanged data); knockback (blast `peak_impulse` stays); making the rating see direct damage on exploding rows.
- Note: lowering a row's `hit_impulse` also lowers its push, because one number drives both. That is accepted.

## Current state

- `unbound/common/weapon/weapons.hpp` `k_weapons`: rows with `hit_impulse`, `cooldown`, `pellets`.
- `unbound/common/weapon/explosion.hpp` `k_explosion_extensions`; `magazine.hpp` `k_magazine_extensions`.
- `unbound/common/weapon/weapon_table.hpp`: `k_shotgun_pattern` (6 rows), `k_shotgun_ring_tan`, `pellet_detail::shotgunPatternIsAnEvenPentagon`, a `static_assert` on pattern size. `pellets` is a `U8`, and `world_step.cpp` spawns one round per pellet.
- `unbound/game/weapon_rating.hpp`: `ratingApplies` lists the rated rows; its pistol note says damage is "pinned to its projectile's other users"; a `\todo ISSUE 26-10-28-09` sits on `k_baseline_dps`.
- Issues: 26-10-28-09 is closed here. 26-07-19-06 item (a) is done by this pass; the orchestrator removes that item, item (c) stays. Tests pinning old values include `weapon_test.cc` line 113 and `projectile_test.cc` line 2613 (`pellets == 6`).

## Design

Only data, one pattern, and the rating's exempt list. No API signature changes, no new files except a test, no wire or map change.

Numbers. Each row's source is the developer's decision or its rating target, `750 * size% * profile% * payload%`. Time-to-kill figures were calculated by hand with the `weapon_ttk.hpp` model; `weapon_ttk_test` and the page are authoritative.

| Row | Field | Today | New | Source |
|---|---|---|---|---|
| `k_pistol` | `hit_impulse` | 55.8 | 55.0 kg·m/s | developer: exception, in band |
| `k_shotgun` | `hit_impulse` | 42.0 | 33.0 | shared bullet |
| `k_shotgun` | `pellets` | 6 | 8 | 281 target at 0.9 s, 293 nominal |
| `k_chaingun_m` | `hit_impulse` | 31.0 | 33.0 | shared bullet |
| `k_chaingun_l` | `hit_impulse` | 29.7 | 33.0 | shared bullet |
| `k_shuriken_launcher_s/m/l` | `cooldown` | 500 ms | 666'666'667 ns | disc's rate |
| `k_shuriken_launcher_s/m/l` | `hit_impulse` | 500 / 625 / 750 | 665 / 831 / 998 | targets 997.5 / 1246.9 / 1496.3 at that rate |
| `k_impaler_s/m/l` | `hit_impulse` | 823 / 763.7 / 810.5 | 400 | draft |
| `k_impaler_ex_s/m/l` | `hit_impulse` | 150 / 140 / 150 | 50 | draft |
| `k_impaler_ex_s/m/l` | `explosive_damage` | 537.5 / 497.5 / 537.5 | 237.5 | 300 centre with the unchanged 500 N·s push's 62.5 |
| `k_wrist_crossbow` | `hit_impulse` | 748 | 400 | same bolt |
| `k_wrist_crossbow_ex` | `hit_impulse` | 112.5 | 50 | same bolt |
| `k_wrist_crossbow_ex` | `explosive_damage` | 481.25 | 237.5 | same bolt |
| `k_impaler_s/m/l`, `k_impaler_ex_s/m/l` | `Magazine::reload` | 1.5 / 2.0 / 2.5 s | 650 / 750 / 850 ms | developer: even spacing |

`k_chaingun_s` is already 33. Crossbow reloads stay 1 s.

Nominal DPS of every changed rated row against its target, 15 % tolerance:

| Row | Nominal | Target | Off by |
|---|---|---|---|
| Shotgun | 293 | 281 | +4.3 % |
| Chaingun M | 660 | 619 | +6.7 % |
| Chaingun L | 825 | 743 | +11.1 % |
| Shuriken S/M/L | 998 / 1247 / 1497 | 998 / 1247 / 1496 | about 0 % |
| Impaler S | 1000 | 998 | +0.3 % |
| Impaler M | 1333 | 1247 | +6.9 % |
| Impaler L | 1500 | 1496 | +0.3 % |
| Impaler ex S | 750 | 750 | 0 % |
| Impaler ex M | 1000 | 938 | +6.7 % |
| Impaler ex L | 1125 | 1125 | 0 % |

Shuriken L's 998 stays below a light's 1000 pool: raising it makes a one-shot, which the CSV rules out.

Shotgun pattern: index 0 is the centre `{0, 0}`; index k = 1..7 is `k_shotgun_ring_tan * (cos a, sin a)` with `a = 9 + (k - 1) * 360 / 7` degrees, baked to 6 decimals: a regular heptagon around a centre. The 9-degree turn keeps every `up_mix` distinct and non-zero, which is what keeps the fan wide in a clamped session. The ring tangent is unchanged. Rename `shotgunPatternIsAnEvenPentagon` to `shotgunPatternIsAnEvenRing`, with its check unchanged except it no longer implies a count; the size `static_assert` already ties the pattern to `pellets`.

Rating: `k_wrist_crossbow` and `k_wrist_crossbow_ex` move to the `false` cases of `ratingApplies`, as a hand-tuned sidearm tier. Their DPS (about 400 and 350) is the developer's choice, well below the size-and-profile target.

### Public API sketch

No signature changes. Changed contracts:

```cpp
// unbound/common/weapon/weapon_table.hpp

/// \brief The shotgun's fixed 8-pellet spread pattern: index 0 the centre {0, 0}; index k = 1..7
///   `k_shotgun_ring_tan * (cos a, sin a)` with a = 9 + (k - 1) * 360 / 7 degrees, baked to 6
///   decimals (a regular heptagon around the centre). Indexed by the pellet number of a shot.
/// \detail A regular ring around a centre averages to zero, so the shot's mean direction is the
///   aim. The 9-degree turn keeps every row's `up_mix` distinct and none of the ring's at 0: in a
///   clamped (2D) session only `up_mix` survives the slice projection, so the fan stays visibly
///   wide in both movement modes.
inline constexpr std::array<ShotgunPelletMix, 8> k_shotgun_pattern;
```

```cpp
// unbound/game/weapon_rating.hpp, ratingApplies

/// \brief Whether the rating rule holds `t`'s `nominalDps` to `targetDps(...)` within
///   `k_rating_tolerance`. False for `k_melee`, `k_shock_lance`, `k_ball_launcher`, `k_railgun`,
///   `k_mortar`, `k_boom_blaster`, an arm throwable, `k_pistol` (a magazine sidearm, hand-tuned,
///   its per-shot damage an exception above the shared bullet), `k_wrist_crossbow` and
///   `k_wrist_crossbow_ex` (hand-tuned sidearms: they share the bolt's damage and keep a slow
///   reload, so they sit far below the size and profile band), and `k_none`. True for every other
///   row.
/// \pre `t` is a valid weapon::WeaponType.
[[nodiscard]] constexpr bool ratingApplies(weapon::WeaponType t);
```

Family rule, stated for the tester:
- Every row firing `k_bullet_light` except `k_pistol` has one `hit_impulse`.
- Every plain-bolt row has one `hit_impulse`; every ex-tip row has one `hit_impulse` and one `blastCentreHitpoints`.
- Every shuriken row has the disc rows' `cooldown`, and more direct damage per projectile than a disc's direct hit; S, M and L rise strictly.
- Impaler reloads are evenly spaced and rise from S to L; each ex-tip row's reload equals its plain row's.

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `weapons.hpp`, `explosion.hpp`, `magazine.hpp`, `weapon_table.hpp` | `//unbound/common:weapon` | 787 |
| `weapon_rating.hpp` | `//unbound/game:weapon_rating` | 127 |

The weapon headers are unavoidable: this plan is their edit. They are all one rebuild, so the data goes in together, and there is no API change for dependents to follow.

Size: 5 production files plus a new test and test updates. Two modules. About 100 coder turns, nearly all in test fallout; expect more in tests that hard-code `k_impaler` damage or the shuriken's cooldown than in the data itself.

## Acceptance criteria

- Every row in the numbers table holds its new value, and nothing outside the table changed in `k_weapons`, `k_explosion_extensions` or `k_magazine_extensions`.
- The family rule above holds.
- `k_shotgun_pattern` has one row per pellet, its mean is on the aim, every ring pellet sits on the ring radius, and every `up_mix` is distinct.
- Every `ratingApplies` row is within `k_rating_tolerance` of `targetDps`.
- `ratingApplies` is false for both crossbows and for the pistol.
- `sustainedDps` of each crossbow is at most 400, the developer's range.
- No shot from any row kills a fresh light in one hit, except the mortar.
- Impaler L's full magazine does not kill a fresh heavy.
- Disc S still takes 3 / 5 / 9 full splashes on light, medium and heavy.
- `weapon_ttk_sim_test` passes for every slot row against every suit.
- ISSUE 26-10-28-09's file and its code link are gone.

## Test contract

- Family rule: a new test `unbound/game/weapon_family_test.cc`, target `//unbound/game:weapon_family_test`, asserts each relation in the family rule by iterating the tables, never by literal.
- `k_shotgun_pattern`: the existing pattern checks over the new size; replace `pellets == 6` pins with `k_shotgun_pattern.size()`.
- `ratingApplies`: exempt set updated; the rating test itself runs unchanged.
- `directHit`, `hitsToKill`, `timeToKill`: existing relations hold; no new literals.
- Clamped session: every shotgun pellet keeps a distinct vertical offset.
- Smoke: `weapon_ttk_sim_test` already exercises every row through `stepWorld`.
- Tests that pin an old tuning value are rewritten to a relation or deleted, not updated to a new literal. Do not test: the table's numbers as literals, including 33, 55 and 400. The one exception is what the plan already lists as a contract: shot counts for disc S in PLAN-armor-reduction-sim.

## Playtest steps

`./play --host`, bots on each suit.

- Chaingun, pistol, shotgun: each hit on a bot reads the same whichever chaingun size you carry; the pistol hits noticeably harder per shot. Shotgun at 10 m: eight pellets in a clear ring around the aim point, no lopsided side.
- 2D slice session (as in P-WPN-24), shotgun at a wall: the fan is still spread vertically with all pellets distinct.
- Impaler L on a heavy: a full magazine leaves it alive, with shield gone and armor well down. Wrong: dead in one magazine. Over-corrected: the reload makes it feel like a second chaingun.
- Crossbow: one bolt, a clear pause. It should feel like a sidearm with weight, not a primary. Wrong: refires as quickly as the shotgun.
- Shuriken S against disc S at range: the shuriken rewards the direct hit, and the disc's splash forgives a miss. Watch whether the shuriken has a reason to exist: their direct-hit kill times now match.
- Loadout screen, wall signs and info page: numbers updated, with the known mismatch of issue 26-10-28-08.

## Sequencing

1. `weapon_table.hpp` and the `k_shotgun` row in `weapons.hpp`: pattern, `pellets` and `hit_impulse` together. The `static_assert` ties pattern to pellets, and 8 pellets at the old 42 would fail the rating test. Pin fixes.
2. `weapon_rating.hpp`: crossbows out of the rating, docs. Green before the data moves.
3. `weapons.hpp`, `explosion.hpp`, `magazine.hpp`: every remaining number in one commit, with the test updates, because the rating and sim tests fail on any partial state of a family. Delete the file of ISSUE 26-10-28-09 and its link in `weapon_rating.hpp` here.
4. `weapon_family_test.cc` and its target.

Requires PLAN-armor-reduction-sim. The numbers are independent of it, but its disc and TTK checks are what this plan's acceptance leans on.

## Out of scope / follow-ups

The rest of docs/backlog/weapon-balance-pass.md, in order:

- PLAN-weapon-ttk-to-game, then PLAN-dps-readouts: 26-10-28-08.
- PLAN-ttk-model-gaps: 26-10-28-10, 26-10-31-01, and 26-10-28-06, which the developer accepted.
- PLAN-weapon-test-decoupling: 26-09-20-19.

Item for the developer: a rating that counts splash and knockback (`ZZZ-housekeeping.md`) would also let the rating see direct damage on exploding rows, and ex-tip's 50 with it.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
