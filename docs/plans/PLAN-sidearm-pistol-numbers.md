# PLAN-sidearm-pistol-numbers: the automatic light pistol and the 50 ms side-arm draw

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md ("light pistol gets the normal chaingun bullets (33 damage iirc) and gets full auto mode (dps kept in range by frequent reload)")
Concept sources: guidance/unbound - numbers - weapons.csv row "pistol,sa,small projectile,3000,fast,low,-,medium"; guidance/unbound - weapons - public summary.csv row "light pistol,"small fast projectile, high rof, medium magazine""; no deviation or under-playtest file touches them. Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-1a, decisions 1, 2, 5, 7).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The pistol becomes the light pistol of the design: automatic, firing the chainguns' bullet, with a medium magazine and a frequent reload, at the sustained damage rate the pistol has today. The side-arm draw goes from 20 ms to 50 ms, still near instant, so the snap animation the later side-arm plans build has five ticks to show in a slow-motion replay. This is the first piece of the side-arm series; the revolver (heavy pistol) follows in `PLAN-sidearm-revolver.md`.

## Scope

- In:
  - `k_pistol` row: automatic, the chaingun rows' yield, the chaingun S's cooldown.
  - `k_pistol` magazine: 16 rounds, 650 ms reload.
  - A documented target for the magazine side arms' sustained damage rate in `game/weapon_rating.hpp`, with a compile-time check of the pistol against it.
  - `k_sidearm_switch_divisor` 10 -> 3 (50 ms side-arm draw on every suit).
  - HUD: the pistol's whole magazine still draws as pips (`k_weapon_row_max_pips` follows the magazine).
  - Doxygen that quotes the old numbers (`sidearm_hand.hpp` "10 ms", "18 ms of 20"; `weapon_pips.hpp` "12-round"; `weapon_rating.hpp`'s reason for not rating the pistol).
  - `kernel_identity_test`'s chaingun predicate no longer matches the automatic pistol.
  - Existing tests whose expectations follow the old pistol (semi-automatic, yield, magazine of 12, 1 s reload, 20 ms draw): rewritten to the new behaviour, keeping their intent, as relations where they pinned literals.
- Out:
  - The revolver, the heavy bullet, any new weapon or projectile type (`PLAN-sidearm-revolver.md`).
  - The light pistol's size and drawn model (later pieces SA-2, SA-5).
  - Any hold, pose or animation change; the snap shares (`k_sidearm_reach_end`, `k_sidearm_swing_end`) keep their fractions.
  - Default loadouts and `configs/*.cfg`: unchanged; every `"pistol"` slot gets the new pistol (decision 5).
  - The hand-carry raise (ISSUE 26-11-08-01): it runs over the side-arm draw and gets longer with it; not closed here.
  - A sound of its own for the automatic pistol (it keeps `pistolFire()`).

## Current state

- `unbound/common/weapon/weapons.hpp` (target `//unbound/common:weapon`), `k_pistol` row: side arm, `ProjectileType::k_bullet_light`, `k_impact`, payload `k_none`, `cooldown = 100'000'000 * ns`, `launch_speed = 833'333 * mm / s`, `lifetime = 1'500'000'000 * ns`, `firing = {.hit_yield = 53.0, .profile = DamageProfile::k_sustained}` (not automatic). The chainguns s/m/l: `firing = {.automatic = true, .hit_yield = 31.0, .profile = k_sustained}`, cooldowns `66'666'667`, `50'000'000`, `40'000'000` ns.
- `unbound/common/weapon/magazine.hpp`: `k_pistol` `{.rounds = 12, .reload = 1'000'000'000 * ns}`.
- `src/unbound/physics/hand_weapons.cpp`: an automatic row fires on the held level (`fire_held`), any other on the press edge (`hand_weapons.hpp` "Deciding step"). A slot cooldown decays by the 10 ms tick and is floored at 0, so a cooldown of 66.7 ms fires every 7 ticks (70 ms).
- `unbound/game/weapon_rating.hpp` (target `//unbound/game:weapon_rating`): `nominalDps(t)` rates a magazine row as `magazine * nominalShotDamage(t) / ((magazine - 1) * cooldown_s + reload_s)`; `nominalShotDamage` of a bullet row is `nominalDirectHitDemand(t)` = contact on the light suit at launch speed + yield (`game/direct_hit.hpp`). `ratingApplies(k_pistol)` is false, reason "a magazine sidearm, hand-tuned, its per-shot damage an exception above the shared bullet".
- Damage per light-bullet round on the nominal target: contact `0.0625 * mu * (833.333 - 15) m/s` with `mu = 0.04 * 100 / 100.04 kg` = 2.045, so yield 31 gives 33.045 and yield 53 gives 55.045 (`game/contact.hpp` `k_contact_safe_speed` 15 m/s, `game/damage.hpp` `k_hitpoints_per_newton_second` 0.0625, suit mass 100 kg in `common/suit/suits.hpp`).
- `unbound/game/loadout.hpp` (target `//unbound/game:loadout`): `k_sidearm_switch_divisor = 10`; `slotSwitchDuration` gives the side-arm carrier's slot `slot_switch_duration / k_sidearm_switch_divisor` rounded up to `k_slot_switch_granularity` (10 ms). Every suit's `slot_switch_duration` is 150 ms (`common/suit/suits.hpp`), so the draw is 20 ms today.
- `src/unbound/animation/sidearm_hand.hpp` (target `//src/unbound/animation:human_arm`): `k_sidearm_reach_end` 1/2 with Doxygen "(10 ms)", `k_sidearm_swing_end` 9/10 with "(18 ms of 20)".
- `src/unbound/render/weapon_pips.hpp`: `k_weapon_row_max_pips = 12`, "the pistol's own 12-round magazine sets it"; a magazine above it draws the plain bar. `weapon_pips_test.cc` relies on `magazineRounds(k_pistol) == k_weapon_row_max_pips`. The HUD row bar is 200 px minus the key column (`render/hud_row_geometry.hpp`), pips 3 px apart (`render/hud.cpp` `drawPipRow`): 16 pips are about 8 px each.
- `src/unbound/physics/kernel_identity_test.cc` `isChaingun`: `automatic && projectile == k_bullet_light && pellets == 1`; the scenario places the first row of `k_weapons` that matches. `k_pistol` comes before the chainguns, so an automatic pistol would replace the chaingun in the scenario.
- Tests that name the pistol's behaviour (not exhaustive): `physics/hand_weapons_test.cc` (`ASSERT_FALSE(... k_pistol).firing.automatic)` as the semi-automatic example), `common/weapon/weapon_token_test.cc` (non-automatic tokens), `physics/weapon_test.cc`, `render/weapon_pips_test.cc`, loadout and switch-timing tests. 91 test files name `k_pistol`.
- Versions: snapshot 82, kernel hash `0x1335b2af8fe7ef6` (STATUS "Current versions"). No wire field or decode range changes here (magazine rounds and reload timers are serialized raw, `sync/serialization.cpp` `putSlots`/`getSlots`).
- Issues: ISSUE 26-11-08-01 (side-arm raise from the carry) is affected, not closed.

## Design

Data changes in four headers, a constant and a static_assert in the rating header, Doxygen in two, one test predicate. No new dependency edge, no new file.

### Numbers

| Value | New | Source |
|---|---|---|
| `k_pistol` `firing.automatic` | `true` | draft "full auto mode"; CSV "high rof" |
| `k_pistol` `firing.hit_yield` | `31.0` | draft "normal chaingun bullets": equal to the chaingun rows' yield |
| `k_pistol` `cooldown` | `66'666'667 * ns` | runway decision 2: the chaingun S's rate |
| `k_pistol` magazine `rounds` | `16` | runway decision 2; CSV "medium magazine" |
| `k_pistol` magazine `reload` | `650'000'000 * ns` | runway decision 2 (developer chose 0.7 s; 0.65 s keeps the tick-floored rate within 3 % too, see below) |
| `k_magazine_sidearm_target_dps` | `314.5` | developer: "both pistols keep today's sustained DPS" (the rate of yield 53, 100 ms, 12 rounds, 1.0 s on `nominalDps`, 314.54) |
| `k_magazine_sidearm_dps_tolerance` | `0.03` | engineering: the band both pistol rows sit in |
| `k_sidearm_switch_divisor` | `3` | developer: side-arm draw 50 ms (150 / 3) |
| `k_weapon_row_max_pips` | `16` | the pistol's magazine, so it keeps drawing as pips |

Recomputed: `nominalDps(k_pistol)` = 16 * 33.045 / (15 * 0.0666667 + 0.65) = 528.72 / 1.65 = 320.4, ratio to 314.5 = 1.019 (inside 3 %). With the cooldown floored to 7 ticks in play the cycle is 15 * 0.07 + 0.65 = 1.70 s, 311.0, ratio 0.989. The developer's 0.7 s would give 311.0 nominal but 302.1 in play (ratio 0.961, outside 3 %), hence 0.65 s. Burst 33.045 / 0.07 = 472 hp/s in play. Draw: ceil(150 / 3 ms to 10 ms) = 50 ms = 5 ticks on every suit.

### Kernel and data

- Sim behaviour changes (fire rule, damage, magazine, switch gate). `kernel_identity_test` is run after the predicate fix; if it reports a new hash, `k_kernel_identity_hash` and/or `k_ski_lock_identity_hash` are rewritten to the reported values and the commit message names both old and new values. The snapshot version does not change (no layout or decode range change). Old replays replay with the new rules; the replay version does not change.
- `kernel_identity_test.cc` `isChaingun` additionally requires `d.category != weapon::WeaponCategoryType::k_side_arm`, so the scenario keeps choosing a chaingun.

### Public API sketch

```cpp
// unbound/common/weapon/weapons.hpp, k_pistol row (data only)
.cooldown = 66'666'667 * ns,
.firing = {.automatic = true, .hit_yield = 31.0, .profile = DamageProfile::k_sustained}},

// unbound/common/weapon/magazine.hpp
{.key = WeaponType::k_pistol, .value = {.rounds = 16, .reload = 650'000'000 * ns}},

// unbound/game/weapon_rating.hpp

/// \brief The sustained damage rate (hp/s) the magazine side arms are tuned to: `nominalDps` of
///   `k_pistol` lies within `k_magazine_sidearm_dps_tolerance` of it (static_asserted below).
///   Developer decision; not part of the rating rule (`ratingApplies` is false for these rows).
inline constexpr double k_magazine_sidearm_target_dps = 314.5;

/// \brief Allowed relative deviation of a magazine side arm's `nominalDps` from
///   `k_magazine_sidearm_target_dps`.
inline constexpr double k_magazine_sidearm_dps_tolerance = 0.03;

/// \brief Whether `t`'s `nominalDps` lies within `k_magazine_sidearm_dps_tolerance` of
///   `k_magazine_sidearm_target_dps`: `|nominalDps(t) / k_magazine_sidearm_target_dps - 1| <=
///   k_magazine_sidearm_dps_tolerance`. True for `k_pistol` (static_asserted); false for a row
///   whose `nominalDps` is 0 (`k_none`, `k_sword`). Pure, constexpr.
/// \pre `t` is a valid weapon::WeaponType.
[[nodiscard]] constexpr bool magazineSidearmOnTarget(weapon::WeaponType t);

static_assert(magazineSidearmOnTarget(weapon::WeaponType::k_pistol),
              "the pistol keeps the magazine side arms' sustained damage rate");

// ratingApplies Doxygen: the pistol's reason becomes "`k_pistol` (a magazine sidearm, hand-tuned
// to `k_magazine_sidearm_target_dps`)".

// unbound/game/loadout.hpp

/// \brief Divisor applied to the suit's `slot_switch_duration` for a switch to the slot the
///   side-arm carrier carries: 3, a third of the suit's switch (50 ms on every shipped suit).
inline constexpr std::int64_t k_sidearm_switch_divisor = 3;

// src/unbound/render/weapon_pips.hpp

/// \brief The most pips a weapon row draws before falling back to the plain reload bar: the
///   pistol's magazine, `magazineRounds(k_pistol)`, so a whole pistol magazine draws as pips
///   (static_asserted).
inline constexpr std::uint8_t k_weapon_row_max_pips = 16;
static_assert(k_weapon_row_max_pips == magazineRounds(weapon::WeaponType::k_pistol));

// src/unbound/animation/sidearm_hand.hpp: Doxygen only
/// \brief The side-arm draw's progress (fraction of `slotSwitchProgress`) at which the right hand
///   reaches the grip, fully open, and the gun starts its arc about the pin ("reach" ends): 1/2.
/// \brief The draw's progress at which the side arm is in the hand and the hand starts to close:
///   9/10.
```

`magazineRounds` must be usable in a constant expression for the pips static_assert; it is (`hasMagazine`/`magazineRounds` read the constexpr extension table). If it is not, the static_assert moves into `weapon_pips_test.cc` as a plain assertion and the Doxygen says "equal to".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `common/weapon/weapons.hpp`, `magazine.hpp` | `//unbound/common:weapon` | 1208 |
| `game/loadout.hpp` | `//unbound/game:loadout` | 964 |
| `game/weapon_rating.hpp` | `//unbound/game:weapon_rating` | 254 |
| `animation/sidearm_hand.hpp` (Doxygen) | `//src/unbound/animation:human_arm` | 181 |
| `render/weapon_pips.hpp` | `//src/unbound/render:weapon_pips` | 19 |

The two wide headers change only data values (API-stable): every step rebuilds most of the tree once. Size: 6 production files plus the existing tests the new behaviour breaks (estimate 10 to 30 test files); 3 modules of production code (common, game, render; the animation edit is Doxygen). Estimate 80 to 130 coder turns, most of them test rewrites.

### Derived data

- Kernel hash: rewritten if `kernel_identity_test` reports a new value (see above).
- Snapshot version, replay version, maps, hold tables: unchanged (checked: no layout, decode range, envelope or hold change).
- `k_hold_cover_residuals` and the hold report: unchanged (the pistol's envelope and hold rows do not change).
- Info page and config server weapon list: read the table, no edit.
- STATUS "Current versions" (orchestrator) if the hash changes; `docs/status/combat.md` pistol numbers (orchestrator).

## Acceptance criteria

1. `weapon::describe(k_pistol)`: `firing.automatic` is true, `firing.hit_yield` equals `weapon::describe(k_chaingun_s).firing.hit_yield`, `cooldown` equals `weapon::describe(k_chaingun_s).cooldown`, projectile `k_bullet_light`, category `k_side_arm` (read in `weapons.hpp`).
2. `magazine.hpp`'s `k_pistol` entry is 16 rounds, 650 ms.
3. `weapon_rating.hpp` declares `k_magazine_sidearm_target_dps`, `k_magazine_sidearm_dps_tolerance` and `magazineSidearmOnTarget` as sketched, with the `k_pistol` static_assert; the build passes.
4. `slotSwitchDuration` for the side-arm carrier's slot is 50 ms on the light, medium and heavy suit (`k_sidearm_switch_divisor` 3).
5. `k_weapon_row_max_pips == magazineRounds(k_pistol)`; a full pistol magazine draws 16 pips.
6. No Doxygen in `sidearm_hand.hpp`, `weapon_pips.hpp` or `weapon_rating.hpp` quotes "10 ms", "18 ms of 20", "12-round" or "above the shared bullet" (`grep`).
7. `kernel_identity_test.cc` `isChaingun` rejects side arms; the test passes; if the hash changed, the commit message names old and new values.
8. `tools/run_tests.sh` passes; `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

- `weapon::describe(k_pistol)` (data): automatic; yield and cooldown equal the `k_chaingun_s` row's; body `k_bullet_light`. Do not assert 31, 66.7 ms or any literal.
- `magazineRounds(k_pistol)`, `magazineReload(k_pistol)`: rounds equal `k_weapon_row_max_pips`; reload > 0 and shorter than `weapon::describe(k_pistol).cooldown * magazineRounds(k_pistol)` (a "frequent reload": the reload is shorter than emptying the magazine). Do not assert 16 or 650 ms.
- `magazineSidearmOnTarget(t)`: true for `k_pistol`; false for `k_none` and `k_sword` (their `nominalDps` is 0); boundary: the predicate equals `|nominalDps(t) / k_magazine_sidearm_target_dps - 1| <= k_magazine_sidearm_dps_tolerance` for every row (loop over `k_weapons`, compare with the formula through the public constants).
- `slotSwitchDuration(suit, weapons, slot)` for the side-arm carrier's slot: equals `slot_switch_duration / k_sidearm_switch_divisor` rounded up to a whole `k_slot_switch_granularity`, for each suit; strictly shorter than the same suit's small-slot switch; a whole number of granules.
- `weaponRowPipFills` with the pistol: a full magazine gives `magazineRounds(k_pistol)` pips, all 1.0; after one round, the last pip is 0.0.
- Smoke (through `stepWorld` or the physics `step` the app uses, light suit, pistol in its side-arm slot, current slot the pistol, full magazine, fire held every tick for 2 s, no reload press): the fire events of the pistol come exactly `ceil(cooldown / tick)` ticks apart until `magazineRounds(k_pistol)` rounds have been fired; then none until the magazine reload has run (`magazineReload(k_pistol)`, within one tick); then firing resumes. A second run with fire pressed once and released fires exactly one round (the press still fires; holding is what continues).
- Smoke (switch): from a small-slot gun, a switch to the side-arm slot lets the first pistol round leave on the first tick at or after `switched_at + slotSwitchDuration(...)` and not before.
- Must not be tested: the literals in the Numbers table, `k_magazine_sidearm_target_dps`'s value, the kernel hash value, the HUD pip pixel sizes.

## Playtest steps

P-WPN-84 (light pistol feel), `./play --host` on `drop`, light suit, a loadout with the pistol:
1. Hold fire with the pistol: it fires continuously (about 14 rounds per second) and stops after 16 rounds; the HUD row shows 16 pips emptying, then the reload bar over the pips for about 0.65 s, then fire resumes on its own while still held. Wrong: one round per click (not automatic), a long pause (> 1 s) or the plain bar instead of pips. Over-corrected: no pause at all.
2. Against a bot in the light suit, a full magazine at close range takes off clearly less per hit than the disc but kills over about the same time as before the change (the sustained rate is unchanged). Wrong: the pistol now clearly out-damages the chaingun S held on the same target.
3. From the disc launcher, press the side-arm key and fire at once: the pistol fires after a barely noticeable delay (50 ms). Wrong: a delay comparable to a normal switch (150 ms).
4. HUD at 1280x720 and 1920x1080: the 16 pips fit the weapon row with visible gaps.

## Sequencing

1. Rows and target: `weapons.hpp` pistol row, `magazine.hpp` pistol entry, `weapon_rating.hpp` constants, `magazineSidearmOnTarget`, the static_assert and the `ratingApplies` reason; `weapon_pips.hpp` `k_weapon_row_max_pips` 16 with its static_assert and Doxygen; `kernel_identity_test.cc` `isChaingun`. Run `bazel test //...`; rewrite the existing tests the new pistol breaks (semi-automatic examples move to another non-automatic side arm, `k_shotgun` or `k_thumper`; magazine and yield literals become relations to the table); rewrite the kernel hash if reported. Commit.
2. Draw: `loadout.hpp` `k_sidearm_switch_divisor` 3 and its Doxygen; `sidearm_hand.hpp` Doxygen. Run `bazel test //...`; rewrite the tests that pinned the 20 ms draw or sampled its ticks (as relations to `slotSwitchDuration`); rewrite the kernel hash if reported again. Commit.
3. Run `tools/run_tests.sh` and the three merge-gate scripts.

Each step builds and leaves `bazel test //...` green on its own. Both steps rebuild most of the tree; do not run beside another plan that edits `common/weapon` or `game/loadout.hpp`. `PLAN-sidearm-support-hand.md` (animation only) may run beside it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (data change; the test-breakage probe was declined by the developer, who chose the split instead).
- [x] Playtest and issue IDs are free or exist (P-WPN-84 free; ISSUE 26-11-08-01 exists); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`weapon_pips.hpp` already reaches `magazineRounds` through `game/loadout.hpp`).
- [x] Blast radius filled in; shared-header edits are data-only; the plan fits the size limit apart from the unknown number of test rewrites.
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
