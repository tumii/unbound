# PLAN-backside-thruster-leaf: thruster placement in its own modelling target

Status: ready
Pair: low
Backlog source: docs/backlog/final-backside-redesign.md (series step 2 of 8; containment step before the thruster re-layout)
Concept sources: none changed. `guidance/deviation-thruster-orb-pairs.md` (two orbs per CSV thruster) stays true and keeps pointing at the per-suit table; its `Code:` line names `unbound/modelling/suit/suit_geometry.hpp` (`k_suit_geometries`), which this plan moves: the coder rewrites that line to the new header (human-owned file; the developer approved the series, the edit is a path only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The backside series (stow, ridge, tube roots, main, shoulder and waist thrusters, fields) moves thruster orbs many times. Today every orb lives in `//unbound/modelling:suit`, which 585 targets depend on, physics and the simulation tests included, although no simulation code reads an orb. This plan moves the orb layout and the per-suit orb table into a new leaf target `//unbound/modelling:thruster_layout` that only presentation code depends on, with no value and no behaviour change, so every later thruster plan rebuilds and re-tests presentation alone.

## Scope

- In:
  - New target `//unbound/modelling:thruster_layout` owning `suit/thruster_placement.hpp` (moved unchanged from `:suit`) and a new header `suit/suit_thrusters.hpp` (the per-suit orb table, `suitThrusters`, `derivedStowFloor`, the orb row checks).
  - `SuitGeometry` loses `thrusters` and `thruster_entries`; `stow_floor_up` stays, now `bodyLandmarks(body_proportions).backpack_bottom` (the value every shipped row already has).
  - Every consumer of the moved names includes the new header and depends on the new target.
- Out: any change of a value, a rule, an orb, a stow or a test expectation. Moving `thruster.hpp` or `thruster_mount.hpp` (they stay in `:suit`: data constants that no planned step changes). Renaming any function.

## Current state

- `unbound/modelling/BUILD.bazel` target `:suit` lists `suit/thruster.hpp`, `suit/thruster_mount.hpp`, `suit/thruster_placement.hpp` among its headers; `:thruster_field` (`suit/thruster_field.hpp`) depends on `:suit` and includes `thruster_placement.hpp` for `thrusterRoles`.
- `unbound/modelling/suit/suit_geometry.hpp`:
  - includes `thruster.hpp` and `thruster_placement.hpp` (lines 27-28);
  - `struct SuitGeometry` has `std::array<ThrusterGeometry, k_max_thrusters> thrusters; U8 thruster_entries;` and `MilliMeterI32 stow_floor_up;`
  - `derivedStowFloor(BodyProportions const&, ThrusterLayout const&)`: `max(backpack_bottom, top of every main orb)`, capped at `backpack_top - 1 mm`;
  - `makeSuitGeometry` fills `thrusters`, `thruster_entries` from `derivedThrusterLayout` and `stow_floor_up = derivedStowFloor(body, layout)`;
  - `suitThrusters(t)` (line ~810) returns the first `thruster_entries` orbs;
  - `detail::thrustersHold(row, layout)` (line ~1430) checks the pack relations, the orb count, `right > 0`, `right + R <= radius` and `row.thrusters == derivedThrusters(layout)`; `suitGeometryRowHolds` calls it.
  - Row doc (line ~652): "`stow_floor_up == derivedStowFloor(body_proportions, layout)`; `body_proportions.backpack_bottom_up == stow_floor_up` on every shipped row".
- Measured (`generated/probe/backside-1/`, BASE a5ea6cb): `stow_floor_up == backpack_bottom` on all three rows (light 1010, medium 1131, heavy 1211), so `stow_floor_up := backpack_bottom` keeps every value.
- Direct readers of `geometry.thrusters` / `thruster_entries` outside modelling: `src/unbound/animation/tube_layout.cpp` (three loops, lines ~324, ~458, ~555).
- Files using a moved name (`suitThrusters`, `derivedThrusterLayout`, `derivedThrusters`, `thrusterRoles`, `thrusterBone`, `isHeelThruster`, `mainThrusterDrop`, `heelThrusterOffset`, `HeelThrusterOffset`, `ThrusterLayout`, `ThrusterPlacement`, `thrusterEntries`, `k_max_thrusters`, `k_max_thruster_pairs`, `k_shoulder_thruster_setback`, `derivedStowFloor`), 57 in all:
  - `unbound/modelling/suit/`: `suit_geometry.hpp`, `suit_geometry_test.cc`, `thruster_field.hpp`, `thruster_field_test.cc` (plus the moved `thruster_placement.hpp`).
  - `src/unbound/animation/`: `arm_layout.{hpp,cpp}`, `pack_shell.{hpp,cpp}`, `pack_shell_smoke_test.cc`, `pack_shell_test.cc`, `pack_wings.{hpp,cpp}`, `pack_wings_test.cc`, `thruster_clearance.hpp`, `thruster_exhaust.hpp`, `thruster_exhaust_test.cc`, `thruster_firing.{hpp,cpp}`, `thruster_firing_test.cc`, `thruster_housing.{hpp,cpp}`, `thruster_housing_test.cc`, `thruster_layout_check.{hpp,cpp}`, `thruster_layout_check_test.cc`, `thruster_mount.{hpp,cpp}`, `thruster_mount_test.cc`, `thruster_slew.hpp`, `thruster_slew_test.cc`, `thruster_tuck.{hpp,cpp}`, and `tube_layout.cpp` (the field loops).
  - `src/unbound/render/`: `entity_effects.{hpp,cpp}`, `entity_effects_test.cc`, `jet_trail.hpp`, `mount_mesh.hpp`, `mount_mesh_test.cc`, `renderer3d_impl.cpp`, `round_parts_quality_test.cc`, `seat_form.hpp`, `seat_form_test.cc`, `suit_mesh.{hpp,cpp}`, `suit_mesh_test.cc`, `thruster_root.{hpp,cpp}`, `thruster_root_test.cc`.
  - `src/unbound/app/flight_tuck_smoke_test.cc`; `tests/render_sim/`: `pack_shell_contract_test.cc`, `pack_shell_measure_test.cc`, `suit_mesh_step_world_test.cc`, `thruster_orbs_step_world_test.cc`, `thruster_slew_step_world_test.cc`; `tools/arm_layout/carry_probe.cpp`.
  - The coder re-runs the grep (names above, `--include=*.hpp --include=*.cpp --include=*.cc src unbound tools tests`) before starting; a file it finds beyond this list is handled the same way.
- Every target owning one of these files already depends on a `//unbound/modelling` target, so the new edge stays inside the allowed `<pkg> -> modelling` edges of `scripts/dependency_rules.txt` (package level; render members listed there already reach modelling). No rule file changes.

## Design

- New target in `unbound/modelling/BUILD.bazel`, placed after `:suit`:

  ```
  # Where every thruster orb of a suit sits and the per-suit orb table (presentation only:
  # physics and the simulation never depend on it).
  cc_library(
      name = "thruster_layout",
      hdrs = [
          "suit/suit_thrusters.hpp",
          "suit/thruster_placement.hpp",
      ],
      deps = [
          ":frame_offset",
          ":suit",
          ":weapon",
          "//unbound/common:fundamental_types",
          "//unbound/common:suit",
          "//unbound/common:units",
          "//unbound/common:weapon",
      ],
  )
  ```
  `:suit` drops `suit/thruster_placement.hpp` from its `hdrs`. `:thruster_field` adds `:thruster_layout`.
- `thruster_placement.hpp` moves byte for byte (same path, same includes); only its owning target changes.
- `suit_geometry.hpp`:
  - drops `#include ".../thruster_placement.hpp"` (keeps `thruster.hpp` only if something left in the header still names a type from it; otherwise drops it too);
  - `SuitGeometry` loses `thrusters` and `thruster_entries`; its Doxygen loses those sentences and says `stow_floor_up` is `bodyLandmarks(body_proportions).backpack_bottom`;
  - `makeSuitGeometry` sets `.stow_floor_up = bodyLandmarks(in.body_proportions).backpack_bottom` and no longer calls `derivedThrusterLayout`;
  - `derivedStowFloor` and `suitThrusters` move to `suit_thrusters.hpp` unchanged in signature and contract;
  - `detail::thrustersHold` keeps only the pack relations, renamed `detail::packHolds(SuitGeometry const&)`; the orb part moves to `suit_thrusters.hpp`;
  - the `k_suit_geometries` row doc replaces "`stow_floor_up == derivedStowFloor(body_proportions, layout)`" by "`stow_floor_up == bodyLandmarks(body_proportions).backpack_bottom`" and drops the orb sentences (they move with the table).
- New `suit_thrusters.hpp` (namespace `unbound`, `inline namespace modelling`), includes `suit_geometry.hpp` and `thruster_placement.hpp`:
  - `k_suit_thruster_tables`: `std::array<std::array<ThrusterGeometry, k_max_thrusters>, 3>`, row `t` = `derivedThrusters(derivedThrusterLayout(t, suitGeometry(t).body_proportions))`;
  - `suitThrusters(t)`: the first `thrusterEntries(derivedThrusterLayout(t, p))` entries of row `t` (same contract text as today);
  - `derivedStowFloor(body, layout)` moved unchanged;
  - `detail::thrusterRowHolds(t)` with today's orb clauses (count `2 * describe(t).thruster_count <= k_max_thrusters`, every right twin `right > 0`, `right + pod_radius <= describe(t).radius`) plus `derivedStowFloor(p, derivedThrusterLayout(t, p)) == suitGeometry(t).stow_floor_up` (today's coupling kept as a check, not a dependency); one `static_assert` per suit.
- `tube_layout.cpp`: the three `geometry.thrusters[i]` loops become range loops over `suitThrusters(suit)`.
- `guidance/deviation-thruster-orb-pairs.md` `Code:` line: `unbound/modelling/suit/suit_thrusters.hpp` (`k_suit_thruster_tables`, `suitThrusters`). `serve:info_page` parses this file; the CSV pin line is untouched.
- No threads, config keys, bindings, wire or map format touched.

### Public API sketch

```cpp
// unbound/modelling/suit/suit_thrusters.hpp, target //unbound/modelling:thruster_layout

/// \brief The orb tables of the three suits, indexed by `suit::SuitType`: row `t` is
///   `derivedThrusters(derivedThrusterLayout(t, suitGeometry(t).body_proportions))`; entries from
///   `thrusterEntries(...)` on are `ThrusterGeometry{}`.
inline constexpr std::array<std::array<ThrusterGeometry, k_max_thrusters>, 3> k_suit_thruster_tables;

/// \brief The orbs of `t`: the first `2 * describe(t).thruster_count` entries of
///   `k_suit_thruster_tables[t]` (light 4, medium 8, heavy 16), roles in `thrusterRoles(t)` order;
///   each role a mirror pair, left first, every radius `k_thruster_pod_radius`.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy`.
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t);

/// \brief The stow floor a thruster layout implies (mm, body frame `up`): `max(bodyLandmarks(body)
///   .backpack_bottom, max over twins q < layout.pair_count with a main role (k_main_lower,
///   k_main_upper, k_main_lower_outer, k_main_rear) of right[q].center.up + layout.pod_radius)`,
///   capped at `bodyLandmarks(body).backpack_top - 1 mm`. The shoulder, waist and heel twins never
///   raise it. On every shipped row it equals `suitGeometry(t).stow_floor_up` (static_asserted).
///   Pure, constexpr.
/// \pre `layout.pair_count <= k_max_thruster_pairs`.
[[nodiscard]] constexpr MilliMeterI32 derivedStowFloor(BodyProportions const& body,
                                                       ThrusterLayout const& layout);
```

```cpp
// unbound/modelling/suit/suit_geometry.hpp, target //unbound/modelling:suit (changed field only)

/// ... `stow_floor_up` is the stow floor, body frame `up`:
///   `bodyLandmarks(body_proportions).backpack_bottom` (the small stow slot's guns sit
///   `k_stow_gap` above it).
struct SuitGeometry { /* thrusters, thruster_entries removed; every other field unchanged */ };
```

### Blast radius

| Target | Today | After |
|---|---|---|
| `//unbound/modelling:suit` | 585 rdeps; edited once here (fields removed, two includes dropped) | unchanged count; later thruster plans no longer touch it |
| `//unbound/modelling:thruster_layout` | new | expected about 80 (`:thruster_field` today has 74); the acceptance criterion records the number |
| `//unbound/modelling:thruster_field` | 74 | gains one dep |

`suit_geometry.hpp` is the whole-tree header: its edit is sequencing step 2 alone, API-stable for every non-thruster reader. Size: about 60 files, almost all one include line plus one BUILD dep line; 2 modules' BUILD files (modelling, animation, render, app, tests, tools BUILDs touched for deps); about 60 to 90 coder turns. Over the dozen-file guideline by design: the change is mechanical, and splitting it would leave `suit_geometry.hpp` including the leaf (no containment) in between. Each sequencing step leaves the tree green.

### Derived data

None: every orb, the stow floor and every derived mesh keep their values. Kernel hash, snapshot version, hold tables, maps: untouched (no sim target depends on the moved code; `kernel_identity_test` must pass unchanged).

## Acceptance criteria

- `unbound/modelling/BUILD.bazel` has `:thruster_layout` with the two headers; `:suit`'s `hdrs` no longer list `suit/thruster_placement.hpp`.
- `unbound/modelling/suit/suit_geometry.hpp` includes no `thruster_placement.hpp`; `SuitGeometry` has no `thrusters` or `thruster_entries` member; `makeSuitGeometry` sets `stow_floor_up` from `backpack_bottom`.
- `bazel query 'somepath(//src/unbound/physics/..., //unbound/modelling:thruster_layout)'`, the same for `//unbound/kinematics/...`, `//unbound/state/...`, `//src/unbound/sync/...` and `//unbound/game/...`, all print nothing; the commit message of the last step states `bazel query 'rdeps(//..., //unbound/modelling:thruster_layout)' | wc -l`.
- `suit_thrusters.hpp` static_asserts, per suit, the orb clauses and `derivedStowFloor(p, derivedThrusterLayout(t, p)) == suitGeometry(t).stow_floor_up`.
- No test assertion changes its expected value; diffs in test files are includes, BUILD deps and `geometry.thrusters` → `suitThrusters` call forms only.
- `guidance/deviation-thruster-orb-pairs.md` `Code:` names `suit_thrusters.hpp`; `//src/unbound/serve:info_page` tests pass.
- Merge gates pass: `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` (no `:suit` dep left where only `:thruster_layout` names are used, none missing), `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`.

## Test contract

- `suitThrusters(t)`, every suit: size `2 * describe(t).thruster_count`; equals the first that-many entries of `derivedThrusters(derivedThrusterLayout(t, suitGeometry(t).body_proportions))`; entries `2q`/`2q+1` mirror in `right`; left first.
- `suitGeometry(t).stow_floor_up == bodyLandmarks(suitGeometry(t).body_proportions).backpack_bottom` for every suit, and `== derivedStowFloor(p, derivedThrusterLayout(t, p))`.
- `derivedStowFloor`: the existing cases of `suit_geometry_test.cc` (shoulder/waist/heel never raise it; a main raises it to its top; cap at `backpack_top - 1 mm`) keep holding against the moved function.
- Smoke: the existing `tests/render_sim/thruster_orbs_step_world_test` passes unchanged (orbs posed and fired through the app's path).
- Do not test: the rdeps count, pod radius or any orb coordinate literal.

## Playtest steps

None: nothing visible changes.

## Sequencing

1. Add `suit/suit_thrusters.hpp` and `:thruster_layout` (owning `thruster_placement.hpp`); `:suit` keeps including `thruster_placement.hpp` through `suit_geometry.hpp` for now, so `thruster_placement.hpp` sits in both targets' `hdrs` for this one step only if Bazel accepts it; otherwise step 1 adds the target with `suit_thrusters.hpp` alone and `suit_thrusters.hpp` includes `thruster_placement.hpp` from `:suit`. `suit_thrusters.hpp` declares `suitThrusters`/`derivedStowFloor` under `detail::` names in this step to avoid duplicate definitions. Green.
2. Edit `suit_geometry.hpp` (fields, includes, `makeSuitGeometry`, `packHolds`), make the `suit_thrusters.hpp` names the public ones, move `thruster_placement.hpp` to `:thruster_layout` alone, add `:thruster_layout` to `:thruster_field`, migrate `unbound/modelling/suit/` users. Builds `//unbound/modelling/...` green; the rest of the tree breaks only where it names moved symbols, so steps 2-4 are committed together if the coder cannot keep each green; say so in the commit.
3. Migrate `src/unbound/animation/` (includes, BUILD deps, `tube_layout.cpp` loops).
4. Migrate `src/unbound/render/`, `src/unbound/app/`, `tests/render_sim/`, `tools/arm_layout/`; update `guidance/deviation-thruster-orb-pairs.md`'s `Code:` line; run the merge gates.

Disjoint from every other open plan except the backside series (run it before `PLAN-backside-ridge`, `-main-roots`, `-shoulder-waist-roots`, `-thruster-fields`); it may run in parallel with `PLAN-backside-stow-shingle` (no shared file except `suit_geometry.hpp`'s doc lines, which that plan does not touch).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result: floor equals pack bottom on all rows, `generated/probe/backside-1/` BASE a5ea6cb.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; size limit exceeded by design and stated.
- [x] Simulation invariants hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
