# PLAN-world-migrate-net: net, sync, client, server, serve, session and ui name the world target they use

Status: ready
Pair: low
Backlog source: none (developer request: remove the architectural debt of `src/unbound/world`; one of five migration plans after `world-data-query-split`)
Concept sources: none (build structure only; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`//src/unbound/world:world` now only forwards to `:map_data` (the map as data, its I/O and the plan-shape tests) and `:volume_sample` (the column and boundary queries).
While a target still depends on the forwarder, a change to a query invalidates it even if it only reads map data.
This plan moves the dependents in seven packages to the target they really use. None of their code calls a query, so all of them should end on `:map_data` alone.

## Scope

- In: every cc target in `src/unbound/net`, `sync`, `client`, `server`, `serve`, `session` and `ui` that lists the forwarder gets `:map_data`, `:volume_sample` or both instead, by the rule below.
- In: files in those packages that include `volume_sample.hpp` without using a query include `plan_shape.hpp` instead, or nothing.
- In: the two allowlist lines of these packages that name the forwarder name `:map_data`.
- Out: any other package; `world/BUILD.bazel`; the forwarder itself (the last migration plan removes it).
- Out: any change to behaviour, to a signature, or to a test assertion.
- Out (the other migration plans, disjoint files, may run in parallel): `world-migrate-sim`, `world-migrate-render`, `world-migrate-app`; then `world-migrate-world`, which needs all four merged.

## Current state

- `src/unbound/world/BUILD.bazel`: `:map_data` owns `box_section.hpp`, `map_data.hpp`, `map_sign.hpp`, `pipe_bend.hpp`, `plan_shape.hpp`, `play_bounds.hpp`, `region.hpp`, `spawn_zone.hpp`, `terrain_square.hpp`; `:volume_sample` owns `volume_sample.hpp` and depends on `:map_data`; `:world` has no files and `deps = [":map_data", ":volume_sample"]`.
- `volume_sample.hpp` includes `plan_shape.hpp`, so a file gets `pointInPlanShape`, `pointInOrOnPlanShape` and `pointInRegionFootprint` through it today.
- BUILD files write the forwarder as `"//src/unbound/world"` or `"//src/unbound/world:world"`. Entries per file (`grep -c`): `session/BUILD.bazel` 21, `server` 11, `client` 10, `sync` 7, `net` 6, `serve` 2, `ui` 1; 58 in all.
- Files here that include `volume_sample.hpp`, none of which names a query (grep count 0): `server/game_host_test.cc`, `session/session_world_test.cc`, `session/client_session_test.cc`.
- `scripts/unused_deps_allow.txt` has two lines of these packages naming the forwarder: `//src/unbound/client:remote_projectile_reconstructor_test -> //src/unbound/world:world  # used without include: GameMap ...` and `//src/unbound/ui:join_prompt_test -> //src/unbound/world:world  # used without include: SpawnPickRefusal ...`.
- `scripts/unused_deps.py --check` reports a dep none of whose headers a target's files include. `.bazelrc` has no `layering_check`, so the build alone does not prove a dep list is exact; `unused_deps.py` proves there is nothing extra.

## Design

**The rule**, applied to each target `T` that lists the forwarder:

1. *Includes.* For each file of `T` that includes `src/unbound/world/volume_sample.hpp`: it uses a query when it names one of `solidIntervals`, `pointInSolidColumn`, `layerSurfaceAt`, `nearestBoundaries`, `sweepBoundaries`, `bearingFace`, `regionBoundaryLoop`, `FaceOrigin`, `FaceId`, `LayerSurface`, `IntervalBound`, `SolidInterval`, `FootprintCylinder`, `BoundaryContact`, `BoundarySweep`, `FootprintDisc`, `BearingFace`, `BoundaryLoopVertex` in code (not only in a comment).
   - Uses a query: keep the include. If it also calls `pointInPlanShape`, `pointInOrOnPlanShape`, `pointInRegionFootprint`, `pointInCircle`, `pointInWall`, `pointInPolygon` or `distancePointToSegment`, add `#include "src/unbound/world/plan_shape.hpp"`.
   - Uses no query: replace the include by `plan_shape.hpp` when it calls one of those seven functions, otherwise delete it. If the file then lacks a name it got through `volume_sample.hpp` (`GameMap`, `Region`, units), add that name's own header.
2. *Deps.* Remove the forwarder entry. Add `//src/unbound/world:volume_sample` when a file of `T` includes `volume_sample.hpp`. Add `//src/unbound/world:map_data` when a file of `T` includes one of `:map_data`'s nine headers. Keep the list sorted as the file has it.
3. *No include at all.* When no file of `T` includes a header of either target but the build needs one (a type named through another header), add `//src/unbound/world:map_data`; its allowlist line reads `//pkg:T -> //src/unbound/world:map_data  # used without include: <Type> at <file>:<line>`. The two existing lines are rewritten this way.

No edge between modules is new or removed: every package here keeps its `world` dependency in `scripts/dependency_rules.txt`.

### Public API sketch

None. No declaration changes.

### Blast radius

No header is edited. Expected size: 7 BUILD files (58 entries), 3 test files (one include line each), the allowlist; 7 packages. That is over the three-module limit; the change per package is the same mechanical rule, and each package's BUILD file builds on its own. About 60 coder turns.

### Derived data

None: no computed value changes. Kernel hashes, baked maps and the snapshot version are untouched.

## Acceptance criteria

- `bazel query 'kind(rule, rdeps(//src/unbound/net/... + //src/unbound/sync/... + //src/unbound/client/... + //src/unbound/server/... + //src/unbound/serve/... + //src/unbound/session/... + //src/unbound/ui/..., //src/unbound/world:world, 1))'` prints only `//src/unbound/world:world`.
- `grep -rn volume_sample.hpp src/unbound/net src/unbound/sync src/unbound/client src/unbound/server src/unbound/serve src/unbound/session src/unbound/ui` prints nothing, or the commit message names the query each remaining file uses.
- `grep -n 'world:world' scripts/unused_deps_allow.txt` shows no line of these seven packages.
- `python3 scripts/unused_deps.py --check` passes.
- The diff of every `.cc`, `.cpp` and `.hpp` file is `#include` lines only.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No behaviour changes and no public declaration changes, so there is nothing new to test.
The tester confirms the suite passes with no assertion edited, and adds no test of the target graph.

## Playtest steps

None.

## Sequencing

One or two packages per commit, each building and passing on its own, libraries before their users:

1. `net`, `sync`
2. `client`
3. `server`, `serve`
4. `session`
5. `ui`

Can run in parallel with `world-migrate-sim`, `world-migrate-render` and `world-migrate-app` (disjoint BUILD files); a shared edit of `scripts/unused_deps_allow.txt` merges line by line.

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
