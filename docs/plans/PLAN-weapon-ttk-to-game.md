# PLAN-weapon-ttk-to-game: move the weapon output model into //unbound/game

Status: ready
Pair: low
Backlog source: docs/backlog/weapon-balance-pass.md, issue 26-10-28-08 ("`//unbound/game` cannot reach `k_physics_tick_ns` in `//unbound/kinematics`")
Concept sources: none; a code move with no behaviour change.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Fifth in the weapon rebalance, after PLAN-weapon-numbers. It prepares PLAN-dps-readouts and is a plan of its own because it is mechanical and touches build files across the tree.

## Goal

`LoadoutStats` and the wall signs live in `//unbound/game`, and they need the same DPS as the info page. The model only reads game tables and the tick, so it belongs in `game`. Moving it is cheaper than moving the tick out of `kinematics:tuning` (469 dependents).

## Scope

- In: move `weapon_ttk.hpp`, `weapon_ttk.cpp` and `weapon_ttk_test.cc` to `unbound/game/`; a tick constant in `game`, pinned to the physics tick; all includes and BUILD deps.
- Out: any change to a function's behaviour, signature or Doxygen beyond paths; the readouts.

## Current state

- `unbound/kinematics/weapon_ttk.{hpp,cpp}`, target `//unbound/kinematics:weapon_ttk` (17 dependents). From `kinematics` it reads only `tuning.hpp`'s `k_physics_tick_ns`; everything else is `common` or `game`.
- `unbound/game/loadout.hpp` already has `k_slot_switch_granularity` (10 ms), pinned to the tick by a `static_assert` at `src/unbound/physics/physics_world.cpp` line 43, because `game` cannot see the tick.
- Includers: `tools/info_stats/info_stats.cpp`, `tools/info_stats/info_stats_reference.cc`, `src/unbound/physics/weapon_ttk_sim_test.cc`. BUILD references: `tools/info_stats/BUILD.bazel` lines 22 and 38, `src/unbound/physics/BUILD.bazel` line 1438, `unbound/kinematics/BUILD.bazel`.
- `kinematics -> game` and `physics -> game` are already allowed by `scripts/dependency_rules.txt`, and `tools/info_stats` already reads `game`. No new edge.

## Design

- `git mv` the three files to `unbound/game/`. New target `//unbound/game:weapon_ttk`, test `//unbound/game:weapon_ttk_test`. The namespace stays `unbound`, so no call site changes beyond the include path.
- New constant in `weapon_ttk.hpp`, replacing the `tuning.hpp` include:

```cpp
/// \brief The simulation tick the weapon schedules sit on: 10 ms. `//unbound/game` cannot reach
///   `k_physics_tick_ns`; physics pins the equality with a static_assert.
inline constexpr std::int64_t k_weapon_tick_ns = 10'000'000;
```

- `physics_world.cpp` gains `static_assert(k_weapon_tick_ns == k_physics_tick_ns, ...)` beside the existing pin. Comments in the moved files that name `k_physics_tick_ns` name `k_weapon_tick_ns`.
- `weapon_ttk_sim_test.cc` keeps its own `k_physics_tick_ns` use.
- `MAP.md` is the orchestrator's; it moves the entry from `kinematics` to `game` when this lands.

### Public API sketch

No function changes. One new constant, above.

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `weapon_ttk.hpp` | `//unbound/kinematics:weapon_ttk` | 17 |

Size: about 10 changed files (`weapon_ttk.hpp`, `weapon_ttk.cpp`, `weapon_ttk_test.cc`, `game/BUILD.bazel`, `kinematics/BUILD.bazel`, `physics/BUILD.bazel`, `tools/info_stats/BUILD.bazel`, `info_stats.cpp`, `info_stats_reference.cc`, `weapon_ttk_sim_test.cc`, `physics_world.cpp`). Every edit is a path or one line. Fewer than 40 coder turns.

## Acceptance criteria

- `unbound/kinematics/weapon_ttk*` no longer exist; `unbound/game/weapon_ttk*` do.
- `grep -rn 'kinematics/weapon_ttk\|kinematics:weapon_ttk'` finds nothing in `src`, `unbound` or `tools`.
- `//unbound/game:weapon_ttk` has no dependency on `//unbound/kinematics`.
- `static_assert(k_weapon_tick_ns == k_physics_tick_ns)` compiles.
- The test bodies of `weapon_ttk_test` and `weapon_ttk_sim_test` are unchanged, and both pass.
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

No new tests: the behaviour does not change, and the existing suites are the check. The tester confirms nothing but that they run from the new target. `k_weapon_tick_ns`'s equality is a `static_assert`, not a test.

## Playtest steps

None; no behaviour change.

## Sequencing

1. Add the constant and the `static_assert`, using it in `weapon_ttk.cpp`, still in `kinematics`.
2. Move the files, with every BUILD and include edit, in one commit.

Runs after PLAN-weapon-numbers, because the earlier plans edit `weapon_ttk.cpp` in place. Runs before PLAN-dps-readouts.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
