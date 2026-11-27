# PLAN-sidearm-revolver: the revolver, the heavy pistol of the design

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md ("heavy pistol gets the heavy bullets (55 now, can be raised to 66 damage per), but have a limited rate of fire (kept in same dps range) and only a 6 bullet magazine")
Concept sources: guidance/unbound - numbers - weapons.csv row "heavy pistol,sa,large projectile,3000,medium,low+,-,small"; guidance/unbound - weapons - public summary.csv row "heavy pistol,"heavy fast projectile, medium rof, small magazine""; no deviation or under-playtest file touches them. Named "Revolver" by the developer (a name-only difference, no deviation file). Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-1b, decisions 1, 2, 6, 10).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A second side arm, the revolver: six heavy rounds at a limited rate, swapped whole on reload, at the same sustained damage rate as the pistol. Players get the CSV's heavy pistol as a real choice beside the automatic light pistol. In this plan it fires the existing light bullet; its own darker heavy bullet comes in `PLAN-sidearm-heavy-bullet.md`, its drum model and drum reload in later pieces.

## Scope

- In:
  - `WeaponType::k_revolver` directly after `k_pistol`; its row in `k_weapons` directly after the pistol's.
  - Its magazine: 6 rounds, 500 ms.
  - `magazineSidearmOnTarget(k_revolver)` static_asserted; `ratingApplies(k_revolver)` false.
  - The revolver's reload occupies the left hand (`leftHandReloading`, so `leftHandBusy` stops the laser) and shows the pistol's magazine placeholder (`ReloadKind::k_pistol_magazine`, progress over the revolver's own reload).
  - Its fire sound: the pistol's recipe.
  - Snapshot version 82 -> 83 (every `WeaponType` after `k_pistol` moves by one; the decode range grows), kernel hash rewritten.
  - Hold residuals of the side-arm class regenerated (the revolver joins the report).
  - Tutorial: a revolver booth on the side-arm floor, regenerated map source.
  - Existing tests that enumerate weapons, tokens, booths or side arms: updated to include the revolver.
- Out:
  - The heavy bullet body and its colour (`PLAN-sidearm-heavy-bullet.md`); the revolver fires `k_bullet_light` here.
  - The revolver's envelope (the bulging drum, SA-2), drawn model (SA-5) and drum reload (SA-7). Until SA-2 its envelope is the side-arm class rule, equal to the pistol's.
  - Default loadouts and `configs/*.cfg` (no slot gets the revolver).
  - Any change to the pistol or to the hold rows.

## Current state

- `unbound/common/weapon/weapon_type.hpp`: `enum class WeaponType : U8 { k_none = 0, k_sword, k_shock_baton, k_speed_lance, k_buckler, k_pistol, k_shotgun, ... k_flag_throw, k_count }`. `weapons.hpp` `k_weapons` is keyed by index (one row per enumerator, in enum order); `weaponFromName` matches `name`.
- After `PLAN-sidearm-pistol-numbers.md`: `k_pistol` is automatic, yield 31, cooldown 66'666'667 ns, magazine 16 / 650 ms; `game/weapon_rating.hpp` has `k_magazine_sidearm_target_dps` (314.5), `k_magazine_sidearm_dps_tolerance` (0.03), `magazineSidearmOnTarget(t)` and a static_assert for the pistol. This plan needs that plan merged.
- `unbound/common/weapon/magazine.hpp` `k_magazine_extensions`: pistol, wrist crossbows, impalers.
- `unbound/game/weapon_rating.hpp` `ratingApplies`: an explicit `switch` listing `k_pistol` among the false cases (and `default: false`).
- `unbound/kinematics/left_hand.hpp` `leftHandReloading`: true for `k_pistol` while `magazine_reload_remaining[slot] > 0` and for `k_shotgun` while its cooldown runs; `leftHandBusy` ORs it in and `laserWanted` reads that (sim and every viewer).
- `src/unbound/animation/weapon_progress.hpp` `reloadMotion`: a pistol gives `{k_pistol_magazine, clamp(1 - remaining / magazineReload(k_pistol), 0, 1)}`, a shotgun `{k_shotgun_break, ...}`. `reload_hand.hpp` `detail::pistolMagazineCenter` and `weapon_motion.hpp` `pistolMagazinePose` place the magazine at `triggerGripPoint(held, k_pistol)`; the revolver's box and trigger box equal the pistol's until SA-2, so that point is the revolver's own. The magazine draws in `color_for_weapon(k_pistol)` (`render/entity_effects.cpp`, `render/renderer.cpp`), equal to the revolver's colour while both fire `k_bullet_light`.
- `src/unbound/audio/sound_cues.cpp`: the fire recipe `switch (w)` has `case WeaponType::k_pistol: return pistolFire();`.
- `unbound/modelling/weapon/weapon_geometry.hpp`: a side arm without its own rule gets `classRuleHalfExtents` (24, 115, 24) (bore `drawnRoundRadius + k_weapon_bore_wall` = 17 below the grip floor 24), the trigger box under its rear third, one box part: the revolver gets exactly the pistol's geometry with no edit there.
- `unbound/modelling/suit/hold_table.hpp` `k_hold_cover_residuals` (409 entries) lists per-weapon residuals of the side-arm class (heavy: pistol at -89/-85/-80); `tools/arm_layout/hold_search_test.cc` asserts the table equals the report exactly. `holdGunSet` takes every side-arm weapon in `WeaponType` order. The report is printed by `bazel run //tools/arm_layout:search -- --hold --class side --report` (usage in `tools/arm_layout/search_main.cpp`).
- `src/unbound/sync/serialization.hpp` `k_snapshot_format_version = 82`; `serialization.cpp` `checkedWeapon` reads a raw `u8` and rejects `>= k_count`. Replays store the snapshot version (`replay/replay_format.hpp`), so the bump invalidates them without a replay version change.
- Tutorial: `tutorial/course.hpp` `booths()` makes one `k_weapon` booth per `WeaponType` except `k_none` and `k_flag_throw`, in enum order, zone `"booth_" + name`. `maps/tutorial_source/gen_tutorial.py` places them: `BOOTH_FLOORS[0] = (0, ["pistol", "shotgun", "thumper", "wrist_crossbow", "wrist_crossbow_ex"])`, `BOOTH_DX` 6 m apart from `BOOTH_FLOOR_INSET` 13 m (floor 3 already holds nine booths, so a sixth fits floor 0); the script writes `tutorial.json` and `tutorial_layer0..2.png` (`python3 maps/tutorial_source/gen_tutorial.py`), `//maps:tutorial_gen_test` checks the outputs byte for byte, `tutorial/map_test.cc` checks the booth zones (line 3204 lists the booths on the top floor).
- Sign texts show the weapon's name and stats from the game's table at run time (the JSON carries `"weapon": "<token>"`), so the revolver's signs need no text.

## Design

### Numbers

| Value | Revolver | Source |
|---|---|---|
| `name` / `display_name` / `family` | `"revolver"` / `"Revolver"` / `"revolver"` | developer (runway decision 1) |
| `category` | `k_side_arm` | CSV slot `sa` |
| `projectile` | `k_bullet_light` (until `PLAN-sidearm-heavy-bullet.md`) | runway decision 4 |
| `behavior`, `payload` | `k_impact`, `k_none` | as the pistol |
| `cooldown` | `150'000'000 * ns` | runway decision 2 ("limited rate", CSV "medium") |
| `launch_speed`, `lifetime` | `833'333 * mm / s`, `1'500'000'000 * ns` | as the pistol (CSV 3000 km/h, draft "same speed") |
| `firing` | `{.hit_yield = 64.0, .profile = DamageProfile::k_direct_impact}`, not automatic | draft "can be raised to 66 damage per"; profile: all damage on the hit, no splash (`damage_profile.hpp`) |
| magazine | `{.rounds = 6, .reload = 500'000'000 * ns}` | draft "only a 6 bullet magazine"; runway decision 2 |

Recomputed: damage per round 2.045 + 64 = 66.045; `nominalDps(k_revolver)` = 6 * 66.045 / (5 * 0.150 + 0.500) = 396.27 / 1.25 = 317.0, ratio to 314.5 = 1.008 (inside 3 %). 150 ms is 15 whole ticks, so the rate in play equals the nominal one. Burst 66.045 / 0.15 = 440 hp/s.

### Rules

- `leftHandReloading`: the `k_pistol` branch becomes "`held` is `k_pistol` or `k_revolver`" (same body: `magazineReload(held) > 0` and the slot's reload running).
- `reloadMotion`: the pistol branch becomes "pistol or revolver" with `R = magazineReload(held)`.
- `pistolMagazineCenter`, `pistolMagazinePose` and the two render call sites stay as they are (the revolver's trigger grip point and colour equal the pistol's in this plan; SA-2 and the heavy-bullet plan make them weapon-specific when they diverge).
- `ratingApplies`: `case weapon::WeaponType::k_revolver:` joins the false cases beside `k_pistol`, with the reason "(a magazine sidearm, hand-tuned to `k_magazine_sidearm_target_dps`)".
- Fire sound: `case WeaponType::k_revolver:` joins `k_pistol` on `pistolFire()`.

### Wire, kernel, data

- `k_snapshot_format_version` 83. Every serialized `WeaponType` after `k_pistol` changes value; no reader for old values.
- Kernel hash: rewritten to what `kernel_identity_test` reports (the version byte is hashed); the commit message names old and new values of every hash that changed.
- Hold residuals: run `bazel run //tools/arm_layout:search -- --hold --class side --report` (report only, no search) and replace the side-arm entries of `k_hold_cover_residuals` (and of `k_hold_yields` in `tools/arm_layout/hold_yields.hpp` if the report prints any) with the printed ones, keeping the array's order and updating its size. Expected: the revolver's entries repeat the pistol's values (same geometry); `hold_search_test` is the check. The test is `size = "small"`, so the report runs in under a minute.
- Tutorial: `BOOTH_FLOORS[0]` becomes `["pistol", "revolver", "shotgun", "thumper", "wrist_crossbow", "wrist_crossbow_ex"]` (the floor's order follows `WeaponType`); regenerate with `python3 maps/tutorial_source/gen_tutorial.py` and commit `tutorial.json` and the layer PNGs it rewrites. The baked tutorial map is a build product.

### Public API sketch

```cpp
// unbound/common/weapon/weapon_type.hpp
    k_pistol,
    k_revolver,  ///< the heavy side arm: six heavy rounds, swapped whole on reload
    k_shotgun,

// unbound/common/weapon/weapons.hpp, row after the pistol's
        {//
         .type = WeaponType::k_revolver,
         .name = "revolver",
         .display_name = "Revolver",
         .family = "revolver",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_bullet_light,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_none,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 833'333 * mm / s,
         .lifetime = 1'500'000'000 * ns,
         .firing = {.hit_yield = 64.0, .profile = DamageProfile::k_direct_impact}},

// unbound/common/weapon/magazine.hpp
            {//
             .key = WeaponType::k_revolver,
             .value = {.rounds = 6, .reload = 500'000'000 * ns}},

// unbound/game/weapon_rating.hpp
static_assert(magazineSidearmOnTarget(weapon::WeaponType::k_revolver),
              "the revolver keeps the magazine side arms' sustained damage rate");
// magazineSidearmOnTarget \brief: "True for `k_pistol` and `k_revolver` (static_asserted)".

// unbound/kinematics/left_hand.hpp

/// \brief Whether the left hand is busy with the current slot's reload at `now`: false while the
///   speed lance is out or a slot switch is in progress (`slotSwitchInProgress`); otherwise true
///   when the current slot holds `k_pistol` or `k_revolver` and its magazine reload is running
///   (`magazineReload(held) > 0` and `slots.magazine_reload_remaining[slot] > 0`), or holds
///   `k_shotgun` and its fire cooldown is running; false for every other weapon. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool leftHandReloading(PlayerState const& state, TickPoint now);

// src/unbound/animation/weapon_progress.hpp

/// \brief The current slot's reload animation at `now`: `nullopt` iff `!leftHandReloading(state,
///   now)`. Otherwise, with `s = state.live.slots.current` and `held` its weapon: `k_pistol` or
///   `k_revolver` -> `{k_pistol_magazine, clamp(1 - remaining / R, 0, 1)}` with `R =
///   magazineReload(held)` and `remaining = slots.magazine_reload_remaining[s]`; `k_shotgun` ->
///   `{k_shotgun_break, clamp(1 - remaining / C, 0, 1)}` with `C = weapon::describe(k_shotgun).cooldown`
///   and `remaining = slots.cooldown_remaining[s]`. Pure.
/// \pre unchanged.
[[nodiscard]] inline std::optional<ReloadMotion> reloadMotion(PlayerState const& state,
                                                              TickPoint now);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `common/weapon/weapon_type.hpp`, `weapons.hpp`, `magazine.hpp` | `//unbound/common:weapon` | 1208 |
| `modelling/suit/hold_table.hpp` (residual data) | `//unbound/modelling:hold_table` | 522 |
| `game/weapon_rating.hpp` | `//unbound/game:weapon_rating` | 254 |
| `animation/weapon_progress.hpp` | `//src/unbound/animation` (weapon motion targets) | under 200 |
| `kinematics/left_hand.hpp`, `sync/serialization.hpp`, `audio/sound_cues.cpp` | their packages | not counted: one-line edits rebuilt by the weapon change anyway |

Size: 10 production files (`weapon_type.hpp`, `weapons.hpp`, `magazine.hpp`, `weapon_rating.hpp`, `left_hand.hpp`, `weapon_progress.hpp`, `sound_cues.cpp`, `serialization.hpp`, `hold_table.hpp`, `gen_tutorial.py`) plus the regenerated tutorial outputs and the existing tests that enumerate weapons. Estimate 70 to 110 coder turns.

### Derived data

- Snapshot version 82 -> 83; kernel hash(es) rewritten; replays recorded before are invalid (by the snapshot version they store).
- `k_hold_cover_residuals` (and `k_hold_yields` if printed): regenerated, side-arm class only.
- Tutorial map source and layer PNGs: regenerated; the baked `.fpsmap` is built.
- STATUS "Current versions" (orchestrator).
- Hold rows, joint-limit tables, steady intervals: unchanged (the revolver's geometry equals the pistol's; steady intervals cover small and medium guns only).

## Acceptance criteria

1. `weapon::weaponFromName("revolver") == WeaponType::k_revolver`; its enumerator directly follows `k_pistol`; its row matches the Public API sketch.
2. `magazineRounds(k_revolver) == 6`, `magazineReload(k_revolver) == 500 ms` (read in `magazine.hpp`).
3. `weapon_rating.hpp` static_asserts `magazineSidearmOnTarget(k_revolver)`; `ratingApplies(k_revolver)` is false.
4. `leftHandReloading` is true for a current revolver slot with its magazine reload running and no switch in progress; `reloadMotion` then gives `k_pistol_magazine`.
5. `k_snapshot_format_version == 83`; `kernel_identity_test` passes with the rewritten hash; the commit message names old and new hash values.
6. `hold_search_test` and `hold_table_test` pass with the regenerated residuals; no hold row changed (`git diff` of `k_hold_curves` empty).
7. `//maps:tutorial_gen_test` passes; the tutorial has a `booth_revolver` zone on the side-arm floor; `tutorial/map_test` passes.
8. `tools/run_tests.sh` passes; the three merge-gate scripts pass.

## Test contract

- `weapon::describe(k_revolver)` (data): side arm; not automatic; body equal to the pistol's body (in this plan); speed and lifetime equal to the pistol's; yield greater than the pistol's; cooldown greater than the pistol's (relations, not literals).
- `magazineRounds(k_revolver)`: less than `magazineRounds(k_pistol)` and greater than 0; `magazineReload(k_revolver)` greater than 0.
- `magazineSidearmOnTarget`: true for `k_pistol` and `k_revolver`.
- `ratingApplies(k_revolver)`: false.
- `leftHandReloading(state, now)`: classes: current slot revolver, reload running, no switch -> true; revolver, reload not running -> false; revolver, reload running, switch in progress -> false; revolver, reload running, speed lance out -> false; pistol unchanged (true while its reload runs). Boundary: `magazine_reload_remaining == 0` -> false, `== 1 ns` -> true.
- `reloadMotion`: revolver with `remaining = magazineReload(k_revolver)` -> progress 0; `remaining = magazineReload(k_revolver) / 2` -> 0.5; `remaining = 1 ns` -> progress just below 1; kind `k_pistol_magazine` in all three; revolver not reloading -> `nullopt`.
- `leftHandBusy` and the laser: a revolver reload running stops `laserWanted` like a pistol reload (one case through `kinematics/wrist_laser.hpp`'s public function).
- `weaponFromName("revolver")` and the token round trip through the loadout config parser (`loadout_N_weapon_M = revolver` parses to `k_revolver` and serializes back to `revolver`).
- Snapshot round trip: a world whose agent carries the revolver and a revolver round in flight serializes and deserializes to an equal state.
- Smoke (physics `step`/`stepWorld`, light suit, revolver current, full magazine, `intents.fire_pressed` set on every tick for 2 s): consecutive fire events come exactly `cooldown / tick` ticks apart, `magazineRounds(k_revolver)` rounds before the reload, the next round no earlier than `magazineReload(k_revolver)` after the last round's tick (within one tick). A second run with one press and then `controls.fire_held` alone (no further press) fires exactly one round.
- Must not be tested: the literals (64, 150 ms, 6, 500 ms), the snapshot version number, the hash value, booth coordinates.

## Playtest steps

P-WPN-85 (revolver feel), `./play --host` on `drop`, light suit, a loadout with the revolver as side arm (loadout screen):
1. The loadout screen lists "Revolver" right after "Pistol" among the side arms, with its stats.
2. Click-fire the revolver: one round per click, at most about 6.7 per second; after six rounds the left hand runs the magazine placeholder for half a second and the HUD shows 6 pips refilling under the reload bar. Wrong: automatic fire, more than six rounds, or no left-hand reload. Over-corrected: the reload takes about as long as the pistol's.
3. With the laser shown (the laser key), reload the revolver: the laser goes off during the reload and returns after it (same as the pistol).
4. Tutorial: the side-arm floor has a sixth booth, "Revolver", between the pistol and the shotgun; stepping on it equips the revolver.

## Sequencing

1. Weapon: `weapon_type.hpp`, `weapons.hpp` row, `magazine.hpp` entry, `weapon_rating.hpp` (case and static_assert), `sound_cues.cpp` case, `left_hand.hpp`, `weapon_progress.hpp`, `k_snapshot_format_version` 83. Build; run `bazel test //...`; update the tests that enumerate weapons, tokens or side arms; rewrite the kernel hash. Do not commit yet: `hold_search_test` and the tutorial booth checks fail until steps 2 and 3.
2. Hold residuals: run the report command, paste, `bazel test //tools/arm_layout:hold_search_test //unbound/modelling/suit:all`.
3. Tutorial: `gen_tutorial.py` floor list, regenerate, update `tutorial/map_test.cc`'s booth list, `bazel test //maps/... //src/unbound/tutorial/...`. Commit steps 1 to 3 as one commit (the first green tree).
4. `tools/run_tests.sh` and the three merge-gate scripts.

Steps 1 to 3 form one commit because adding the enumerator makes the residual and booth checks fail until both are regenerated. Needs `PLAN-sidearm-pistol-numbers.md` merged. Not beside another plan that edits `common/weapon`, `hold_table.hpp` or the tutorial map; `PLAN-sidearm-support-hand.md` may run beside it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (data; the residual regeneration is checked by `hold_search_test`).
- [x] Playtest and issue IDs are free or exist (P-WPN-85); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are data-only and in step 1; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
