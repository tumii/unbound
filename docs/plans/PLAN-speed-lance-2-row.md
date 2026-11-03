# PLAN-speed-lance-2-row: the speed lance as a catalogue row (swinging as the blade for now)

Status: ready
Pair: normal (the weapon enum shifts every later weapon byte: a wire-format change; otherwise mechanical)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance", refined with the developer in planning (draft quoted in `PLAN-speed-lance-4-sim.md`).
Concept sources: guidance/unbound - numbers - weapons.csv rows "melee-type,effect" / "speedlance,damage dependent on current velocity" and the melee note "melee has its own slot and key ... Melee ignores shield"; guidance/unbound - weapons - public summary.csv rows "(speed) lance,weapon with a bit of range, damage proportional to relative speed" and "melee weapons are mounted to left arm, always ready". No deviation file touches these rows; the developer decided the draft's damage rule needs none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of 5. Series: 1 wire (`PLAN-speed-lance-1-wire.md`) -> **2 row** (this) -> 3 rules (`PLAN-speed-lance-3-rules.md`) -> 4 sim (`PLAN-speed-lance-4-sim.md`) -> 5 visuals (`PLAN-speed-lance-5-visuals.md`, draft).

## Goal

Add `WeaponType::k_speed_lance` as the third melee-category row. Every list derived from the table then offers it: loadout screen, browser panel, config token, info page. A new enumerator in `//unbound/common:weapon` invalidates almost the whole tree (794 of 993 cc targets) and breaks every test that pins the melee list. This plan absorbs all of that fallout once and changes no rule. Until plan 4, the lance swings exactly as the blade does: it carries the blade's `Melee` numbers and cooldown, and its rested grip and swing are drawn with the blade's box.

## Scope

- In: the enumerator; the `k_weapons` row; the `Melee` extension entry (a shared `k_blade_melee` value, so the two rows cannot drift); the rest and fold box cases in `weapon_geometry.hpp`; `ratingApplies` false; `k_snapshot_format_version` + 1; every doc that lists the melee slot's occupants; every existing test that pins the list of melee weapons or tokens.
- Out: any hold or speed rule (plans 3 and 4); any new visual (plan 5); default loadouts (`configs/default.loadouts.cfg` keeps the blade); tutorial booths and popups (`tutorial/course.cpp` `boothPopup` returns nothing for the lance, which is correct); badge collisions (ISSUE 26-09-04-00 (j); `speed_lance` gives a badge distinct from every current one).

## Current state

- `unbound/common/weapon/weapon_type.hpp`: `k_none, k_melee, k_shock_lance, k_pistol, ...`. `k_weapons` in `weapons.hpp` is keyed by index (`isKeyedByIndex`), so the row goes at the same position.
- `unbound/common/weapon/melee.hpp`: `k_melee_extensions` with the blade `{range 2500 mm, half_angle_cos 0.5, hit_impulse 200 kg*m/s, swing 250 ms, energy_cost 0}` and the shock lance. `detail::exactlyMeleeWeaponsHaveMelee` static-asserts that every melee-category row has an entry. `melee_table.hpp` (`meleeWeapon`, `meleeOf`, `meleeCooldown`, `meleeIsShock`) needs no change.
- Blade row in `weapons.hpp`: category `k_melee`, projectile/behavior `k_none`, payload `k_kinetic`, cooldown 700 ms, pellets 0.
- `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponBoxHalfExtents` and `weaponFoldedHalfExtents` have `case k_melee: case k_shock_lance:`.
- `unbound/game/weapon_rating.hpp` `ratingApplies`: `default:` already returns false, but the doc and case list name the melee rows explicitly.
- Melee choice lists are table-derived: `meleeOptionsForLoadout` (app), `/loadout_tables` `melee_weapons` (serve), the loadouts config field (config), info page groups (`make_info_page.py`, by category). `hitsToKill`/`timeToKill` (`game/weapon_ttk`) already give 0/empty for every melee row except `k_melee`.
- Docs that enumerate the melee occupants (find them with `grep -rn "k_shock_lance\|\"shock_lance\"" --include=*.hpp src unbound`): `src/unbound/animation/forearm_mount.hpp` (`meleeRestBox` `\pre`), `human_arm_pose.hpp` (`meleeGripInHandBox` `\pre`), `weapon_motion.hpp` (two `\pre`s), `weapon_progress.hpp` (`k_melee_stow_duration` doc and its `static_assert`), `src/unbound/audio/sound_cues.hpp` (the "other (k_none, k_melee, k_shock_lance)" family), `src/unbound/config/game_config.hpp` (melee token comment), `src/unbound/config/loadout_config.hpp`, `src/unbound/serve/config_server.hpp` (`melee_weapons`), `src/unbound/app/loadout_screen.hpp` (two "today `k_melee` then `k_shock_lance`" lines), `src/unbound/app/loadout_panel_model.hpp` ("for the blade and the shock lance alike" becomes "for every melee weapon").
- Tests that pin the melee list (find them with `grep -rln "\"shock_lance\"}\|k_shock_lance}" --include=*_test.cc src unbound`): `src/unbound/config/default_config_files_test.cc`, `game_config_test.cc`, `player_set_test.cc` (`melee_choices = {"melee", "shock_lance"}`), `src/unbound/serve/config_server_test.cc` (`melee_choices`, and the `{k_melee, k_shock_lance}` loop), `src/unbound/app/loadout_screen_test.cc` (the table-order expectation).

## Design

- `weapon_type.hpp`: insert `k_speed_lance` directly after `k_shock_lance` (the melee rows stay together; every later byte shifts, hence the version bump).
- `weapons.hpp`: a row directly after the shock lance's: `.type = k_speed_lance, .name = "speed_lance", .display_name = "Speed Lance", .family = "speed_lance", .category = k_melee, .projectile = k_none, .behavior = k_none, .payload = k_kinetic, .cooldown = 700'000'000 * ns, .lifetime = 0 * ns, .firing = {.pellets = 0}`. Cooldown source: the draft "time between re deploys as normal melees" (= the blade's 700 ms). Payload: the blade's (`k_kinetic`), so `meleeIsShock` is false.
- `melee.hpp`: hoist the blade's value into `inline constexpr Melee k_blade_melee{...}` (same numbers) above the table, and use it for both `k_melee` and `k_speed_lance`. The shock lance entry is unchanged. Update the table's `\details` (see API sketch).
- `weapon_geometry.hpp`: add `case weapon::WeaponType::k_speed_lance:` to the blade's case group in both switches, and name it in both docs. The lance's own shaft is drawn by plan 5. Until then the rested grip and the swing use the blade's box.
- `weapon_rating.hpp`: add `case k_speed_lance:` beside `k_shock_lance` and name it in the doc ("the melee slot's third occupant, no projectile either").
- `serialization.hpp`: `k_snapshot_format_version` + 1.
- Doc lists above: name `k_speed_lance` / `"speed_lance"` wherever the melee occupants are enumerated. In the animation `\pre`s, write "`w` is a melee-category weapon" instead of listing the rows. Add `k_speed_lance` to the `weapon_progress.hpp` `static_assert`.
- Pinned tests above: add `"speed_lance"` / `k_speed_lance` in table order (`melee`, `shock_lance`, `speed_lance`).
- No new dependency edge, no config key, no KEYS.md change. `docs/STATUS.md` gains the third melee row when the plan lands (orchestrator).

### Public API sketch

```cpp
// unbound/common/weapon/weapon_type.hpp
enum class WeaponType : U8 {
    k_none = 0,
    k_melee,
    k_shock_lance,
    k_speed_lance,
    k_pistol,
    // ... unchanged
};

// unbound/common/weapon/melee.hpp
/// @brief The blade's swing (`k_melee`): 2.5 m reach, a 120 degree arc, 200 kg*m/s push, a
///        250 ms swing, free. The speed lance carries the same numbers.
inline constexpr Melee k_blade_melee{...};

/// @brief \ref Melee of every melee weapon
/// @details the shock lance's hit_impulse is half the blade's, following the shock payload's half
///          push; the speed lance's entry is `k_blade_melee` itself
inline constexpr std::array k_melee_extensions = ...;  // k_melee, k_shock_lance, k_speed_lance
```

Unchanged signatures whose results now cover the new row (the tester reads these headers): `weapon::describe(k_speed_lance)` (name `"speed_lance"`, category `k_melee`, payload `k_kinetic`); `weaponFromName("speed_lance") == k_speed_lance`; `meleeWeapon(k_speed_lance) == k_speed_lance`; `meleeOf(k_speed_lance)` equals `k_blade_melee` field by field; `meleeCooldown(k_speed_lance) == meleeCooldown(k_melee)`; `meleeIsShock(k_speed_lance) == false`; `weaponBoxHalfExtents`/`weaponFoldedHalfExtents(k_speed_lance)` equal the blade's; `ratingApplies(k_speed_lance) == false`; `hitsToKill(k_speed_lance, s) == 0` and `timeToKill(k_speed_lance, s)` empty for every suit.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/common/weapon/weapon_type.hpp`, `weapons.hpp`, `melee.hpp` | `//unbound/common:weapon` | 794 of 993 |
| `unbound/modelling/weapon/weapon_geometry.hpp` | `//unbound/modelling:weapon` | 393 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 109 |
| `unbound/game/weapon_rating.hpp`, the `config`/`serve`/`app`/`audio`/`animation` headers | inside the above | (doc-only) |

`//unbound/common:weapon` is included by most of the tree, and a new weapon cannot avoid it. That is why this plan holds no rule and the rule plans (3, 4) leave the table alone. Size: 17 changed headers plus 5 pinned tests, about 22 files. Every edit is one to five lines: an enumerator, a row, a case label, a doc phrase or a list entry. 9 modules, about 50 coder turns. The file count is above the guide only because of doc and test fallout that cannot be avoided. Splitting it would leave `main` with stale occupant lists between the parts.

## Acceptance criteria

- `k_speed_lance` follows `k_shock_lance` in `WeaponType`; its `k_weapons` row has the values in Design; `static_assert`s in `weapons.hpp`/`melee.hpp` hold.
- `meleeOf(k_speed_lance)` and `meleeOf(k_melee)` are the same `k_blade_melee` value; `meleeCooldown` of both is equal.
- The loadout screen's melee combo, the browser panel's melee list (`/loadout_tables` `melee_weapons`) and the `loadout_N_melee` config field all accept and offer `speed_lance` after `shock_lance`.
- `k_snapshot_format_version` is one above its value before this plan.
- No doc or `\pre` in the tree lists the melee occupants without the speed lance (`grep -rn "k_shock_lance" --include=*.hpp src unbound`: every hit that enumerates melee occupants also names `k_speed_lance` or speaks of "a melee-category weapon").
- With `loadout_1_melee = speed_lance`, a press of the melee key swings exactly as the blade does (same reach, arc, damage, push and cooldown), the blade's grip is drawn on the left forearm rail, and nothing crashes in either renderer.
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `weapon::describe`/`weaponFromName`/`weapon::name`: the new row's token round-trips; its category is `k_melee`; it is the only row with family `speed_lance`.
- `meleeOf`/`meleeWeapon`/`meleeCooldown`/`meleeIsShock`: the relations in the API sketch. Assert equality with the blade, never the blade's literals.
- `weaponBoxHalfExtents`/`weaponFoldedHalfExtents`: the lance equals the blade on every axis.
- `ratingApplies`: false. `hitsToKill`/`timeToKill`: 0/empty for every suit.
- Loadout lists (existing tests, updated): the melee options are exactly the melee-category rows in table order.
- Smoke: a `stepWorld` run on `testing::flatFloor` with two agents, the attacker's melee slot holding `k_speed_lance`, a `melee_pressed` intent with the target inside the blade's reach and arc: the target takes the same armour damage and velocity change as with `k_melee` in the same setup (compare the two runs, not a number).
- Do not test: the version value, the cooldown or reach literals, enum byte values.

## Playtest steps

- `P-SPEEDLANCE-01` (interim, superseded by plan 4): `./play`, loadout screen (L), set the melee slot to Speed Lance, spawn on any map. Correct: the combo lists Melee, Shock Lance, Speed Lance; the melee key swings like the blade. Wrong: the lance missing from the combo, a crash, a lance swing different from the blade's.

## Sequencing

1. `weapon_type.hpp` enumerator + `weapons.hpp` row + `melee.hpp` (`k_blade_melee`, new entry) in one commit, since the `static_assert`s require all three together. Then build `//unbound/common/...`.
2. `weapon_geometry.hpp` cases, `weapon_rating.hpp` case, version bump. Then `bazel build //...`.
3. Doc lists (animation, audio, config, serve, app headers).
4. Pinned tests; `tools/run_tests.sh`.

Needs `PLAN-speed-lance-1-wire.md` landed first (both bump the version). `PLAN-speed-lance-3-rules.md` needs this plan's enumerator.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (exceeded only by unavoidable one-line fallout, stated above).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
