# PLAN-blast-yield-rename: `Explosion::explosive_damage` becomes `blast_yield`

Status: ready
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md ("leftovers: Renaming explosive_damage to a yield name. It touches a header about 900 targets depend on, so it should be its own small plan with the cheaper low coder/reviewer pair.")
Concept sources: none (a naming change; the damage model "push part + yield" is already in `unbound/game/damage.hpp` and STATUS "Simulation core").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every weapon damage is "push part + yield", and the round and melee tables already call their flat part `hit_yield`. The blast table still calls it `explosive_damage`, which reads as "the damage of the explosive payload" and hides that it is the blast's yield. Rename it everywhere, so a reader of `weapon::Explosion` sees the same model as `Firing` and `Melee`. Behaviour does not change.

## Scope

- In: rename the field `weapon::Explosion::explosive_damage` to `blast_yield`, and every name derived from it (list below), in code, tests and Doxygen.
- Out: any value change, any behaviour change, renaming `hit_yield`, `peak_impulse` or `ProjectileYieldProperties`, the info page, and history documents (`docs/reports/`, `docs/backlog/`), which keep their wording.

## Current state

- `unbound/common/weapon/explosion.hpp`: `struct Explosion { MilliMeterF64 radius; MomentumF64 peak_impulse; double explosive_damage; }` (line 22, Doxygen "The yield: hitpoints at the centre on top of the push part"), 13 table rows set `.explosive_damage`, and two `consteval` checks read it: `everyExplosionPushesAndDamagesNonNegatively` and `onlyExplosivePayloadsCarryExplosiveDamage`, with their `static_assert` messages.
- `unbound/common/weapon/projectile_properties.hpp`: `ProjectileYieldProperties::explosion_explosive_damage`, filled in `yieldPropertiesForWeapon`.
- `unbound/game/damage.hpp`: `blastCentreHitpoints` reads the field and names it in its Doxygen.
- `src/unbound/physics/projectile.hpp`: `ProjectileEntity::explosionExplosiveDamage()` (default 0) and three overrides (`DiscProjectile`, `GrenadeProjectile`, `MortarShell`) returning `explosionRow().explosive_damage`.
- `src/unbound/physics/explosion.hpp` / `.cpp`: `applyExplosionForce(..., double explosive_damage, ...)`, with Doxygen naming `explosion_explosive_damage`.
- `src/unbound/physics/world_step.cpp` (lines 637, 692) passes `yield_props.explosion_explosive_damage` and `mine_yield.explosion_explosive_damage`.
- Tests: `unbound/common/weapon/arm_weapons_test.cc`, `unbound/common/weapon/weapons.test.cpp`, `unbound/game/damage_test.cc`, `unbound/game/rubber_payload_test.cc`, `src/unbound/physics/explosion_test.cc`, `src/unbound/physics/projectile_test.cc`.
- `git grep -n 'explosive_damage\|ExplosiveDamage'` outside `docs/` lists exactly these 13 files (verified at `4369f95`).

## Design

A mechanical rename, one commit. Name map (old -> new):

| Old | New | Where |
|---|---|---|
| `Explosion::explosive_damage` | `Explosion::blast_yield` | `unbound/common/weapon/explosion.hpp` and every reader |
| `detail::onlyExplosivePayloadsCarryExplosiveDamage` | `detail::onlyExplosivePayloadsCarryBlastYield` | `explosion.hpp` |
| `static_assert` texts "explosive_damage >= 0", "explosive_damage > 0 only on rows ..." | same texts with `blast_yield` | `explosion.hpp` |
| `ProjectileYieldProperties::explosion_explosive_damage` | `ProjectileYieldProperties::explosion_blast_yield` | `projectile_properties.hpp` and readers |
| `ProjectileEntity<...>::explosionExplosiveDamage()` (and the three overrides) | `explosionBlastYield()` | `src/unbound/physics/projectile.hpp` and readers |
| parameter `explosive_damage` of `applyExplosionForce` | `blast_yield` | `src/unbound/physics/explosion.hpp` / `.cpp` |
| local names in tests (`k_explosive_damage`, lambda parameter `explosive_damage`) | `k_blast_yield`, `blast_yield` | `explosion_test.cc` |
| test names `EveryExplodingRowIsItsPushPlusItsExplosiveDamage`, `OnlyExplosivePayloadRowsCarryExplosiveDamage`, `ShockDamageIgnoresExplosiveDamage` | `...PlusItsBlastYield`, `...CarryBlastYield`, `ShockDamageIgnoresBlastYield` | `damage_test.cc`, `explosion_test.cc` |

Doxygen and comments that say "explosive_damage" or "explosive damage term" say `blast_yield` / "the blast yield" afterwards. The `Explosion::blast_yield` Doxygen keeps its meaning: "The yield: hitpoints at the centre on top of the push part (same falloff); > 0 only for the explosive payload".

No new dependency edge, no new file, no data change.

### Public API sketch

```cpp
// unbound/common/weapon/explosion.hpp
/// @brief Splash of an exploding payload: a push part and a yield
struct Explosion {
    MilliMeterF64 radius = 0.0 * mm;
    /// @brief Push at the centre; full out to half the radius, then linear to 0 at the radius. Its
    ///        damage (the push part) is `bluntHitpoints(peak_impulse)` (unbound/game/damage.hpp)
    MomentumF64 peak_impulse = 0.0 * kg * mm / s;
    /// @brief The yield: hitpoints at the centre on top of the push part (same falloff); > 0 only
    ///        for the explosive payload
    double blast_yield = 0.0;
};

// unbound/common/weapon/projectile_properties.hpp
struct ProjectileYieldProperties {
    NanosecondI64 lifetime = 0 * ns;
    bool has_explosion = false;
    MilliMeterF64 explosion_radius_mm = 0.0 * mm;
    MomentumF64 explosion_peak_impulse = 0.0 * kg * mm / s;
    double explosion_blast_yield = 0.0;  // weapon::Explosion::blast_yield
};

// src/unbound/physics/projectile.hpp, ProjectileEntity and the three exploding classes
static constexpr double explosionBlastYield();

// src/unbound/physics/explosion.hpp: unchanged signature apart from the parameter name
void applyExplosionForce(..., MomentumF64 peak_impulse, double blast_yield, std::uint64_t source_owner, ...);
```

The Doxygen of each declaration is the current one with the name replaced; no contract changes.

### Blast radius

| Header | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `unbound/common/weapon/explosion.hpp`, `projectile_properties.hpp` | `//unbound/common:weapon` | 1057 of 1439 rules |
| `unbound/game/damage.hpp` | `//unbound/game:damage` | 613 |
| `src/unbound/physics/projectile.hpp` | `//src/unbound/physics:types` | 284 |
| `src/unbound/physics/explosion.hpp` | `//src/unbound/physics:sim` | 276 |

`//unbound/common:weapon` is included by most of the tree, so this plan is kept separate from any feature, as the backlog asks. 13 files in 3 modules (common, game, physics), which the size rule flags. The plan still stays whole: a rename cannot be split without leaving the tree uncompilable between steps, and every edit is the same substitution. About 15 to 25 coder turns. One full rebuild.

### Derived data

None. The kernel identity hash (`0x73661a306ef6c28b`), snapshot version 81, replay version 8, baked maps and hold tables are unchanged: no value, layout or behaviour moves.

## Acceptance criteria

- `git grep -n 'explosive_damage\|ExplosiveDamage'` returns no line outside `docs/reports/` and `docs/backlog/`.
- `git grep -n 'blast_yield'` hits `unbound/common/weapon/explosion.hpp` (the field and the 13 rows that set it), `projectile_properties.hpp`, `unbound/game/damage.hpp` and `src/unbound/physics/explosion.hpp`.
- `git diff --stat` touches only the 13 files listed in "Current state".
- `physics/kernel_identity_test` passes with `k_kernel_identity_hash` and `k_ski_lock_identity_hash` unchanged (no edit to `kernel_identity_test.cc`).
- `tools/run_tests.sh` and the merge gates in CLAUDE.md pass.

## Test contract

No new behaviour, so no new test. The coder renames the identifiers in the six test files listed above as part of the rename (the tree must compile). The tester confirms that no assertion changed apart from the identifiers (`git diff -w` on the test files shows only renamed tokens) and adds nothing.
Must not be tested: the yield values themselves (tuning).

## Playtest steps

None (no player-visible change).

## Sequencing

1. One commit: rename per the table in Design across all 13 files, Doxygen and static_assert texts included; build `//...`, run `tools/run_tests.sh`. The commit message names the rename and states "kernel hash unchanged".

Can run in parallel with any plan that does not edit these 13 files. It conflicts textually with any plan touching `explosion.hpp`, `projectile.hpp`, `world_step.cpp` or `damage.hpp`: land it before or after such a plan, not interleaved. PLAN-conc-flag-drop also edits `world_step.cpp` (line 760, this plan lines 637 and 692): land one after the other.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (unchanged contracts).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed (rename).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (exception stated).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
