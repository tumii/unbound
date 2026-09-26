# PLAN-extract-4-flag-deployable-rules-to-game: flag and deployable definitions and the loadout readout move to //unbound/game

Status: ready (developer approved the extraction series 2026-09-27)
High pair: no
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md ("no bleed from physics defines outwards ...")
Concept sources: docs/reports/2026-09-25-refactor-series.md "Dependency audit" moves (8) and (10) ("flag and deployable definitions to common, keeping FlagState/DeployableState with the world state"; `loadout_stats` is a UI view model; the developer placed rules in game, 2026-09-26); csvs/unbound - gametypes.csv row "capture the flag (ctf),first things first: the bread-and-butter mode in unbound".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The extraction series (context, same in every plan of it)

Developer decisions (2026-09-26): game rules go to a new `//unbound/game` (depends only on `//unbound/common`, reaches nothing in `//src`, checked by `scripts/check_structural_deps.sh` assertion 7), pure weapon definitions go to `//unbound/common/weapon`, presentation goes to a new `//src/unbound/pose`. Plans run strictly serially, extract-0 … extract-6. **This plan starts after PLAN-extract-3-loadout-to-game has merged.**

### Move rules (binding)

1. **Move only.** No behaviour, name, signature or Doxygen change except include paths, `namespace` wrappers and a header's file comment. Splitting one header into two is allowed. Each declaration moves with its Doxygen.
2. **Names stay.** Code moved into `//unbound/game` is wrapped in `namespace unbound { inline namespace game { ... } }`, keeping any nested namespace; call sites change only their `#include`.
3. **No forwarding headers.** Every include of a moved header is rewritten in the same step. Acceptance greps are anchored on the full include path with its closing quote, or on the full declaration text.
4. **BUILD.** Every target that includes a moved header gets a direct dep on its new target. A target left with no `src/unbound/physics/` include drops its physics deps, and the commit message lists them.
5. **Edges are explicit.** Every package edge the depgraph reports as new gets a line in `scripts/dependency_rules.txt`, named in the commit message. Never claim "no new edge".
6. **Checks after every step:** `bazel test //...`; `scripts/dependency-graph.sh --check` shows exactly the 11 known render violations; `scripts/check_structural_deps.sh` run directly.
7. **Kernel identity.** `//src/unbound/physics:kernel_identity_test` passes with its committed hash unchanged. With the unedited `net_session_test` and `client_actions_smoke_test`, this is the real-path smoke.
8. **Tests move with their header**, named `*_test.cc`; bodies change only in includes and deps. A test that covers both halves of a split header stays in physics.

## Goal

What a flag is (its phases, dimensions, grab and return rules, how hard it is thrown) and what a deployable is (its kinds, the mine's numbers) are game definitions that the overview, the browser, the HUD and the serializer read. Their runtime state (`FlagState`, `DeployableState`) is part of the simulated world and stays in physics. With the flag rule in game, the loadout readout (`loadout_stats`) can follow, and `physics:types` becomes header-only.

## Scope

- In:
  1. Split `physics/flag.hpp`. A new `unbound/game/flag.hpp` (`//unbound/game:flag`) receives: `FlagPhase`, `k_flag_phase_count`, `k_flag_projectile_id_flag`, `flagProjectileId`, every geometry and rule constant (`k_flag_pole_height_mm`, `k_flag_tbar_width_mm`, `k_flag_patch_mm`, `k_flag_pole_radius_mm` with its `static_assert`, `k_flag_patch_half_thickness_mm`, `k_flag_stand_radius_mm`, `k_flag_stand_thickness_mm`, `k_flag_socket_radius_mm`, `k_flag_socket_height_mm`, `k_flag_grab_radius_mm`, `k_flag_grab_half_height_mm`, `k_flag_return_default_ns`, `k_flag_com_height_mm`, `k_flag_unearth_min_delta_mm_s`, `k_flag_unearth_min_lift_mm_s`, `k_flag_conc_speed_mm_s`, and `k_flag_impulse_scale` if PLAN-flag-hit-volume-and-mass added it), `flagThrowSpeed`, `armCanHandleFlag`. `physics/flag.hpp` keeps `FlagState`, `flagCarryVelocityCorrection`, `initialFlags`, `flagTouches`, `flagIndexHeldBy`, and (until extract-5) `k_flag_charge_pullback_mm` and the three `k_flag_held_lean_*_weight`. It includes `unbound/game/flag.hpp`.
  2. Split `physics/deployable.hpp`. A new `unbound/game/deployable.hpp` (`//unbound/game:deployable`) receives: `DeployableKind`, `k_deployable_kind_count`, `k_mine_radius_mm`, `k_mine_half_thickness_mm`, `k_mine_arm_fraction_percent`, `k_mine_arm_delay_ns`, `k_mine_hitpoints`, `k_deployable_projectile_id_flag`, `deployableProjectileId`. `physics/deployable.hpp` keeps `deployableHalfExtents` (it returns the core vector type), `DeployableState`, `deployableSolid`, `liveMineCountForOwner`.
  3. `physics/loadout_stats.{hpp,cpp}` → `unbound/game/loadout_stats.{hpp,cpp}` (`//unbound/game:loadout_stats`) with `loadout_stats_test`. `physics:types` loses its only `srcs` entry.
- Out: `FlagState`/`DeployableState` (world state), `initialFlags` (needs `GameMap`), the flag-pose weights (extract-5), the flag hit volume (physics), the deploy probes (physics).

## Current state

- `physics/flag.hpp` (254 lines, plus whatever the flag-hit-volume plan added): see Scope for the declarations. It includes `core/units.hpp`, `core/vec3.hpp`, `arm_item` (game after extract-2), `projectile_properties`/`weapon_table` (common after extract-1), `world/map_data.hpp` and common headers. `flagThrowSpeed` uses `launchSpeedMmPerSecond` and the projectile masses (common); `Speed` is a common alias.
- Consumers of `flag.hpp` outside physics: server (3), render (`renderer_api.hpp`, `view_state.hpp`), ui (`flag_highlight`), sync (2), serve (2), app (6), overview (2), net (1), tools/scene_viewer (3); inside physics 16 files.
- `physics/deployable.hpp` (201 lines): includes `core/angle.hpp`, `core/units.hpp`, `core/vec3.hpp`, `world/structure_primitive.hpp`, `unbound/common/weapon/payload_type.hpp`. Consumers outside physics: 17 files (server, render, sync, client, app, tools).
- `physics/loadout_stats.cpp` uses, beyond its own header: `armCapacity`, `armItem`, `armWeapon`, `armCanHandleFlag`, `k_shield_max_hitpoints`, `k_overcharge_ns`, `nominalDps`/rating, the weapon and melee tables. After extract-1..3 and this plan's step 1, all of these are in common or game. Its `core/units.hpp` include becomes `unbound/common/units.hpp`. Consumers: `serve/config_server.cpp` and its test, `app/loadout_panel_model.{cpp,_test.cc}`, `app/loadout_screen.cpp`.

## Design

Include rule for consumers of a split header: include `unbound/game/flag.hpp` (resp. `deployable.hpp`) when only moved names are used, keep the physics header when `FlagState`/`DeployableState` or a kept function is used, and include both when both are used.

`unbound/game/BUILD.bazel` gains `:flag` (deps `:arm_item`, `//unbound/common:weapon`, `//unbound/common:units`), `:deployable` (deps `//unbound/common:units`, `//unbound/common:weapon`), `:loadout_stats` (a `cc_library` with `srcs`, deps `:loadout`, `:arm`, `:flag`, `:shield`, `:shock`, `:weapon_rating`, `//unbound/common:suit`, `//unbound/common:weapon`) and `loadout_stats_test`.

Expected new edges (the depgraph wins): `overview -> game`; the render targets owning `renderer_api.hpp`/`view_state.hpp` `-> game` if not already present; everything else already has `-> game` after extract-0..3.

### Public API sketch

No API change; declarations and Doxygen verbatim inside `namespace unbound { inline namespace game { ... } }`.

## Acceptance criteria

1. `grep -n 'enum class FlagPhase' src/unbound` is empty and it is in `unbound/game/flag.hpp`; the same for `enum class DeployableKind`, `flagThrowSpeed(`, `armCanHandleFlag(`, `deployableProjectileId(`.
2. `grep -rn 'src/unbound/physics/loadout_stats.hpp"' src tools tests unbound` is empty; `physics:types` has no `srcs`.
3. `scripts/check_structural_deps.sh` (directly) passes, including assertion 7.
4. `kernel_identity_test` passes with the unchanged hash; `bazel test //...` is green.
5. The commit message lists the targets that dropped every physics dep. Expected candidates: `serve:config_server`, the app loadout panel and screen targets, `ui:flag_highlight` if it uses only moved names. Report the measured list.

## Test contract

Tests move with the declarations they cover (`flag_test` cases for `flagThrowSpeed`, `armCanHandleFlag` and `flagProjectileId` → `//unbound/game:flag_test`; `deployable_test` cases for `deployableProjectileId` → `//unbound/game:deployable_test`; `loadout_stats_test` whole). Cases that use `FlagState`/`DeployableState` stay in physics. No new tests.

## Playtest steps

None.

## Sequencing

1. The flag split and its consumers.
2. The deployable split and its consumers.
3. `loadout_stats` to game.

Each step builds and passes alone. Serial after extract-3, before extract-5.

## Open questions

None for the coder.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
