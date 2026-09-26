# PLAN-extract-3-loadout-to-game: loadout rules, the weapon rating and damage-per-joule move to //unbound/game

Status: ready (developer approved the extraction series 2026-09-27)
High pair: no
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md ("no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!")
Concept sources: docs/reports/2026-09-25-refactor-series.md "Dependency audit" move (7) ("app, serve and scene_viewer then need no physics"); csvs/unbound - loadout.csv row "default,most weapons are available as small, medium and large variant ...".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The extraction series (context, same in every plan of it)

Developer decisions (2026-09-26): game rules go to a new `//unbound/game` (depends only on `//unbound/common`, reaches nothing in `//src`, checked by `scripts/check_structural_deps.sh` assertion 7), pure weapon definitions go to `//unbound/common/weapon`, presentation goes to a new `//src/unbound/pose`. Plans run strictly serially, extract-0 … extract-6. **This plan starts after PLAN-extract-2-arm-shock-shield-to-game has merged.**

### Move rules (binding)

1. **Move only.** No behaviour, name, signature or Doxygen change except include paths, `namespace` wrappers and a header's file comment.
2. **Names stay.** Code moved into `//unbound/game` is wrapped in `namespace unbound { inline namespace game { ... } }`, keeping any nested namespace; call sites change only their `#include`.
3. **No forwarding headers.** Every include of a moved header is rewritten in the same step. Acceptance greps are anchored on the full include path with its closing quote.
4. **BUILD.** Every target that includes a moved header gets a direct dep on its new target. A target left with no `src/unbound/physics/` include drops its physics deps, and the commit message lists them.
5. **Edges are explicit.** Every package edge the depgraph reports as new gets a line in `scripts/dependency_rules.txt`, named in the commit message. Never claim "no new edge".
6. **Checks after every step:** `bazel test //...`; `scripts/dependency-graph.sh --check` shows exactly the 11 known render violations; `scripts/check_structural_deps.sh` run directly.
7. **Kernel identity.** `//src/unbound/physics:kernel_identity_test` passes with its committed hash unchanged. With the unedited `net_session_test` and `client_actions_smoke_test`, this is the real-path smoke.
8. **Tests move with their header**, named `*_test.cc`; bodies change only in includes and deps.

## Goal

The loadout is the game's central rule set: which slots a suit has, what fits where, what capacity a suit carries, what a legal loadout is, the default loadout, and the spawn slot. The weapon rating is the balance rule over the weapon table. After this plan both live in `//unbound/game`, and the loadout screen, the config loader, the browser config page and the net codecs can reason about loadouts without the physics package.

## Scope

- In:
  1. `physics/loadout.hpp` → `unbound/game/loadout.hpp` (`//unbound/game:loadout`): everything in it (`InventorySlot`, `k_inventory_slot_count`, `SlotWeapons`, `k_all_melee_weapons`, `suitHasSlot`, `capacityHolds`, `Loadout`, `fitsArmSlot`, `armWeapon`, `armItemForWeapon`, `armItem`, the arm-throw choice helpers, `setArmChoices`, `setArmItem`, `setGrenade`, `weaponFitsLoadout`, `validateLoadout`, `sanitizeLoadout`, `nthWeaponSlot`, `defaultSpawnSlot`, `defaultLoadout`), with `loadout_test`.
  2. `k_damage_per_joule` leaves `physics/constants.hpp` for a new `unbound/game/damage.hpp` (`//unbound/game:damage`). `physics/projectile.hpp`/`.cpp` and every other user include it from there.
  3. `physics/weapon_rating.hpp` → `unbound/game/weapon_rating.hpp` (`//unbound/game:weapon_rating`; deps `:damage`, `//unbound/common:weapon`, `//unbound/common:units`), with `weapon_rating_test`.
- Out: `loadout_stats` (extract-4, it needs `armCanHandleFlag`), `physics:tutorial_course` (it needs `GameMap` from `//src/unbound/world`, so it cannot enter game; it stays), `AgentLoadout` in `physics/state.hpp` (world state, stays), any merge of loadout helpers.

## Current state

- `physics/loadout.hpp` (552 lines). After extract-0..2 it includes `unbound/game/arm_item.hpp`, `unbound/common/weapon/slot.hpp`, `unbound/common/weapon/weapon_table.hpp` and common headers only (verify at Step 0; if a `src/` include remains, it is a bug of an earlier plan: report it and move the needed piece first).
- Consumers outside physics: about 40 files: server (2), render (`entity_effects.cpp`, `melee_trail.cpp`, `weapon_pips.hpp` and tests), sync (2), serve (2), client (1), app (about 20: `loadout_config`, `loadout_screen*`, `loadout_panel_model*`, `tutorial_*`, `shell_panels.hpp`, `session_test.cc`, `binding_resolve_test.cc`), net (3), `tools/scene_viewer` (`scene_runner.hpp`, `scene_script`, tests). Inside physics: 15 files including `state.hpp`.
- `physics/weapon_rating.hpp` (164 lines; `k_baseline_dps`, `k_rating_tolerance`, `sizeFactorPercent`, `profileFactorPercent`, `targetDps`, `nominalShotDamage`, `nominalDps`, `ratingApplies`). It includes `physics/constants.hpp` only for `k_damage_per_joule`. Consumers: `physics/loadout_stats.cpp`, `projectile_test.cc`, `weapon_rating_test.cc`, `loadout_stats_test.cc`.
- `k_damage_per_joule` (`physics/constants.hpp:24`) is used by `projectile.hpp`/`.cpp`, `projectile_test.cc` and `weapon_rating.hpp`.

## Design

`unbound/game/BUILD.bazel` gains:
- `:loadout` (deps `:arm_item`, `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/common:units`, `//unbound/common:enum`);
- `:damage` (no deps);
- `:weapon_rating` (see above);
- tests `loadout_test` and `weapon_rating_test`.

`physics:types` depends on `:loadout` and `:damage`. Every consumer's include is rewritten.

Expected new edges (the depgraph wins): after extract-2 most consumer packages already have `-> game`. New ones are likely the render targets owning `entity_effects.cpp`, `melee_trail.cpp` and `weapon_pips.hpp` `-> game`, and `tools/scene_viewer -> game` if extract-2 did not add it.

### Public API sketch

No API change; declarations and Doxygen verbatim inside `namespace unbound { inline namespace game { ... } }`.

## Acceptance criteria

1. Anchored greps empty: `'src/unbound/physics/loadout.hpp"'`, `'src/unbound/physics/weapon_rating.hpp"'`; `grep -n 'k_damage_per_joule =' src/unbound/physics` is empty and the definition is in `unbound/game/damage.hpp`.
2. `scripts/check_structural_deps.sh` (directly) passes, including assertion 7.
3. `kernel_identity_test` passes with the unchanged hash; `bazel test //...` is green.
4. The commit message lists the targets that dropped every physics dep. Expected candidates: the app loadout targets (`loadout_config`, `loadout_screen_row`), `serve:config_server` if nothing else ties it to physics, the scene viewer's script target. Report the measured list; there is no promise.

## Test contract

Moved tests keep their bodies (`bazel test //unbound/game/...`). No new tests.

## Playtest steps

None.

## Sequencing

1. `damage.hpp` (define it there, remove it from `constants.hpp`, rewrite its users).
2. `weapon_rating.hpp` with its test.
3. `loadout.hpp` with its test and all consumers (the large mechanical step).

Each step builds and passes alone. Serial after extract-2, before extract-4.

## Open questions

None for the coder.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
