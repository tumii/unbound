# PLAN-extract-1-weapon-tables-to-common: slot, weapon, melee and projectile tables leave physics

Status: ready (developer approved the extraction series 2026-09-27)
High pair: no
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md ("no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!")
Concept sources: docs/reports/2026-09-25-refactor-series.md "Dependency audit" move (4); docs/MAP.md `unbound/common` entry ("pure types and definitions shared by every layer").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The extraction series (context, same in every plan of it)

`//src/unbound/physics:types` mixes the kernel's data with game rules, pure definitions and presentation. Developer decisions (2026-09-26): rules go to a new `//unbound/game` (depends only on `//unbound/common`, reaches nothing in `//src`), pure weapon definitions go to `//unbound/common/weapon`, presentation goes to a new `//src/unbound/pose`, and the palettes wait for NEXT--4. Plans run strictly serially: extract-0 … extract-6. **This plan starts after PLAN-extract-0-game-package has merged** (it provides `kernel_identity_test` and the structural assertion 7).

### Move rules (binding)

1. **Move only.** No behaviour, name, signature or Doxygen change except include paths, `namespace` wrappers and a header's file comment. `git diff -M --stat` shows renames with small deltas.
2. **Names stay.** Code moved into `//unbound/common` is wrapped in `namespace unbound { inline namespace common { ... } }` like its neighbours, keeping any nested namespace, so call sites change only their `#include`.
3. **No forwarding headers.** Every include of a moved header is rewritten in the same step. Acceptance greps are anchored on the full include path with its closing quote, e.g. `grep -rn 'src/unbound/physics/weapon_table.hpp"' src tools tests unbound` is empty.
4. **BUILD.** Every target that includes a moved header gets a direct dep on its new target. A target whose sources no longer include any `src/unbound/physics/` header drops its physics deps. The commit message lists them (the measurable gain).
5. **Edges are explicit.** Every package edge the depgraph reports as new gets its own line in `scripts/dependency_rules.txt`, named in the commit message. Never claim "no new edge".
6. **Checks after every step:** `bazel test //...`; `scripts/dependency-graph.sh --check` shows exactly the 11 known render violations; `scripts/check_structural_deps.sh` run directly (assertion 6: common reaches nothing in `//src`).
7. **Kernel identity.** `//src/unbound/physics:kernel_identity_test` passes with its committed hash unchanged. With the unedited `net_session_test` and `client_actions_smoke_test`, this is the real-path smoke.
8. **Tests move with their header** into a `cc_test` in `unbound/common/BUILD.bazel`, named `*_test.cc`; bodies change only in includes and deps.

## Goal

The weapon catalogue's derived accessors (launch speed, damage percent, magazines, the shotgun pattern, melee rows, blast yields, beam kinds, slot capacity) are definitions over the common tables, not physics. After this plan, every reader of weapon numbers (HUD, loadout screen, audio, browser config, net codecs) gets them from `//unbound/common` alone.

## Scope

- In: move these four headers into `unbound/common/weapon/` and the `//unbound/common:weapon` target, with their tests:
  - `physics/slot.hpp` → `unbound/common/weapon/slot.hpp` (`slotMeetsCapacity`);
  - `physics/weapon_table.hpp` → `unbound/common/weapon/weapon_table.hpp` (`launchSpeedMmPerSecond`, `damagePercent`, `magazineRounds`, `magazineReload`, `hasMagazine`, `ShotgunPelletMix`, `k_shotgun_pattern`);
  - `physics/melee_table.hpp` → `unbound/common/weapon/melee_table.hpp` (`meleeWeapon`, `meleeOf`, `meleeCooldown`, `meleeIsShock`);
  - `physics/projectile_properties.hpp` → `unbound/common/weapon/projectile_properties.hpp` (`ProjectileYieldProperties`, `yieldPropertiesForWeapon`, `referenceWeapon`, `isBeamProjectile`).
  - Tests: `physics:melee_table_test` and `physics:projectile_properties_test` move to `//unbound/common` as `melee_table_test` and `projectile_properties_test`. Any physics test that tests only these headers moves too; tests that also drive physics stay and change only includes and deps.
- Out: `weapon_rating.hpp` (a balance rule, extract-3), `weapon.hpp`'s arm functions (extract-2), `WeaponFiringProperties` (stays in physics), any merging of these headers into `weapons.hpp`.

## Current state

- All four include `src/unbound/core/units.hpp` but use only `NanosecondI64`, `MilliMeterF64` and `MomentumF64`, which `unbound/common/units.hpp` defines (core re-exports it). `weapon_table.hpp` also includes `physics/slot.hpp`; `melee_table.hpp` includes `weapon_table.hpp`. Otherwise they include only `//unbound/common` headers.
- Consumers outside physics: `weapon_table.hpp`: app (7 files), net (1), render (6), serve (1), server (1), tools (1). `melee_table.hpp`: render (4), serve (1). `projectile_properties.hpp`: app (1), audio (1), client (2), render (1). `slot.hpp`: none. Inside physics: `weapon_table` 20 files, `projectile_properties` 11, `melee_table` 9, `slot` 8 (including `loadout.hpp`, `weapon.hpp`, `weapon_rating.hpp`, `weapon_pose.hpp`, `weapon_shape.hpp`, `loadout_stats.hpp`).
- `unbound/common/BUILD.bazel` `:weapon` lists the `weapon/*.hpp` headers with deps `:enum`, `:extension`, `:fundamental_types`, `:units` and so on.

## Design

Rewrite each moved header's own includes: `src/unbound/core/units.hpp` → `unbound/common/units.hpp`; `src/unbound/physics/slot.hpp` → `unbound/common/weapon/slot.hpp`; `physics/weapon_table.hpp` → `unbound/common/weapon/weapon_table.hpp`. If a moved header needs an alias that `common/units.hpp` lacks (none expected), add the alias there (core keeps re-exporting). Add the four headers to `:weapon`'s `hdrs`.

Expected edges (the depgraph wins): **no new package edge is expected**, because every consumer package already has `X -> common` (core, world, audio, server, sync, input, serve, testing, ui, net, client, overview, tools/scene_viewer, the render targets listed in MAP.md). A render target that did not yet depend on `common` and now does needs its own `render:<target> -> common` line. Physics loses nothing (`physics -> common` exists).

### Public API sketch

No API change; declarations move verbatim into `namespace unbound { inline namespace common { ... } }` (keeping any `weapon::` nesting they had).

## Acceptance criteria

1. The four anchored greps (`'src/unbound/physics/slot.hpp"'`, `weapon_table.hpp"`, `melee_table.hpp"`, `projectile_properties.hpp"`) over `src tools tests unbound` are empty; the files exist under `unbound/common/weapon/`.
2. `scripts/check_structural_deps.sh` (directly) passes: common still reaches nothing in `//src`.
3. `kernel_identity_test` passes with the unchanged hash; `bazel test //...` is green.
4. The commit message lists the targets that dropped every physics dep, and any new rules line.

## Test contract

Moved tests keep their bodies. The tester adds nothing beyond confirming that the moved tests run under `//unbound/common/...` (`bazel test //unbound/common/...` includes them). Do not add tests of table values.

## Playtest steps

None.

## Sequencing

1. `slot.hpp` and `weapon_table.hpp` together (the latter includes the former), with all include rewrites and BUILD deps.
2. `melee_table.hpp` with its test.
3. `projectile_properties.hpp` with its test.

Each step builds and passes alone. Serial after extract-0, before extract-2. Not parallel with any plan of the nine playtest series (they touch many of the same consumer files).

## Open questions

None for the coder.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
