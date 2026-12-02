# PLAN-route-leg-modes: terrain-aware leg modes and the flick disc jump for flag-run routes

Status: ready
Pair: normal
Backlog source: no backlog file. Developer request in a planning session, 2026-12-02, after playtest P-MOV-34 ("it was not using disc jumps or utilizing the bowls very well (smooth landing, jetting up high, etc.)"). The design is quoted from the same session: "legs could also get two variants (low and high, where low uses ski and jets just forward if it has energy (and does not need a full pool for the next leg (if it is a high leg, it should try to end with >80% energy) and high tries to rise as high as possible (jets forward upwards, can skip forwards when the leg is short in the x-y plane (assumption: end of leg is on ground and that ground should be hit, not overshot); the disc jump is an enum since we will later have different jumps". Flick timing (developer): "Do a 5 tick flick, shoot on the third, 2 per turn". Series context: `docs/plans/PLAN-RUNWAY-flag-run-routes.md`, piece RR-10.
Concept sources: guidance/unbound - movement.csv "achivable speeds?" (">300 km/h on good CTF routes, at a cost of health"); guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s). No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The route follower gets a per-leg mode (default, low, high) and a per-leg jump (none, or the flick disc jump), and the route search tries both. Routes can then climb high and come down on a leg's end point, ski low while saving energy for the next climb, and disc-jump the way a player does. This serves all three consumers of the route series (videos, bots, map evaluation). Bots (RR-2) come after this plan, so they get this controller and not today's.

## Scope

- In:
  - `LegMode {k_default, k_low, k_high}` and `LegJump {k_none, k_disc_45_behind}` replace `LegPolicy::disc`.
  - The follower rules per mode, the grounded flick disc jump over 5 ticks, and the high-leg advance rule.
  - Route JSON keys `"mode"` and `"jump"` replace `"disc"`.
  - Two seed families (plain, modes). The neighbours toggle the jump and cycle the mode.
  - `searchRouteVariants` (family x grid, keep the better) replaces `searchRouteGrids`. CLI `--seeds plain|modes|both`, default `both`.
  - New allowed dependency edge `route -> kinematics`, for `k_gravity`.
- Out:
  - Today's fire-then-jump disc (removed, not kept as a value).
  - A jump fired at the grab: a pending jump is set only when a leg advances or the run starts, as today. A return leg's jump therefore fires only when it is not the first return leg. Follow-up.
  - A slope rule in low mode (cut the jet on downslopes).
  - More jump kinds (flat behind, grenades: RR-3).
  - Robustness (RR-6), checkpoints (RR-5).
  - Any change to `tools/route_replay` beyond what the API change forces (none expected).

## Current state

Read for this plan at `625a734`:
- `src/unbound/route/route.hpp`:
  - `LegPolicy {jet_on_pct = 80, jet_off_pct = 30, disc = false}`.
  - Disc constants `k_disc_surface_mm` (3000), `k_disc_min_shield_pct` (60), `k_disc_aim_behind_mm` (1000), `k_disc_jump_delay_ticks` (2).
  - `k_leg_radius_mm` 30000, `k_final_zone_mm` 120000, `k_arrive_band_mm` 1500.
  - `routeShapeValid` checks the policy percentages.
- `src/unbound/route/route_follow.hpp/.cpp`:
  - `FollowerState {leg, leg_ticks, carrying, jetting, disc_pending, jump_in, yaw, yaw_set}`.
  - `followRoute` Doxygen steps (1)-(7): advance, yaw, hysteresis, final zone, jet/thrust_z (always 1 while jetting), jump countdown, disc fire at the surface 1 m behind the feet.
  - `startFollower` sets `disc_pending = policies[0].disc`. `noteFlagEvents` moves to leg A+1 "without touching disc_pending".
- `src/unbound/route/route_file.cpp`: writes `{"jet_on_pct","jet_off_pct","disc"}` per policy. `parseRouteJson` requires all three.
- `tools/route_search/route_search.hpp/.cpp`:
  - `seedRoutes` order: spawn, lateral (7), behind (2), jet {80/30, 60/20}, disc {false, true}, arrive {0, 1500}, so 112 per spawn point.
  - `neighbours` flips each leg's disc after its percentages.
  - `searchRouteGrids` runs once per grid and keeps the better (ties to the earlier). `SearchResult::grid`.
- `tools/route_search/route_io.hpp`: `RouteArgs::spawn_grids`, grammar with `--spawn-grid even|high|both`.
- `tools/route_search/route_search_main.cpp`: prints "route_search: grid <g> won; seed tiers ...".
- Physics facts the rules rely on:
  - `jetThrust` (`src/unbound/physics/agent_drive.cpp`) accelerates along normalized (move_x, move_f, thrust_z). With no move key and `thrust_z == 0` it hovers (`jetHovers`).
  - `PlayerControls::aim_target` nullopt aims along the view (`unbound/state/controls.hpp`).
  - Pitch quanta: 16384 = 90°, positive up (`unbound/common/angle.hpp`, `aimDirFromYawPitch` in `unbound/kinematics/weapon_pose.hpp`).
  - Regen: `suit::describe(t).energy_regen_per_second` (`unbound/common/suit/suits.hpp`), added per tick while not jetting (`src/unbound/physics/vitals_step.hpp`).
  - `k_gravity` = 9810 mm/s² (`unbound/kinematics/tuning.hpp`, target `//unbound/kinematics:tuning`).
  - Tick = 10 ms (12000 ticks = 120 s, `k_max_rollout_ticks`).
- `scripts/dependency_rules.txt`: `route -> physics, rules, world, state, game, json`. `route -> kinematics` is not yet allowed.
- Status: `docs/status/maps.md` "Route search" bullet (katabatic_ta 23.6 s and the per-map grid results). Open issues nearby, not closed here: 26-12-01-13, 26-12-01-14, 26-12-02-01, 26-12-02-02, 26-12-02-03.

## Probe evidence

Patches and outputs are in `generated/probe/route-leg-modes-<n>/`, cumulative, BASE `625a734`. Sanity in every round: the kata_high route rolls out exactly as before (return 23620 ms, armor 500->393, peak 53624 mm/s).
- Round 1: mode seeds alone. raindance 20.87 s (today 21.72 s), dangerous_crossing first capture (t4), kata and arx worse. Winners use both low and high legs.
- Round 2: one search over legacy and mode seeds lost on 3 maps. The search refines only the best-ranked seeds, so it misses the legacy optimum. Hence two separate searches.
- Rounds 2 and 3, flick disc on kata_high leg 0 (grounded gate):
  - 1-tick flick: +37.9 m/s horizontal at +100 ticks.
  - 5-tick flick with move keys and jet held: +37.4 m/s. **Released: +39.3 m/s.**
  - Today's disc: +17.3 m/s.
  - Every flick takes the shield from 500 to 0.
- Round 4 (`generated/probe/route-leg-modes-4/`, both sanity lines passed): the planned controller, families and neighbours. A faithful implementation reproduces these runs, because the search is deterministic.
  Default flags, team 1, light suit; each map searched with both grids:

  | Map | plain family | modes family | kept | today |
  |---|---|---|---|---|
  | katabatic_ta | t5, 23.58 s, armor 500->489, peak 68.7 m/s | t5, 24.89 s | plain | t5, 23.62 s |
  | raindance_t1 | t5, 20.74 s | t5, 23.25 s | plain | t5, 21.72 s |
  | arx_novena_ta | t5, 33.60 s | t4, 34.12 s | plain | t5, 30.05 s |
  | dangerous_crossing_t2 | t4, 32.18 s | **t5, 24.60 s**, armor 500->373 | modes | t3 |

  - Wall time per map, with 16 jobs: plain 33-89 s plus modes 47-132 s.
  - Seeds alone reach tier 5 on katabatic_ta in both families (plain 7 seeds, modes 8).
  - The kata winner flicks on its 3 approach-side legs (k_default, k_disc_45_behind, 60/20). Its peak horizontal speed is 68.7 m/s (247 km/h) against 53.6 m/s today.
  - **arx_novena_ta loses 3.55 s.** The developer accepted this (2026-12-02): the search ends in another local optimum, and today's arx route still runs unchanged under the new controller as k_default/k_none.

## Design

Modules: `src/unbound/route` (`:route`, `:follow`, `:file`) and `tools/route_search` (`:route_search_lib`, `:route_io`, binary). New edge `route -> kinematics` (`//unbound/kinematics:tuning` in `:follow`'s deps, one line in `scripts/dependency_rules.txt`). It points down the tree, as `physics -> kinematics` already does. No sim, wire, map-format or thread change. The follower stays a pure function of (route, stands, map, agent, state).

Numbers (all in `route.hpp`):
- `k_high_leg_reserve_pct = 80`: developer ("it should try to end with >80% energy").
- `k_reserve_min_hspeed_mm_s = 5000`: engineering. It floors the speed in the time-to-go estimate. Probe value.
- `k_high_coast_share_pct = 50`: engineering. A high leg releases forward once its landing estimate reaches this share of the plan distance to go. Probe value.
- `k_high_advance_radius_mm = 10000` (= k_leg_radius_mm / 3): engineering. Within it, an airborne high leg still advances. Probe value.
- `k_flick_ticks = 5`, `k_flick_fire_tick = 2`, `k_flick_yaw_offsets = {16384, 32768, 32768, 16384, 0}`, `k_flick_pitches = {-4096, -8192, -8192, -4096, 0}`: developer ("5 tick flick, shoot on the third, 2 per turn"). The flick turns 90° then 180°, fires looking back and 45° down, then turns back. The developer chose the 45° pitch; it beat 60° and 75° in round 2.
- `k_disc_min_shield_pct = 60` and `k_disc_surface_mm = 3000`: kept. The probes gated the flick on both and on grounded, so the plan keeps all three to reproduce round 4.
- Removed: `k_disc_aim_behind_mm` and `k_disc_jump_delay_ticks`. The flick table replaces the aim and the delay.
- Gravity: `k_gravity` from `unbound/kinematics/tuning.hpp`.

The flick is exempt from `HumanLimits::max_yaw_step`. The developer judged a 5-tick (50 ms) look-back and return humanly possible. The follower's carried yaw keeps its capped turn during the flick; only the emitted view changes.

Round 3 found that releasing the move keys and the jet during the flick ticks gains more (+39.3 against +37.4 m/s), so the follower releases them.

### Public API sketch

`src/unbound/route/route.hpp`:
```cpp
/// \brief Share of max energy a low leg keeps for a following high leg, percent.
inline constexpr std::int32_t k_high_leg_reserve_pct = 80;
/// \brief Smallest horizontal speed the low-leg reserve's time-to-go uses, mm/s.
inline constexpr std::int64_t k_reserve_min_hspeed_mm_s = 5000;
/// \brief Share of the plan distance to go at which a high leg's landing estimate releases
///   forward, percent.
inline constexpr std::int32_t k_high_coast_share_pct = 50;
/// \brief Plan distance to its waypoint within which an airborne high leg still advances, mm.
inline constexpr std::int64_t k_high_advance_radius_mm = 10000;
/// \brief Ticks of the flick disc jump, from its jump tick on.
inline constexpr std::int32_t k_flick_ticks = 5;
/// \brief The flick tick on which the disc fires (0 = the jump tick).
inline constexpr std::int32_t k_flick_fire_tick = 2;
/// \brief View yaw offset from the follower's yaw on each flick tick, yaw quanta (16384 = 90 deg).
inline constexpr std::array<std::uint16_t, k_flick_ticks> k_flick_yaw_offsets = {
    16384, 32768, 32768, 16384, 0};
/// \brief View pitch on each flick tick, pitch quanta (16384 = 90 deg, negative = down).
inline constexpr std::array<std::int16_t, k_flick_ticks> k_flick_pitches = {-4096, -8192, -8192,
                                                                            -4096, 0};

/// \brief How a leg uses its jet outside the final zone (see followRoute).
/// \detail k_default: jet forward and up by the energy hysteresis. k_low: jet forward only, and
///   keep a reserve when the next leg is k_high. k_high: jet forward and up until empty, then
///   release forward and cut the jet by the landing estimate so the runner comes down on the leg
///   target.
enum class LegMode : std::uint8_t { k_default, k_low, k_high };

/// \brief The jump a leg starts with (see followRoute).
/// \detail k_none: no jump. k_disc_45_behind: on the ground, jump and run the flick (fire the
///   disc looking back and 45 deg down, see k_flick_*).
enum class LegJump : std::uint8_t { k_none, k_disc_45_behind };

/// \brief One leg's jet hysteresis, mode and jump.
/// \detail Hysteresis: the jet turns on when energy rises above `jet_on_pct` % of the settled
///   body's energy and off when it falls below `jet_off_pct` % (k_high: off only at energy 0);
///   the state carries across legs. Valid: 0 <= jet_off_pct < jet_on_pct <= 100, mode and jump
///   named enumerators.
struct LegPolicy {
    std::int32_t jet_on_pct = 80;
    std::int32_t jet_off_pct = 30;
    LegMode mode = LegMode::k_default;
    LegJump jump = LegJump::k_none;
    friend bool operator==(LegPolicy const&, LegPolicy const&) = default;
};

/// \brief Whether `route` meets Route's validity rules that need no map: policies.size() ==
///   approach.size() + ret.size() + 2, approach and ret each at most k_max_waypoints long, team 1
///   or 2, validateLoadout(Loadout{suit, weapons}), and for every policy 0 <= jet_off_pct <
///   jet_on_pct <= 100, mode <= k_high and jump <= k_disc_45_behind (as integers). Pure.
[[nodiscard]] bool routeShapeValid(Route const& route);
```

`src/unbound/route/route_follow.hpp`:
```cpp
/// \brief The follower's memory between ticks: current leg, calls made on it, carrying, jet
///   hysteresis, pending jump, flick tick, current yaw (unset until the first call).
/// \detail `flick_tick`: the flick tick the next call emits, 0..k_flick_ticks-1, or -1 when no
///   flick runs.
struct FollowerState {
    std::size_t leg = 0;
    std::int32_t leg_ticks = 0;
    bool carrying = false;
    bool jetting = false;
    bool jump_pending = false;
    std::int32_t flick_tick = -1;
    std::uint16_t yaw = 0;
    bool yaw_set = false;
    friend bool operator==(FollowerState const&, FollowerState const&) = default;
};

/// \brief The follower's state at the start of `route`: leg 0, no ticks, not carrying, jet off,
///   jump_pending = (policies[0].jump != k_none), flick_tick -1, yaw unset.
/// \pre routeShapeValid(route).
[[nodiscard]] FollowerState startFollower(Route const& route);

/// \brief This tick's input for `agent` following `route`; advances `*state`.
/// \pre routeShapeValid(route); `agent` alive; `max_energy > 0`; `state` from startFollower and
///   only advanced by followRoute/noteFlagEvents.
/// \detail Leg targets (A = approach.size(), R = ret.size()): leg i < A targets approach[i], leg A
///   the enemy stand, leg A+1+j targets ret[j], leg A+R+1 the own stand. Legs A and A+R+1 are the
///   final legs. "Plan" is the plan distance from the feet to the current leg's target; "the
///   policy" is policies[leg] after step 1. Per call, in order:
///   (1) Advance. A waypoint leg advances to the next leg when plan < k_leg_radius_mm, leg_ticks
///   >= limits.min_leg_ticks, and, when its mode is k_high, the runner is grounded or plan <
///   k_high_advance_radius_mm. leg_ticks resets to 0; the new leg's jump != k_none sets
///   jump_pending. Final legs never advance here.
///   (2) Yaw. The yaw turns toward the leg target by at most limits.max_yaw_step quanta (shortest
///   way); the first call sets it straight. view_yaw = the yaw, view_pitch 0, move_forward and
///   ski_held true.
///   (3) Hysteresis. off -> on when energy * 100 > max_energy * jet_on_pct; on -> off when the
///   mode is k_high and energy <= 0, or the mode is not k_high and energy * 100 < max_energy *
///   jet_off_pct.
///   (4) Mode, only outside the final zone (the final zone: a final leg with plan <
///   k_final_zone_mm). jet = the hysteresis state, then:
///   k_default: no change; thrust_z 1 while jetting.
///   k_low: thrust_z 0 while jetting. When leg < A+R+1 and policies[leg+1].mode == k_high, jet is
///   also false while energy <= reserve, reserve = max(0, max_energy * k_high_leg_reserve_pct /
///   100 - regen * plan / max(hspeed, k_reserve_min_hspeed_mm_s)), with regen =
///   suit::describe(agent's suit).energy_regen_per_second (energy per second), hspeed the
///   horizontal speed in mm/s, plan in mm (so plan / speed is seconds), all in double.
///   k_high: thrust_z 1 while jetting. ground = the stand's z on a final leg, else
///   spawnSurfaceHeight at the waypoint; h = feet z - ground; with vz the vertical speed and g =
///   k_gravity, t_fall = max(0, (vz + sqrt(vz^2 + 2 g h)) / g) when vz^2 + 2 g h > 0, else 0;
///   land = hspeed * t_fall. land >= plan: jet false and move_forward false. Else land >= plan *
///   k_high_coast_share_pct / 100: move_forward false (a jet then pushes straight up). Else no
///   change.
///   (5) Final zone (mode ignored): as before. Jet forced on while feet z < stand z + arrive_dz
///   and energy > 0, forced off above stand z + arrive_dz + k_arrive_band_mm (arrive_dz:
///   enemy_arrive_dz_mm on leg A, home_arrive_dz_mm on leg A+R+1); thrust_z 1 while jetting;
///   move_right / move_left against a sideways drift beyond k_drift_threshold_mm_s.
///   (6) jet_held = jet; thrust_z = 0 when not jetting.
///   (7) Jump. A pending k_disc_45_behind jump starts when the runner is grounded, the feet are
///   less than k_disc_surface_mm above spawnSurfaceHeight at the feet, and shield * 100 >=
///   k_shield_max_hitpoints * k_disc_min_shield_pct: jump_pressed, flick_tick = 0,
///   jump_pending false. Otherwise it stays pending.
///   (8) Flick. While flick_tick = k in [0, k_flick_ticks): view_yaw = yaw + k_flick_yaw_offsets[k]
///   (wrapping), view_pitch = k_flick_pitches[k]; move_forward, move_left, move_right and jet_held
///   false and thrust_z 0; fire_pressed and fire_held only on k == k_flick_fire_tick; aim_target
///   stays nullopt (the shot aims along the view); flick_tick becomes k + 1, or -1 after the last.
///   The flick ignores limits.max_yaw_step and does not change the carried yaw. So the jump call
///   is flick tick 0, and the fire comes k_flick_fire_tick calls after the jump.
///   No call outside a flick sets fire or aim_target. leg_ticks then counts this call.
[[nodiscard]] PlayerInputState followRoute(Route const& route, RouteStands const& stands,
                                           GameMap const& map, PlayerState const& agent,
                                           std::int32_t max_energy, FollowerState* state);

/// \brief Applies one tick's flag events: a k_grabbed whose agent is `agent_id` sets carrying and
///   moves to leg A+1, leg_ticks 0, without touching jump_pending or flick_tick (so the first
///   return leg's own jump does not fire). Other events change nothing.
/// \pre `route` is the one `state` follows.
void noteFlagEvents(Route const& route, std::span<FlagEvent const> events, std::uint64_t agent_id,
                    FollowerState* state);
```

`src/unbound/route/route_file.hpp`, `routeToJson`: the policies key becomes `"policies" ([{"jet_on_pct": int, "jet_off_pct": int, "mode": "default" | "low" | "high", "jump": "none" | "disc_45_behind"}, ...])`. `parseRouteJson` adds to its error list "an unknown mode or jump name", and states that "mode" and "jump" are required per policy. A policy with only the old "disc" key is an error (missing "mode"); "disc" itself is an unknown key and ignored.

`tools/route_search/route_search.hpp`:
```cpp
/// \brief Which seed family a search starts from (see seedRoutes).
enum class SeedFamily : std::uint8_t { k_plain, k_modes };

/// \brief The seed routes, in this order (outermost first): spawn (legalSpawnGrid(map, team, grid)
///   order), lateral {-0.45, -0.30, -0.15, 0, 0.15, 0.30, 0.45}, behind {0, 100000} mm, jet
///   {80/30, 60/20}, then the family's policy pattern, then arrive {0, 1500} mm.
///   k_plain patterns: {every leg k_default/k_none, every leg k_default/k_disc_45_behind}.
///   k_modes patterns: {every leg k_low; every leg k_high; legs 0 and last k_high, the others
///   k_low; every leg k_low with k_disc_45_behind on legs 0 and last}, jump k_none where not
///   named. "last" is leg approach.size() + 1 (seeds have no return waypoints).
/// \pre routeStands(map, team) has a value.
/// \detail With u the plan unit vector own->enemy stand, p = (-u.y, u.x) and d the plan distance:
///   approach = [midpoint + p * lateral * d] plus [enemy + u * behind] when behind > 0 (rounded to
///   mm); ret empty; jet percentages from the jet entry; both arrive_dz = arrive; suit `suit`,
///   k_route_weapons, team `team`, map_name `map_name`, default HumanLimits. Every seed is
///   routeShapeValid. Size = legalSpawnGrid(map, team, grid).size() * 112 for k_plain and * 224
///   for k_modes.
[[nodiscard]] std::vector<route::Route> seedRoutes(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit,
                                                   SpawnGrid grid = SpawnGrid::k_even,
                                                   SeedFamily family = SeedFamily::k_plain);
```
- `SearchOptions` gains `SeedFamily family = SeedFamily::k_plain`. `SearchResult` gains `SeedFamily family = SeedFamily::k_plain` (the family the result came from).
- `searchRoute`'s `\detail`:
  - Seeds come from `seedRoutes(..., options.grid, options.family)`.
  - The per-leg coordinates are "jet_on_pct, jet_off_pct, jump, mode". The neighbours of a leg after its percentages are: the jump toggled (k_none <-> k_disc_45_behind), then the mode advanced by 1, then by 2, cyclically in the order k_default, k_low, k_high.
  - `result.family = options.family`.
- `searchRouteGrids` is replaced by:
```cpp
/// \brief searchRoute once per (family, grid) pair, keeping the best.
/// \pre routeStands(map, options.team) has a value; `families` and `grids` are not empty; at
///   least one grid g has legalSpawnGrid(map, options.team, g) not empty.
/// \detail Pairs in order: families outer, grids inner. Pairs whose grid has an empty
///   legalSpawnGrid are skipped. For the others, searchRoute(map, map_name, options with family =
///   f and grid = g). The result is the first such search's, replaced by a later one's when
///   betterScore(later.score, current.score) (ties keep the earlier); `family` and `grid` are the
///   kept search's. `rollouts` and `seed_tiers` are the sums over the searches run;
///   `best_seed_score` is the best of their best_seed_scores by betterScore (ties to the
///   earlier). So !betterScore(result.best_seed_score, result.score) holds; with one family and
///   one grid the result equals searchRoute's. Independent of options.jobs.
[[nodiscard]] SearchResult searchRouteVariants(GameMap const& map, std::string_view map_name,
                                               SearchOptions const& options,
                                               std::span<SeedFamily const> families,
                                               std::span<SpawnGrid const> grids);
```

`tools/route_search/route_io.hpp`:
- `RouteArgs` gains `std::vector<SeedFamily> seed_families = {SeedFamily::k_plain, SeedFamily::k_modes};`.
- The grammar gains `[--seeds plain|modes|both]`: plain gives {k_plain}, modes {k_modes}, both {k_plain, k_modes} (also the default). It is parsed and ignored with --route.
- "unknown ... spawn grid" in the error list becomes "unknown suit, spawn grid or seed family". The error text for a bad value is "invalid value for --seeds: '<v>'".

`route_search_main.cpp`:
- Calls `searchRouteVariants(map, args.map, options, args.seed_families, args.spawn_grids)`.
- Its stderr summary becomes `route_search: seeds <plain|modes> grid <even|high> won; seed tiers ...`; the rest of the line is unchanged.
- The stdout line is unchanged.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/route/route.hpp` | `//src/unbound/route:route` | 16 |
| `src/unbound/route/route_follow.hpp` | `//src/unbound/route:follow` | 14 |
| `src/unbound/route/route_file.hpp` | `//src/unbound/route:file` | 6 |
| `tools/route_search/route_search.hpp` | `//tools/route_search:route_search_lib` | 9 |
| `tools/route_search/route_io.hpp` | `//tools/route_search:route_io` | 5 |

All dependents are inside `src/unbound/route`, `tools/route_search` and `tools/route_replay`. No header the tree shares is touched.

Size:
- About 13 files: the 5 headers, 5 `.cpp` (route.cpp, route_follow.cpp, route_file.cpp, route_search.cpp, route_io.cpp), `route_search_main.cpp`, `src/unbound/route/BUILD.bazel` and `scripts/dependency_rules.txt`.
- Existing tests are adapted to follow the API: `route_run_test.cc`, `route_io_test.cc`, `route_search_smoke_test.cc`, `route_test.cc` if it builds policies.
- Two modules, about 100 coder turns.

### Derived data

- **Route JSON format:** old files are rejected. Every probe route in `generated/probe/*` and every test fixture string with `"disc"` must be regenerated or edited. Test fixtures are in scope; files in `generated/` are not (they are throwaway).
- **Search results:** the per-map numbers in `docs/status/maps.md` change. The orchestrator takes the four stdout lines from the last commit message and rewrites the bullet: dangerous_crossing's first capture, arx slower, and search time per map about 1.5-4 min with 16 jobs.
- **CLI grammar:** the `--seeds` flag goes in the maps status line.
- `scripts/dependency_rules.txt`: one new line `route -> kinematics`. `docs/MAP.md`'s route line (`route -> physics, rules, world, state, game`) gains kinematics; the orchestrator does that.
- No snapshot, wire, map or kernel change.

## Acceptance criteria

- `LegPolicy` has no `disc` member; `rg -n 'disc_pending|k_disc_aim_behind_mm|k_disc_jump_delay_ticks|\.disc\b' src/unbound/route tools/route_search` is empty.
- `followRoute`'s Doxygen carries steps (1)-(8) as sketched, and each step is implemented as written.
- `routeToJson` writes `"mode"` and `"jump"` with the sketched names. `parseRouteJson` rejects a policy without "mode" or "jump" and an unknown name. The round trip is exact for every mode/jump combination.
- `seedRoutes(..., k_plain)` has 112 and `seedRoutes(..., k_modes)` 224 seeds per spawn point, in the documented order.
- `route_search --map M` with default flags prints a `seeds <family> grid <grid> won` stderr line and reaches tier 5 for each M in katabatic_ta, raindance_t1, arx_novena_ta and dangerous_crossing_t2. The last commit message carries the four stdout lines. Round 4 expects return 23580, 20740, 33600 and 24600 ms. A different value is not a failure, but the commit message says so.
- `--seeds plain`, `--seeds modes` and `--seeds both` parse. `--seeds x` gives `invalid value for --seeds: 'x'`.
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `tools/run_tests.sh` pass.

## Test contract

`routeShapeValid`:
- Each mode and jump value is valid.
- A mode or jump cast from 3 or 2 is invalid.
- The existing classes stay.

`startFollower`:
- jump_pending is true iff policies[0].jump != k_none.
- flick_tick is -1.

`followRoute`, on `flatFlagCourse()` with hand-built `PlayerState`s (as the existing route_run_test does):
- **k_default:** while jetting, thrust_z == 1 and move_forward true outside the final zone; identical inputs across the hysteresis classes as before.
- **k_low:**
  - While jetting, thrust_z == 0 and move_forward true.
  - With the next leg k_high, compute the reserve for a chosen speed and plan (use the published constants and `suit::describe`). Energy one unit above the reserve gives jet_held (given the hysteresis is on). Energy at or below it gives no jet.
  - With the next leg not k_high, there is no reserve gate.
  - On the last leg (A+R+1) there is no next leg and no gate.
- **k_high:**
  - The hysteresis stays on down to energy 1 and turns off at 0.
  - Landing bands, using states whose land/plan ratio is clearly inside each band (for example grounded and still means land 0, airborne high and fast means land > plan): land >= plan gives jet false and move_forward false; between the coast share and 1 gives move_forward false with the jet per the hysteresis and thrust_z 1; below the coast share gives move_forward true.
  - Do not test exact band edges in float.
- **Final zone:** inside it the mode is ignored. A k_low or k_high final leg behaves like the existing final-zone tests.
- **Advance:** a k_high waypoint leg with plan below k_leg_radius_mm and above k_high_advance_radius_mm does not advance while airborne and does advance when grounded. Airborne with plan below k_high_advance_radius_mm, it advances. A k_low or k_default leg advances airborne, as before.
- **Jump:**
  - A pending jump while airborne stays pending, with no jump or fire.
  - Grounded with shield below the threshold, it stays pending.
  - Grounded at the threshold: on that call jump_pressed. Over that call and the next k_flick_ticks-1 calls, view_yaw - yaw == k_flick_yaw_offsets[k] and view_pitch == k_flick_pitches[k]; move keys and jet_held are false; fire_pressed only on call k_flick_fire_tick; aim_target nullopt. Then flick_tick == -1 and normal inputs resume.
  - Advancing into a leg with a jump sets jump_pending.
  - No fire outside a flick.

`noteFlagEvents`: jump_pending and flick_tick are unchanged by a grab.

`routeToJson` / `parseRouteJson`:
- Round trip for each of the 3 x 2 policy combinations.
- Missing "mode", missing "jump", an unknown name, or a non-string value is an error.
- A file with "disc" but no "mode" is an error.

`seedRoutes`:
- Sizes 112 and 224 per point.
- Order: the pattern index sits between jet and arrive. Assert seed[1] and seed[2] / seed[4] relations as the existing order test does.
- Each k_modes pattern has its documented per-leg values.
- Every seed is routeShapeValid.

`searchRouteVariants`:
- Sums of rollouts and seed_tiers over the pairs run.
- With one family and one grid it equals searchRoute.
- `family` and `grid` name the kept search.
- Pairs with an empty grid are skipped.
- Use small caps (`max_rollouts_per_start` 0 or small) on the flat course.

`parseRouteArgs`: the `--seeds` values, the default, last-wins, and the error string.

Smoke (`route_search_smoke_test`, manual/smoke tag):
- A seeds-only search on katabatic_ta over both families finds a tier-5 route that survives the file round trip. This adapts today's test; round 4 found tier-5 seeds in both families.
- The capped search stays independent of jobs and never worse than its best seed.

Must not be tested:
- Exact search results per map (return ms, armor).
- The tuning constants' values.
- Exact speeds after a disc jump.

## Playtest steps

P-MOV-36, route video with leg modes and the flick:
1. Run `bazel run //tools/route_search:route_search -- --map dangerous_crossing_t2 --out /tmp/dc.json` and `bazel run //tools/route_search:route_search -- --map katabatic_ta --out /tmp/kata.json`.
2. For each file, run `bazel run //tools/route_replay:route_replay -- --route /tmp/<f>.json --out /tmp/<f>.ubreplay`, then `./play --replay /tmp/<f>.ubreplay`.
3. Check:
   - **Correct:** high legs climb, then come down near the next waypoint and keep skiing. Low legs stay near the ground with short forward jet bursts. A flick, where the route has one, reads as a quick look back with a strong forward push.
   - **Wrong:** the runner hovers or stalls mid-air at a high leg's end, or lands far past the waypoint and turns back. A flick that fires without a push.
   - **Over-corrected:** high legs that never use their height (coasting before the climb).

## Sequencing

1. **`route.hpp`, `route.cpp`:** the enums, new constants, `LegPolicy` without `disc`, `routeShapeValid`. In the same step, change every use of `.disc` in `route_follow.cpp`, `route_file.cpp`, `route_search.cpp` and the tests minimally so the tree builds:
   - follower: `jump != k_none` where it read `disc`;
   - file: write/read "jump" as a string;
   - search: the disc dimension becomes the jump toggle.
   The tree is green but the follower behaviour is still the old disc (an intermediate state).
2. **`scripts/dependency_rules.txt`** (`route -> kinematics`) and `:follow` deps (`//unbound/kinematics:tuning`, `//unbound/common:suit`). Then `route_follow.hpp/.cpp`: FollowerState and followRoute steps (1)-(8), startFollower, noteFlagEvents Doxygen. Adapt the existing follower tests in `route_run_test.cc` that pinned the old disc (rewrite DiscFires*/DiscWaits*/AdvancingSetsTheNewLegsDisc/StartFollower* to the new contract; list them in the report).
3. **`route_file.hpp/.cpp`:** the "mode" and "jump" keys and errors. Adapt `route_io_test.cc` fixtures.
4. **`route_search.hpp/.cpp`:** SeedFamily, seedRoutes patterns, neighbours (jump toggle, mode +1, +2), SearchOptions/SearchResult family, `searchRouteVariants` replacing `searchRouteGrids`. Adapt the SeedRoutes and SearchRouteGrids tests and the smoke test.
5. **`route_io.hpp/.cpp` and `route_search_main.cpp`:** `--seeds`, the stderr line.
6. Run `route_search --map M --jobs 16` for the four maps (about 1.5-4 min each) and put the four stdout lines in the last commit message.

Each step builds on its own. It touches only `src/unbound/route`, `tools/route_search` and `scripts/dependency_rules.txt`, so it can run beside any plan outside those paths.

## Out of scope / follow-ups

- A jump on the first return leg (fired at the grab).
- A low-mode slope rule (bowl landings).
- Search breadth so one search over both families does not lose (RR-7). That would let the two-search cost go and might win arx back.
- `--seed FILE` (RR-9): a saved route as an extra start, so a re-run from an old best can never lose.
- More jump kinds (RR-3).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (route -> kinematics named); no include cycle.
- [x] Blast radius filled in; no shared header; fits the size limit.
- [x] Simulation invariants hold (follower outside the sim; stepWorld untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
