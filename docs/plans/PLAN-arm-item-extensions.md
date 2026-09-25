# PLAN-arm-item-extensions: grapple and protector numbers in //unbound/common

Status: ready
High pair: no
Backlog source: none (developer, session 2026-09-25; `TODO(review)` markers in `unbound/common/weapon`)
Concept sources: `csvs/unbound - weapons - public summary.csv` ",grappling hook,\"as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage\""; the protector's CSV rows as quoted in `physics/deployable.hpp` / `constants.hpp` ("needs at least 5 gren slots", "alternative to grenades ... takes up all grenade slots"). No number changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The grapple and the protector are weapons in `unbound/common/weapon/weapons.hpp`, but their numbers still live as loose constants in `src/unbound/physics/constants.hpp` (`k_grapple_*`, two `k_protector_*`) and `src/unbound/physics/deployable.hpp` (`k_protector_*`), and three of them repeat what the weapon and projectile rows already say. This plan gives each item its own extension (`weapon::Grapple`, `weapon::Protector`) next to `Melee`/`Explosion`, deletes the duplicates in favour of the rows, and closes the grapple hook body's `TODO(review)`, so that every weapon's data is in one place. No behavior or number changes.

## Scope

- In:
  1. Prerequisite: move the `NewtonF64` alias from `src/unbound/core/units.hpp` to `unbound/common/units.hpp` (moved, not duplicated; `core/units.hpp` already includes and re-exports `common/units.hpp`).
  2. `unbound/common/weapon/grapple.hpp`: `struct Grapple`, `k_grapple_extensions` (one row, key `k_grapple`), `ExtensionTable<Grapple>`, `static_assert` that exactly `k_grapple` has it.
  3. `unbound/common/weapon/protector.hpp`: `struct Protector`, `k_protector_extensions` (one row, key `k_protector`), `ExtensionTable<Protector>`, `static_assert` that exactly `k_protector` has it.
  4. Both headers are added to `//unbound/common:weapon`'s `hdrs`; their static checks live in the headers; `weapons.test.cpp` gains the runtime lookups.
  5. Physics, render, server, app and the scene viewer read `*extension<weapon::Grapple>(weapon::WeaponType::k_grapple)` / `*extension<weapon::Protector>(weapon::WeaponType::k_protector)`. These constants are deleted (full list in Design): `k_grapple_reload_ns`, `k_grapple_fire_cooldown_ns`, `k_grapple_range_mm`, `k_grapple_hook_radius_mm`, `k_grapple_line_ns`, `k_grapple_retract_ns`, `k_grapple_flyoff_speed_mm_s`, `k_grapple_ground_step_mm`, `k_grapple_stretch_ratio`, `k_grapple_min_stretch_mm`, `k_grapple_full_stretch_force`, `k_grapple_constraint_bias`, `k_grapple_flag_hit_radius_mm`, `k_protector_min_grenade_slots`, `k_protector_reload_ns`, `k_protector_radius_mm`, `k_protector_tower_height_mm`, `k_protector_track_radius_mm`, `k_protector_muzzle_mm`, `k_protector_turn_rate_max`, `k_protector_turn_accel_max`, `k_protector_fire_cone_rad`, `k_protector_burst_shots_after_target_lost`, `k_protector_hitpoints`, `k_protector_shield`.
  6. Three grapple duplicates go to their rows instead of the extension: fire cooldown → `weapon::describe(k_grapple).cooldown` (1.5 s, already the row's); line time → `weapon::describe(k_grapple).lifetime` (1 s, already the row's); hook radius → `weapon::describe(weapon::ProjectileType::k_grapple_hook).radius` (50 mm, already the body's). The protector's turret gun, hard-coded as `k_chaingun_s` in `deployable_step.cpp`, becomes `Protector::gun`.
  7. `ProjectileType::k_grapple_hook` row: mass and drag stay 0, and the `TODO(review)` becomes a plain comment: the hook has no ballistic flight, because `grappleCast` sweeps its radius along the aim ray within the cast tick.
  8. Remove the `TODO(review)` comments on the `k_grapple` and `k_protector` rows in `weapons.hpp`.
- Out:
  - Any number change. The protector's doc comments say "180 deg/s" and "360 deg/s^2" for `4π` rad/s and `8π` rad/s²; the moved fields' docs state the actual values (720 °/s, 1440 °/s²) and the numbers stay. The mismatch is recorded for the developer (see Docs).
  - The grenade pouch reload (`k_grenade_reload_ns`), the railgun pouch reload (`k_railgun_reload_ns`), the arm spin-up and the other arm constants: a later "arm pouch" extension covering every arm item (follow-up).
  - `ProjectileType::k_bullet_heavy` (deleted by PLAN-weapon-common-cleanup, developer decision 2026-09-25).
  - Grapple render constants (`k_grapple_line_color`, `k_grapple_line_target_px`, …) and shape constants (`k_grapple_launcher_half_extents_mm`): presentation, not weapon data.

## Current state

- `src/unbound/physics/constants.hpp` ~241-330: `k_grenade_reload_ns` (stays), `k_protector_min_grenade_slots` (5, CSV "needs at least 5 gren slots"), `k_protector_reload_ns` (`5 * k_grenade_reload_ns` = 50 s), `k_railgun_reload_ns` (stays), `k_grapple_reload_ns` 30 s, `k_grapple_fire_cooldown_ns` 1.5 s, `k_grapple_range_mm` 40 m, `k_grapple_hook_radius_mm` 50 mm, `k_grapple_line_ns` 1 s, `k_grapple_retract_ns` 400 ms, `k_grapple_flyoff_speed_mm_s` 30 000 (double), `k_grapple_ground_step_mm` 250 (double), `k_grapple_stretch_ratio` 0.2, `k_grapple_min_stretch_mm` 1 m, `k_grapple_full_stretch_force` 3000 N, `k_grapple_constraint_bias` 0.2, `k_grapple_flag_hit_radius_mm` 500 mm, each with a Doxygen source line (draft/developer decision/engineering choice) that moves with it.
- `src/unbound/physics/deployable.hpp` ~28-92: `k_protector_radius_mm` 500, `k_protector_tower_height_mm` 500, `k_protector_track_radius_mm` 10 000, `k_protector_muzzle_mm` 1100, `k_protector_turn_rate_max` 4π, `k_protector_turn_accel_max` 8π, `k_protector_fire_cone_rad` π/4, `k_protector_burst_shots_after_target_lost` 3, `k_protector_hitpoints` 1500, `k_protector_shield` 500 (mine constants beside them stay).
- `src/unbound/physics/deployable_step.cpp` 438: `weapon::describe(WeaponType::k_chaingun_s)` is the turret gun's row.
- Readers (file: count): `render/renderer3d_impl.cpp` 30, `physics/deployable.hpp` 16, `physics/constants.hpp` 17, `physics/grapple_step.cpp` 13, `physics/deployable_step.hpp` 11, `physics/deployable_step.cpp` 10, `physics/grapple_pose.hpp` 7, `physics/grapple_step.hpp` 7, `physics/grapple.cpp` 6, `physics/weapon.hpp` 6 (`armReloadNs`, `armFireCooldownNs`), `physics/loadout.hpp` 5, `server/slice_wars.cpp` 4, `tools/scene_viewer/scene_viewer.cpp` 4, `physics/grapple.hpp` 3, `physics/world_step.cpp` 3, `app/loadout_screen.*` 3, `physics/state.hpp` 2, `sync/serialization.*` 3, `physics/physics_world.*` 2, `physics/projectile_properties.hpp` 1, plus tests.
- `unbound/common/weapon/melee.hpp`: the shape to copy (struct, table, `ExtensionTable` specialisation, `detail::` consteval check + `static_assert`).

## Design

- One header per extension, same shape as `melee.hpp`. Namespace `unbound::weapon`, module comment style `@brief`.
- Units: durations `NanosecondI64`, lengths `MilliMeterF64`, force `NewtonF64` (moved to common), ratios `double`. There is no angular quantity type yet, so turn rates, acceleration and cone stay `double` in radians with the unit in the field name. `k_grapple_flyoff_speed_mm_s` and `k_grapple_ground_step_mm` were raw doubles; they become `MilliMeterPerSecondI32` (30 000 mm/s is exact) and `MilliMeterF64` (250 mm). Readers that did double math call `.numerical_value_in(mm / s)` / `.numerical_value_in(mm)`, and the results stay bit-identical.
- `Protector::pouch_reload` is `50'000'000'000 * ns`, with its source in the doc: "5 × the 10 s grenade reload, one refill per grenade slot it occupies (CSV 'takes up all grenade slots')". The coupling to `k_grenade_reload_ns` becomes a documented number, because common cannot see physics constants; a `static_assert` in `physics/weapon.hpp` pins `pouch_reload == 5 * k_grenade_reload_ns`, so a retune of either side is caught at compile time.
- `armReloadNs(k_grapple)` reads `Grapple::pouch_reload`; `armReloadNs(k_protector_turret)` reads `Protector::pouch_reload`; `armFireCooldownNs(k_grapple)` reads `weapon::describe(k_grapple).cooldown`.
- Dependency direction: every reader already depends on `//unbound/common:weapon` at the package level (physics, render, server, app, tools); a target that lacks the label in its BUILD `deps` gets it added. No new package edge.
- Wire: none (constants only).

### Public API sketch

`unbound/common/weapon/grapple.hpp`:

```cpp
namespace unbound::inline common::weapon {
/// @brief The grapple's cast and rope; its cast cooldown is WeaponDescription::cooldown, the
///        drawn line's life WeaponDescription::lifetime, the hook radius
///        ProjectileType::k_grapple_hook's radius (see src physics/grapple.hpp, grapple_step.hpp)
struct Grapple {
    NanosecondI64 pouch_reload = 0 * ns;    ///< refill of one pouch shot ("as railgun", 30 s)
    MilliMeterF64 range = 0.0 * mm;         ///< cast reach; a miss draws the full line
    NanosecondI64 retract = 0 * ns;         ///< a ground cast's hook runs back this long
    MilliMeterPerSecondI32 flyoff_speed = 0 * mm / s;  ///< a missed cord flies off this fast
    MilliMeterF64 ground_step = 0.0 * mm;   ///< marching step of the cast's clearance check
    double stretch_ratio = 0.0;             ///< stretch allowance, fraction of rest length
    MilliMeterF64 min_stretch = 0.0 * mm;   ///< stretch allowance at least this long
    NewtonF64 full_stretch_force = 0.0 * N; ///< band pull at full stretch
    double constraint_bias = 0.0;           ///< Baumgarte fraction of over-length removed per tick
    MilliMeterF64 flag_hit_radius = 0.0 * mm;  ///< swept against a flag's pole capsule
};
/// @brief \ref Grapple of the grapple (one row, \ref WeaponType::k_grapple)
inline constexpr std::array k_grapple_extensions = /* one ExtensionEntry, today's numbers */;
}
```

`unbound/common/weapon/protector.hpp`:

```cpp
namespace unbound::inline common::weapon {
/// @brief The protector turret (see src physics/deployable_step.hpp stepProtector)
struct Protector {
    NanosecondI64 pouch_reload = 0 * ns;     ///< 5 x the grenade reload (50 s)
    U8 min_grenade_slots = 0;                ///< a suit needs this many grenade slots to equip it
    MilliMeterF64 radius = 0.0 * mm;         ///< base disc radius
    MilliMeterF64 tower_height = 0.0 * mm;
    MilliMeterF64 track_radius = 0.0 * mm;   ///< tracks hostile large projectiles this close
    MilliMeterF64 muzzle = 0.0 * mm;         ///< muzzle distance from the turret centre
    double turn_rate_max_rad_per_s = 0.0;    ///< 4 pi rad/s = 720 deg/s
    double turn_accel_max_rad_per_s2 = 0.0;  ///< 8 pi rad/s^2 = 1440 deg/s^2
    double fire_cone_rad = 0.0;              ///< fires only within this half angle
    U8 burst_shots_after_target_lost = 0;
    I32 hitpoints = 0;
    I32 shield = 0;
    WeaponType gun = WeaponType::k_none;     ///< the row its rounds are fired as (chaingun S)
};
/// @brief \ref Protector of the protector (one row, \ref WeaponType::k_protector)
inline constexpr std::array k_protector_extensions = /* one ExtensionEntry, today's numbers */;
}
```

Each field's Doxygen carries the source line of the constant it replaces (draft quote, developer decision with date, or "engineering choice").

## Acceptance criteria

1. `grep -rn "k_grapple_\(reload\|fire_cooldown\|range\|hook_radius\|line_ns\|retract\|flyoff\|ground_step\|stretch\|min_stretch\|full_stretch\|constraint_bias\|flag_hit\)\|k_protector_\(min_grenade\|reload\|radius\|tower\|track\|muzzle\|turn\|fire_cone\|burst\|hitpoints\|shield\)" src tools tests` finds nothing.
2. `extension<weapon::Grapple>` is non-null exactly for `k_grapple`, `extension<weapon::Protector>` exactly for `k_protector` (compile-time `static_assert`s in the headers).
3. No `TODO(review)` remains on the `k_grapple` / `k_protector` weapon rows or on the `k_grapple_hook` body row.
4. `NewtonF64` is declared once, in `unbound/common/units.hpp`.
5. `deployable_step.cpp` names no weapon row for the turret gun; it reads `Protector::gun`.
6. `bazel test //...` passes without changing any expected number; `replay_test` unchanged; `scripts/dependency-graph.sh --check` passes.

## Test contract

- Extension presence (runtime, `weapons.test.cpp`): over every `WeaponType`, `hasExtension<Grapple>(t)` iff `t == k_grapple`, `hasExtension<Protector>(t)` iff `t == k_protector`; each table row is reachable (`extension<…>(entry.key) == &entry.value`).
- Plausibility relations only: `Protector::gun` is a weapon that fires a projectile (`weapon::projectile(gun) != k_none`); `Protector::track_radius > Protector::radius`; `Grapple::range > Grapple::flag_hit_radius`; `Protector::min_grenade_slots` is not more than the largest suit's grenade count (so some suit can equip it).
- Existing grapple/protector behaviour tests stay and pass unchanged; the ones that read a deleted constant read the extension field instead (same values, no literal).
- Must not test: any of the moved numbers as a literal.
- Smoke (existing tests serve): a grapple cast at a wall within `Grapple::range` attaches; a protector placed by a heavy suit tracks and fires at a hostile disc inside `track_radius`.

## Playtest steps

- `./play`, practice map. Grapple (arm item grapple, any suit): hook a wall 20 m away, swing, release; hook a dropped flag; miss into the sky and watch the cord fly off. Heavy suit with protector: place it, let a bot fire discs at you nearby; the turret turns and shoots them. Correct: everything identical to before. Wrong: any range, pull, turn or refill time that feels different.

## Sequencing

Every step builds and passes `bazel test //...` on its own.

1. Move `NewtonF64` to `unbound/common/units.hpp`.
2. `grapple.hpp` with the row; switch readers; delete the grapple constants (including the three row duplicates); grapple hook body comment.
3. `protector.hpp` with the row (incl. `gun`); switch readers; `static_assert` on `pouch_reload` in `physics/weapon.hpp`; delete the protector constants.
4. Remove the two row `TODO(review)`s; tests.

Runs after PLAN-weapon-common-cleanup (shares `unbound/common/weapon/weapons.hpp`). Must not run at the same time as PLAN-projectile-weapon-identity (both edit `physics/weapon.hpp`, `physics/deployable_step.cpp`) or PLAN-client-actions (`physics/physics_world.*`, `physics/state.hpp`, `sync/serialization.*`). Any order relative to those is fine once they are not in flight.

Docs (orchestrator, on landing): MAP.md (an `unbound/common` section naming `grapple.hpp`, `protector.hpp` if MAP has none yet); STATUS "Grapple" / "Deployables" one line each; ISSUES: "protector turn-rate docs said 180 °/s and 360 °/s² for 4π rad/s and 8π rad/s²; the values (720 °/s, 1440 °/s²) are unchanged, confirm with the developer which was meant" and the follow-up "arm pouch extension for grenade, railgun, grapple, protector reloads".

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
