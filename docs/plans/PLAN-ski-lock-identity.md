# PLAN-ski-lock-identity: a second pinned hash over a ski lock on a stacked map

Status: ready
Pair: low
Backlog source: none (developer request: extend the kernel identity with a stacked-map ski lock); closes items (b) and (c) of `docs/issues/low-26-09-27-02-kernel-identity-scenario-gaps.md`
Concept sources: none (a test scenario; no game behaviour changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The kernel identity hash is what tells an exact refactor from a behaviour change, but its scenario runs on a flat floor with one structure in a clamped session: no lock ever forms, and no layer above the ground, no region and no bounded pair is ever queried.
So a change to the ski lock rules, to `solidIntervals` with regions or to the plan-shape tests leaves the hash unchanged.
This plan adds a second scenario with its own pinned hash: three suits lock onto a region wall standing on a bounded slab, ride, climb, descend onto the lock line, jump off and fall into a shaft.

## Scope

- In: a second scenario and a second constant, `k_ski_lock_identity_hash`, in `src/unbound/physics/kernel_identity_test.cc`, with one test that asserts the scenario's observation flags and the hash and one that asserts reproducibility.
- In: the file's header comment and the BUILD comment say that both hashes follow the same edit rule.
- Out: `k_kernel_identity_hash` and its scenario; they do not change by one character.
- Out: any change outside `kernel_identity_test.cc` and its BUILD stanza. No sim, header or fixture change; the map is built inside the test file.
- Out (follow-ups): item (a) of issue 26-09-27-02 and issue 26-10-25-09 (attached rope) stay open.

## Current state

- `src/unbound/physics/kernel_identity_test.cc`: `makeScenarioMap()` is `flatFloor()` plus one box and two flag stands; `makeInitialWorld` sets only `w.rules.slice = Slice{}`; `run()` folds `serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_loadouts)` of every tick into FNV-1a 64 (`k_fnv_offset_basis`, `k_fnv_prime`, `foldFnv1a`). `k_kernel_identity_hash = 0xa1e0ff80cac346f6`. Line 443 links `ISSUE 26-09-27-02`.
- Issue 26-09-27-02: (b) "never reaches the bearing-fade band, a costed lock or a jump from a ski lock"; (c) "No lock ever forms ... Done when an unclamped agent in the scenario opens a lock on a steep face (view along it, ski and forward-engaged attach held), rides, steers and jumps off it."
- `src/unbound/physics/BUILD.bazel:1149`: `kernel_identity_test`, Linux only, deps `:sim`, `:types`, `sync:serialization`, `testing:map_fixtures`, `testing:net_test_util`, `//src/unbound/world` and the common, game, kinematics, state and structure targets its includes need.
- The pieces the scenario is built from, all in `src/unbound/physics/ski_step_test.cc`:
  - `slabWithRegionWall()` (line 2388): floor 0, slab layers 3000 and 4000 mm, a solid `k_wall` region, `k_layer_offset` on layer 2, 0 to 8000 mm, half width 200 mm, its face at x = 6000 mm.
  - `SkiLockFloorSmokeTest` (line 2553): through `stepWorld` with `world.rules.constraint = freeHeading()`, a body at `x = face - radius - layer` with ski and attach held and `view_yaw = 16384` (along +y) locks on the first tick, for every suit.
  - `steered()` (line 1447): with the view along +y and the wall on +x, `move_right` steers toward the face (climb), `move_left` away (descend).
  - `Trace` (line 613): a tick is in the fade band when it starts with `skiSurface(...).distance` strictly between `k_ski_layer` and `k_ski_layer + k_ski_layer_ramp`.
- `physics/ski_field.hpp`: `skiSurface`, `skiUp`, `isSkiLockFace`, `skiLockMinHeight(radius)`, `skiLockBoardClearance(map, feet, normal, radius)`. `physics/constants.hpp`: `k_ski_layer`, `k_ski_layer_ramp`.
- `MapLayer::pair_bounded` (`world/map_data.hpp`): on an odd layer with a layer above, the slab exists only inside the pair's solid `k_layer_gap` regions with that `base_layer`.

## Design

Everything is added to `kernel_identity_test.cc`, below the existing scenario, reusing `foldFnv1a` and the FNV constants. No name of the existing scenario changes.

**Map** (`makeSkiLockMap()`): 81 x 81 samples, 2000 mm apart (160 m square), through `map_fixtures_detail::initExtent` and `buildLayer`.
- Layers: flat at 0, 3000 and 4000 mm; `layers[1].pair_bounded = true`.
- Footprint: solid `k_polygon`, `k_layer_gap`, `base_layer` 1, four `region_points` (-30 000, -78 000), (40 000, -78 000), (40 000, 78 000), (-30 000, 78 000).
- Wall: solid `k_wall`, `k_layer_offset`, `base_layer` 2, `z_min_mm` 0, `z_max_mm` 8000, `half_width_mm` 200, from (6200, -76 000) to (6200, 76 000). Its -x face is at x = 6000 mm.
- Shafts: per lane one void `k_circle`, `k_layer_gap`, `base_layer` 1, centre (1000, lane + 35 000), radius 3000.
- `buildRegionIndex(&map)` last.

**Agents**: one per suit, light, medium, heavy, `agent_id` 0, 1, 2, lanes y = -70 000, -20 000, 30 000 mm. Each is a default `PlayerState` with suit, the suit's full armor and energy, position `(6000 - radius - k_ski_layer - k_ski_layer_ramp / 2, lane, 4000 + skiLockMinHeight(radius) + 800)` rounded to whole mm, `prev_position` equal to it, velocity (0, 8000, 0) mm/s. `world.rules.constraint = freeHeading()`; nothing else in `WorldState` is set.

**Script**, the same for every agent, `controls.tick = tickFromNanos((t + 1) * k_physics_tick_ns)`, `ski_held` on every tick:

| Ticks | attach | view_yaw | Extra |
|---|---|---|---|
| 0 to 9 | held | 0 (into the wall) | |
| 10 to 109 | held | 16384 (along +y) | |
| 110 to 159 | held | 16384 | `move_right` (climb) |
| 160 to 259 | held | 16384 | `move_left` (descend) |
| 260 to 349 | held | 16384 | |
| 350 | held | 16384 | `intents.jump_pressed` |
| 351 to 449 | released | 32768 (along -x) | |

450 ticks. Inputs are keyed by `agent_id`, as the existing `run()` does, and each tick's serialized state is folded with the same sections.

**Observation flags**, per suit, asserted before the hash (so a scenario that stops doing its job fails by name, not by hash):

| Flag | True when |
|---|---|
| gate refused | on ticks 0 to 9 the agent is never `ski_locked`, and on at least one of them `skiSurface` at the tick's start finds a face with `isSkiLockFace` |
| locked | some tick ends `ski_locked` |
| fade band | some tick starts with the surface distance strictly inside (`k_ski_layer`, `k_ski_layer + k_ski_layer_ramp`) |
| costed lock | some tick ends locked with less energy than it started |
| climbed | z after tick 159 is more than 100 mm above z after tick 109 |
| on the line | some locked tick ends with `skiLockBoardClearance(map, feet, ski_normal, radius)` below 1 mm |
| jumped off | tick 350 starts locked, ends unlocked, and its velocity x dropped by more than 500 mm/s |
| skied after | some tick after 350 ends `skiing` and not `ski_locked` |
| in the shaft | some tick after 350 ends with z below 3999 mm |

Also asserted: all three agents are alive at the end.

**Probe.** This scenario was run through `stepWorld` on a scratch tree: `generated/probe/ski-lock-identity-2/` (in the main checkout), `BASE` b46169d4028307e7df9f6a4d0d0c329289062e8f, sanity passed (first-tick lock for every suit as `SkiLockFloorSmokeTest` asserts; two runs hash equal).
- Every flag above held for all three suits.
- First locked tick 10; locked through tick 349; first tick on the line 265; z after the descent equals the line (4212, 4354, 4495 mm against lines 4212.1, 4353.6, 4495.0).
- Lateral travel 33.1 to 33.4 m per agent; the closest two agents ever came is 50.0 m.
- Hash at that base: `0x6bca4e3d11a5492a`.
Round 1 (`generated/probe/ski-lock-identity-1/`) started 700 mm higher with a 300-tick lock and never reached the line; that is why the start is `+ 800` and the descent runs to tick 259.
`probe.patch` in the round 2 directory holds a working implementation of the map, the script and the flags as a standalone test; the coder may take the code from it.

**The pinned value.** The coder pins the hash the finished test prints. It is expected to be `0x6bca4e3d11a5492a`. If it differs, first check the scenario against the tables above; if the scenario is exact, a commit on `main` since the probe's base changed sim behaviour or the snapshot layout, and the commit message names that commit.

**Comments.** The file header says the file holds two scenarios and that the edit rule (only a plan that intends a sim change or a snapshot layout change edits a hash, naming it in its commit message) covers both constants. The `ISSUE 26-09-27-02` link at the first test stays (item (a) is open).

No dependency edge between modules is new: `physics` tests already depend on `world`, `sync`, `testing`, `kinematics`, `state` and `common`.

### Public API sketch

None. No header changes; the scenario is test-local.

### Blast radius

`kernel_identity_test.cc` and `physics/BUILD.bazel` (the test's `deps` gain the targets of the newly included headers: `ski_field.hpp` and `constants.hpp` are in `:sim` / `:types`; add `//unbound/kinematics:suit`, `//unbound/state:rules` and `//unbound/common:vec3` if the includes need them). The test target has no dependents. Two files, one module, about 30 coder turns.

### Derived data

- `k_kernel_identity_hash`: unchanged; the existing test must pass untouched.
- A new pinned value, `k_ski_lock_identity_hash`. STATUS's "Kernel identity" line names the first hash and gets the second (orchestrator, at merge).
- Issue 26-09-27-02: items (b) and (c) are done by this plan, (a) stays; the orchestrator ticks them at merge. The coder does not delete the issue file or its code link.
- Baked maps, snapshot version: untouched.

## Acceptance criteria

- `git diff` of `kernel_identity_test.cc` shows no changed or removed line in the existing scenario, its helpers, `k_kernel_identity_hash` or the two existing tests; the header comment is the only edited existing text.
- A test `KernelIdentityTest.SkiLockScenarioHashMatchesCommittedHash` asserts, for each of the three suits, the nine flags of the table and that the agent is alive, then `EXPECT_EQ(hash, k_ski_lock_identity_hash)` with the computed hash printed on failure, as the existing test does.
- A test `KernelIdentityTest.SkiLockScenarioHashIsReproducible` asserts two runs give the same hash.
- The map, the starts and the script match the Design tables number for number.
- `k_ski_lock_identity_hash` is `0x6bca4e3d11a5492a`, or the commit message names the commit on `main` that moved it.
- `bazel test //src/unbound/physics:kernel_identity_test` passes; `tools/run_tests.sh` and the three merge-gate scripts pass.
- No file outside `src/unbound/physics/kernel_identity_test.cc` and `src/unbound/physics/BUILD.bazel` changes.

## Test contract

The deliverable is itself a test, written by the coder from the tables above; there is no public function to test.
The tester adds nothing and checks two things by reading: every flag is asserted for every suit (light, medium, heavy), and no flag's condition was weakened relative to the table.
Not to assert anywhere: per-tick positions, the lock tick numbers, the travel distances or the energy values reported under "Probe"; they are what the hash is for.

## Playtest steps

None. Nothing a player can see changes.

## Sequencing

1. Add the map builder, the agent starts, the script, the flag collection and the two tests to `kernel_identity_test.cc` with `k_ski_lock_identity_hash = 0`; add the BUILD deps. The file builds; the new hash test fails and prints the computed value, the flags pass.
2. Pin the printed value; update the header comment and the BUILD comment.

Step 1 does not leave the test green, so the two steps are one commit.
Can run in parallel with any plan that does not edit `kernel_identity_test.cc`.
It should merge before `PLAN-world-data-query-split`: that plan moves the plan-shape tests and names the kernel identity as a check, and only this scenario exercises them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real: no API.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
