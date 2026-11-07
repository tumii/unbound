# PLAN-buckler-2-row: the buckler as a catalogue row and its rule leaf

Status: ready
Pair: normal (the weapon enum shifts every later weapon byte: a wire-format change; otherwise mechanical)
Backlog source: none. The developer asked for it in the planning session (draft quoted in `PLAN-buckler-3-deploy.md`).
Concept sources: guidance/unbound - numbers - weapons.csv rows "melee-type,effect" / "buckler,"no dmg, but absorbs frontal dmg at cost of energy"" and the melee note "melee has its own slot and key ... Melee ignores shield"; guidance/unbound - weapons - public summary.csv rows "buckler,energy-based shield that can absorb some frontal damage at the cost of energy" and "melee weapons are mounted to left arm, always ready". No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of 5. Series: 1 wire (`PLAN-buckler-1-wire.md`) -> **2 row** (this) -> 3 deploy (`PLAN-buckler-3-deploy.md`) -> 4 block (`PLAN-buckler-4-block.md`) -> 5 visuals (`PLAN-buckler-5-visuals.md`, draft).

## Goal

Add `WeaponType::k_buckler` as the fourth melee-category row, held out while the melee key is held (like the speed lance) and dealing no damage. Every list derived from the table then offers it: loadout screen, browser panel, config token, info page, tutorial booth. A new enumerator in `//unbound/common:weapon` invalidates 904 of 1118 targets. This plan absorbs that fallout once, together with the buckler's pure rule leaf `unbound/game/buckler.hpp`. The sim plans 3 and 4 then work inside `kinematics` and `physics`. After this plan, holding melee with the buckler deploys it (the replicated `deployed` bit) and, until plan 3, locks fire and throws as the lance does. It blocks nothing yet.

## Scope

- In: the enumerator and its row; the `Melee` extension entry (no reach, no push, no yield); `holdsToDeploy` true for the buckler; the speed-lance-only readers keyed on `k_speed_lance` instead of `holdsToDeploy` (`speedLanceOut`, `resolveSpeedLanceHits`, `meleeStatLines`); the new `unbound/game/buckler.hpp` (constants, `bucklerBlock`, `bucklerDrainSince`); the buckler's stat lines; weapon-geometry, rating and stow-assert cases; the info page note; the tutorial booth; `k_snapshot_format_version` + 1; the kernel hash re-pinned; every doc that lists the melee occupants; every existing test that pins the melee list.
- Out: any buckler sim rule (deploy gate, drain, regen block, block: plans 3 and 4); any new visual (plan 5); default loadouts (`configs/default.loadouts.cfg` keeps the sword); the tutorial booth popup (`boothPopup` returns nothing for the buckler, which is correct); a deploy sound (the swing cue plays, as for the lance).

## Current state

- `unbound/common/weapon/weapon_type.hpp`: `k_none, k_sword, k_shock_baton, k_speed_lance, k_pistol, ...`. `k_weapons` in `weapons.hpp` is keyed by index, so the row goes at the enumerator's position.
- `weapons.hpp` speed lance row (line 63): category `k_melee`, projectile/behavior `k_none`, payload `k_kinetic`, cooldown 700 ms, lifetime 0, pellets 0, no own colour. `weapon::color` (line 853): a row's own `color`, else from projectile and payload; its doc says the three melee weapons are pairwise distinct (sword grey `{200,200,200}`, shock baton cyan, speed lance the kinetic payload's white). `melee_rows_test.cc` pins that.
- `unbound/common/weapon/melee.hpp`: `k_blade_melee`, `k_melee_extensions` (sword, shock baton, speed lance); `detail::exactlyMeleeWeaponsHaveMelee` static-asserts an entry for every melee row; every `hit_yield >= 0` static-asserted.
- `unbound/game/speed_lance.hpp:83` `holdsToDeploy(t)` is `t == k_speed_lance`. Its readers (grep `holdsToDeploy`): generic deploy semantics in `physics/melee_step.cpp:24`, `physics/physics_world.cpp:307` (`resolveMeleeHits` skips the attacker), `animation/weapon_progress.hpp:87,131` (no swing or put-back drawn); lance-specific semantics in `kinematics/left_hand.hpp:20` (`speedLanceOut`) and `game/loadout_stats.cpp:230` (`meleeStatLines`'s lance lines).
- `src/unbound/physics/speed_lance.cpp:77` `resolveSpeedLanceHits` takes every agent with `live.melee.deployed` as a lance attacker, whatever its melee weapon.
- `unbound/game/loadout_stats.hpp:194` `meleeStatLines(t)`: name, "per hit", "knockback" (+ shock lines), or for a `holdsToDeploy` weapon the lance's four lines. It feeds the loadout card (`app/loadout_panel_model.cpp:155`) and the booth stat signs (`game/sign_text.cpp:97`, via `printableAscii`). `formatSecondsTrimmed` is file-local in `loadout_stats.cpp`.
- `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponBoxHalfExtents` (line 394) and `weaponFoldedHalfExtents` (line 829) have `case k_sword: case k_shock_baton: case k_speed_lance:`.
- `unbound/game/weapon_rating.hpp:160` `ratingApplies`: the lance's case beside the shock baton's; the doc lists the melee rows.
- `src/unbound/animation/weapon_progress.hpp:108` static_asserts `meleeCooldown(w) - meleeOf(w).swing >= k_melee_stow_duration` for the three melee rows.
- `src/unbound/serve/info_page/make_info_page.py:713` `ABSENT_READOUT_NOTES`; `weapon_notes` appends "ignores shield" for every melee row.
- `maps/tutorial_source/gen_tutorial.py:181` `MELEE_ROW = {"speed_lance": "explosive", "sword": "impulse", "shock_baton": "shock"}` (columns of `CLUSTER_PAYLOADS`; "rubber" is free). `tutorial/course.cpp` `makeBooths` makes one booth per weapon from `k_sword` up to `k_flag_throw`. `course_test.cc` `ResolveCourseMapTest.EveryBoothResolvesToTheZoneOfItsName` needs a `booth_buckler` zone in the map; `//maps:tutorial_gen_test` (`--check`) needs the checked-in outputs regenerated.
- Docs that enumerate the melee occupants (find them with `grep -rn "k_speed_lance\|\"speed_lance\"" --include=*.hpp src unbound`): `modelling/weapon/weapon_geometry.hpp` (two docs), `game/weapon_rating.hpp`, `game/weapon_ttk.hpp` (two docs), `animation/weapon_progress.hpp`, `audio/sound_cues.hpp` (the "other" fire family), `config/game_config.hpp:762`, `config/loadout_config.hpp:32`, `serve/config_server.hpp:253`, `app/loadout_screen.hpp:63,72`, `physics/physics_world.hpp:473`.
- Tests that pin the melee list (from `grep -rn 'speed_lance"\|k_speed_lance}' --include=*_test.cc`): `config/{default_config_files,game_config,player_set}_test.cc`, `serve/config_server_test.cc` (lines 72, 1532), `app/loadout_config_test.cc:144`, `app/loadout_screen_test.cc:198`, `common/weapon/melee_rows_test.cc` (lines 24, 101-110), `ui/event_log_test.cc`, `rules/match_test.cc:714`, `session/session_feed_test.cc:819`, `game/loadout_stats_test.cc:475`, `game/speed_lance_test.cc:82` (`holdsToDeploy`).
- Energy pools (`unbound/common/suit/suits.hpp`): light 1000, medium 2000, heavy 4000; regen 500/750/1000 per second. Shield 500 for every suit (`game/shield.hpp`).

## Design

- `weapon_type.hpp`: `k_buckler` directly after `k_speed_lance`.
- `weapons.hpp`: a row directly after the lance's: `.type = k_buckler, .name = "buckler", .display_name = "Buckler", .family = "buckler", .category = k_melee, .projectile = k_none, .behavior = k_none, .payload = k_kinetic, .cooldown = 700'000'000 * ns, .lifetime = 0 * ns, .firing = {.pellets = 0}, .color = Color{120, 140, 255, 255}`. Cooldown: the other melee rows' 700 ms (engineering choice: time between two deploys, as for the lance). Colour: an own pale blue, distinct from the other three melee colours and `k_default_weapon_color` (it tints the kill-log text and the rested grip; the drawn shield uses the owner's effect colour, plan 5). The `color` doc names four pairwise distinct melee colours.
- `melee.hpp`: `{.key = k_buckler, .value = {.range = 0.0 * mm, .half_angle_cos = 1.0, .hit_impulse = 0.0 * kg * m / s, .hit_yield = 0.0, .swing = 0 * ns, .energy_cost = 0}}`, and the table's `\details` sentence "the buckler reaches, pushes and yields nothing (it is never swung; its rules are game/buckler.hpp)". So `meleeHitArmorDamage(k_buckler) == 0`, `meleeIsShock` false, and the stow assert holds (700 - 0 >= 50 ms).
- `game/speed_lance.hpp` `holdsToDeploy`: `t == k_speed_lance || t == k_buckler`, doc as sketched.
- Lance-specific readers keyed on the lance:
  - `kinematics/left_hand.hpp` `speedLanceOut`: `deployed && melee weapon == k_speed_lance`.
  - `physics/speed_lance.cpp`: attacker loop skips `!speedLanceOut(agent)`; `speed_lance.hpp` doc "each agent `a` with `speedLanceOut(a)`"; `//src/unbound/physics:sim` gains the direct dep `//unbound/kinematics:left_hand`.
  - `game/loadout_stats.cpp` `meleeStatLines`: the lance branch on `t == k_speed_lance`, plus the buckler branch below.
  - `physics/physics_world.hpp:473`: "An attacker whose melee-slot weapon `holdsToDeploy` is skipped (the speed lance's hits are `resolveSpeedLanceHits`'; the buckler deals none)".
- New `unbound/game/buckler.hpp`, target `//unbound/game:buckler` (deps `//unbound/common:units`; header-only), API below. Numbers from the draft: setup 200 ms, 2 energy per blocked hitpoint (tuning, "may be too strong"), drain 20 energy per second. Full-pool capacity by the rule `energy / 2`: light 500, medium 1000, heavy 2000 hitpoints, which is one, two and four body shields.
- `meleeStatLines(k_buckler)`, four lines: the display name; `"frontal block " + k_buckler_energy_per_hitpoint + " energy per hp"`; `"drain " + k_buckler_drain_per_second + " energy/s, no regen"`; `"setup " + formatSecondsTrimmed(k_buckler_setup in s) + " s"`. That gives "Buckler" / "frontal block 2 energy per hp" / "drain 20 energy/s, no regen" / "setup 0.2 s"; the longest line has 29 characters, the lance's longest 30. `//unbound/game:loadout_stats` gains the dep `:buckler`.
- `weapon_geometry.hpp`: `k_buckler` joins the blade group in both switches (rested grip on the forearm rail, `k_melee_grip_half_extents` folded) and both docs.
- `weapon_rating.hpp`: `case k_buckler:` beside the lance, doc "the melee slot's fourth occupant, no projectile either".
- `weapon_ttk.hpp`: both docs name `k_buckler` among the rows with 0 / empty ("deals no damage").
- `weapon_progress.hpp`: the static_assert and its doc gain `k_buckler`.
- `make_info_page.py`: `ABSENT_READOUT_NOTES['buckler'] = 'no damage, blocks frontal hits for energy'`, and `weapon_notes` skips "ignores shield" for `buckler` (docstring updated).
- `gen_tutorial.py`: `MELEE_ROW` gains `"buckler": "rubber"`; regenerate with `python3 maps/tutorial_source/gen_tutorial.py` from the repo root (writes `tutorial.json` and the PNGs) and check with `--check`.
- `serialization.hpp`: `k_snapshot_format_version` + 1 (78 if plan 1 landed as written). Kernel hash re-pinned in its own commit: "kernel identity hash: re-pinned for the snapshot wire-layout change (WeaponType gains k_buckler, every later weapon byte shifts)".
- Doc lists in Current state: name `k_buckler` / `"buckler"` wherever the melee occupants are enumerated; where a doc says "the speed lance" for hold-to-deploy, say "a hold-to-deploy weapon (the speed lance, the buckler)" only where the rule is generic.
- Pinned tests: add `"buckler"` / `k_buckler` in table order (`sword`, `shock_baton`, `speed_lance`, `buckler`); `melee_rows_test.cc`'s pairwise-distinct colour test covers four rows.
- No new package edge (game -> common, kinematics -> game, physics -> kinematics exist). No config key, no KEYS.md change.

### Public API sketch

```cpp
// unbound/common/weapon/weapon_type.hpp
enum class WeaponType : U8 { k_none = 0, k_sword, k_shock_baton, k_speed_lance, k_buckler, k_pistol, /* unchanged */ };

// unbound/game/speed_lance.hpp
/// \brief Whether the melee weapon `t` is held out while its key is held instead of being swung:
///   true for `k_speed_lance` and `k_buckler`, false for every other weapon. Pure, constexpr.
[[nodiscard]] constexpr bool holdsToDeploy(weapon::WeaponType t);

// unbound/kinematics/left_hand.hpp
/// \brief Whether `state`'s speed lance is held out: `state.live.melee.deployed` and the melee
///   slot's weapon is `k_speed_lance`. False for every other melee weapon (the buckler included),
///   whatever `deployed` says. Pure.
[[nodiscard]] inline bool speedLanceOut(PlayerState const& state);

// unbound/game/buckler.hpp  (namespace unbound, inline namespace game)
// The buckler's rules as numbers and pure functions: the setup before it blocks, the energy a
// blocked hitpoint costs and the passive drain while it is up. A data leaf: nothing here reads a
// state.

/// \brief Time from the deploy commit until the buckler blocks (200 ms, 20 ticks).
inline constexpr NanosecondI64 k_buckler_setup = 200'000'000 * ns;

/// \brief Energy units one hitpoint absorbed by the buckler costs its wielder (2; tuning).
inline constexpr std::int32_t k_buckler_energy_per_hitpoint = 2;

/// \brief Energy units the raised buckler drains per second, setup included (20).
inline constexpr std::int32_t k_buckler_drain_per_second = 20;

/// \brief What the buckler takes of one damage instance.
struct BucklerBlock {
    std::int32_t absorbed = 0;      ///< hitpoints the buckler takes; the rest goes on to the body
    std::int32_t energy_spent = 0;  ///< `absorbed * k_buckler_energy_per_hitpoint`
};

/// \brief The share of a `damage` hitpoint hit a buckler absorbs when its wielder has `energy`.
/// \pre `damage >= 0`, `energy >= 0`.
/// \detail `absorbed = min(damage, energy / k_buckler_energy_per_hitpoint)` (integer division),
///   `energy_spent = absorbed * k_buckler_energy_per_hitpoint`. So `energy_spent <= energy`, and
///   `damage - absorbed > 0` exactly when `energy < damage * k_buckler_energy_per_hitpoint`;
///   then `energy - energy_spent < k_buckler_energy_per_hitpoint`. `damage == 0` or
///   `energy < k_buckler_energy_per_hitpoint` gives `{0, 0}`. Pure, constexpr.
[[nodiscard]] constexpr BucklerBlock bucklerBlock(std::int32_t damage, std::int32_t energy);

/// \brief Whole energy units the passive drain has taken `elapsed` after the deploy commit:
///   0 for `elapsed <= 0`, else `floor(elapsed_ns * k_buckler_drain_per_second / 1e9)` in integer
///   arithmetic.
/// \pre `elapsed <= 1e8 s` (the product fits `std::int64_t`).
/// \detail Non-decreasing in `elapsed`; the first unit falls at 50 ms; exactly
///   `k_buckler_drain_per_second * n` at `n` whole seconds. A tick's drain is
///   `bucklerDrainSince(e) - bucklerDrainSince(e - k_physics_tick)`, which is 0 or 1 per 10 ms
///   tick and sums to `bucklerDrainSince(e)` over the ticks from the commit on. Pure, constexpr.
[[nodiscard]] constexpr std::int64_t bucklerDrainSince(NanosecondI64 elapsed);
```

Unchanged signatures whose results now cover the new row (the tester reads these headers): `weapon::describe(k_buckler)` (name `"buckler"`, category `k_melee`, payload `k_kinetic`); `weaponFromName("buckler") == k_buckler`; `meleeWeapon(k_buckler) == k_buckler`; `meleeHitArmorDamage(k_buckler) == 0`; `meleeIsShock(k_buckler) == false`; `meleeCooldown(k_buckler) == meleeCooldown(k_sword)`; `weapon::color(k_buckler)` differs from the other three melee rows and from `k_default_weapon_color`; `weaponBoxHalfExtents`/`weaponFoldedHalfExtents(k_buckler)` equal the sword's; `ratingApplies(k_buckler) == false`; `hitsToKill(k_buckler, s) == 0` and `timeToKill(k_buckler, s)` empty for every suit; `meleeStatLines(k_buckler)` as in Design (doc updated in `loadout_stats.hpp`: "the buckler gives its name, the block cost, the drain and the setup, four lines, every number read off `game/buckler.hpp`").

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/common/weapon/weapon_type.hpp`, `weapons.hpp`, `melee.hpp` | `//unbound/common:weapon` | 904 of 1118 |
| `unbound/modelling/weapon/weapon_geometry.hpp` | `//unbound/modelling:weapon` | 461 |
| `unbound/game/speed_lance.hpp` | `//unbound/game:speed_lance` | 433 |
| `unbound/kinematics/left_hand.hpp` | `//unbound/kinematics:left_hand` | 328 |
| `src/unbound/physics/physics_world.hpp` (doc only) | `//src/unbound/physics:types` | 240 |
| `src/unbound/sync/serialization.hpp` (version only) | `//src/unbound/sync:serialization` | 154 |
| `unbound/game/buckler.hpp` | `//unbound/game:buckler` (new) | 0 |

A new weapon cannot avoid `//unbound/common:weapon`, which most of the tree includes. That is why this plan holds no sim rule, and plans 3 and 4 leave the table alone. Size: about 20 production files plus 13 pinned tests and the regenerated tutorial outputs. Every edit is one to ten lines: an enumerator, a row, a case label, a doc phrase, a list entry. The only new code is the 3-function leaf and one stat-line branch. 10 modules, about 60 coder turns. The file count is above the guide only because of doc and test fallout that cannot be avoided; splitting it would leave `main` with stale occupant lists or a missing tutorial booth between the parts (the booth test fails without the zone).

### Derived data

- Snapshot version + 1 and the kernel hash (in scope; STATUS by the orchestrator). Replays recorded before stop loading.
- The tutorial map `maps/tutorial_source/tutorial.json` (+ PNGs if they change): regenerated in scope; `tutorial.fpsmap` is a build product.
- Info page: the buckler appears in the melee cards and the weapon table (built from `info_stats`); its absent damage readouts carry the new note.
- Hold tables, steady intervals, view cover: none (the buckler rests and draws as the sword's grip until plan 5).

## Acceptance criteria

- `k_buckler` follows `k_speed_lance` in `WeaponType`; its row has the values in Design; every `static_assert` in `weapons.hpp`, `melee.hpp` and `weapon_progress.hpp` holds.
- `holdsToDeploy` is true for exactly the speed lance and the buckler; `speedLanceOut` is false for a deployed buckler; `resolveSpeedLanceHits` never strikes with a deployed buckler.
- `unbound/game/buckler.hpp` exists with the API above, and `//unbound/game:buckler` has no dep beyond `//unbound/common:units`.
- `meleeStatLines(k_buckler)` returns the four lines of Design, each number read from `game/buckler.hpp`; the lance's four lines are unchanged.
- The loadout screen's melee combo, the browser panel's `melee_weapons` list and the `loadout_N_melee` config field accept and offer `buckler` after `speed_lance`.
- The tutorial map has a `booth_buckler` zone in the melee row's rubber column; `//maps:tutorial_gen_test` and `//src/unbound/tutorial:course_test` pass.
- `bazel build //src/unbound/serve:info_page` passes; the buckler's weapon-table Notes cell reads "no damage, blocks frontal hits for energy" and not "ignores shield".
- `k_snapshot_format_version` is one above its value before this plan; the kernel hash commit names the enum shift.
- No doc in the tree lists the melee occupants without the buckler (`grep -rn "k_speed_lance" --include=*.hpp src unbound`: every hit that enumerates melee occupants also names `k_buckler`).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `weapon::describe`/`weaponFromName`/`weapon::name`: the token round-trips; category `k_melee`; the only row with family `buckler`.
- `melee_table`: `meleeWeapon(k_buckler) == k_buckler`; reach, push and yield of `meleeOf(k_buckler)` are 0; `meleeHitArmorDamage(k_buckler) == 0`; not shock; cooldown equals the sword's (relation, not 700).
- `weapon::color`: the four melee colours pairwise distinct; none equals `k_default_weapon_color`.
- `holdsToDeploy`: true for lance and buckler, false for sword, shock baton, `k_none` and one row of every other category. `speedLanceOut`: false for a deployed buckler, true for a deployed lance, false for an undeployed lance.
- `bucklerBlock`: classes `damage == 0`; `energy == 0`; `energy == 1` (below one hitpoint's cost); `energy` exactly `damage * k`; one unit below that (`damage * k - 1`: absorbed `damage - 1`, one energy unit left); far above (absorbed `damage`). The relations in `\detail` hold on each: `energy_spent == absorbed * k`, `energy_spent <= energy`, `absorbed <= damage`. Write `k` as `k_buckler_energy_per_hitpoint`, never 2.
- `bucklerDrainSince`: 0 at `elapsed` -10 ms, 0 and 10 ms; the first unit appears at the first tick where `elapsed * k_buckler_drain_per_second >= 1 s` and not one tick earlier; exactly `k_buckler_drain_per_second` at 1 s; non-decreasing over 0..3 s in 10 ms steps; per-tick differences are 0 or 1 and sum to the total.
- `meleeStatLines(k_buckler)`: four lines; the first is the display name; lines 2 to 4 contain `std::to_string` of `k_buckler_energy_per_hitpoint`, of `k_buckler_drain_per_second` and the setup in seconds; the result passes `printableAscii` unchanged (booth signs).
- `resolveSpeedLanceHits`: two agents touching, the attacker with a deployed buckler (`deployed` true): no damage, no event, `deployed` unchanged.
- Loadout lists (existing tests, updated): the melee options are exactly the melee-category rows in table order.
- Smoke: `stepWorld` on `testing::flatFloor` with two agents, the first agent's melee slot holding `k_buckler`, `melee_pressed` plus `melee_held` with the second agent inside the sword's reach and arc: the second agent's armour, shield and velocity are exactly those of the same run with no melee input, and the first agent has `deployed` true.
- Do not test: the version value, the cooldown or colour literals, enum byte values, the setup, cost or drain literals.

## Playtest steps

- `P-WPN-67` (interim; plan 3 supersedes the lock): `./play`, loadout screen (L), melee slot: the combo lists Sword, Shock Baton, Speed Lance, Buckler. Pick Buckler. The card reads "frontal block 2 energy per hp", "drain 20 energy/s, no regen", "setup 0.2 s". Spawn on `testbed`. Holding melee changes nothing visible, and the gun does not fire while it is held (the interim lance-like lock). Releasing it lets the gun fire again. Tutorial (`./play` -> Tutorial, armory): a Buckler booth stands in the melee row with the same three lines on its sign. Info page: a Buckler card among the melee cards. Wrong: the buckler missing from a list, a crash, a buckler press damaging a bot.

## Sequencing

1. `weapon_type.hpp` enumerator + `weapons.hpp` row + `melee.hpp` entry in one commit (the `static_assert`s need all three), plus `weapon_geometry.hpp` cases, `weapon_rating.hpp` case and the `weapon_progress.hpp` assert. `bazel build --config=quiet //...`.
2. `game/speed_lance.hpp` `holdsToDeploy`; `left_hand.hpp` `speedLanceOut`; `physics/speed_lance.cpp`/`.hpp` and the BUILD dep; `physics_world.hpp` doc. Build.
3. `unbound/game/buckler.hpp` + BUILD target; `meleeStatLines` buckler branch and lance branch on `k_speed_lance`, with its BUILD dep. Build.
4. Version bump; kernel hash re-pinned (own commit).
5. `make_info_page.py` note; `gen_tutorial.py` row; regenerated tutorial outputs (`--check` passes).
6. Doc lists; pinned tests; `tools/run_tests.sh` and the gates.

Needs `PLAN-buckler-1-wire.md` landed first (both bump the version). Plans 3 and 4 need this plan's enumerator and leaf. It can run beside any plan that does not touch `//unbound/common:weapon`, the tutorial map or the version.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry: the buckler borrows the sword's boxes.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (exceeded only by unavoidable one-line fallout, stated above).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
