# PLAN-scene-replay-route-agent: route-following bots in scene_replay

Status: ready
Pair: normal
Backlog source: docs/backlog/short-videos.md:
- video 3: "same 3 routes incoming as 2nd video, but a second heavy bot stands near the flag";
- video 4: "light bot doing a side route".

Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A flag runner that follows a searched route (`routes/*.json`) and scripted defenders run in one GameHost match and one recording.
`route_replay` records a route only alone; `scene_replay` scripts only open-loop inputs.
With `--route-agent <i>=<file>`, scene_replay's agent i is driven each tick by the route follower (`route::followRoute`), so video 3's defenders can stop the very capper that video 2 shows capping.
Part 5 of the series (`PLAN-unbound-alphabet.md`, follow-ups).

## Scope

- In:
  - `--route-agent <i>=<file>` (repeatable) in `scene_replay`: parsing, file loading, applying the route's suit, weapons, team and airborne spawn to agent i, and per-tick `followRoute` input with `noteFlagEvents` after each tick;
  - the dependency rule `tools/scene_replay -> route`;
  - a demo script.
- Out:
  - side routes or hand-made routes (video 4 authors its own route file in its plan);
  - routes in `scene_viewer` or `scene_trace`;
  - a respawned route agent resuming its route;
  - any change to `//src/unbound/route`.

## Current state

- `tools/scene_replay/scene_replay_args.hpp`: `parseSceneReplayArgs` takes `--mode`, `--viewer`, `--team-score` and `--clock-left` out of argv wherever they stand (the last one wins). The rest goes to `parseSceneArgs`, then checks 3 to 11 run in a stated order. It is pure.
- `tools/scene_replay/scene_replay_run.hpp` `runSceneReplay(args, base_map, config, work_dir)`:
  - agent i is id i, and agent 0 is the host's ego;
  - pre-roll until live, `placeAgent` of every body, optional staging, then for each tick 0..`lastSceneTick(script)`: `sceneInputsForTick(script, host.state(), tick)`, then `host.setBotInput(agents[k].spawn.agent_id, ...)` for every agent, the ego included (`scene_replay_run.cpp:157-166`), `step()`, and the trace from `host.state()` and `host.events()`.
- `tools/scene_replay/scene_replay.cpp`: the CLI main; bad arguments exit 2.
- Scene grammar (`tools/scene_viewer/scene_script.hpp`):
  - `SceneAgentSpec` has suit, loadout_index, weapons, arm_item, x_mm, y_mm, z_mm (nullopt = on the surface), team, yaw_deg, flag_team, colours, name, armor_pct and energy_pct;
  - the ego's own top-level fields are `suit`, `weapons`, `arm_item`, `ego_team`, `--spawn-xy` and `spawn` (`SceneSpawn::k_ground`, or `k_air` = `makeSpawnState`'s own 10 m spawn height).
- Route library `//src/unbound/route` (targets `:route`, `:follow`, `:file`):
  - `parseRouteJson(text)` gives `RouteParse` (route or error); `Route` has `map_name` (JSON key `"map"`), team, suit, weapons (`k_route_weapons`: sword, disc launcher S), `spawn_x_mm` and `spawn_y_mm`;
  - `routeShapeValid(route)`; `routeStands(map, team)`; `startFollower(route)`;
  - `followRoute(route, stands, map, agent, max_energy, &state)` (pre: agent alive, max_energy > 0);
  - `noteFlagEvents(route, events.flags, agent_id, &state)`.
- `startRouteRun` spawns the runner by `makeSpawnState(map, spawn_x, spawn_y, Loadout{suit, weapons}, 0)`: feet `k_spawn_height_above_ground_mm` (10 m, `rules/spawn_state.hpp`) above `spawnSurfaceHeight`, airborne, and `max_energy` is that body's energy (`route_follow.cpp:247-261`).
- Routes in `routes/`: `katabatic_ta.json`, `raindance_t1.json`, `dangerous_crossing_t2.json`, `arx_novena_ta.json`; all light, team 1. The search's numbers for them are in STATUS maps (route search bullet).
- `tools/route_replay` prints the same grab and capture times as the search for one route alone.
- `scripts/dependency_rules.txt:1093-1103` lists `tools/scene_replay`'s allowed edges; `route` is not among them. `tools/route_replay -> route` exists.

## Design

### Arguments (`scene_replay_args`, pure)

- `SceneReplayOptions::route_agents`: `std::vector<SceneRouteAgentArg>` with `{int agent; std::string file;}` in argv order. `--route-agent` is taken out of argv like `--mode`, and a bare `--route-agent` as the last argument gives `"--route-agent needs a value"` in check 1.
- Check 12, after 11, for each `--route-agent <v>` in argv order:
  - `<v>` not a decimal int, `=`, then a non-empty path: `"invalid --route-agent '<v>'"`;
  - i outside `[0, agents.size())`: `"--route-agent: no agent <i>"`;
  - i already named: `"--route-agent: agent <i> already follows a route"`.
- Check 13: the lowest action index whose agent is a route agent: `"agent <i> follows a route and takes no --do actions"`. Then the lowest route agent with `flag_team != 0`: `"agent <i> follows a route and cannot start with a flag"`.

### Loading (`scene_replay.cpp`)

For each route agent, the main reads the file:
- unreadable: `"--route-agent <i>: cannot read '<file>'"`;
- a parse error: `"--route-agent <i>: <RouteParse error>"`.

Each is printed as the other argument errors are and exits 2. Then it calls `applySceneRouteAgents`, and on an error message prints it and exits 2.

### Applying (`scene_replay_run`, pure)

`applySceneRouteAgents(script, route_agents, map, mode)` checks each agent in ascending index and returns the first error:
- `!routeShapeValid(route)`: `"agent <i>: route is not valid"`;
- `route.map_name != script.map_name`: `"agent <i>: route is for map '<map_name>'"`;
- `route.team > rulesFor(mode).team_count`: `"agent <i>: route team <t> is beyond <mode>'s <n> teams"`;
- `!routeStands(map, route.team)`: `"agent <i>: map has no stands for route team <t>"`.

Otherwise it sets the agent's spec:
- suit = route.suit; weapons = route.weapons; loadout_index 0; arm_item and grenade as the default spec has them;
- team = route.team; x_mm, y_mm = the route spawn; z_mm = `spawnSurfaceHeight(map, x, y) + k_spawn_height_above_ground_mm`; yaw 0.

For agent 0 the same values also go into the ego's top-level fields (`suit`, `weapons`, `ego_team`, the spawn column, `spawn = SceneSpawn::k_air`), whichever ones `buildSceneSetup` reads. So the ego's body starts where `startRouteRun`'s does. Name, colours, armor_pct and energy_pct are kept (video 3 lowers a capper's armor).

### Run (`runSceneReplay`)

`runSceneReplay` gains `std::span<SceneRouteAgent const> route_agents` (`{int agent; route::Route route;}`). Per route agent it keeps a `FollowerState` from `startFollower`, its stands, `max_energy` and a `stopped` flag.
- `max_energy` is the agent's `vitals.energy` in `host.state()` just before tick 0, after placement and staging. With `energy=` staged below full, the hysteresis scales to that start; the run documents this.
- Each tick, after `sceneInputsForTick`:
  - the route agent's input is `followRoute(route, stands, base_map, agent, max_energy, &follower)` when it is present in `host.state()` with armor above 0 and not stopped;
  - otherwise its input is a default `PlayerInputState`, and once a present-and-alive agent is found dead or absent, `stopped` stays true for the rest of the run (a respawned body idles).
- After `step()`: `noteFlagEvents(route, host.events().flags, agent, &follower)` for each route agent that is not stopped.
- The trace, digest and file contract are otherwise unchanged; a run without `--route-agent` produces byte-identical output to today.

### Dependency and demo

- `scripts/dependency_rules.txt`: add `tools/scene_replay -> route` under the scene_replay block with a comment ("a route agent is driven by the route follower").
- BUILD: `scene_replay_run` and `scene_replay` gain `//src/unbound/route:follow` and `//src/unbound/route:file` as they need.
- Demo `tools/scene_replay/scenes/demo_c_route_runner.sh`, shaped like `demo_a_crossfire.sh`: `--map katabatic_ta --mode ctf --route-agent 0=routes/katabatic_ta.json --viewer 0 --until 40000 --digest - --out generated/scene_replay/demo_c_route_runner.ubreplay`. The header comment states what correct looks like: a grab and a capture by agent 0 in the digest.

### Public API sketch

```cpp
// tools/scene_replay/scene_replay_args.hpp
/// \brief One `--route-agent <i>=<file>`: scene agent `agent` follows the route in `file`.
struct SceneRouteAgentArg {
    int agent = 0;
    std::string file;
    friend bool operator==(SceneRouteAgentArg const&, SceneRouteAgentArg const&) = default;
};
// SceneReplayOptions gains:
//   /// `--route-agent <i>=<file>`, repeatable, in argv order.
//   std::vector<SceneRouteAgentArg> route_agents;
// parseSceneReplayArgs' \detail gains check 1's flag, checks 12 and 13 (Design), unchanged
// otherwise.

// tools/scene_replay/scene_replay_run.hpp
/// \brief A loaded route agent.
struct SceneRouteAgent {
    int agent = 0;
    route::Route route;
};

/// \brief Gives each route agent its route's body and start; nullopt, or the first error.
/// \pre every `route_agents[k].agent` indexes `script->agents`, no index twice, none carries a
///   flag and none has a `--do` action (parseSceneReplayArgs' checks 12 and 13); `map` is the
///   scene's map.
/// \detail <the checks and their messages, in order, and the spec writes of the Design>. On an
///   error `*script` is unchanged. Pure.
[[nodiscard]] std::optional<std::string> applySceneRouteAgents(
    SceneScript* script, std::span<SceneRouteAgent const> route_agents, GameMap const& map,
    ModeKind mode);

/// \brief <existing brief>
/// \detail <existing text>, plus: each route agent's input is followRoute's while it is alive and
///   has not died before, a default input after; noteFlagEvents runs after every tick for each
///   route agent still following; max_energy is the agent's energy before tick 0. Without route
///   agents the output equals the existing contract's byte for byte.
/// \pre <existing>; `route_agents` went through applySceneRouteAgents for this script and map.
[[nodiscard]] SceneReplayResult runSceneReplay(SceneReplayArgs const& args,
                                               GameMap const& base_map, GameConfig const& config,
                                               std::filesystem::path const& work_dir,
                                               std::span<SceneRouteAgent const> route_agents);
```

### Blast radius

- `scene_replay_args.hpp` (`//tools/scene_replay:scene_replay_args`, rdeps 6) and `scene_replay_run.hpp` (`:scene_replay_run`, rdeps 4); testonly tool targets nothing else depends on.
- Files: `scene_replay_args.hpp/.cpp`, `scene_replay_run.hpp/.cpp`, `scene_replay.cpp`, `tools/scene_replay/BUILD.bazel`, `scripts/dependency_rules.txt`, `scenes/demo_c_route_runner.sh`; 9 files, 1 tool module plus the rules file, about 70 coder turns.

### Derived data

None: no state, wire, snapshot or kernel change. Existing scene_replay runs keep their bytes (acceptance below).

## Acceptance criteria

- Without `--route-agent`, `tools/scene_replay/scenes/demo_a_crossfire.sh` writes a file byte-identical to the one `main` writes (the coder compares `sha256sum` before and after and quotes both in the commit message).
- For each of `routes/katabatic_ta.json`, `routes/raindance_t1.json` and `routes/dangerous_crossing_t2.json`, a run `--map <route map> --mode ctf --route-agent 0=<file> --viewer 0 --until 40000 --digest -` prints a grab and a capture by agent 0. The coder's commit message lists, per route, the digest's grab and capture `t_ms` next to `route_replay`'s grab and capture times for the same file.
  - Decision rule: a missing grab or capture on any of the three routes stops the plan at step 3; the coder reports to the orchestrator and the plan goes back to the planner.
  - Tick differences between the two tools are expected (a match host, not the bare stepper) and are recorded, not fixed.
- The args checks 12 and 13 and `applySceneRouteAgents`' errors give the documented messages (pinned by `scene_replay_args_test` and `scene_replay_run_test`).
- `scripts/dependency-graph.sh --check` passes with the new rule.

## Test contract

- `parseSceneReplayArgs`:
  - `--route-agent` forms: `1=routes/x.json`, `0=a`, `=a`, `1=`, `x=a`, `-1=a`;
  - an index equal to `agents.size()` vs one below it;
  - a repeated index; a route agent with a `--do` action and with `flag=`;
  - a bare trailing `--route-agent`;
  - the order of checks against an earlier-check error (an unsupported `--mode` wins);
  - two route agents kept in argv order.
- `applySceneRouteAgents` (map from `resolveSceneMap` of a route map; routes built in the test from a parsed `routes/*.json` data file or by hand):
  - each error and their order;
  - on success the agent's suit, weapons, team, x, y and z relation (z − surface height = `k_spawn_height_above_ground_mm`);
  - agent 0 also sets the ego's top-level fields;
  - name and armor_pct kept;
  - `*script` unchanged on error.
- `runSceneReplay` with a route agent (run test, on `katabatic_ta`):
  - the recording's runner moves toward the enemy stand (its plan distance to the stand falls over the first 5 s);
  - with a scripted second agent killing the runner (armor staged low, a shot at it), the runner idles after death;
  - two equal runs give equal bytes.
  - Keep the run short (`--until` at most 8000) so the test stays under its size budget.
- Smoke (manual): the three-route acceptance runs.
- Do not test: route tuning, exact grab and capture ticks, follower internals.

## Playtest steps

- P-REP-30 Route runner in a scene replay. Run `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main`, then `tools/scene_replay/scenes/demo_c_route_runner.sh`, then `./play --replay generated/scene_replay/demo_c_route_runner.ubreplay`. Correct: the light spawns in the air over its base, flies the route, grabs the enemy flag and caps at home, as `route_replay`'s file of the same route shows. Wrong: the runner stands still, spirals at a waypoint, or starts on the ground. Over-corrected: none.

## Sequencing

1. `scene_replay_args.hpp/.cpp`: `SceneRouteAgentArg`, `route_agents`, checks 12 and 13. Builds alone (no run change).
2. `scripts/dependency_rules.txt` rule and BUILD deps; `scene_replay_run.hpp/.cpp`: `SceneRouteAgent`, `applySceneRouteAgents`, and the `runSceneReplay` parameter and per-tick follower; `scene_replay.cpp` loading and the call (one commit with the signature change and its caller).
3. The demo script and the three-route acceptance runs (the gate in Acceptance).

Disjoint from `PLAN-unbound-alphabet`, `PLAN-clip-edit-cards`, `PLAN-track-chase-pov` and `PLAN-replay-pov-knowledge`; runs in parallel with all of them.

## Out of scope / follow-ups

- A side-route file for video 4 (the video 4 plan authors it or searches it).
- Route agents in `scene_trace` / `scene_viewer`.
- Next parts: see `PLAN-unbound-alphabet.md` "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [ ] Geometric, manoeuvre or search premises carry a probe result: not probed. Whether the follower still captures under a GameHost (match rules, server stepping) is measured by the plan's own step-3 gate, with a stop rule, because a probe would be this implementation.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (new edge `tools/scene_replay -> route` added to the rules file in step 2).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (tool-side input only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
