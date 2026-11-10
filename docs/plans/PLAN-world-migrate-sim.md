# PLAN-world-migrate-sim: physics, rules, tutorial, overview, visibility, preview and testing name the world target they use

Status: ready
Pair: low
Backlog source: none (developer request: remove the architectural debt of `src/unbound/world`; first of five migration plans after `world-data-query-split`)
Concept sources: none (build structure only; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`//src/unbound/world:world` now only forwards to `:map_data` (the map as data, its I/O and the plan-shape tests) and `:volume_sample` (the column and boundary queries).
While a target still depends on the forwarder, a change to a query invalidates it even if it only reads map data.
This plan moves the dependents in seven packages to the target they really use. The largest gain is `rules`: its code calls only plan-shape tests, so it and what hangs on it stop depending on the queries.

## Scope

- In: every cc target in `src/unbound/physics`, `rules`, `tutorial`, `overview`, `visibility`, `preview` and `testing` that lists the forwarder gets `:map_data`, `:volume_sample` or both instead, by the rule below.
- In: files in those packages that include `volume_sample.hpp` without using a query include `plan_shape.hpp` instead, or nothing.
- Out: any other package; `world/BUILD.bazel`; the forwarder itself (the last migration plan removes it).
- Out: any change to behaviour, to a signature, or to a test assertion.
- Out (the other migration plans, disjoint files, may run in parallel): `world-migrate-net`, `world-migrate-render`, `world-migrate-app`; then `world-migrate-world`, which needs all four merged.

## Current state

- `src/unbound/world/BUILD.bazel`: `:map_data` owns `box_section.hpp`, `map_data.hpp`, `map_sign.hpp`, `pipe_bend.hpp`, `plan_shape.hpp`, `play_bounds.hpp`, `region.hpp`, `spawn_zone.hpp`, `terrain_square.hpp`; `:volume_sample` owns `volume_sample.hpp` and depends on `:map_data`; `:world` has no files and `deps = [":map_data", ":volume_sample"]`.
- `volume_sample.hpp` includes `plan_shape.hpp`, so a file gets `pointInPlanShape`, `pointInOrOnPlanShape` and `pointInRegionFootprint` through it today.
- BUILD files write the forwarder as `"//src/unbound/world"` or `"//src/unbound/world:world"`. Entries per file (`grep -c`): `physics/BUILD.bazel` 24, `rules` 8, `tutorial` 5, `overview` 3, `visibility` 3, `testing` 2, `preview` 1; 46 in all.
- Files here that include `volume_sample.hpp`:
  - use a query: `physics/volume_contact.hpp`, `physics/ski_field.cpp`, `physics/grapple_step.cpp`, `physics/body_contacts_test.cc`, `physics/cave_sim_test.cc`, `physics/rabbit_hole_map_test.cc`, `tutorial/director.cpp`, `tutorial/map_test.cc`;
  - use no query name (grep count 0): `rules/spawn_select.cpp`, `rules/slice_wars.cpp`, `rules/spawn_select_test.cc`, `tutorial/director_test.cc`, `tutorial/course_test.cc`.
- `scripts/unused_deps.py --check` reports a dep none of whose headers a target's files include; `scripts/unused_deps_allow.txt` holds `//a:b -> //c:d  # reason` exceptions. None of this plan's packages has a line naming `//src/unbound/world:world` today.
- `.bazelrc` has no `layering_check`: a file may include a header reached through another dep, so the build alone does not prove a dep list is exact; `unused_deps.py` proves there is nothing extra.

## Design

**The rule**, applied to each target `T` that lists the forwarder:

1. *Includes.* For each file of `T` that includes `src/unbound/world/volume_sample.hpp`: it uses a query when it names one of `solidIntervals`, `pointInSolidColumn`, `layerSurfaceAt`, `nearestBoundaries`, `sweepBoundaries`, `bearingFace`, `regionBoundaryLoop`, `FaceOrigin`, `FaceId`, `LayerSurface`, `IntervalBound`, `SolidInterval`, `FootprintCylinder`, `BoundaryContact`, `BoundarySweep`, `FootprintDisc`, `BearingFace`, `BoundaryLoopVertex` in code (not only in a comment).
   - Uses a query: keep the include. If it also calls `pointInPlanShape`, `pointInOrOnPlanShape`, `pointInRegionFootprint`, `pointInCircle`, `pointInWall`, `pointInPolygon` or `distancePointToSegment`, add `#include "src/unbound/world/plan_shape.hpp"`.
   - Uses no query: replace the include by `plan_shape.hpp` when it calls one of those seven functions, otherwise delete it. If the file then lacks a name it got through `volume_sample.hpp` (`GameMap`, `Region`, units), add that name's own header.
2. *Deps.* Remove the forwarder entry. Add `//src/unbound/world:volume_sample` when a file of `T` includes `volume_sample.hpp`. Add `//src/unbound/world:map_data` when a file of `T` includes one of `:map_data`'s nine headers. Keep the list sorted as the file has it.
3. *No include at all.* When no file of `T` includes a header of either target but the build needs one (a type named through another header), add `//src/unbound/world:map_data` and an allowlist line `//pkg:T -> //src/unbound/world:map_data  # used without include: <Type> at <file>:<line>`.

A header's own includes count: `physics/volume_contact.hpp` includes `volume_sample.hpp`, so `physics:types` (or whichever target owns it) gets `:volume_sample`, and a test that only includes `volume_contact.hpp` gets neither world target.

No edge between modules is new or removed: every package here keeps a `world` dependency (`rules -> world`, `physics -> world` and so on in `scripts/dependency_rules.txt`). Inside the rule there is no judgement left: the include lists decide.

### Public API sketch

None. No declaration changes.

### Blast radius

No header is edited except the include lines of the five files above, none of which is a shared header. `physics:types` and `physics:sim` change their `deps` only.
Expected size: 7 BUILD files (46 entries), about 5 source files, 7 packages. That is over the three-module limit; the change per package is the same mechanical rule, and each package's BUILD file builds on its own. About 60 coder turns.

Measured before this plan: 593 rules depend on the forwarder. No count is promised here; the count is taken after the last migration plan.

### Derived data

None: no computed value changes. Kernel hashes (`k_kernel_identity_hash`, `k_ski_lock_identity_hash`), baked maps and the snapshot version are untouched; `kernel_identity_test` is the check.

## Acceptance criteria

- `bazel query 'kind(rule, rdeps(//src/unbound/physics/... + //src/unbound/rules/... + //src/unbound/tutorial/... + //src/unbound/overview/... + //src/unbound/visibility/... + //src/unbound/preview/... + //src/unbound/testing/..., //src/unbound/world:world, 1))'` prints only `//src/unbound/world:world`.
- `bazel query 'somepath(//src/unbound/rules:spawn_select, //src/unbound/world:volume_sample)'` and the same for `//src/unbound/rules:slice_wars` print nothing.
- `grep -n volume_sample.hpp src/unbound/rules/*.cpp src/unbound/rules/*.cc src/unbound/tutorial/director_test.cc src/unbound/tutorial/course_test.cc` prints nothing.
- `python3 scripts/unused_deps.py --check` passes, and the diff of `scripts/unused_deps_allow.txt` holds only lines of the form rule 3 gives.
- The diff of every `.cc`, `.cpp` and `.hpp` file is `#include` lines only.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No behaviour changes and no public declaration changes, so there is nothing new to test.
The tester confirms the suite passes with no assertion edited, and adds no test of the target graph.

## Playtest steps

None.

## Sequencing

One package per commit, each building and passing on its own, in this order (a library before the tests that use it):

1. `testing`
2. `physics`
3. `rules`
4. `overview`, `visibility`, `preview`
5. `tutorial`

Can run in parallel with `world-migrate-net`, `world-migrate-render` and `world-migrate-app` (disjoint BUILD files); a shared edit of `scripts/unused_deps_allow.txt` merges line by line.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real: no API.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; module count exceeded and stated.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
