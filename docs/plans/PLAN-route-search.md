# PLAN-route-search: automated flag-run route search (first part: search tool)

Status: ready
Pair: normal
Backlog source: developer request in the planning session (no backlog file), quoted: "For the automated videos, but also for training bots and to evaluate map design, I need an automated way to generate viable flag-run routes. [...] A spawn position and orientation, and usually in a light suit loadout [...] with at least one self propulsion weapon [...]. The route utilizes the jets and ski mechanics to maximize the speed [...]. Fall damage should be prevented/minimized [...]. Optimal routes are back to front [...] ending behind the enemy flag pointing towards the own flag (return route as direct and fast as possible). [...] For us now, however, pure min maxing of the quickest return route is the goal. [...] automated probing of optimal routes that are humanly executable but could also be run by bots, the video scripts."
Concept sources: guidance/unbound - gametypes.csv row "routes": "usual exit routes (approx 20[s]) should allow for chasing, setup times for fast routes can take over 45[s]"; guidance/unbound - movement.csv row "achivable speeds?": "on good routes in ctf >300[kp/h] are achievable (at cost of health and hard to keep, ofc)". No deviation or under-playtest file touches either row. Both are yardsticks for reading results, not acceptance numbers.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A headless, deterministic, sandbox-runnable tool `route_search` that finds a fast capture route for one runner on a two-flag map: a legal spawn point, a loadout, and a short list of closed-loop legs (waypoint plus jet/disc policy), followed by one controller function that reads the agent's state each tick. It ranks routes by hard requirements first (survive, grab, capture, armor budget), then by return time, then total time. The route file and the controller are what the later video plan (scene playback) and the bot plan will reuse, and the per-tick trace is the material for map-design evaluation.

## Scope

- In:
  - New package `tools/route_search/` (testonly): route data, the closed-loop follower `followRoute`, the rollout `rollRoute` through pure `stepWorld` with milestone scoring, the spawn grid and seed family, a deterministic coarse-to-fine pattern search with `--jobs` threads, route JSON read/write, per-tick TSV trace, CLI.
  - Light suit default; medium and heavy selectable. Propulsion: ski, jet, disc S jumps.
  - Human limits: turn-rate cap and minimum leg duration (no perturbation/robustness check, the developer's decision).
  - `third_party/json/BUILD.bazel` visibility gains `//tools/route_search:__pkg__`; `scripts/dependency_rules.txt` gains the new package's edges.
- Out (follow-ups, see the end): scene_viewer/scene_replay route playback (video), a bot route follower in the server, grenade/thumper/rubber propulsion, raindance_t1's elevated-stand rule, rollout checkpoints, robustness under jitter, waypoint add/remove in the search, map-design reports. Nothing in `src/` changes.

## Current state

Every claim below was read from the code at the probes' BASE.

- **Rollout engine.** `stepWorld(WorldState const&, WorldInput const&, GameMap const&, WorldStepTiming*, WorldStepEvents*, ...)` in `src/unbound/physics/world_state.hpp` (`//src/unbound/physics:types`, defined in `:sim`). `WorldInput::agent_inputs` runs parallel to `WorldState::agents`; `AgentInput` converts implicitly from `PlayerInputState` (`unbound/state/controls.hpp`). `WorldState{tick, rules, agents, projectiles, ..., flags, ...}` (`unbound/state/world.hpp`); `rules.constraint = freeHeading()` (`unbound/state/rules.hpp`). A loop of `stepWorld` on `{agents = {body}, flags = initialFlags(map), rules.constraint = freeHeading()}` gives samples bit-identical to `course_dims::runScripted` through `GameServer::tick()` for the same body and controller (probe route-search-1: `samples_identical=1` on both maps, 6001 samples each).
- **Speed.** Pure loop: about 70k ticks/s on katabatic_ta, about 80-85k on raindance_t1; one `WorldState` copy (one agent, two flags) about 30 ns (route-search-1). With timeouts and the follower, the seed grid averaged about 0.15 s per rollout of up to 12000 ticks (route-search-4: 3584 rollouts in 542 s).
- **Spawn.** `makeSpawnState(map, x, y, loadout, 0 * ns)` (`src/unbound/rules/spawn_state.hpp`, `//src/unbound/rules:spawn_state`) puts the feet `k_spawn_height_above_ground_mm` (10 m) above `spawnSurfaceHeight`. Legality: `spawnPickAllowed(map, team, {}, x, y, {}, 0.0)` (`src/unbound/rules/spawn_select.hpp`, `//src/unbound/rules:spawn_select`) refuses points outside the play bounds or outside every zone the team may use. Zones: `GameMap::spawn_zones` (`SpawnZone{footprint, team_id, ...}`, `src/unbound/world/spawn_zone.hpp`), polygon vertices in `GameMap::region_points` (`RegionPoint{x_mm, y_mm}`, `src/unbound/world/region.hpp`), `PlanShape{shape, center/radius, first_point, point_count}`.
- **Flags.** `initialFlags(map)` (`src/unbound/physics/flag.hpp`) gives one `FlagState` per stand, `spawn.team_id`, `spawn.stand` (mm). Touch rule `flagTouches` (`unbound/kinematics/flag.hpp`): horizontal distance `<= k_flag_grab_radius_mm` (1500 mm) and `|dz| <= k_flag_grab_half_height_mm` (3000 mm) (`unbound/game/flag.hpp`). `resolveFlagTouches` (`src/unbound/physics/flag_step.hpp`): capture needs the own flag `k_home`, which always holds in a solo run. `WorldStepEvents::flags` carries `FlagEvent{kind, agent, ...}` with `FlagEventKind::k_grabbed` / `k_captured` (`unbound/state/events.hpp`).
- **Controls.** `PlayerControls{move_left/right/forward/back, jet_held, thrust_z ∈ {-1,0,1}, ski_held, fire_held, view_yaw (uint16 quantum), view_pitch, aim_target}` and `PlayerIntents{jump_pressed, fire_pressed, ...}`. The jet's thrust is `(move_x, move_f, thrust_z)` in the ego frame. Yaw helpers `yawToQuantum`/`yawFromQuantum` (`unbound/common/angle.hpp`, 65536 units per turn; `cos`/`sin` of the yaw is world x/y).
- **Disc jump.** `course_dims` measures the light suit's best disc jump with `disc_plan {fire_tick 0, jump_tick 2, aim_behind_mm 1000}` (probe route-search-1 output, reproduced by `bazel run //tools/course_dims:course_dims`).
- **Names.** `suit::suitFromName`, `suit::describe(t).name` (`unbound/common/suit/suits.hpp`); `weapon::weaponFromName`, `weapon::name` (`unbound/common/weapon/weapons.hpp`); `validateLoadout` (`unbound/game/loadout.hpp`). `k_shield_max_hitpoints` = 500 (`unbound/game/shield.hpp`).
- **JSON.** `//third_party/json` (nlohmann 3.11.3) has `visibility = ["//src/unbound/world:__pkg__"]`. Its comment cites "a lint tripwire" forbidding includes outside `world/map_compile*`. No such check exists in `scripts/`, `tools/` or any BUILD file (grep over the repo).
- **Bots.** No bot AI exists; bots get scripted per-tick input (`setBotInput` in `tools/scene_replay`). Nothing to reuse or close; no issue in `docs/issues/` covers routes.

### What the probes established (cited by result)

All four live under `generated/probe/route-search-<n>/`. BASE: n=1 `040d190`, n=2 `4f22eb6`, n=3 and n=4 `00cf131`. Every sanity line passed with no fixes, except one added `<string_view>` include in n=3.

- n=1: pure loop == server path; the naive "ski + jet straight at the flag" never grabs on either map.
- n=2: on katabatic_ta, a straight line from behind the own flag stalls against an obstacle about 14 m out (x and y frozen to the mm for 115 s while z oscillates). On raindance_t1, near-misses pass over the stand in plan view but about 15 m below it. Return legs miss the home stand by 5-17 m of sideways drift at 40-50 m/s.
- n=3: a 2 m-in-3 s stall abort killed hovering arrivals (416 of 448 runs aborted). Stall checks must be skipped inside the final zone, with a long window.
- n=4 (legal spawns, the rule set of this plan). katabatic_ta: 17 of 1792 seeds capture; 6 are within the 50 % armor budget. Best: spawn (-409600, -658409), lateral 0.30, behind 100000, jet 60/20, no disc, arrive 1500, drift on. Grab at tick 5396, capture at 7622 (return 22.26 s), armor 500 -> 387, peak 52.5 m/s. Drift on vs off: 14 vs 3 captures. Arrive 1500 vs 0: 12 vs 5 captures. raindance_t1: no capture. Best run arrives 1.7 m (plan) from home but 3.4 m below the stand, falls off the stand's terrace and hovers underneath until timeout.

## Design

### Package and dependencies

`tools/route_search/` (all targets `testonly = True`, like every tool that links the sim):

| File | Content |
|---|---|
| `route.hpp` | Data only: `RouteWaypoint`, `LegPolicy`, `HumanLimits`, `Route`, `RouteEnd`, `RouteScore`, constants. No algorithms. |
| `route_run.hpp/.cpp` | `routeStands`, `FollowerState`, `followRoute`, `noteFlagEvents`, `RolloutOptions`, `RouteTraceRow`, `RolloutResult`, `rollRoute`, `betterScore`, `flatFlagCourse`. |
| `route_search.hpp/.cpp` | `legalSpawnGrid`, `seedRoutes`, `SearchOptions`, `SearchResult`, `searchRoute`. |
| `route_io.hpp/.cpp` | `routeToJson`, `parseRouteJson`, `routeTraceTsv`, `RouteArgs`, `parseRouteArgs`. |
| `route_search_main.cpp` | CLI `route_search`. |
| `BUILD.bazel` | `:route` (hdr only), `:route_run`, `:route_search_lib`, `:route_io`, `cc_binary :route_search` (data `//maps:all_ubdmaps`). |

Deps (labels from `bazel query`): `//src/unbound/physics:types`, `//src/unbound/physics:sim`, `//src/unbound/rules:spawn_state`, `//src/unbound/rules:spawn_select`, `//src/unbound/world:map_data`, `//src/unbound/world:spawn_surface`, `//unbound/state:world`, `//unbound/state:controls`, `//unbound/state:events`, `//unbound/state:flag`, `//unbound/game:loadout`, `//unbound/game:flag`, `//unbound/common:angle`, `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/common:units`, `//third_party/json` (only `:route_io`).

New edges in `scripts/dependency_rules.txt`, under a comment `# tools/route_search: headless flag-run route search over the pure stepWorld (tool only; nothing in the game links it).`: `tools/route_search -> physics`, `-> rules`, `-> world`, `-> state`, `-> game`. If `scripts/dependency-graph.sh --check` names a further edge from `tools/route_search` (e.g. `common`), add exactly that one under the same comment. No other package's rules change. No `src/` target depends on the new package.

`third_party/json/BUILD.bazel`: `visibility = ["//src/unbound/world:__pkg__", "//tools/route_search:__pkg__"]`. Rewrite the comment to say what is true: tool-scoped; `map_compile` and `route_search` parse JSON; the visibility list keeps it out of the game and server graph. Drop the nonexistent tripwire sentence.

Threads: `searchRoute` evaluates independent rollouts on `jobs` `std::jthread` workers over an index range and writes each result into its own slot. All choices are made afterwards, sequentially, by index, so the result is identical for every `jobs >= 1`. `stepWorld` is pure; each rollout owns its `WorldState`. Floating point appears only in the follower (`atan2`, `hypot`, the ground lookup), which runs in the tool, not the kernel; results are deterministic on one binary.

### Numbers (each with its source)

| Constant (in `route.hpp`) | Value | Source |
|---|---|---|
| `k_max_rollout_ticks` | 12000 (120 s) | probes n=2..4 (captures at 70-112 s) |
| `k_settle_ticks` | 100 | mirrors `course_dims::k_settle_ticks` (the probes' settle) |
| `k_leg_radius_mm` | 30000 | probes n=2..4 |
| `k_final_zone_mm` | 120000 | probes n=2..4 |
| `k_arrive_band_mm` | 1500 | probes n=3..4: cut the jet above stand z + arrive_dz + band |
| `k_drift_threshold_mm_s` | 800 | probes n=3..4 |
| `k_disc_surface_mm` | 3000 | probes n=2..4: fire only within 3 m of the surface |
| `k_disc_min_shield_pct` | 60 | probes n=2..4: shield >= 300 of `k_shield_max_hitpoints` 500 |
| `k_disc_aim_behind_mm` | 1000 | course_dims light `disc_plan.aim_behind_mm` |
| `k_disc_jump_delay_ticks` | 2 | course_dims light `disc_plan` jump_tick 2 after fire_tick 0 |
| `k_stall_window_ticks` | 1000 | probe n=4 |
| `k_stall_min_motion_mm` | 2000 | probe n=4 |
| `k_max_waypoints` | 4 per phase | engineering choice (seeds use 1-2) |
| `k_default_armor_budget_pct` | 50 | developer decision |
| `HumanLimits::max_yaw_step` | 655 quanta/tick (360 deg/s) | engineering choice, the probes' value |
| `HumanLimits::min_leg_ticks` | 50 (0.5 s) | developer decision "minimum segment length"; never binds on the seed legs, which are hundreds of metres long |
| `k_route_weapons` | `{k_sword, k_disc_launcher_s, k_none x4}` | the course_dims probe inventory, valid for every suit |
| Spawn grid fractions | x {1/8, 3/8, 5/8, 7/8} x y {1/4, 3/4} of each zone's bounding box | probe n=4 (8 legal points on both maps) |
| Seed lateral offsets | {-0.45, -0.30, -0.15, 0, 0.15, 0.30, 0.45} x flag distance | probe n=4 |
| Seed behind distances | {0, 100000} mm | probe n=4 |
| Seed jet pairs (on/off %) | {80/30, 60/20} | probe n=4 |
| Seed disc | {off, on} | probe n=4 |
| Seed arrive_dz | {0, 1500} mm | probe n=4 |
| Pattern-search steps by level 0..4 | position 32000 >> level mm; pct max(1, 10 >> level); arrive_dz 1000 >> level mm | engineering choice (coarse to fine) |
| Search defaults | starts 3, max rollouts per start 1000, jobs = `std::thread::hardware_concurrency()` clamped to [1, 16] | engineering choice |

Seeds: 8 spawns x 7 x 2 x 2 x 2 x 2 = 896 per map at most. That is probe n=4's grid with drift always on, which on katabatic_ta contains the tier-5 seeds probe-4 i = 1307, 195, 419 and 1069 (all drift=1).

### The follower (implementation is a function of probe n=4)

`followRoute` is probe n=4's `Follower::step` (in `generated/probe/route-search-4/probe.patch`, `tools/course_dims/route_probe4.cpp`), generalized as follows:

```cpp
// probe n=4, Follower::step (pol = the current leg's policy; t = current target; final_leg as below)
if (!carrying && leg + 1 < approach.size() && hypot(approach[leg] - f) < k_leg_radius_mm) { ++leg; if (pol.disc) disc_pending = true; }
want = yawToQuantum(atan2(t.y - f.y, t.x - f.x)); if (!yaw_init) { yaw = want; yaw_init = true; }
diff = clamp(int16(want - yaw), -max_yaw_step, max_yaw_step); yaw += diff;
in.view_yaw = yaw; in.view_pitch = 0; in.move_forward = true; in.ski_held = true;
if (!jetting && energy*100 > max_energy*jet_on_pct) jetting = true;
if (jetting && energy*100 < max_energy*jet_off_pct) jetting = false;
jet = jetting;
if (final_leg && plan < k_final_zone_mm) {
  tz = t.z + arrive_dz; if (f.z < tz && energy > 0) jet = true; if (f.z > tz + k_arrive_band_mm) jet = false;
  cross_left = vx*(-dy) + vy*dx   // (dx,dy) unit vector feet->target, plan view
  if (cross_left >  k_drift_threshold_mm_s) move_right = true;
  if (cross_left < -k_drift_threshold_mm_s) move_left = true;
}
jet_held = jet; thrust_z = jet ? 1 : 0;
if (jump_in == 0) jump_pressed = true; if (jump_in >= 0) --jump_in;
if (disc_pending && f.z - ground(f) < k_disc_surface_mm && shield*100 >= k_shield_max_hitpoints*k_disc_min_shield_pct) {
  h = yawFromQuantum(yaw); a = f - (cos h, sin h) * k_disc_aim_behind_mm;
  fire_pressed = fire_held = true; aim_target = (a.x, a.y, ground(a)) rounded to mm; disc_pending = false; jump_in = k_disc_jump_delay_ticks - 1;
}
```

Generalization (the only differences from the probe):

1. **Legs.** A route has `A = approach.size()` and `R = ret.size()`. Legs `0..A-1` target `approach[i]`, leg `A` the enemy stand, legs `A+1..A+R` target `ret[i]`, leg `A+R+1` the own stand. `policies[leg]` is the leg's policy (`policies.size() == A + R + 2`). A waypoint leg advances when its plan distance is below `k_leg_radius_mm` and it has run at least `min_leg_ticks` ticks. The new leg's disc flag then sets `disc_pending`. The final legs are `A` (before the grab) and `A+R+1`. A missed stand keeps the runner on its final leg, so it turns and tries again.
2. **Grab.** `noteFlagEvents` sees a `k_grabbed` by the agent, sets `carrying`, jumps to leg `A+1` (or `A+R+1` when `R == 0`) and resets its leg tick count. The grab never sets `disc_pending`.
3. **Start.** `disc_pending` starts as `policies[0].disc`.
4. **Arrive.** The enemy stand uses `enemy_arrive_dz_mm`, the own stand `home_arrive_dz_mm`. Seeds set both to the seed's arrive value, as the probe did.
5. **Ground.** `ground(p)` is `spawnSurfaceHeight(map, p.x, p.y)` in mm.

The jet hysteresis state carries across legs. `max_energy` is the spawned body's energy (`makeSpawnState`'s full energy), as in the probe.

### Rollout and score

`rollRoute`:
1. Build the body: `makeSpawnState(map, spawn_x, spawn_y, Loadout{suit, weapons}, 0 ns)` with `agent_id = k_ego_agent_id`, `team_id = route.team`. Build the world: `{agents = {body}, flags = initialFlags(map), rules.constraint = freeHeading()}`.
2. Settle: up to `k_settle_ticks` idle ticks with `view_yaw` toward leg 0's target, until the body is grounded. A lost body here gives tier 0, end `k_lost_body`.
3. Run ticks `t = 0..k_max_rollout_ticks-1`. Before each tick, record the sample and the gap. Then apply the stall check: skipped while on a final leg within `k_final_zone_mm` of its target; otherwise, if `t >= k_stall_window_ticks` and plan motion since `t - k_stall_window_ticks` is below `k_stall_min_motion_mm`, end `k_stalled`. Then step with `followRoute`'s input and feed the tick's `FlagEvent`s to `noteFlagEvents`. A body missing after the step ends `k_lost_body`; a capture ends `k_captured`.

Gap to a stand: `hypot(max(0, horizontal - k_flag_grab_radius_mm), max(0, |feet z - stand z| - k_flag_grab_half_height_mm))`, rounded to whole mm.

Tier:
- 5: captured, `(start_armor - end_armor) * 100 <= start_armor * armor_budget_pct`;
- 4: captured over budget;
- 3: grabbed, alive at the end (timeout or stall);
- 2: grabbed, body lost;
- 1: no grab, alive;
- 0: no grab, body lost.

`betterScore(a, b)` (strict; false when equal):
- higher tier wins;
- tier 5: smaller `capture_tick - grab_tick`, then smaller `capture_tick`, then smaller armor lost;
- tier 4: smaller armor lost, then smaller return ticks, then smaller `capture_tick`;
- tiers 2-3: smaller `min_gap_home_mm`, then smaller `grab_tick`;
- tiers 0-1: smaller `min_gap_enemy_mm`.

Hard requirements thus always rank above any time.

### Search

1. `legalSpawnGrid(map, team)` lists, for every spawn zone with `team_id == team || team_id == 0`, in zone order, the grid points of its bounding box (polygon: vertex min/max; circle: centre ± radius; other shapes skipped), y-fraction outer, x-fraction inner. It keeps the points `spawnPickAllowed` accepts.
2. `seedRoutes(map, map_name, team, suit)` loops spawn-major, then lateral, behind, jet pair, disc, arrive, innermost last. Let `u` be the plan unit vector own→enemy stand, `p = (-u.y, u.x)` and `d` the plan distance between the stands. Approach = `[mid + p * lateral * d]`, then `enemy + u * behind` when `behind > 0`. `ret` is empty and every policy is the seed's.
3. Evaluate all seeds (parallel, results by index). Pick the `starts` best distinct seeds by `betterScore`, ties to the lower index.
4. Run a pattern search from each start. The coordinate vector, in order: spawn x, spawn y; each approach waypoint x, y; each return waypoint x, y; `enemy_arrive_dz_mm`, `home_arrive_dz_mm`; per leg `jet_on_pct`, `jet_off_pct`, `disc`.
   - Neighbours: ± step on each numeric coordinate (in that order, + before -), and the flipped `disc` per leg.
   - A neighbour is skipped unevaluated when its spawn fails `spawnPickAllowed`, a waypoint leaves `effectivePlayBounds(map)`, its percentages leave `0 <= off < on <= 100`, or an arrive_dz leaves [-5000, 10000].
   - One pass evaluates every valid neighbour in parallel and takes the best by `betterScore` (ties to the lower neighbour index). If it beats the incumbent, move there and repeat at the same level; otherwise go to the next level.
   - Stop after level 4 or once the start's evaluated rollouts reach `max_rollouts_per_start`; evaluation is in pass units, so a pass that would cross the cap is not started.
5. The result is the best of the start results and the best seed by `betterScore`. It is never worse than the best seed.

Expected run time on katabatic_ta or raindance_t1, at about 0.15 s per rollout. Seeds: 896 rollouts, about 135 s with `jobs 1`, about 20 s with `jobs 8`. Pattern search, at most 3 x 1000 rollouts: about 450 s with `jobs 1`, about 60-70 s with `jobs 8` (a pass holds about 30-40 neighbours).

### Public API sketch

`tools/route_search/route.hpp` (data):

```cpp
namespace unbound::route_search {

/// \brief A plan-view point a waypoint leg steers to, world mm.
struct RouteWaypoint { std::int64_t x_mm = 0; std::int64_t y_mm = 0; friend bool operator==(RouteWaypoint const&, RouteWaypoint const&) = default; };

/// \brief One leg's jet and disc policy.
/// \detail The jet turns on when energy rises above `jet_on_pct` % of the settled body's energy
///   and off when it falls below `jet_off_pct` % (hysteresis, carried across legs). `disc`: the leg
///   starts with a pending disc jump (see followRoute). Valid: 0 <= jet_off_pct < jet_on_pct <= 100.
struct LegPolicy { std::int32_t jet_on_pct = 80; std::int32_t jet_off_pct = 30; bool disc = false; friend bool operator==(LegPolicy const&, LegPolicy const&) = default; };

/// \brief The human-executability limits the follower obeys.
/// \detail `max_yaw_step`: largest view-yaw change per tick, in yaw quanta (655 = 360 deg/s).
///   `min_leg_ticks`: a waypoint leg never advances before it has run this many ticks.
struct HumanLimits { std::int32_t max_yaw_step = 655; std::int32_t min_leg_ticks = 50; friend bool operator==(HumanLimits const&, HumanLimits const&) = default; };

/// \brief One flag-run route: who runs it, where it spawns, and its legs.
/// \detail Legs: approach[0..A-1], the enemy stand (leg A), ret[0..R-1], the own stand (leg A+R+1);
///   `policies[i]` belongs to leg i, so a valid route has policies.size() == A + R + 2,
///   A, R <= k_max_waypoints, team in {1, 2}, validateLoadout(Loadout{suit, weapons}) and every
///   policy valid (LegPolicy). `map_name` is the .ubdmap stem (e.g. "katabatic_ta").
///   `enemy_arrive_dz_mm` / `home_arrive_dz_mm`: the feet height above the stand the final legs
///   climb to (see followRoute).
struct Route {
    std::string map_name;
    std::uint8_t team = 1;
    suit::SuitType suit = suit::SuitType::k_light;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_route_weapons;
    std::int64_t spawn_x_mm = 0;
    std::int64_t spawn_y_mm = 0;
    std::vector<RouteWaypoint> approach;
    std::vector<RouteWaypoint> ret;
    std::vector<LegPolicy> policies;
    std::int32_t enemy_arrive_dz_mm = 0;
    std::int32_t home_arrive_dz_mm = 0;
    HumanLimits limits;
    friend bool operator==(Route const&, Route const&) = default;
};

/// \brief Whether `route` meets Route's validity rules that need no map. Pure.
[[nodiscard]] bool routeShapeValid(Route const& route);

/// \brief How a rollout ended: captured, ran out of ticks, stalled (see rollRoute) or lost its body.
enum class RouteEnd : std::uint8_t { k_captured, k_timeout, k_stalled, k_lost_body };

/// \brief A rollout's outcome, integers only.
/// \detail `tier`: 5 captured within the armor budget, 4 captured over it, 3 grabbed and alive at
///   the end, 2 grabbed then body lost, 1 no grab and alive, 0 no grab and body lost.
///   `grab_tick` / `capture_tick`: the run tick of the event, -1 when none. `min_gap_enemy_mm`:
///   smallest gap to the enemy stand before the grab; `min_gap_home_mm`: smallest gap to the own
///   stand after the grab, -1 when no grab. Gap: hypot(max(0, horizontal distance - 1500),
///   max(0, |feet z - stand z| - 3000)) in mm, i.e. 0 inside the touch cylinder of
///   k_flag_grab_radius_mm and k_flag_grab_half_height_mm, rounded to whole mm.
///   `start_armor`: after the settle; `end_armor`: at the last sample (0 when the body was lost).
///   `max_hspeed_mm_s`: largest horizontal speed over the samples. `ticks`: run ticks stepped.
struct RouteScore {
    std::int32_t tier = 0;
    std::int32_t grab_tick = -1;
    std::int32_t capture_tick = -1;
    std::int64_t min_gap_enemy_mm = 0;
    std::int64_t min_gap_home_mm = -1;
    std::int32_t start_armor = 0;
    std::int32_t end_armor = 0;
    std::int64_t max_hspeed_mm_s = 0;
    RouteEnd end = RouteEnd::k_timeout;
    std::int32_t ticks = 0;
    friend bool operator==(RouteScore const&, RouteScore const&) = default;
};

}  // namespace unbound::route_search
```

`tools/route_search/route_run.hpp`:

```cpp
/// \brief The two stands a route of `team` runs between: own = the stand of `team`, enemy = the
///   first stand of the other numbered team (3 - team), from initialFlags(map), mm.
/// \pre team in {1, 2}. Returns nullopt when either stand is missing (not a two-flag map).
[[nodiscard]] std::optional<RouteStands> routeStands(GameMap const& map, std::uint8_t team);

/// \brief The follower's memory between ticks: current leg, ticks on it, carrying, jet
///   hysteresis, pending disc, jump countdown, current yaw (unset until the first tick).
struct FollowerState { std::size_t leg = 0; std::int32_t leg_ticks = 0; bool carrying = false; bool jetting = false; bool disc_pending = false; std::int32_t jump_in = -1; std::uint16_t yaw = 0; bool yaw_set = false; };

/// \brief The follower's state at the start of `route` (leg 0, disc_pending = policies[0].disc).
/// \pre routeShapeValid(route).
[[nodiscard]] FollowerState startFollower(Route const& route);

/// \brief This tick's input for `agent` following `route`; advances `*state`.
/// \pre routeShapeValid(route); `agent` alive; `max_energy > 0`; `state` from startFollower and
///   only advanced by followRoute/noteFlagEvents.
/// \detail Per tick, in order:
///   (1) A waypoint leg advances when the plan distance to its waypoint is below
///   k_leg_radius_mm and leg_ticks >= limits.min_leg_ticks; the new leg's policy.disc sets
///   disc_pending. The enemy-stand leg advances only by noteFlagEvents.
///   (2) The yaw turns toward the leg target by at most limits.max_yaw_step quanta (shortest way);
///   the first call sets it straight to the target. view_pitch 0, move_forward and ski_held
///   always true.
///   (3) Jet hysteresis per LegPolicy with the agent's energy against `max_energy`.
///   (4) On a final leg (enemy stand before the grab, own stand after it) within k_final_zone_mm
///   in plan: the jet is forced on while feet z < stand z + arrive_dz and energy > 0, and forced
///   off while feet z > stand z + arrive_dz + k_arrive_band_mm. When the horizontal velocity's
///   component to the left of the feet-to-target line exceeds k_drift_threshold_mm_s,
///   move_right is set; when it is below -k_drift_threshold_mm_s, move_left is set.
///   (5) jet_held = the jet decision; thrust_z = 1 while jetting, else 0.
///   (6) A pending jump fires k_disc_jump_delay_ticks after its disc: jump_pressed on that tick.
///   (7) A pending disc fires once the feet are less than k_disc_surface_mm above
///   spawnSurfaceHeight at the feet and shield >= k_disc_min_shield_pct % of
///   k_shield_max_hitpoints: fire_pressed and fire_held set, aim_target = the surface point
///   k_disc_aim_behind_mm behind the feet along the current yaw; disc_pending clears. Other ticks
///   carry no aim_target and no fire.
[[nodiscard]] PlayerInputState followRoute(Route const& route, RouteStands const& stands, GameMap const& map, PlayerState const& agent, std::int32_t max_energy, FollowerState* state);

/// \brief Applies one tick's flag events to the follower: a k_grabbed whose agent is `agent_id`
///   sets carrying and moves to the first return leg (leg A+1, the own-stand leg when R == 0),
///   leg_ticks 0, without a disc. Other events change nothing.
/// \pre `route` is the one `state` follows.
void noteFlagEvents(Route const& route, std::span<FlagEvent const> events, std::uint64_t agent_id, FollowerState* state);

/// \brief Rollout settings. `armor_budget_pct` in [0, 100]; `keep_trace` fills RolloutResult::trace.
struct RolloutOptions { std::int32_t armor_budget_pct = k_default_armor_budget_pct; bool keep_trace = false; };

/// \brief One traced tick: the sample before the tick and the input applied in it.
/// \detail Row 0 is the settled state (tick 0, before the first run tick). Fields: tick, feet
///   x/y/z mm, velocity x/y/z mm/s, energy, shield, armor, grounded, leg, carrying, view_yaw,
///   jet_held, ski_held, fire_pressed, jump_pressed, move_left, move_right. Row k is the sample
///   before run tick k and the input applied in it; a run with `ticks` = n has rows 0..n (row n:
///   the final sample, input fields all false/0), except k_lost_body, which has rows 0..n-1 (no
///   body after the last step), and a body lost in the settle, which has no rows.
struct RouteTraceRow { /* the fields above, integers and bools */ };

struct RolloutResult { RouteScore score; std::vector<RouteTraceRow> trace; };

/// \brief Runs `route` on `map` with pure stepWorld and scores it.
/// \pre routeShapeValid(route); spawnPickAllowed(map, route.team, {}, spawn) holds; routeStands(map,
///   route.team) has a value.
/// \detail World: one agent (makeSpawnState at the spawn, agent k_ego_agent_id, team
///   route.team, the route's loadout), flags = initialFlags(map), rules.constraint freeHeading().
///   Settle up to k_settle_ticks idle ticks (yaw toward leg 0's target) until grounded; a lost body
///   there gives tier 0, k_lost_body, ticks 0. Then up to k_max_rollout_ticks run ticks of
///   followRoute + stepWorld + noteFlagEvents. Ends: k_captured on the agent's k_captured event;
///   k_lost_body when the agent is gone after a step; k_stalled when, outside a final leg's
///   k_final_zone_mm, the feet moved less than k_stall_min_motion_mm in plan over the last
///   k_stall_window_ticks ticks (checked from tick k_stall_window_ticks on, before stepping);
///   else k_timeout. Score per RouteScore. Deterministic: equal inputs give equal results.
[[nodiscard]] RolloutResult rollRoute(GameMap const& map, Route const& route, RolloutOptions const& options);

/// \brief Strict ranking of two scores: true when `a` ranks above `b`.
/// \detail Higher tier first. Tier 5: smaller capture_tick - grab_tick, then smaller
///   capture_tick, then smaller armor lost (start - end). Tier 4: smaller armor lost, then
///   smaller capture_tick - grab_tick, then smaller capture_tick. Tiers 2-3: smaller
///   min_gap_home_mm, then smaller grab_tick. Tiers 0-1: smaller min_gap_enemy_mm. False when
///   none of these differ (irreflexive, asymmetric, transitive).
[[nodiscard]] bool betterScore(RouteScore const& a, RouteScore const& b);

/// \brief A flat 2 km x 2 km course for tests: terrain at z 0, team 1's stand at (-400 m, 0, 0),
///   team 2's at (+400 m, 0, 0), one circle spawn zone of radius 50 m per team centred 100 m
///   behind its stand (outward along x), flag modes two_flag, region index built. Pure.
[[nodiscard]] GameMap flatFlagCourse();
```

`tools/route_search/route_search.hpp`:

```cpp
/// \brief The legal spawn grid for `team`: for each spawn zone with team_id == team or 0, in map
///   order, the points at x-fractions {1/8, 3/8, 5/8, 7/8} and y-fractions {1/4, 3/4} of the zone's
///   bounding box (polygon: vertex min/max; circle: centre +- radius; other shapes contribute
///   nothing), y-fraction outer, x-fraction inner, kept only where spawnPickAllowed(map, team, {},
///   x, y, {}, 0.0). Pure. Empty when no zone serves the team.
[[nodiscard]] std::vector<RouteWaypoint> legalSpawnGrid(GameMap const& map, std::uint8_t team);

/// \brief The seed routes, in this order (outermost first): spawn (legalSpawnGrid order), lateral
///   {-0.45, -0.30, -0.15, 0, 0.15, 0.30, 0.45}, behind {0, 100000} mm, jet {80/30, 60/20}, disc
///   {false, true}, arrive {0, 1500} mm.
/// \pre routeStands(map, team) has a value.
/// \detail With u the plan unit vector own->enemy stand, p = (-u.y, u.x) and d the plan distance:
///   approach = [midpoint + p * lateral * d] plus [enemy + u * behind] when behind > 0 (rounded to
///   mm); ret empty; every policy {jet on, jet off, disc}; both arrive_dz = arrive; suit `suit`,
///   k_route_weapons, team `team`, map_name `map_name`, default HumanLimits. Every seed is
///   routeShapeValid. Size = legalSpawnGrid(map, team).size() * 112.
[[nodiscard]] std::vector<Route> seedRoutes(GameMap const& map, std::string_view map_name, std::uint8_t team, suit::SuitType suit);

/// \brief Search settings; jobs >= 1, starts >= 1, max_rollouts_per_start >= 0 (0: seeds only).
struct SearchOptions { std::uint8_t team = 1; suit::SuitType suit = suit::SuitType::k_light; std::int32_t jobs = 1; std::int32_t starts = 3; std::int32_t max_rollouts_per_start = 1000; RolloutOptions rollout; };

/// \brief The search's answer: the best route and its score, the best seed's score, how many
///   rollouts ran, and how many seeds reached each tier (index = tier).
struct SearchResult { Route route; RouteScore score; RouteScore best_seed_score; std::int64_t rollouts = 0; std::array<std::int32_t, 6> seed_tiers{}; };

/// \brief Seeds, then a coarse-to-fine pattern search from the best `starts` seeds.
/// \pre routeStands(map, options.team) has a value and legalSpawnGrid(map, options.team) is not
///   empty.
/// \detail Exactly as the plan's Search section (coordinates, steps 32000 >> level mm, pct
///   max(1, 10 >> level), arrive 1000 >> level mm, levels 0..4, neighbour validity, best-of-pass
///   moves, per-start rollout cap counted in whole passes). The result is independent of
///   options.jobs. !betterScore(result.best_seed_score, result.score) always holds.
///   rollouts = seeds + every evaluated neighbour.
[[nodiscard]] SearchResult searchRoute(GameMap const& map, std::string_view map_name, SearchOptions const& options);
```

`tools/route_search/route_io.hpp`:

```cpp
/// \brief `route` (and `score` when given) as pretty JSON. Keys:
///   "map" (string), "team" (int), "suit" (suit name), "weapons" (array of 6 weapon names, "none"
///   for k_none), "spawn_mm" ([x, y]), "spawn_yaw_deg" (int, degrees in [0, 360) of the yaw from the
///   spawn toward leg 0's target; written, ignored on read), "approach_mm" ([[x, y], ...]),
///   "return_mm" ([[x, y], ...]), "policies" ([{"jet_on_pct": int, "jet_off_pct": int, "disc":
///   bool}, ...]), "enemy_arrive_dz_mm", "home_arrive_dz_mm" (int), "limits" ({"max_yaw_step": int,
///   "min_leg_ticks": int}), and when `score` is given "score" ({"tier", "grab_tick",
///   "capture_tick", "min_gap_enemy_mm", "min_gap_home_mm", "start_armor", "end_armor",
///   "max_hspeed_mm_s", "ticks": int; "end": "captured" | "timeout" | "stalled" | "lost_body"}).
///   Key order is not part of the contract. `stands` gives spawn_yaw_deg's leg-0 target when the
///   route has no approach waypoint.
[[nodiscard]] std::string routeToJson(Route const& route, RouteStands const& stands, std::optional<RouteScore> const& score);

/// \brief A parsed route file: the route, the stored score when present, or an error.
struct RouteParse { std::optional<Route> route; std::optional<RouteScore> score; std::string error; };

/// \brief Parses routeToJson's format. Unknown keys are ignored; "spawn_yaw_deg" is ignored.
/// \detail Error (route empty, `error` non-empty) on: invalid JSON, a missing required key (all
///   but "score" and "spawn_yaw_deg"), a wrong type, an unknown suit or weapon name, a weapons
///   array not of length 6, a coordinate pair not of length 2, or a result that is not
///   routeShapeValid. parseRouteJson(routeToJson(r, s, sc)) gives back r and sc exactly.
[[nodiscard]] RouteParse parseRouteJson(std::string_view text);

/// \brief The trace as TSV: a header line "tick\tx_mm\ty_mm\tz_mm\tvx_mm_s\tvy_mm_s\tvz_mm_s\t
///   energy\tshield\tarmor\tgrounded\tleg\tcarrying\tview_yaw\tjet\tski\tfire\tjump\tleft\tright",
///   then one line per row, integers, bools as 0/1, '\n' after every line.
[[nodiscard]] std::string routeTraceTsv(std::span<RouteTraceRow const> trace);

/// \brief The CLI's request.
struct RouteArgs { std::string map; std::uint8_t team = 1; suit::SuitType suit = suit::SuitType::k_light; std::int32_t jobs = 0; std::int32_t starts = 3; std::int32_t max_rollouts_per_start = 1000; std::int32_t armor_budget_pct = k_default_armor_budget_pct; std::optional<std::string> route_file; std::optional<std::string> out_file; std::optional<std::string> trace_file; };

/// \brief Parses the CLI (argv without the program name). Grammar:
///   --map <stem> (required) [--team 1|2] [--suit light|medium|heavy] [--jobs N>=1]
///   [--starts N>=1] [--max-rollouts-per-start N>=0] [--armor-budget-pct 0..100]
///   [--route FILE] [--out FILE] [--trace FILE]
/// \detail `jobs` 0 in the result means "not given" (the binary uses the clamped hardware
///   concurrency). Errors (returned as the string, exactly): "missing --map",
///   "unknown flag '<f>'", "missing value for <f>", "invalid value for <f>: '<v>'" (bad number,
///   out of range, unknown suit, team not 1 or 2), "--route excludes --out" (a saved route is only
///   evaluated). Flags may repeat; the last wins.
[[nodiscard]] std::variant<RouteArgs, std::string> parseRouteArgs(std::span<std::string_view const> args);
```

CLI behaviour (`route_search_main.cpp`, thin):
- Load `maps/<stem>.ubdmap` from the runfiles (data `//maps:all_ubdmaps`). Relative `--route`, `--out` and `--trace` paths resolve against `$BUILD_WORKING_DIRECTORY` when it is set (`bazel run`), else the current directory; missing parent directories of `--out` and `--trace` are created.
- Exit codes: 2 on an argument error (message on stderr); 1 on a map with no two stands, an empty spawn grid, an unreadable or invalid route file, or a route spawn `spawnPickAllowed` refuses.
- Without `--route`: `searchRoute`, write `--out` (route JSON with score) and `--trace` (TSV of `rollRoute(best, keep_trace)`).
- With `--route`: `rollRoute` the file's route and write `--trace`.
- Both print one stdout line: `route map=<stem> team=<t> suit=<name> tier=<n> end=<end> grab_ms=<g*10|-1> capture_ms=<c*10|-1> return_ms=<(c-g)*10|-1> armor=<start>-><end> max_speed_mm_s=<v> rollouts=<n>`, with rollouts 1 for `--route`. Progress (seed tiers, per-start results, wall time) goes to stderr.

Example invocations (valid in the grammar above):

```sh
bazel run //tools/route_search:route_search -- --map katabatic_ta --out generated/routes/katabatic_ta.json --trace generated/routes/katabatic_ta.tsv
bazel run //tools/route_search:route_search -- --map katabatic_ta --route generated/routes/katabatic_ta.json --trace generated/routes/katabatic_ta_check.tsv
bazel run //tools/route_search:route_search -- --map raindance_t1 --suit medium --jobs 8 --max-rollouts-per-start 0
```

### Blast radius

- Changed existing targets: `//third_party/json:json`, a visibility list only. It has 251 transitive rdeps, through `map_compile` into every baked map, but the header is unchanged, so no compile action reruns. Plus `scripts/dependency_rules.txt` (not a Bazel target).
- No `src/` or `unbound/` header changes. All new code is in new leaf files of one new package that nothing else depends on.
- Size: 11 files (9 new in `tools/route_search/`, 2 one-line-scale edits), one module subtree, an estimated 100-140 coder turns.

### Derived data

None. No sim, snapshot, kernel hash, replay format, map bake, hold table or layout changes. `docs/MAP.md` (new tools entry) and `docs/status/maps.md` (tools bullet) are the orchestrator's on landing.

## Acceptance criteria

1. `bazel build //tools/route_search:all` and `tools/run_tests.sh` pass; `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.
2. `third_party/json/BUILD.bazel` visibility is exactly `["//src/unbound/world:__pkg__", "//tools/route_search:__pkg__"]`, and its comment no longer mentions a tripwire.
3. `scripts/dependency_rules.txt` has the `tools/route_search` block. No other package's lines change.
4. `route.hpp` includes no algorithm header (no physics, rules or world algorithm headers). `routeShapeValid` is its only function.
5. On `katabatic_ta`, `searchRoute` with `max_rollouts_per_start = 0` (seeds only), team 1, light suit returns `score.tier == 5` (smoke test, see Test contract).
6. On `katabatic_ta`, with default options, the result has `result.score.tier == 5`, and the returned route passes `spawnPickAllowed` and has every waypoint inside `effectivePlayBounds`: the commit message of sequencing step 5 carries the stdout line of the first example invocation, showing `tier=5`. `!betterScore(result.best_seed_score, result.score)` is pinned by the smoke test with a capped search.
7. `searchRoute` gives an identical `SearchResult` for `jobs 1` and `jobs 4` on the same input (smoke, seeds only plus a capped search).
8. `rollRoute` of `parseRouteJson(routeToJson(r, stands, score)).route` equals `rollRoute(r)`'s score. The CLI's `--route` run of a file written by `--out` prints the same tier, ticks and armor as the search's line.
9. The follower never changes `view_yaw` by more than `limits.max_yaw_step` quanta between consecutive traced rows (checked over the katabatic_ta best route's trace).
10. No code comment or identifier names this plan, a probe id or a date (`check_docs_refs`).

## Test contract

The tester works from the headers. Pin relations, not tuning values: no test asserts a specific tick, speed, armor or coordinate of a real map, and none asserts the value of a `k_` constant.

- **routeShapeValid**
  - Valid: the default `Route` plus `policies.size() == 2`.
  - Invalid, one class each: policies size off by one either way; `jet_off_pct == jet_on_pct`; `jet_on_pct == 101`; `jet_off_pct == -1`; `team` 0 and 3; `approach.size() == k_max_waypoints + 1`; a loadout `validateLoadout` refuses.
- **routeStands**
  - `flatFlagCourse()`: team 1 gives own at x < 0 and enemy at x > 0; team 2 gives the mirror.
  - A map with one stand gives nullopt.
- **legalSpawnGrid**
  - `flatFlagCourse()`: every point passes `spawnPickAllowed` and lies in its team's circle; team 1's and team 2's points are disjoint.
  - A map with no spawn zone for the team gives empty.
  - On `katabatic_ta`, every point passes `spawnPickAllowed` and the result is non-empty.
- **seedRoutes**
  - Size is `legalSpawnGrid(...).size() * 112`; every seed is `routeShapeValid`; the order matches the documented nesting: the first 112 share spawn 0, and seed 0 has lateral -0.45, behind 0, jet 80/30, disc false, arrive 0.
  - A behind-0 seed has 1 approach waypoint, a behind-100000 seed 2.
  - The lateral-0 seed's waypoint is the stands' midpoint ± 1 mm.
- **startFollower / followRoute / noteFlagEvents** (on `flatFlagCourse()` with a hand-built `PlayerState` from `makeSpawnState`):
  - First call: `view_yaw` equals `yawToQuantum` of the direction to leg 0's target.
  - With a target behind the agent, each call turns by exactly `max_yaw_step` until within one step, then lands on the target.
  - `move_forward` and `ski_held` are always true.
  - Jet hysteresis: energy just above `on%` switches the jet on; staying between `off%` and `on%` keeps the previous state; just below `off%` switches it off (bounds ±1 energy unit around `max_energy * pct / 100`).
  - Waypoint advance: inside `k_leg_radius_mm - 1` with `leg_ticks >= min_leg_ticks` advances; at `k_leg_radius_mm + 1` it does not; inside the radius with fewer ticks it does not.
  - Disc: with `disc` on and the feet on the surface at full shield, fire is set on that call, `aim_target` lies behind the feet relative to the yaw, `jump_pressed` comes exactly `k_disc_jump_delay_ticks` calls later and nothing fires again. With shield below the threshold, no fire until it recovers. With the feet higher than `k_disc_surface_mm`, no fire.
  - Final zone: left-drifting velocity above the threshold sets `move_right`, right-drifting sets `move_left`, below the threshold neither. The jet is forced on below `stand z + arrive_dz` and off above it plus `k_arrive_band_mm`.
  - Outside the final zone, `move_left` and `move_right` are false.
  - `noteFlagEvents`: an own-agent `k_grabbed` moves to the first return leg (or the own-stand leg when R = 0) and sets `carrying` without `disc_pending`; another agent's grab or a `k_captured` changes nothing.
- **rollRoute**
  - Deterministic: two calls give equal results.
  - `keep_trace`: trace size is `score.ticks + 1` (`score.ticks` for `k_lost_body`), row 0 is the settled state, and every row's yaw step obeys the limit.
  - Tier consistency (any route, any map): `tier >= 4` ⇔ `capture_tick >= 0` and `end == k_captured`; `tier` 2-3 ⇔ `grab_tick >= 0 && capture_tick < 0`; `tier` 0 and 2 ⇔ `end == k_lost_body`; `min_gap_home_mm == -1` ⇔ `grab_tick < 0`.
  - Armor budget: the same captured route scored with `armor_budget_pct` 100 is tier 5, and with 0 it is tier 4 when armor was lost.
  - A route whose target sits inside an enclosed obstacle the agent cannot leave ends `k_stalled` or `k_timeout`, never `k_captured`. Precondition violations are undefined; do not test them.
  - The contract does not promise any tier for any route on `flatFlagCourse()`.
- **betterScore**
  - Irreflexive; asymmetric over a set of hand-built scores covering every tier and every tie-break level; higher tier always wins regardless of times.
  - Tier 5: a shorter return beats a longer one even with a later capture.
  - Tier 4: less armor lost beats a shorter return.
  - Tiers 0-1: a smaller enemy gap wins.
- **searchRoute** (on katabatic_ta, data `//maps:katabatic_ta_ubdmap`; tag these `manual` + `smoke` so they run in `//:smoke`, size `large`; seeds only takes about 135 s / jobs)
  - Seeds only with `jobs 4`: `score.tier == 5`, `rollouts == seeds count`, and `seed_tiers` sums to the seeds count.
  - With `max_rollouts_per_start = 200`: `!betterScore(best_seed_score, score)`, and the same `SearchResult` for `jobs 1` and `jobs 4`.
- **routeToJson / parseRouteJson**
  - Round trip exact with and without a score, and with return waypoints present.
  - Each documented error class returns an empty route and a non-empty error.
  - Unknown keys are ignored.
- **routeTraceTsv**
  - Header exact; line count = rows + 1; each line has 20 tab-separated fields.
- **parseRouteArgs**
  - Every flag and its range bounds (team 0/1/2/3, budget -1/0/100/101, jobs 0/1, max-rollouts -1/0).
  - Each documented error string; last-wins on repeats.
- **Smoke scenario** (end to end through the binary's own functions): `searchRoute` on katabatic_ta, seeds only, `jobs 4` → `routeToJson` → `parseRouteJson` → `rollRoute` gives the same score as the search, with tier 5.

## Playtest steps

`P-MOV-34`: judge a found route's plausibility.

1. `bazel run //tools/route_search:route_search -- --map katabatic_ta --out generated/routes/katabatic_ta.json --trace generated/routes/katabatic_ta.tsv`.
2. Read the stdout line and the JSON's spawn, waypoints and stands.
3. In `./play --host` on katabatic_ta (mode ctf, team 1, light suit with the disc S), pick the JSON's spawn point and fly the route by hand, using the TSV's leg column and positions every 5 s as a guide.

Results:
- Correct: the route is a recognisable sweep (out wide, around behind the enemy flag, ski home), the return time is in the 20-30 s range of the gametypes "routes" row, and a skilled human can fly it.
- Wrong: the route hugs a wall, needs a turn faster than a human can make, or the "landings" visibly cost armor that the score does not show.
- Over-corrected: a route so conservative that the return time is far above the classic route's.

The video plan replaces step 3 with playback.

## Sequencing

Each step builds and leaves `bazel test //...` green.

1. `third_party/json/BUILD.bazel` visibility and comment. Add `tools/route_search/BUILD.bazel` with `:route` and `route.hpp` (data, constants, `routeShapeValid` inline or in a tiny `route.cpp` inside `:route`). Add the `scripts/dependency_rules.txt` block, and run `scripts/dependency-graph.sh --check`.
2. `route_run.hpp/.cpp` and `:route_run`: `routeStands`, `flatFlagCourse`, `startFollower`, `followRoute`, `noteFlagEvents`, `rollRoute`, `betterScore`.
3. `route_search.hpp/.cpp` and `:route_search_lib`: `legalSpawnGrid`, `seedRoutes`, the parallel evaluator, `searchRoute`.
4. `route_io.hpp/.cpp` and `:route_io` (deps `//third_party/json`): JSON, TSV, `parseRouteArgs`.
5. `route_search_main.cpp` and `cc_binary :route_search` (data `//maps:all_ubdmaps`). Run the first example invocation once and record its stdout line in the commit message.

Steps 2-5 touch only `tools/route_search/`, so this plan runs in parallel with any plan that does not edit `scripts/dependency_rules.txt` or `third_party/json/BUILD.bazel`.

## Open questions

None.

## Out of scope / follow-ups

This plan is part 1. The next plans, in the developer's chosen order:

1. **Route video playback.** `scene_viewer` / `scene_replay` take `--route FILE`, drive the ego (or a bot) with `followRoute` against the scene's live state, and record the run. Touches `tools/scene_viewer`, `tools/scene_replay`, and an edge `tools/scene_* -> tools/route_search`.
2. **Bot route follower.** Session bots follow a route through `setBotInput`-style per-tick input. Needs `followRoute` and `Route` out of a testonly tool, into a library a `src/` package may depend on (e.g. a new `src/unbound/route/`). That move is that plan's first step.
3. **More propulsion.** Impact/impulse grenades, the thumper, and rubber-grenade bounce routes as further `LegPolicy` actions.
4. **raindance_t1** (no capture yet). An elevated-stand rule: approach from above and brake at the stand's edge. Probe n=4's best run arrived 3.4 m below the own stand and fell off its terrace. Then `dangerous_crossing_t2` and `arx_novena_ta`, the developer's next maps.
5. **Speed.** Rollout checkpoints at leg starts, so a neighbour that changes leg k re-simulates from leg k's start (`WorldState` copies cost about 30 ns).
6. **Robustness.** Accept a route only if it survives timing jitter of a few ticks and aim jitter of about 1° (declined for part 1).
7. **Search breadth.** Adding and removing waypoints, and return-leg seeds.
8. **Map-design report.** Per map, exit-route time against the gametypes "routes" row (about 20 s), and peak speed against the movement row (over 300 km/h).
