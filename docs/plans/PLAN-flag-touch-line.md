# PLAN-flag-touch-line: no flag grab, return or capture through geometry

Status: ready
Pair: normal
Backlog source: docs/backlog/fix-bug-flag-grabable-throug-floor.md:
> currently, flag can be grapped through the floor, see the route used in the raindance_t1 video (/ai/unbound/generated/advent/02/raindance_t1.ubreplay)
>
> desired state: if there is gemoetry between the grapping player and the flag, they cannot grab the flag (neither form the field nor the stand); note that it is explicityl geometry, so that an opponent standing on the flagstand cannot deny a grab by their pure presence.

Developer decision (this session): the advent 02 "Grab a flag" section is re-recorded after this change. The sim change is accepted even though it breaks that video's route and edit list.
Concept sources: guidance/unbound - weapons - public summary.csv row `general,"... flag grabbing/retrieval is done with arm ..."` (the arm rule is unchanged). No deviation or under-playtest file touches flag touches.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A flag is taken only by a player who could actually reach it. Terrain, region solids and map structures between the player and the flag pole block a grab, a return and a capture. Players, deployables, rounds and flags never block. The touch cylinder (1.5 m radius, ±3 m) alone reaches through any floor thinner than 3 m, and the shipped raindance_t1 route grabs the enemy flag from under its 1 m stand deck.

## Scope

- In:
  - A new leaf `src/unbound/physics/flag_line.hpp/.cpp` with `flagLineClear`, the geometry-only line test.
  - `resolveFlagTouches` takes the map, and every one of its touch tests (capture, grab, return; home, dropped and flying flags) also needs `flagLineClear`.
  - The `stepWorld` call site and the existing `flag_step_test` call sites follow the new signature.
  - `routes/raindance_t1.json` is re-searched under the new rule, so `//:smoke`'s raindance route test (`tools/scene_replay/scene_replay_route_smoke_test.cc:128`, grab then capture) stays green.
- Out:
  - The touch cylinder itself (`kinematics/flag.hpp` `flagTouches`, `k_flag_grab_radius_mm`, `k_flag_grab_half_height_mm`) is unchanged.
  - The flag-reach animation (`animation/arm_reach.hpp`), the route search's access-fan survey (still floods from the touch cylinder), and bot steering are unchanged.
  - The advent 02 re-record is a follow-up.

## Current state

- **Touch test.** `unbound/kinematics/flag.hpp:67-79` `flagTouches(flag, agent_position)`: horizontal distance <= `k_flag_grab_radius_mm` (1500 mm) and |dz| <= `k_flag_grab_half_height_mm` (3000 mm) between `flag.live.position` (the pole base) and the agent's `live.body.position`.
  - That position is the FEET: `physics/melee_line.cpp` and `laser_ray.hpp` build the capsule from feet + radius. The "capsule centre" wording in `flag.hpp:67` and `game/flag.hpp:69` is wrong; see follow-ups.
  - Nothing tests geometry.
- **Touch resolution.** `src/unbound/physics/flag_step.hpp:110-147` / `flag_step.cpp:276-370`: `void resolveFlagTouches(WorldState* next, WorldStepEvents* events_out)`.
  - It calls `flagTouches` three times: capture at `:294` (own flag k_home), grab at `:323`, and return at `:359`.
  - Its only production caller is `world_step.cpp:792` inside `stepWorld(prev, input, map, …)`, which has `map`.
  - `flag_step_test.cc` calls it at 45 sites.
  - It is in `//src/unbound/physics:sim` (header `flag_step.hpp`; 347 dependents).
- **Client.** Client prediction runs the same `stepWorld` with its map (`client/game_client.cpp:77`, `:254`), so it uses the same predicate with no extra work.
- **Precedent.** `physics/melee_line.hpp` `meleeLineClear`: a line between the two capsule cores marched with `clearanceAlong(map, o, dir, len, k_melee_line_step_mm = 25, 0)` (`world/jet_clearance.hpp:18-43`). Terrain, regions and map structures block; deployables, agents, flags and rounds never do. 25 mm is below the thinnest shipped structure (28 mm).
- **Flag geometry.** `unbound/game/flag.hpp`: `k_flag_pole_height_mm` = 3000, `k_flag_pole_radius_mm` = 40. The stand disc and socket are visual only, not solid (`:61-67`).
- **Measured** (probe flaggrab-1, `generated/probe/flaggrab-1/`, BASE `d9ec7f7d`, rule exactly as in Design; sanity: production `flagTouches` holds at every recorded grab):
  - raindance_t1 route grab: feet 2984 mm below the base, horizontal 955 mm. The base column is solid from 1000 mm below the base up to it (the deck). The line hits solid at 575 mm of its 1850 mm, so it is blocked.
  - katabatic_ta, dangerous_crossing_t2 and arx_novena_ta route grabs: clear (dz +282, +168 and +2457 mm).
  - Stand sweep on all four maps, both stands, all three suits, feet at dz ∈ {-500, 0, +1000, +2500} mm from the base and 97 points within 1450 mm horizontally: 1940 capsule-free positions per map, 0 blocked.
  - Run time 0.4 s.

## Design

### New leaf `src/unbound/physics/flag_line.hpp/.cpp`

New target `//src/unbound/physics:flag_line`, deps:
- `//src/unbound/world:jet_clearance`, `//src/unbound/world:map_data`;
- `//unbound/common:units`, `//unbound/common:vec3`;
- `//unbound/game:flag`;
- `//unbound/kinematics:suit`;
- `//unbound/state:agent`.

These are the edges `:melee_line` already has, plus `game:flag`. `physics -> game` is allowed (`:sim` already includes `game/flag.hpp`).

```cpp
namespace unbound {

/// \brief Spacing of the solid samples along a flag line: k_melee_line_step_mm's value (25 mm,
///   below the thinnest shipped map structure, 28 mm).
inline constexpr double k_flag_line_step_mm = 25.0;

/// \brief How far above the flag's base the pole segment of a flag line starts (100 mm), so a
///   flag resting on a surface never reads that surface as cover.
inline constexpr double k_flag_line_base_lift_mm = 100.0;

/// \brief Whether `agent` reaches a flag whose pole base is at `flag_base` without terrain, a
///   region solid or a map structure in between.
/// \pre The agent's suit is valid; every layer height of `map` is finite.
/// \detail In double millimetres. With `r` and `s` the radius and segment length of
///   suitCapsule(agent.spawn.suit_type) and `f` = agent.live.body.position (the feet), the agent's
///   core is the vertical segment at f.x, f.y from f.z + r to f.z + r + s. The pole is the vertical
///   segment at flag_base.x, flag_base.y from flag_base.z + k_flag_line_base_lift_mm to
///   flag_base.z + k_flag_pole_height_mm. The line runs from the core point `o` to the pole point
///   `q`: core top to pole bottom when the core lies wholly below the pole; core bottom to pole
///   top when it lies wholly above; otherwise both at the middle height of the two segments'
///   z overlap (a horizontal line). With d = |q - o|: d < 1 mm is clear; otherwise the result is
///   `!clearanceAlong(map, o, (q - o) / d, d, k_flag_line_step_mm, 0).hit`. Solid columns and map
///   structures block; agents, deployables, flags and rounds never do (they are not in the map).
///   A solid thinner than the step can be missed; none is shipped. Pure; safe from several
///   threads.
[[nodiscard]] bool flagLineClear(GameMap const& map, PlayerState const& agent,
                                 Vec3Point<ExactLength> const& flag_base);

}  // namespace unbound
```

### `resolveFlagTouches`

New signature: `void resolveFlagTouches(GameMap const& map, WorldState* next, WorldStepEvents* events_out);`.

- **Rule.** In every place the function tests `flagTouches(flag, agent.live.body.position)` (capture, grab, return), the condition becomes `flagTouches(…) && flagLineClear(map, agent, flag.live.position)`. Evaluate `flagTouches` first so the march only runs inside the cylinder.
- **Doxygen.** In the `\brief` of `flag_step.hpp:110-147`, every "touching (`flagTouches`)" becomes "touching (`flagTouches`) with a clear line (`flagLineClear(map, agent, flag.live.position)`)". Add the sentence: "Other agents, deployables and rounds never block a touch."
- **Call site.** `world_step.cpp:792` becomes `resolveFlagTouches(map, &next, events_out);`.
- **BUILD.** `:sim` gains `":flag_line"`.
- **Existing tests.** The 45 calls in `flag_step_test.cc` pass that test file's `flatFloor()` map. A test whose expectation changes because a line is now blocked is listed in the coder's report under "Tests I rewrote or deleted". None is expected: the fixtures put flags and agents on an open floor.

### Route re-search

After the rule is in, run from the repo root (180-488 s with 16 jobs, `docs/status/maps.md`):

```sh
bazel run //tools/route_search:route_search -- --map raindance_t1 --out "$PWD/routes/raindance_t1.json"
```

Commit the rewritten `routes/raindance_t1.json` in the same commit as the rule, so `//:smoke` never sees the old route under the new rule. The other three routes' grabs are clear under the rule (probe), so they are not re-searched.

### Derived data

| Data | Effect | Handling |
|---|---|---|
| `k_kernel_identity_hash` (`physics/kernel_identity_test.cc:64`) | Expected unchanged: its scenario's grab and capture are on an open flat floor (`:174-211`). | In scope. If the test fails, stop and report; do not re-pin. |
| Snapshot format, replay format | No serialized field changes. | Nothing to do. |
| `routes/raindance_t1.json` | Its grab is blocked. | Re-searched in step 2. |
| Other `routes/*.json` | Grabs clear (probe). | Unchanged. |
| Advent 02 `feature.sh` raindance capture (track `feature_raindance_t1.track`, `feature_edit.json`, `generated/advent/02/raindance_t1.ubreplay`) | Invalid. `feature.sh` stops on the digest check. | Out of scope: follow-up re-record (developer decision). |
| Recorded replays (`replays/`) | They replay recorded worlds; nothing is re-simulated. | Unaffected. |

### Blast radius

| Changed file | Target | Dependents | Edit |
|---|---|---|---|
| `physics/flag_line.hpp/.cpp`, `physics/BUILD.bazel` | `//src/unbound/physics:flag_line` (new) | 0 | new leaf |
| `physics/flag_step.hpp/.cpp`, `physics/world_step.cpp` | `//src/unbound/physics:sim` | 347 | one parameter, three conditions |
| `physics/flag_step_test.cc` | test | — | 45 call sites, mechanical |
| `routes/raindance_t1.json` | `//routes:route_files` | smoke | regenerated |

- Size: 7 files in one module (physics) plus one data file; about 40-60 coder turns plus one route-search run.
- The 347-dependent header edit is one parameter, done in a step of its own together with the route file it forces.

No wire, config, key or HUD change. STATUS impact (orchestrator): `docs/status/combat.md`'s flag bullet gains "a touch needs a clear line through the map (`physics/flag_line.hpp`)".

## Acceptance criteria

1. `flagLineClear` exists as sketched. `resolveFlagTouches` takes the map, and each of its three touch tests requires `flagLineClear` (read in `flag_step.cpp`).
2. Grab, return and capture are each refused with a map structure slab between the agent's core and the pole, while the touch cylinder holds. Each is allowed with the slab removed. This holds for every suit.
3. An enemy agent standing on the stand, or a deployable between agent and flag, never blocks a grab.
4. A flying flag behind a structure wall inside the touch cylinder is not caught.
5. `physics/kernel_identity_test` passes with its current hash.
6. `routes/raindance_t1.json` is re-searched under the new rule. `//:smoke`, including `SceneReplayRouteSmoke.RaindanceRouteGrabsAndCaptures` and the other route smokes, is green.
7. `tools/run_tests.sh`, `unused_deps`, `dependency-graph` and `check_docs_refs` are green.

## Test contract

`flagLineClear(map, agent, flag_base)`:
- **Open floor.** Flat floor map, flag base on the floor, agent feet on the floor at any horizontal distance within the touch radius: clear. Every suit.
- **Pole lift.** A flag base exactly on a solid surface: clear (the line starts above the lift).
- **Slab.** A structure slab above the agent and below the flag (agent core wholly below the pole): blocked. The same slab moved aside: clear.
- **Wall.** A structure wall between agent and pole at overlapping heights (horizontal line): blocked. A wall beside the line but not across it: clear.
- **Above the pole.** Agent core wholly above the pole top, with open air between: clear; with a slab between: blocked.
- **On the axis.** Agent on the pole's axis with overlapping heights (d < 1 mm): clear.
- **Terrain.** A terrain ridge between agent and flag on a layered map: blocked.
- **Do not test.** The step or lift values themselves, and hit distances.

`resolveFlagTouches(map, next, events)`:
- **Blocked by a slab.** For each of capture, grab (k_home, k_dropped, k_flying) and return, with a slab between: no event and no state change. Without the slab: the event as today.
- **No blocking by presence.** A second agent (an enemy on the stand, inside the line) does not block. A deployable on the line does not block.
- **Smoke.** Flat floor plus a 1 m structure deck. The flag stand is on the deck, the agent's feet are 2.9 m below the base within 1 m horizontally (inside the touch cylinder), and `stepWorld` runs 10 ticks with the agent standing: no `k_grabbed`. With the agent on the deck beside the flag: `k_grabbed` on the first tick.

## Playtest steps

P-WPN-94 (flag touch needs a clear line). `./play --host`, map raindance_t1, CTF, any suit:
1. Go under the enemy stand's deck, directly below the flag, and jet up against the deck's underside. The flag is not taken, and no "flag taken" line appears.
   - Wrong: the flag is grabbed through the deck.
2. Land on the deck beside the flag: grabbed at once.
3. With a bot or second client standing on the stand, run through it: still grabbed.
4. Drop your own team's flag (die carrying it near a wall), then touch it from the other side of a thin wall: no return. Touch it in the open: returned.

## Sequencing

1. **Leaf.** `physics/flag_line.hpp/.cpp` and the `cc_library` `flag_line` in `physics/BUILD.bazel`. Commit. Nothing uses it yet.
2. **Rule and route.**
   - The `resolveFlagTouches` signature, Doxygen and three conditions; `world_step.cpp:792`; `":flag_line"` in `:sim`'s deps; the 45 `flag_step_test.cc` call sites.
   - Build and run `physics/...` tests, then run the route search above and confirm `bazel test //tools/scene_replay:scene_replay_route_smoke_test` passes on the new `routes/raindance_t1.json`.
   - Commit everything together (347 dependents; this step alone touches the shared header).
   - If the search finds no capturing route, stop and report: do not commit the rule without a green smoke.

## Out of scope / follow-ups

- Re-record the advent 02 "Grab a flag" raindance clip: new `routes/raindance_t1.json` capture, `feature_raindance_t1.track`, `feature_edit.json` cut times, stills 185-300 (`tools/capture/advent/02/README.md`). It belongs to the advent runway (`PLAN-RUNWAY-advent-videos.md`) after this plan merges.
- The route search survey's access fan floods from the touch cylinder without the line rule. A gate it reports under a deck may be unreachable; the search's rollouts already obey the rule, so only seeds are affected.
- Doc nit: `kinematics/flag.hpp:67` and `game/flag.hpp:69` call `live.body.position` the capsule centre; it is the feet.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, `\pre` and the input classes.
- [x] Every number has a source: step 25 mm = melee step; lift 100 mm (engineering, below every probe margin); pole height from `game/flag.hpp`.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premise probed: flaggrab-1, BASE `d9ec7f7d`, sanity passed, no fixes. The +1 between run ticks and stored grab ticks is the same on all maps and feeds no number here.
- [x] Derived data is listed with scope.
- [x] P-WPN-94 is free; no "with tests" in coder steps.
- [x] No dependency edge violates MAP.md; one shared predicate for server and client prediction (same `stepWorld`).
- [x] Blast radius is filled in; the shared-header edit is a step of its own.
- [x] Simulation invariants hold: pure, deterministic, no serialized field; double maths as in `meleeLineClear`.
- [x] Acceptance holds for every suit (rule built from `suitCapsule`; sweep covered all three).
- [x] Open questions are empty.
