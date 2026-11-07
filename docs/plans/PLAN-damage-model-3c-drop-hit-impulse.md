# PLAN-damage-model-3c-drop-hit-impulse: delete the round rows' design hit impulse

Status: ready
Pair: low (deletion of an unread field and its invariants; no sim, wire or threading change; every decision written down)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the damage model series decided with the developer (`PLAN-damage-model-handover.md`, part 3; split 3a/3b/3c decided this session).
Concept sources: none beyond 3b's; this plan changes no behaviour.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Runs right after `PLAN-damage-model-3b-direct-hits.md` has landed.** After 3b no production code outside `unbound/common/weapon/` reads `WeaponDescription::Firing::hit_impulse`; this plan deletes it.

## Goal

A direct hit's push now comes from the round's mass and the contact rule (3b). The per-row design momentum `Firing::hit_impulse` is dead data that contradicts that rule, so it goes, together with the invariants and comments that still name it. The weapons table then has one direct-hit number per row, `hit_yield`.

## Scope

- In:
  1. Delete `Firing::hit_impulse` (`unbound/common/weapon/weapon_description.hpp`) and its value on the 17 rows of `unbound/common/weapon/weapons.hpp`.
  2. Delete the invariant `everyHitImpulseRowLaunchesRounds` (`weapons.hpp`); 3a's `everyHitYieldRowLaunchesRounds` replaces it.
  3. `unbound/common/weapon/explosion.hpp`: `onlyTheExTipCrossbowsExplodeAndHitDirectly` keys on `hit_yield > 0`.
  4. Comments that name the field or the pre-3b rule: `unbound/state/projectile.hpp:60-64` (`ProjectileSpawn::weapon`), `unbound/common/weapon/round_mass.hpp:47-51` (`roundMass` `\detail`), and `unbound/game/damage.hpp:27-30` (`k_penetration_factor` `\brief`, rewrap).
  5. Existing tests that read `firing.hit_impulse` follow the API change (coder): they read `hit_yield`, `roundMass` or the 3b functions instead, keeping their intent.
- Out:
  - `weapon::Melee::hit_impulse` (`unbound/common/weapon/melee.hpp`, a different field: the melee push) and every melee reader: part 5.
  - `penetratingHitpoints`, `k_penetration_factor`: part 5 (melee is their last reader).
  - Any value or behaviour change.

## Current state

Read on main at `196ac50` (3b landed; kernel hash `0x180f6c0f73991707`). No production code outside `unbound/common/weapon/` reads `firing.hit_impulse`.
- `unbound/common/weapon/weapon_description.hpp:32-39`: `Firing::hit_impulse` and its `@brief` (which still describes the pre-3b rule); 3a's `hit_yield` follows at 40-45.
- `unbound/common/weapon/weapons.hpp`: `.hit_impulse = ...` on `k_pistol` (86), `k_shotgun` (102), `k_wrist_crossbow` (143), `k_wrist_crossbow_ex` (158), `k_chaingun_s/m/l` (174, 190, 206), `k_shuriken_launcher_s/m/l` (260, 275, 290), `k_impaler_s/m/l` (306, 322, 338), `k_impaler_ex_s/m/l` (354, 370, 386), `k_railgun` (466). `detail::everyHitImpulseRowLaunchesRounds` at 771-779 and its `static_assert` at 800-801.
- `unbound/common/weapon/explosion.hpp:228-240`: `onlyTheExTipCrossbowsExplodeAndHitDirectly` returns false when a non-ex-tip exploding row has `describe(e.key).firing.hit_impulse > 0`; message "exploding rows other than the ex-tip crossbows have hit_impulse == 0".
- `unbound/common/weapon/round_mass.hpp:47-51` (`roundMass` `\detail`): "...and so does the blunt branch of `directImpactHitpoints`" (stale since 3b: there is no blunt branch).
- `unbound/state/projectile.hpp:60-64`: "resolveProjectileCollisions reads weapon::describe(weapon).firing.hit_impulse for a direct hit's push and damage."
- `unbound/game/damage.hpp:27-30`: 3b already rewrote the `k_penetration_factor` `\brief` ("a penetrating hit (a melee swing; a round's direct hit is the contact rule plus a yield, contact.hpp)"), but with a broken line wrap (`/// the` alone on line 28).
- Tests that read the field: `src/unbound/physics/weapon_test.cc` (88; comment 130; 144-145), `unbound/game/weapon_family_test.cc` (50-51, 65, 78), `unbound/game/damage_test.cc` (261). Comments only: `unbound/game/weapon_rating_test.cc` (226-238). The `hit_impulse` in `physics_world_test.cc:6148-6153` and `speed_lance_test.cc:147` is `weapon::Melee::hit_impulse` (part 5), not this field.

## Design

Deletions plus comment rewrites; no new file, edge, value or behaviour.

Replacement text:
- `onlyTheExTipCrossbowsExplodeAndHitDirectly`: `describe(e.key).firing.hit_yield > 0.0` in place of the momentum test; message "exploding rows other than the ex-tip crossbows have hit_yield == 0". (After part 1 and 3a this holds: discs, grenades, launchers, mortar and mines have yield 0; the ex-tip rows have 50.)
- `state/projectile.hpp` `ProjectileSpawn::weapon`: "... and resolveProjectileCollisions reads the direct-hit rule of that weapon (game/direct_hit.hpp: its round mass and `firing.hit_yield`) for a direct hit's push and damage."
- `damage.hpp` `k_penetration_factor` `\brief`: "How many times more hitpoints a melee swing deals per N·s of its `weapon::Melee::hit_impulse` than a blunt push: 16, so a swing deals exactly 1 hp per N·s. A round's direct hit is the contact rule plus a yield (contact.hpp, direct_hit.hpp)." (Its value and `penetratingHitpoints` stay until part 5.)
- `round_mass.hpp` `roundMass` `\detail`: "...and so does the direct-hit rule (`directHitDemand` and its siblings in game/direct_hit.hpp)."
- Tests: a check of "rows with a direct hit" uses `hit_yield > 0`. A check that a family shares its direct hit (`weapon_family_test`) compares `hit_yield`. A check of "the bigger size hits harder" (`weapon_test.cc:144-145`) compares `hit_yield`. A check of a row's direct-hit push compares against `directImpactImpulse` / `nominalDirectHitImpulse`. A test that only asserted `hit_impulse == 0` for a non-direct row asserts `hit_yield == 0`.

### Blast radius

| Header | Target | Dependents (of 1212) |
|---|---|---|
| `unbound/common/weapon/weapon_description.hpp`, `weapons.hpp`, `explosion.hpp`, `round_mass.hpp` (comment) | `//unbound/common:weapon` | 894 |
| `unbound/state/projectile.hpp` (comment) | `//unbound/state:projectile` | 431 |
| `unbound/game/damage.hpp` (comment) | `//unbound/game:damage` | 372 |

One full rebuild; every edit is a deletion or a comment. Expected size: 6 production files, 3 modules (`common`, `state` and `game`, the last two comment-only), 3 test files following the API change plus comment touch-ups in `weapon_rating_test.cc`, about 25 coder turns.

### Derived data

None. Kernel hash, snapshot version, info page, rating and TTK are unchanged (nothing read the field after 3b). `kernel_identity_test` must pass without a re-pin.

## Acceptance criteria

1. `grep -rn "firing\.hit_impulse\|everyHitImpulseRowLaunchesRounds" src unbound tools` finds nothing; `WeaponDescription::Firing` has no `hit_impulse` member.
2. `weapons.hpp` has no `.hit_impulse` in any `.firing` initializer.
3. `onlyTheExTipCrossbowsExplodeAndHitDirectly` reads `hit_yield` with the message above.
4. The three comments (`state/projectile.hpp`, `round_mass.hpp`, `damage.hpp`) read as in Design.
5. `kernel_identity_test` passes unchanged; no production change under `src/unbound/physics/` (test files may follow the API change).
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` green.

## Test contract

- No new public function. The tester checks the tests the coder changed against their old intent (a family shares its yield; sizes order by yield; exactly the ex-tip rows among the exploding rows carry a yield) and that none asserts a literal yield.
- Must not be tested: literal yields.

## Playtest steps

None: nothing a player sees changes.

## Sequencing

1. One commit: the deletions in `weapon_description.hpp`, `weapons.hpp` (17 initializers, one invariant), `explosion.hpp`; the comments in `state/projectile.hpp`, `round_mass.hpp` and `game/damage.hpp`; the tests that read the field follow. Run `tools/run_tests.sh`. Commit "weapons table: drop the design hit impulse; direct hits read the yield".

Touches no hash; may run beside a plan that re-pins it, but not beside one that edits `unbound/common/weapon/weapons.hpp` (part 5 edits `melee.hpp`, not `weapons.hpp`).

## Open questions

None.

## Out of scope / follow-ups

- Part 5: melee onto push + yield; delete `penetratingHitpoints` and `k_penetration_factor`.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new function).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (no numbers).
- [x] Every "Current state" claim is cited from code read for this plan (re-read after 3b).
- [x] Geometric, manoeuvre or search premises carry a probe result (none); derived data is listed.
- [x] Playtest and issue IDs are free or exist (none); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
