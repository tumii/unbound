# PLAN-extract-2-arm-shock-shield-to-game: arm items, shock and shield rules move to //unbound/game

Status: ready (developer approved the extraction series 2026-09-27)
High pair: no
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md ("no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!")
Concept sources: docs/reports/2026-09-25-refactor-series.md "Dependency audit" moves (5) and (6); csvs/unbound - loadout.csv row "arm-slot,all armors; usually grenades (# carried varies on armor), or deployables but also unique choices for replacing the arm are available".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The extraction series (context, same in every plan of it)

Developer decisions (2026-09-26): game rules go to a new `//unbound/game` (depends only on `//unbound/common`, reaches nothing in `//src`, checked by `scripts/check_structural_deps.sh` assertion 7), pure weapon definitions go to `//unbound/common/weapon`, presentation goes to a new `//src/unbound/pose`. Plans run strictly serially, extract-0 … extract-6. **This plan starts after PLAN-extract-1-weapon-tables-to-common has merged.**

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

What an arm can hold, how many it carries, how fast it reloads and spins up, whether it places or throws; what a shock hit takes and how long overcharge lasts; how big the shield is and when it regenerates. These are game rules the HUD, the key mapper, the loadout screen, the browser config and the wire codecs all read. After this plan they read them from `//unbound/game`, and physics only applies them.

## Scope

- In:
  1. `physics/arm_item.hpp` → `unbound/game/arm_item.hpp` (`//unbound/game:arm_item`): `ArmItem`, `k_arm_item_count`, `armItemToken`, `armItemFromToken`.
  2. From `physics/weapon.hpp` into a new `unbound/game/arm.hpp` (`//unbound/game:arm`): `armItemName`, `armCapacity`, `armReloadNs`, `armSpinupNs`, `armFireCooldownNs`, `armUsesThrowKey`, `armPlaces`, `armCarriesMines`. From `physics/constants.hpp` into the same header: `k_arm_spinup_ns`, `k_grenade_reload_ns`, `k_railgun_reload_ns`, and the Protector `pouch_reload` `static_assert` that sits with them in `weapon.hpp`. `weapon.hpp` keeps `WeaponFiringProperties` and `firingPropertiesForWeapon` and includes `unbound/game/arm.hpp` if it still needs it.
  3. `physics/shock.hpp` → `unbound/game/shock.hpp` (`//unbound/game:shock`) with `shock_test`.
  4. From `physics/sim_constants.hpp` into a new `unbound/game/shield.hpp` (`//unbound/game:shield`): `k_shield_max_hitpoints`, `k_shield_regen_delay`.
  5. Tests: `physics:weapon_test` cases that test only the moved arm functions move to `//unbound/game:arm_test`; `physics:shock_test` → `//unbound/game:shock_test`. Cases that drive physics stay and change includes only.
- Out: `k_deploy_*` constants (placement probing is kernel work and stays in physics), `firingPropertiesForWeapon`, any conversion of the arm switch statements into an `ArmItem` table (a follow-up once this move has landed; the move stays verbatim), `loadout.hpp` (extract-3).

## Current state

- `physics/arm_item.hpp` (62 lines; no src includes). Consumers outside physics: `sync/serialization.cpp`, `serve/config_server.cpp`, `serve/config_server_test.cc`, `app/loadout_config.cpp`, `app/loadout_panel_model.cpp`, `app/loadout_screen.cpp`, `tools/scene_viewer/scene_runner_test.cc`; inside physics 9 files (`state.hpp`, `loadout.hpp`, `weapon.hpp`, `flag.hpp`, `arm_pose.hpp`, ...).
- `physics/weapon.hpp` (171 lines) holds the arm functions above plus `WeaponFiringProperties`/`firingPropertiesForWeapon`. It includes `arm_item.hpp`, `constants.hpp`, `loadout.hpp`, `slot.hpp` (common after extract-1), `weapon_table.hpp` (common after extract-1) and common headers. Consumers outside physics: 26 files across server, render (`hud.cpp`, `renderer.cpp`, `hud_bar_values.cpp`, `renderer.hpp`, tests), sync, serve, testing, app, net, input (`keymap.hpp`), `tests/stress/stress_client.hpp`.
- `physics/constants.hpp` ~236–264: `k_arm_spinup_ns` (0.5 s), `k_grenade_reload_ns` (10 s), `k_railgun_reload_ns` (30 s), next to the kernel's `k_deploy_*` probes.
- `physics/shock.hpp` (40 lines; `k_shock_damage_percent_of_energy`, `k_overcharge_ns`, `shockHitpoints`; includes `core/units.hpp` for `NanosecondI64` only). Consumers: `render/hurt_ring_test.cc`, `serve/config_server.cpp`, `client/game_client_test.cc`; 11 physics files.
- `physics/sim_constants.hpp` (40 lines): `k_physics_tick`, `k_physics_tick_ns`, `k_gravity` (kernel, stay) and `k_shield_max_hitpoints` (500), `k_shield_regen_delay` (3 s) (rules, move). Consumers of `sim_constants.hpp` outside physics: 24 files. Each consumer gets `game/shield.hpp` if it uses a shield constant and keeps `sim_constants.hpp` if it uses the tick or gravity.

## Design

`unbound/game/BUILD.bazel` gains:
- `:arm_item` (no deps);
- `:arm` (deps `:arm_item`, `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/common:extension`, `//unbound/common:units`);
- `:shock` (deps `//unbound/common:units`);
- `:shield` (deps `//unbound/common:units`);
- `:game` re-exports them.

`physics:types` depends on `//unbound/game:arm_item`, `:arm`, `:shock` and `:shield` as needed. Per consumer: include `unbound/game/arm.hpp` when it uses only arm functions or arm constants, keep `physics/weapon.hpp` when it uses `firingPropertiesForWeapon`, and include both when it uses both.

Expected new edges (the depgraph wins): `sync -> game`, `serve -> game`, `input -> game`, `testing -> game`, the render targets owning `hud.cpp`, `renderer.cpp`, `hud_bar_values.cpp` and the hurt-ring test `-> game`, `tools/scene_viewer -> game` (or the package name the graph uses for it), and the stress-test package `-> game` if it is in the graph. `server`, `client`, `net`, `ui` and `physics -> game` exist after extract-0.

### Public API sketch

No API change. Every moved declaration keeps its Doxygen and body verbatim, wrapped in `namespace unbound { inline namespace game { ... } }`.

## Acceptance criteria

1. Anchored greps empty: `'src/unbound/physics/arm_item.hpp"'` and `'src/unbound/physics/shock.hpp"'`; `physics/weapon.hpp` declares none of the eight arm functions; `physics/constants.hpp` defines none of the three arm constants; `physics/sim_constants.hpp` defines neither shield constant (check each with an anchored grep on the declaration, e.g. `grep -n 'constexpr NanosecondI64 k_grenade_reload_ns' src/unbound/physics`).
2. `scripts/check_structural_deps.sh` (directly) passes, including assertion 7 (game reaches nothing in `//src`).
3. `kernel_identity_test` passes with the unchanged hash; `bazel test //...` is green.
4. The commit message lists new rules lines and the targets that dropped every physics dep (expected candidates: `input:keymap` if `weapon.hpp` was its only physics include beyond `state.hpp`, `serve` targets, app loadout targets; report what actually happened).

## Test contract

Moved tests keep their bodies (`bazel test //unbound/game/...` runs them). No new tests: the moves change no behaviour and the kernel hash guards the sim.

## Playtest steps

None.

## Sequencing

1. `arm_item.hpp` (every consumer, `physics:types` dep).
2. `arm.hpp` (the arm functions and constants), consumers split between `arm.hpp` and `weapon.hpp`; `arm_test`.
3. `shock.hpp` with its test.
4. `shield.hpp`.

Each step builds and passes alone. Serial after extract-1, before extract-3.

## Open questions

None for the coder.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
