# PLAN-tutorial-dims: measure the course's physics dimensions with the real step()

Status: ready
Pair: low (one new tool directory, every decision below; no sim, wire, map or threading change) — developer decides
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md ("dimensions must be derived from physics"; Leg B "distance between A and B is such that it is barely reachable by all armors when they perform a disc jump from A and burn all their jet (i.e., jump impulse + small disc boost + jet up-forward until apex)"; "The hight of the vulcano and belt around it also depends on some physics calculations.")
Concept sources: guidance/unbound - movement.csv and unbound - numbers - armors.csv are the physics the probes run (through `step()`, never re-implemented); no row is changed. Series: plan 2 of 8 (see PLAN-tutorial-module).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The new tutorial map's key distances must come from the game's physics, not from guesses:
- the A to B disc-jump gap (which also sets the side of the A-B-C-D square);
- the volcano rim height (taller than any suit can jet up);
- the crater spiral's step height (low enough for every suit to jet up).

This plan builds a deterministic, headless probe tool. It flies scripted manoeuvres for each suit through the real `GameServer::tick()` and prints the reaches and climbs as JSON. The same runner is the library PLAN-tutorial-map-east's map tests call to prove every leg is passable for every suit on the baked map.

## Scope

- In: `tools/course_dims/` with a `:maneuvers` library (probe map, manoeuvre runner, platform-flight and climb probes, the per-suit search, JSON), a `course_dims` binary that prints the JSON for light, medium and heavy, and `maneuvers_test`.
- Out:
  - Any map, tutorial or physics change.
  - Deriving map numbers (margins, square side, map size); PLAN-tutorial-map-east does that from this tool's output.
  - Wall-ride, bowl, rubber-bounce and grapple probes. Those are verified on the baked map by PLAN-tutorial-map-east with `runManeuver`, because they depend on the geometry being built.

## Current state

- `GameServer` (`src/unbound/server/game_server.hpp`):
  - constructor `GameServer(GameMap, Slice, std::size_t history_capacity)`;
  - `setConstraint(freeHeading())`, `resetAgent(id, PlayerState)` (also adds an id), `setInput(id, PlayerInputState)`, `tick()`, `state()`.
  - The tutorial director's tests drive it this way (`src/unbound/app/tutorial_director_test.cc`, `tutorial_boss_test.cc`).
- Spawn bodies: `makeSpawnStateOnSurface(x, y, surface_z, loadout, hold)` puts the feet at `surface_z + k_spawn_height_above_ground_mm`. Today this is in `app/session.hpp`; PLAN-tutorial-module moves it to `src/unbound/rules/spawn_state.hpp`, so include whichever exists when this plan lands. Both plans may run in parallel; if the module plan has landed, use `rules:spawn_state`.
- Maps in code: `world/viewer_stage.cpp` builds a `GameMap` with one height layer plus a `StructurePrimitive` and calls `buildRegionIndex(&map)`. A layer is `MapLayer{grid_width, grid_height, heights_m, normals_xyz_m}` on a grid centred on the origin (`testing/map_fixtures.hpp` `map_fixtures_detail::buildLayer` shows the indexing).
- Controls (`unbound/state/controls.hpp`):
  - `PlayerControls{move_forward, jet_held, thrust_z, fire_held, view_yaw, view_pitch, aim_target}`;
  - `PlayerIntents{jump_pressed, fire_pressed}`.
  - Heading +x is `view_yaw` 0 (`yawToQuantum(atan2(dy, dx))`, `unbound/common/angle.hpp`).
  - Jet: a press needs 200 ms of energy, then a running burn goes to 0, so holding jet longer than the pool lasts is the same as "burn all their jet".
- Loadout validity: `capacityHolds` / `validateLoadout` (`unbound/game/loadout.hpp`). `{k_melee, k_disc_launcher_s, k_none, k_none, k_none, k_none}` is valid for every suit (one small weapon in position 1 fits each suit's cumulative capacity).
- Similar tools: `tools/info_stats` (prints game tables as JSON) and `tools/arm_layout` (deterministic search binary). Both have their own lines in `scripts/dependency_rules.txt`.

## Design

### Files and dependencies

`tools/course_dims/BUILD.bazel`:
- `cc_library :maneuvers` (`testonly = True`; `maneuvers.hpp`, `maneuvers.cpp`). Deps: `//src/unbound/server:game_server`, the spawn-state target, `//src/unbound/world`, `//unbound/structure`, `//unbound/state:{agent,controls,world}`, `//unbound/common:{suit,units,vec3,weapon,angle}`, `//unbound/game:loadout`, `//unbound/kinematics:tuning`.
- `cc_binary :course_dims` (`testonly = True`, `course_dims.cpp`: prints `dimsJson(measureAll(probeMap()))` + newline to stdout, exit 0).
- `cc_test :maneuvers_test` (`size = "medium"`).

Add these rules lines (package `tools/course_dims`) in a block commented `# Headless physics probes for map dimensions (the tutorial's disc-jump gap and jet climbs).`:
`tools/course_dims -> server`, `-> rules` (only if the spawn helper is in rules when this lands; else `-> app`), `-> world`, `-> structure`, `-> state`, `-> game`, `-> kinematics`.
Namespace: `unbound::course_dims`.

### Probe map (constants in `maneuvers.hpp`, engineering choices)

- Flat terrain at z = 0: one layer of 201 x 201 samples, 10 m apart (2 km square centred on the origin), normals +z.
- One box structure, the take-off platform:
  - centre (-50 m, 0, 50 m), half extents (50, 50, 50) m, yaw 0;
  - top `k_platform_top_mm` = 100000 (high enough that no ground effect or terrain touches a flight over the gap);
  - east edge at x = `k_platform_edge_x_mm` = 0.
- Take-off feet: (`-k_takeoff_setback_mm`, 0, `k_platform_top_mm`), setback 2000 mm, so the disc can hit the platform behind the feet.
- Climb spot: feet (`k_climb_spot_x_mm` = 500000, 0, 0), far from the platform.

### Runner

`runManeuver(map, maneuver)` drives one agent (id 0, team 0, spawn hold 0) on a fresh `GameServer(map, Slice{}, 64)` with `setConstraint(freeHeading())`:
1. Spawn it with `makeSpawnStateOnSurface(feet.x, feet.y, feet.z - k_spawn_height_above_ground_mm, Loadout{suit, weapons}, 0 ns)`, so the feet start exactly at `feet`.
2. Settle: up to `k_settle_ticks` (100) ticks of default input with `view_yaw = yaw` until the body is `grounded`. Then sample tick 0 is recorded.
3. Run `max_ticks` manoeuvre ticks. On tick t:
   - `jump_pressed` iff t == plan.jump_tick;
   - `jet_held` iff t >= plan.jump_tick, with `thrust_z = plan.thrust_z`;
   - `move_forward = plan.forward`;
   - `view_yaw = yaw`, `view_pitch` 0;
   - if plan.disc and t == plan.fire_tick: `fire_pressed`, `fire_held` and `aim_target` = the point `aim_behind_mm` behind tick 0's feet along the heading, at tick 0's feet z.
4. One `Sample` is recorded per manoeuvre tick (after that tick's `tick()`), plus tick 0.
5. A run ends early when the agent has no body (death).

### Platform flight

`flyFromPlatform(map, suit, plan)` runs the take-off manoeuvre (yaw 0, weapons `k_probe_weapons`, max `k_max_flight_ticks` = 3000) and reads the samples:
- The flight ends at the first sample after `jump_tick` whose feet z < `k_platform_top_mm`, or which is grounded with x < `k_platform_edge_x_mm` (landed back on the platform), or at the last sample.
- `reach_mm` = max(0, x of the last sample before the end whose z >= top), measured from the edge (x = 0).
- `apex_gain_mm` = max feet z over the flight - top.
- `flight_ticks` = end sample index - jump_tick.

### Per-suit search

`measureSuit(map, suit)`:
- `disc_jump`: the best of `flyFromPlatform` with `disc = true`, `fire_tick` 0, `jump_tick` in {0, 2, 4, 6, 8, 10}, `aim_behind_mm` in {0, 500, 1000, 1500} (24 runs, iterated jump_tick-major then aim ascending). Best = largest `reach_mm`; ties keep the earlier run. `disc_plan` is that run's plan.
- `jump_jet`: `flyFromPlatform` with `disc = false`, `jump_tick` 0.
- `jet_climb_mm`: `runManeuver` at the climb spot with plan {disc false, jump_tick 0, thrust_z 1, forward false}, max ticks 3000. The result is max feet z - start feet z over all samples.

`thrust_z` is 1 and `forward` true unless stated. "Jet up-forward until apex" in the draft is "hold forward + up jet from the jump on"; the pool empties before the apex, so stopping at the apex changes nothing.

### Determinism and cost

There is no RNG. The same inputs give identical results (the sim is deterministic on one binary). About 26 runs of at most 3100 ticks per suit with one agent, which takes seconds on `-c opt`.

### Public API sketch

```cpp
namespace unbound::course_dims {

/// \brief The probe world's take-off platform top, mm.
inline constexpr std::int64_t k_platform_top_mm = 100000;
/// \brief The platform's east edge, mm: flights cross it heading +x; reaches are measured from it.
inline constexpr std::int64_t k_platform_edge_x_mm = 0;
/// \brief How far behind the edge the take-off feet stand, mm.
inline constexpr std::int64_t k_takeoff_setback_mm = 2000;
/// \brief Where the climb probe stands (x, mm; y 0, on the floor at z 0).
inline constexpr std::int64_t k_climb_spot_x_mm = 500000;
/// \brief Settle ticks before a manoeuvre's tick 0, at most.
inline constexpr std::int32_t k_settle_ticks = 100;
/// \brief Manoeuvre ticks a platform flight or climb runs at most.
inline constexpr std::int32_t k_max_flight_ticks = 3000;
/// \brief The probes' inventory: melee and the small disc launcher in position 1 (valid for every suit).
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_probe_weapons = {
    weapon::WeaponType::k_melee, weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none,            weapon::WeaponType::k_none};

/// \brief The probe world: flat terrain at z 0 over 2 km x 2 km centred on the origin, and one box
///   platform with top k_platform_top_mm spanning x in [-100 m, k_platform_edge_x_mm], y in
///   [-50 m, 50 m]. Region index built. Pure.
[[nodiscard]] GameMap probeMap();

/// \brief The scripted inputs of one manoeuvre, in manoeuvre ticks (tick 0 = first tick after
///   settling).
/// \detail `jump_tick`: the one tick with jump_pressed; jet is held from it on with `thrust_z`.
///   `forward`: move_forward on every tick. `disc`: fire once at `fire_tick` at the point
///   `aim_behind_mm` behind tick 0's feet along the heading, at tick 0's feet z.
struct FlightPlan {
    bool disc = false;
    std::int32_t jump_tick = 0;
    std::int32_t fire_tick = 0;
    std::int64_t aim_behind_mm = 0;
    std::int8_t thrust_z = 1;
    bool forward = true;
};

/// \brief One agent's manoeuvre: suit, inventory (equipped slot = defaultSpawnSlot), start feet
///   position, heading and plan.
struct Maneuver {
    suit::SuitType suit = suit::SuitType::k_light;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_probe_weapons;
    std::int64_t feet_x_mm = 0, feet_y_mm = 0, feet_z_mm = 0;
    std::uint16_t yaw = 0;
    FlightPlan plan;
    std::int32_t max_ticks = k_max_flight_ticks;
};

/// \brief One manoeuvre tick's outcome: feet position (mm), grounded, energy.
struct Sample {
    std::int64_t x_mm = 0, y_mm = 0, z_mm = 0;
    bool grounded = false;
    std::int32_t energy = 0;
};

/// \brief Flies `m` on `map` through GameServer::tick() and returns the settled state and the
///   state after every manoeuvre tick, in order.
/// \detail Spawns agent 0 (team 0, no spawn hold) with feet at the start position, settles it (up
///   to k_settle_ticks no-key ticks with the heading set, until grounded), then runs max_ticks
///   ticks of the plan's inputs (see FlightPlan). `result[0]` is the settled state; `result[t + 1]`
///   is the state after manoeuvre tick t. The result has max_ticks + 1 samples, or fewer when the
///   agent lost its body. Deterministic.
/// \pre validateLoadout(Loadout{m.suit, m.weapons}); the start position lies above a surface of
///   `map` within the play bounds; m.max_ticks >= 0; plan.jump_tick, plan.fire_tick >= 0.
[[nodiscard]] std::vector<Sample> runManeuver(GameMap const& map, Maneuver const& m);

/// \brief A platform flight's measures.
/// \detail The flight is the samples from index jump_tick (the last state before the jump) up to
///   its end: the first sample with index > jump_tick whose feet z < k_platform_top_mm, or that is
///   grounded with x < k_platform_edge_x_mm (landed back), or the last sample. `reach_mm`:
///   max(0, x of the last flight sample before the end with z >= k_platform_top_mm). `apex_gain_mm`:
///   highest feet z over the flight minus k_platform_top_mm (>= 0, since the flight starts on the
///   top). `flight_ticks`: end index - jump_tick.
struct FlightResult {
    std::int64_t reach_mm = 0;
    std::int64_t apex_gain_mm = 0;
    std::int32_t flight_ticks = 0;
};

/// \brief Runs `plan` for `suit` from the take-off feet on probeMap()'s platform heading +x and
///   measures it (FlightResult). Deterministic.
/// \pre `map` is probeMap() (or has the same platform); plan.jump_tick < k_max_flight_ticks.
[[nodiscard]] FlightResult flyFromPlatform(GameMap const& map, suit::SuitType suit,
                                           FlightPlan const& plan);

/// \brief The probes' measures for one suit.
/// \detail `disc_jump` / `disc_plan`: the best platform flight over the search
///   {disc true, fire_tick 0, jump_tick in {0,2,4,6,8,10}, aim_behind_mm in {0,500,1000,1500},
///   thrust_z 1, forward true}, best = largest reach, ties to the earlier run in jump_tick-major,
///   aim-ascending order; flyFromPlatform(map, suit, disc_plan) reproduces disc_jump exactly.
///   `jump_jet`: the platform flight {disc false, jump_tick 0}. `jet_climb_mm`: highest feet z
///   minus start feet z of a standing jump plus straight-up jet {disc false, jump_tick 0,
///   thrust_z 1, forward false} at the climb spot.
struct SuitDims {
    suit::SuitType suit = suit::SuitType::k_light;
    FlightResult disc_jump;
    FlightPlan disc_plan;
    FlightResult jump_jet;
    std::int64_t jet_climb_mm = 0;
};

/// \brief measureSuit as SuitDims documents it. Deterministic. \pre `map` is probeMap().
[[nodiscard]] SuitDims measureSuit(GameMap const& map, suit::SuitType suit);

/// \brief measureSuit for light, medium, heavy, in that order. \pre `map` is probeMap().
[[nodiscard]] std::vector<SuitDims> measureAll(GameMap const& map);

/// \brief The dims as one line of JSON, integers only, keys in exactly this order:
///   {"suits":[{"suit":"<name>","disc_jump_reach_mm":N,"disc_jump_apex_mm":N,
///   "disc_jump_ticks":N,"disc_plan":{"jump_tick":N,"fire_tick":N,"aim_behind_mm":N},
///   "jump_jet_reach_mm":N,"jump_jet_apex_mm":N,"jet_climb_mm":N}, ...]}
///   one object per entry of `dims` in order; <name> is the suit's name as suitFromName reads it
///   ("light", "medium", "heavy"); no whitespace. Pure.
[[nodiscard]] std::string dimsJson(std::span<SuitDims const> dims);

}  // namespace unbound::course_dims
```

## Acceptance criteria

1. `bazel run -c opt //tools/course_dims:course_dims` prints one JSON line in the documented shape for light, medium, heavy and exits 0, using only `GameServer::tick()` for motion.
2. The tool reads no clock, no RNG and no file; two runs print identical output.
3. `maneuvers_test` passes; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass with only the new `tools/course_dims` lines.
4. No file outside `tools/course_dims/` and `scripts/dependency_rules.txt` changes.

## Test contract

- `probeMap`: `spawnSurfaceHeight` at (-50 m, 0) is `k_platform_top_mm`, and at (`k_climb_spot_x_mm`, 0) it is 0. Do not test the grid size.
- `runManeuver`:
  - `result[0]` is grounded and its feet lie within 50 mm of the start position;
  - the result has `max_ticks + 1` samples for a survivable manoeuvre (e.g. light, climb plan, 300 ticks);
  - two calls return equal vectors;
  - `max_ticks` 0 gives exactly one sample;
  - with the climb plan at `jump_tick` 5 (forward false), `result[0..5]` stay grounded within 50 mm of the start z and a later sample is above it.
- `flyFromPlatform`: for each suit,
  - the jump_jet plan gives `reach_mm > 0` and `apex_gain_mm >= 0`;
  - two calls are equal;
  - `flight_ticks > 0`.
- `measureSuit`: for each suit,
  - `flyFromPlatform(map, suit, dims.disc_plan)` equals `dims.disc_jump`;
  - `dims.disc_jump.reach_mm >=` the reach of every plan in the documented search set (the tester may re-run a sample of them, at least the four corners: jump_tick 0 and 10 x aim 0 and 1500);
  - `jet_climb_mm > 0`.
- `dimsJson`: for a hand-built two-entry span, the exact string with the documented key order and integer values; an empty span gives `{"suits":[]}`.
- Preconditions: an invalid loadout, a negative tick or a start outside the bounds are undefined; do not test.
- Do not test: any reach, apex or climb value; which suit goes farthest; which plan wins; the probe map's grid spacing or platform size beyond the documented top and edge. These are physics tuning, and the tool exists to report them.
- Smoke: `measureAll(probeMap())` then `dimsJson`. It yields three objects named light, medium, heavy, every number non-negative.

## Playtest steps

None (a headless tool). The orchestrator records the printed JSON in the hand-over to PLAN-tutorial-map-east, which turns it into map numbers.

## Sequencing

1. BUILD, `maneuvers.hpp` with constants and declarations, `probeMap` and `runManeuver`; the dependency-rules lines; the test cases for these two.
2. `flyFromPlatform`, `measureSuit`, `measureAll`, `dimsJson` and their tests.
3. `course_dims.cpp` binary.

Runs in parallel with PLAN-tutorial-module (disjoint files; only the spawn-helper include depends on which one lands first, see Current state).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (all probe constants are stated engineering choices; motion comes from `step()`).
- [x] No new dependency edge violates MAP.md (tools sit above every module).
- [x] Simulation invariants hold (the probes only call `GameServer::tick()`).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
