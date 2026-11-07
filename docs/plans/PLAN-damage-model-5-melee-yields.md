# PLAN-damage-model-5-melee-yields: melee hits as push part plus yield

Status: ready
Pair: normal (small, every decision written down, but it changes damage in the simulation)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the damage model series decided with the developer (`PLAN-damage-model-handover.md`, part 5).
Concept sources:
- `guidance/unbound - numbers - weapons.csv` row 42: "melee will be seldom and should be rewarding … Melee ignores shield". This plan keeps that rule.
- Row 49: "speedlance, damage dependent on current velocity". The quadratic speed term stays.
- `guidance/unbound - weapons - public summary.csv` row 18: "(speed) lance, weapon with a bit of range, damage proportional to relative speed". Unchanged.
- No `guidance/deviation-*.md` touches melee.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Runs after `PLAN-damage-model-3d-ball-nominal.md` (landed at `f24d63d`).** It is independent of part 4 (crashes, landings, ski turn). It may run before or after part 4, but not beside it, because both re-pin the kernel hash.

## Goal

Every weapon hit is now "push part + yield", except melee. Melee still converts its swing momentum at a separate piercing rate (`k_penetration_factor`, 16 times the blunt κ). This plan moves the three melee weapons onto the shared model:
- damage = κ · `hit_impulse` (the push the swing already gives) + a round-number yield per weapon;
- the speed lance gains the same push part on its base, so its hits are consistent with the blade's.

The piercing factor and `penetratingHitpoints` disappear. That removes the last special conversion between momentum and hitpoints.

Developer decisions:
- "Melee round numbers are preferable (or a round base and an explainable delta)."
- On the speed lance gaining the push part, with base 100 as its yield: "yes, stay consistent".
- "Shown numbers shall be the experienced ones." Panels show the total, push part included.

Planner decision: the round base is each weapon's former figure, kept as its yield, and the push part is the explainable delta on top:
- sword: yield 200, push 12.5;
- shock baton: yield 100, push 6.25;
- speed lance: yield 100, push 12.5.

This is the same rule for all three, and it is what makes the lance consistent.

## Scope

- In:
  1. `weapon::Melee` gains `double hit_yield` (flat hitpoints per landing hit, ≥ 0, checked by a `static_assert`):
     - blade (`k_sword`) 200;
     - shock baton 100;
     - speed lance 100. The lance gets its own entry: the blade's numbers with yield 100.
  2. `unbound/game/damage.hpp`:
     - new `meleeHitDemand(t)` = `bluntHitpoints(meleeOf(t).hit_impulse) + meleeOf(t).hit_yield`;
     - `meleeHitArmorDamage(t)` becomes `constexpr`, rounds that demand, and loses its speed lance special case;
     - `k_penetration_factor` and `penetratingHitpoints` are deleted;
     - the `#include` of `speed_lance.hpp` and the `:speed_lance` dep are dropped.
  3. `unbound/game/speed_lance.hpp`: `k_speed_lance_base_hitpoints` becomes `meleeHitArmorDamage(weapon::WeaponType::k_speed_lance)`. It includes `damage.hpp`, and `:speed_lance` gains the dep `:damage`. The edge is inverted, with no cycle. `speedLanceHitpoints` and `speedLanceOneShotSpeed` keep their formulas, so the coefficient follows the new base and the one-shot contract (a fresh heavy at 300 km/h) still holds.
  4. Comments that name the piercing rule:
     - `melee.hpp` (`Melee::hit_impulse`, `k_blade_melee`, the table `@details`);
     - `melee_table.hpp` (`meleeIsShock`);
     - `src/unbound/physics/physics_world.hpp` (`resolveMeleeHits` contract).
  5. Existing tests that name `penetratingHitpoints` or `k_penetration_factor` follow the API change (coder): `unbound/game/damage_test.cc` and `src/unbound/physics/physics_world_test.cc:6148-6151`. Their intent is kept and now reads `meleeHitArmorDamage`. Tests that only pinned the factor are deleted.
  6. Re-pin `k_kernel_identity_hash` if `kernel_identity_test` fails (its scenario swings the melee slot).
- Out:
  - Any change to melee push, reach, arc, swing time or energy cost. `hit_impulse` keeps its values and its use as the knockback.
  - The speed lance's quadratic term, its reference suit and its 300 km/h reference speed.
  - Shock: `shockHitpoints(energy, 1.0)` still comes on top for the baton.
  - Panels, config page and info page code. They read `meleeHitArmorDamage` / `k_speed_lance_base_hitpoints` already, so their numbers follow without a code change.
  - Part 4 (crashes, landings, ski turn).
  - The info page JSON key rename `hit_impulse` (follow-up from 3d).

## Current state

Read on main at `7ecd797` (3d landed at `f24d63d`; kernel hash `0x180f6c0f73991707`).

**`unbound/common/weapon/melee.hpp`**
- Lines 15-23: `struct Melee { range; half_angle_cos; hit_impulse; swing; energy_cost; }`. The `@brief` of `hit_impulse` (18-19) says "its armor damage is `penetratingHitpoints` of it".
- Lines 25-31: `k_blade_melee` with `.hit_impulse = 200.0 * kg * m / s`; its `@brief` says "The speed lance carries the same numbers".
- Lines 33-50: `k_melee_extensions`:
  - `k_sword` = `k_blade_melee`;
  - `k_shock_baton` spelled out with `.hit_impulse = 100.0 * kg * m / s`;
  - `k_speed_lance` = `k_blade_melee`.
  - The `@details` say "the shock baton's hit_impulse is half the blade's … the speed lance's entry is `k_blade_melee` itself".
- `weapon::detail::exactlyMeleeWeaponsHaveMelee` + `static_assert` at the end.

**`unbound/common/weapon/melee_table.hpp:29-37`**: the `meleeIsShock` `\brief` names "the push damage `penetratingHitpoints(hit_impulse)`".

**`unbound/game/damage.hpp`** (target `//unbound/game:damage`, deps `:speed_lance`, `//unbound/common:units`, `//unbound/common:weapon`):
- Includes `melee_table.hpp` and `speed_lance.hpp` (10).
- κ `k_hitpoints_per_newton_second` = 0.0625 (18-25).
- `k_penetration_factor` = 16 (27-30).
- `bluntHitpoints` (32-39), `penetratingHitpoints` (41-45), `blastCentreHitpoints` (47-56).
- `meleeHitArmorDamage` (58-68), `inline`, not constexpr: `holdsToDeploy(t) ? k_speed_lance_base_hitpoints : llround(penetratingHitpoints(meleeOf(t).hit_impulse))`.

**`unbound/game/speed_lance.hpp`** (target `:speed_lance`, deps `//unbound/common:suit`, `:units`, `:weapon`; 473 dependents, including animation):
- `k_speed_lance_base_hitpoints = 100` (18).
- `unbound::detail::speedLanceHitpointsPerSpeedSquared()` (28-42): `(A + r − base) / v_ref²`, with A and r the heavy's armor 3500 and reduction 4, and v_ref = 300 km/h.
- `speedLanceHitpoints(closing)` = `base + static_cast<int32>(c·closing² + 0.5)`.
- `speedLanceOneShotSpeed(suit)`.
- `holdsToDeploy`.

**Readers that need no code change** (all read through the functions above):

| Reader | What it reads |
|---|---|
| `src/unbound/physics/physics_world.cpp:423` (`resolveMeleeHits`) | `push_damage = meleeHitArmorDamage(melee_weapon)`, then shock on top, then `reducedArmorDamage`, `applyArmorDamage` (armor only); knockback `spec.hit_impulse / mass` (435) |
| `src/unbound/physics/speed_lance.cpp:89-92` | `speedLanceHitpoints(strike.closing)`; knockback from `meleeOf(k_speed_lance).hit_impulse` |
| `unbound/game/weapon_ttk.cpp:129` | `hitsToKill(k_sword, …)` via `meleeHitArmorDamage` |
| `unbound/game/loadout_stats.cpp:236-246` | "per hit <k_speed_lance_base_hitpoints> + speed² (armor)" for the lance, "per hit <meleeHitArmorDamage(t)> (armor)" otherwise; knockback from `hit_impulse` |
| `src/unbound/serve/config_server.cpp:410-411` | `"armor_damage"` = `meleeHitArmorDamage`, `"knockback_ns"` = `hit_impulse` |
| `tools/info_stats/info_stats.cpp:238,247` | `impact_hp` and `shot_hp` of melee rows = `meleeHitArmorDamage` |
| `src/unbound/animation/speed_lance_pose.hpp:79,102` | the ring lights, via `speedLanceOneShotSpeed` |

**Other facts**
- No file includes `damage.hpp` to get `holdsToDeploy` or any speed lance symbol (checked by grep). Every user of those includes `game/speed_lance.hpp` itself. Dropping the include is safe.
- `penetratingHitpoints` / `k_penetration_factor` readers outside `damage.hpp`:
  - `unbound/game/damage_test.cc` (27-33, 53, 127-138, 267-273);
  - the `physics_world_test.cc` helper `meleePushDamage` (6148-6151, used at 6198);
  - comments in `melee.hpp:19`, `melee_table.hpp:32`, `physics_world.hpp:488-490`.
- `kernel_identity_test.cc` cycles the melee slot (`k_all_melee_weapons`, line 225; "the melee slot swings", 279), so its hash may move.
- The info page is generated at build time (`//src/unbound/serve:info_stats_json` genrule); no derived numbers are checked in.
- STATUS.md "Damage" bullet (line 34) says "melee stays at 1 hp per N·s through `k_penetration_factor`". The orchestrator updates it on landing.

## Design

### Numbers (derived from κ = 1/16 and the rows; recomputed)

| Weapon | `hit_impulse` | Push part κ·J | Yield | Demand | `meleeHitArmorDamage` | Today |
|---|---|---|---|---|---|---|
| Sword | 200 N·s | 12.5 | 200 | 212.5 | 213 | 200 |
| Shock baton | 100 N·s | 6.25 | 100 | 106.25 | 106 (+ shock) | 100 (+ shock) |
| Speed lance | 200 N·s | 12.5 | 100 | 112.5 | 113 = `k_speed_lance_base_hitpoints` (+ speed term) | 100 (+ speed term) |

Rounding is half up (`static_cast<std::int32_t>(demand + 0.5)`), which equals `std::llround` for every non-negative demand: 212.5 gives 213 and 112.5 gives 113.

Consequences, armor only and reduced per hit by the suit's `armor_damage_reduction`:

| Suit | Armor / reduction | Sword per hit today → new | Swings to kill today → new |
|---|---|---|---|
| Light | 500 / 1 | 199 → 212 | 3 → 3 |
| Medium | 1500 / 2 | 198 → 211 | 8 → 8 (7 × 211 = 1477 < 1500) |
| Heavy | 3500 / 4 | 196 → 209 | 18 → 17 (17 × 209 = 3553) |

Speed lance: c = (3500 + 4 − 113) / (83.33 m/s)² = 0.4883 hp/(m/s)² (today 0.4902).
- At 300 km/h a fresh heavy still dies in one hit, by construction.
- The light's one-shot speed goes from about 103 to 101 km/h, the medium's from about 193 to 192 km/h.
- Between 0 and 300 km/h each hit deals up to 13 hp more; above it, marginally less.
- These figures are examples. Tests use relations, not these numbers.

### Changes

**`unbound/common/weapon/melee.hpp`** (`//unbound/common:weapon`)
- `Melee` gains `hit_yield` directly after `hit_impulse`, so designated initializers keep declaration order.
- `k_blade_melee` sets `.hit_yield = 200.0`; the baton entry sets `.hit_yield = 100.0`.
- The `k_speed_lance` entry is spelled out from `k_blade_melee`'s fields (`.range = k_blade_melee.range`, … ) with `.hit_yield = 100.0`. It keeps its reach, arc, push, swing and cost equal to the blade's.
- New `weapon::detail::everyMeleeHitYieldIsNonNegative()` plus `static_assert(…, "every Melee hit_yield is >= 0")`, in the file's existing `namespace weapon { namespace detail {` block style.

**`unbound/game/damage.hpp`** (`//unbound/game:damage`)
- Delete `k_penetration_factor`, `penetratingHitpoints`, and `#include "unbound/game/speed_lance.hpp"`.
- In BUILD, drop the `:speed_lance` dep.
- Add `meleeHitDemand`; rewrite `meleeHitArmorDamage` (sketch below).
- The κ `\brief` lists "melee hit" among the pushes it converts.

**`unbound/game/speed_lance.hpp`** (`//unbound/game:speed_lance`)
- `#include "unbound/game/damage.hpp"`; the BUILD gains the dep `:damage`.
- `k_speed_lance_base_hitpoints` = `meleeHitArmorDamage(weapon::WeaponType::k_speed_lance)`.
- Nothing else in the file changes. `detail::speedLanceHitpointsPerSpeedSquared` already reads the base.
- The file comment's "a base hit" becomes "a base hit (the lance's push part plus its yield, damage.hpp)".

New edge: `game:speed_lance → game:damage`, inside one package (allowed by MAP: `game` may depend on `common`, and on itself). The edge `game:damage → game:speed_lance` is removed, so there is no cycle. Afterwards `rdeps(:damage)` grows from 377 to 473 (the union with `:speed_lance`'s dependents, measured), because animation reaches `damage.hpp` through `speed_lance.hpp`. That is accepted: damage.hpp changes rarely once this series is done, and melee tuning lives in `melee.hpp`.

**Comments**
- `melee.hpp` `hit_impulse` `@brief`: "Momentum a landing hit delivers along the swing's (or the lance's) forward: the target's knockback, and the push part `bluntHitpoints` of the hit's damage (unbound/game/damage.hpp)".
- `k_blade_melee` `@brief`: "… 200 kg·m/s push, yield 200, a 250 ms swing, free".
- Table `@details`: "the shock baton's push and yield are half the blade's, following the shock payload's half push; the speed lance swings the blade's numbers with yield 100 (its speed term comes on top, unbound/game/speed_lance.hpp)".
- `melee_table.hpp` `meleeIsShock`: "… on top of `meleeHitArmorDamage(t)` (unbound/game/damage.hpp) …".
- `physics_world.hpp:488-490`: `damage` is `meleeHitArmorDamage(melee weapon)` for an ordinary melee weapon, or `shockHitpoints(t.vitals.energy, 1.0) + meleeHitArmorDamage(melee weapon)` when `meleeIsShock`. This replaces both `llround(penetratingHitpoints(spec.hit_impulse))` spellings. Nothing else in that contract changes.

### Public API sketch

```cpp
// unbound/common/weapon/melee.hpp
struct Melee {
    MilliMeterF64 range = 0.0 * mm;
    double half_angle_cos = 1.0;
    /// @brief Momentum a landing hit delivers along the swing's (or the lance's) forward: the
    ///        target's knockback, and the push part `bluntHitpoints` of the hit's damage
    ///        (unbound/game/damage.hpp)
    MomentumF64 hit_impulse = 0.0 * kg * mm / s;
    /// @brief The yield of a landing hit: flat armor hitpoints on top of its push part, before the
    ///        target's armor reduction. >= 0 (checked below). The shock baton's shock term and the
    ///        speed lance's speed term come on top of push part plus yield.
    double hit_yield = 0.0;
    NanosecondI64 swing = 0 * ns;
    I32 energy_cost = 0;
};

// unbound/game/damage.hpp
/// \brief Unrounded armor hitpoints one landing hit of melee weapon `t` demands, before the
///   target's `armor_damage_reduction`, shock and speed terms excluded: the push part
///   `bluntHitpoints(meleeOf(t).hit_impulse)` plus the yield `meleeOf(t).hit_yield`.
/// \detail A `t` without a `weapon::Melee` extension reads the blade, as `meleeOf` does. Always
///   > 0 for a melee row (every row's push is > 0, its yield >= 0). For the speed lance it is the
///   speed-independent part of `speedLanceHitpoints`. Pure, constexpr.
[[nodiscard]] constexpr double meleeHitDemand(weapon::WeaponType t);

/// \brief `meleeHitDemand(t)` rounded to the nearest whole hitpoint, a tie rounding up
///   (`static_cast<std::int32_t>(meleeHitDemand(t) + 0.5)`, equal to `std::llround` of it, since the
///   demand is never negative).
/// \detail The armor damage of one blade or shock baton hit before the target's reduction, and the
///   speed lance's base (`k_speed_lance_base_hitpoints`). `resolveMeleeHits`, the TTK model and the
///   loadout, config and info panels read it. A shock weapon adds `shockHitpoints(target energy,
///   1.0)` at hit time; the speed lance adds its speed term. Pure, constexpr.
[[nodiscard]] constexpr std::int32_t meleeHitArmorDamage(weapon::WeaponType t);

// unbound/game/speed_lance.hpp
/// \brief Armour damage of a speed lance hit at zero closing speed: the lance's push part plus its
///   yield, rounded, `meleeHitArmorDamage(weapon::WeaponType::k_speed_lance)`.
inline constexpr std::int32_t k_speed_lance_base_hitpoints =
    meleeHitArmorDamage(weapon::WeaponType::k_speed_lance);
```

`speedLanceHitpoints`, `speedLanceOneShotSpeed` and `holdsToDeploy` keep their declarations and Doxygen word for word. Their contracts ("exactly the base at 0", "at `k_speed_lance_one_shot_speed` one hit kills a fresh reference suit") hold with the new base.

Deleted: `k_penetration_factor`, `penetratingHitpoints(MomentumF64)`.

### Blast radius

| Header | Target | Dependents (of 1217) |
|---|---|---|
| `unbound/common/weapon/melee.hpp`, `melee_table.hpp` (comment) | `//unbound/common:weapon` | 899 |
| `unbound/game/speed_lance.hpp` | `//unbound/game:speed_lance` | 473 |
| `unbound/game/damage.hpp` | `//unbound/game:damage` | 377 (473 after the edge inversion) |
| `src/unbound/physics/physics_world.hpp` (comment) | `//src/unbound/physics:physics_world` (part of `:sim`) | ≤ 225 |

Step 1 alone touches `//unbound/common:weapon`: one full rebuild, additive, nothing reads the field yet. Step 2 stays inside `unbound/game` plus one physics comment and the test follow-ups.

Expected size:
- 6 production files (`melee.hpp`, `melee_table.hpp`, `damage.hpp`, `speed_lance.hpp`, `unbound/game/BUILD.bazel`, `physics_world.hpp`);
- 2 test files following the API change, plus the kernel hash re-pin if needed;
- modules `common`, `game`, `physics` (comment only);
- about 35 coder turns.

### Derived data

- **Kernel hash** (`src/unbound/physics/kernel_identity_test.cc:50`, `0x180f6c0f73991707`): melee damage changes. If the test fails, the coder re-pins it in step 2 and the commit message says that melee damage changed.
- **Snapshot version**: unchanged. `Melee` is table data and is not serialized.
- **Info page, config page, loadout panel**: they follow automatically:
  - sword "per hit 213";
  - baton "per hit 106";
  - lance "per hit 113 + speed²", with its one-shot speeds;
  - info page `impact_hp` / `shot_hp` / `to_kill`.
- **TTK**: `hitsToKill(k_sword, k_heavy)` 18 → 17; light and medium are unchanged.
- **Relation tests whose margins move**:
  - the speed lance one-shot contract (the heavy at 300 km/h) holds by construction, as the coefficient is derived from the base;
  - `speedLanceOneShotSpeed` stays strictly increasing over light, medium and heavy (needs 388 < 1389 < 3391 hp of speed term);
  - `meleeIsShock` and every hits-to-kill monotonicity test (`weapon_ttk_test.cc:466-487`) hold, since one per-hit amount for every suit keeps the order.
- **STATUS.md** "Damage" bullet: the orchestrator rewrites the melee clause on landing.

## Acceptance criteria

1. `grep -rn "penetratingHitpoints\|k_penetration_factor" src unbound tools` finds nothing.
2. `weapon::Melee` has `double hit_yield` after `hit_impulse`; the `k_sword`, `k_shock_baton` and `k_speed_lance` entries carry 200, 100 and 100. The lance entry's other fields equal `k_blade_melee`'s. A `static_assert` in `melee.hpp` checks that every yield is ≥ 0.
3. `meleeHitDemand` and `meleeHitArmorDamage` in `damage.hpp` read as in the API sketch and are `constexpr`. `meleeHitArmorDamage` has no `holdsToDeploy` branch.
4. `damage.hpp` does not include `speed_lance.hpp`. `//unbound/game:damage` has no `:speed_lance` dep, and `//unbound/game:speed_lance` has the dep `:damage`.
5. `k_speed_lance_base_hitpoints` is defined as `meleeHitArmorDamage(weapon::WeaponType::k_speed_lance)`; `speedLanceHitpoints` / `speedLanceOneShotSpeed` are otherwise unchanged.
6. No production change under `src/unbound/physics/` besides the `physics_world.hpp` comment. Test files may follow the API change, and the kernel hash may be re-pinned.
7. The comments in `melee.hpp`, `melee_table.hpp` and `physics_world.hpp` read as in Design.
8. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

**`weapon::Melee::hit_yield`** (table)
- Every melee row's yield is ≥ 0.
- The shock baton's push and yield are each half the blade's (the documented relation).
- The speed lance's range, arc, push, swing and cost equal the blade's.
- Must not be tested: the literal yields.

**`meleeHitDemand(t)`**
- For each of `k_sword`, `k_shock_baton`, `k_speed_lance`: equals `bluntHitpoints(meleeOf(t).hit_impulse) + meleeOf(t).hit_yield` (`EXPECT_DOUBLE_EQ`), and is strictly greater than `meleeOf(t).hit_yield`, because the push part is included.
- A non-melee `t` (e.g. `k_pistol`, `k_none`) equals `meleeHitDemand(k_sword)`.
- Usable in a constant expression (`static_assert` in the test).

**`meleeHitArmorDamage(t)`**
- For each melee row: equals `std::llround(meleeHitDemand(t))`.
- A non-melee `t` reads the blade.
- `meleeHitArmorDamage(k_speed_lance) == k_speed_lance_base_hitpoints`.
- Usable in a constant expression.
- The blade's damage exceeds the baton's.

**`k_speed_lance_base_hitpoints` / `speedLanceHitpoints` / `speedLanceOneShotSpeed`**: the existing contracts, unchanged:
- `speedLanceHitpoints(0 m/s) == k_speed_lance_base_hitpoints`;
- at `k_speed_lance_one_shot_speed`, `reducedArmorDamage(…, heavy r) >= heavy armor`;
- the one-shot speed is strictly increasing over light, medium, heavy;
- the `0.99 ×` boundary.
- Add: `k_speed_lance_base_hitpoints > meleeOf(k_speed_lance).hit_yield`, so the lance's push part is in its base.

**Must not be tested**
- The literal yields 200/100/100, the totals 213/106/113, the hits-to-kill counts and the one-shot km/h figures. Each is a tuning value; test the relations above.
- `k_hitpoints_per_newton_second`'s value.

**Precondition**: `t` outside `WeaponType` is undefined. Not tested.

**Smoke** (through `PhysicsWorld`, as the existing melee tests in `physics_world_test.cc` swing):
- For each suit (light, medium, heavy), a fresh target at rest in arc and reach takes one sword swing. It loses exactly `reducedArmorDamage(meleeHitArmorDamage(k_sword), r)` armor (r its suit's `armor_damage_reduction`), and its shield is unchanged.
- Control: the loss is greater than `reducedArmorDamage(llround(meleeOf(k_sword).hit_yield), r)`, so the push part arrives in the sim.
- The armor one swing removes, times `hitsToKill(k_sword, suit)`, is ≥ the suit's armor; times one fewer, it is < the armor. So the TTK model and the sim agree.
- The existing speed lance sim tests (`src/unbound/physics/speed_lance_test.cc`, read off `speedLanceHitpoints` / `k_speed_lance_base_hitpoints`) must pass unchanged.

## Playtest steps

P-WPN-66 Melee push plus yield (`testbed`, `bots 3`, tdm, a light, a medium and a heavy bot standing still; 3D):
- Sword on the heavy: 17 swings kill a fresh heavy (one fewer than before); light 3 and medium 8 as before. Wrong: 18 on the heavy. Over-corrected: a medium in 7.
- Shock baton on the light: about 6 more armor per hit than before, shock on top as before; knockback unchanged.
- Speed lance standing still (closing speed near 0) on the light: a little more than before (113 instead of 100 before reduction). At about 300 km/h closing speed (HUD `speed_unit kmh`) on the heavy: still one hit. The lance's rings light at about the same speeds as before (light about 101, medium about 192, heavy 300 km/h).
- Loadout screen (L), melee slot, 1280x720 then 1920x1080: sword "per hit 213 (armor)", baton "per hit 106 (armor)", lance "per hit 113 + speed² (armor)". Knockback lines unchanged.

## Sequencing

1. `unbound/common/weapon/melee.hpp`: the `hit_yield` member, the three values, the spelled-out lance entry, the `static_assert`, and the `melee.hpp` comments. Also `melee_table.hpp`'s `meleeIsShock` comment. Nothing reads the field yet, and behaviour is unchanged. Run `tools/run_tests.sh`. Commit "melee table: a yield per melee weapon".
2. One commit, because the tests and the hash couple:
   - `damage.hpp`: `meleeHitDemand`, the constexpr `meleeHitArmorDamage`, the deletions, the include drop;
   - `speed_lance.hpp`: the include and the base definition;
   - `unbound/game/BUILD.bazel`: `:damage` drops `:speed_lance`; `:speed_lance` gains `:damage`;
   - the `physics_world.hpp` comment;
   - `damage_test.cc` and the `physics_world_test.cc` helper follow the API change;
   - re-pin `k_kernel_identity_hash` if its test fails.

   Run `tools/run_tests.sh` and the three merge-gate scripts. Commit "melee: push part plus yield; drop the piercing factor" (state the re-pin and its reason if there is one).

Each step builds on its own. It may not run beside part 4 (both re-pin the hash), and not beside any plan that edits `unbound/common/weapon/melee.hpp`.

## Open questions

None.

## Out of scope / follow-ups

- Part 4: crashes, landings and the ski turn onto the contact rule (separate plans 4a/4b).
- The info page JSON key `hit_impulse` rename (follow-up from 3d).
- Optional containment follow-up: if melee or speed lance damage is tuned often, a leaf header `game/melee_damage.hpp` (`meleeHitDemand`, `meleeHitArmorDamage`, the lance rule) would take `damage.hpp` out of animation's include closure again. Not needed now.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (κ, `hit_impulse` rows, the developer's yields, the suit rows). Every criterion and Design sentence was recomputed from those numbers: the hit counts and one-shot speeds were recomputed per suit.
- [x] Every "Current state" claim is cited from code read on `7ecd797`.
- [x] No geometric, manoeuvre or search premise. Derived data is listed: kernel hash, TTK, panels, STATUS.
- [x] P-WPN-66 is free (last is P-WPN-65). No issue IDs are named. No "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md. The include cycle is avoided by removing `damage → speed_lance` first, and no file relied on that transitive include (grep).
- [x] Blast radius filled in. The plan fits the size limit.
- [x] Simulation invariants hold: integer armor damage, deterministic, no new state.
- [x] Acceptance criteria and the test contract cover every "In" scope line.
- [x] Open questions empty.
