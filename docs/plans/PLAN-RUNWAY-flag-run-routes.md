# PLAN-RUNWAY-flag-run-routes: automated flag-run routes, the series

Status: runway (not implementable; no coder reads this as a task)
Related: docs/plans/PLAN-route-search.md (part 1, ready)
Backlog source: developer request in a planning session, 2026-12-01. No backlog file; the request is quoted in `PLAN-route-search.md`'s header.
Concept rows: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s, fast-route setup can exceed 45 s, no or only highly visible back-to-front routes); guidance/unbound - movement.csv "achivable speeds?" (>300 km/h on good CTF routes, at a cost of health).
Owner: planner + developer.

This file hands the route work from one planner session to the next and tells the orchestrator when to ask for the next piece.
A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as pieces land.

## Goal of the series

Generate fast, humanly executable capture routes from the map geometry and the exact physics, for three consumers:
1. automated route videos;
2. bots that run flag routes;
3. map-design evaluation.

Today's objective is pure min-max of the quickest return (grab to capture). Hidden or short-setup routes are not a goal yet.

## State

- **Part 1, `PLAN-route-search.md` (ready, not started).** A testonly package `tools/route_search/`:
  - route data (`Route`, `LegPolicy`, `HumanLimits`, `RouteScore`);
  - the closed-loop follower `followRoute`;
  - `rollRoute` through pure `stepWorld`, with milestone tiers;
  - a spawn-zone grid with a seed family, then a coarse-to-fine pattern search (`--jobs`, deterministic);
  - route JSON and a per-tick TSV trace;
  - CLI `route_search`.
  
  Acceptance is a tier-5 route on katabatic_ta, captured within the 50 % armor budget. Playtest P-MOV-34.
- Nothing else in the series is planned.

## Decisions that still bind (developer, 2026-12-01)

- **Closed-loop routes.** A route is a spawn plus legs: a plan-view waypoint and a per-leg policy (jet hysteresis, disc jump, arrival height at stands). One controller reads the agent state each tick. No open-loop per-tick input lists are stored; videos and bots both run the controller.
- **Objective, lexicographic.** First the tier (hard requirements: alive, grab, capture, armor lost <= 50 % of start armor). Then return ticks, then total ticks, then armor lost. A run that dies after a grab still ranks above one that never grabbed. Giving up is never cheaper than meeting a requirement.
- **Propulsion in part 1:** ski, jet, disc S. Impact and impulse grenades, the thumper and rubber-grenade bounces come later. Suit: light by default; medium and heavy selectable; heavy only in edge cases.
- **Human limits:** a turn-rate cap (360 deg/s) and a minimum leg duration (0.5 s). There is no robustness or perturbation check in part 1.
- **Map order:** katabatic_ta and raindance_t1 (the refined postfix variants), then dangerous_crossing_t2 and arx_novena_ta.
- **Plan order after part 1:** video playback, then the bot follower, then more propulsion.
- **Spawns must be legal:** `spawnPickAllowed` (`rules/spawn_select.hpp`) is the only legality rule. The search never invents a spawn outside the team's zone.

## What the probes established

Patches and outputs are in `generated/probe/route-search-<n>/`. Each round's patch stacks on the previous one; round 4's patch holds all four probe binaries under `tools/course_dims/route_probe*.cpp`. BASE: n=1 `040d190`, n=2 `4f22eb6`, n=3 and n=4 `00cf131`.

- **Engine.** A pure `stepWorld` loop is bit-identical to `GameServer::tick()` for a solo agent. Speed is about 70-85k ticks/s; a `WorldState` copy costs about 30 ns; a scored rollout of up to 120 s costs about 0.15 s.
- **katabatic_ta** (legal spawns, probe 4): 17 of 1792 seeds capture, 6 of them within budget.
  - Best: grab at 54.0 s, capture at 76.2 s, return 22.3 s, armor 500 -> 387, peak 52.5 m/s (189 km/h; the concept row's >300 km/h is not reached yet).
  - Drift correction: 14 captures with it against 3 without. Arrival height: 12 against 5.
- **raindance_t1**: no capture in any round.
  - Approaches pass under the elevated enemy stand by about 15 m.
  - The best probe-4 run grabs, reaches 1.7 m (plan) from its own stand but 3.4 m below it (the touch allows 3 m), falls off the stand's terrace and hovers underneath until timeout.
- **Pitfalls found:**
  - On katabatic_ta, a straight line from behind the own flag stalls against an obstacle 14 m out.
  - A short stall abort (2 m in 3 s) kills hovering arrivals at stands. Skip the stall check near a stand and use a long window.
  - Probes 1-3 used spawns 50 m before or behind the own flag. Those lie outside the spawn zone on both maps, so their capture counts are not evidence.

## Pieces to plan

Each piece names its trigger (when the orchestrator should offer it), what to read first, and the premises already known.

### RR-1 Route video playback

- **Trigger:** `PLAN-route-search` merged.
- **What it is:** `tools/scene_viewer` and `tools/scene_replay` take `--route FILE`. The ego (or a scripted bot) is driven by `followRoute` against the scene's live state, and the run is recorded as screenshots or a `.ubreplay`. The route JSON's `spawn_mm`, legs and loadout set up the scene. Camera choices come from the existing scene grammar.
- **Read first:** `tools/scene_viewer/scene_script.hpp` (grammar, agent specs, `k_scene_tick_ms`, the 10 ms shot rule), `scene_runner.hpp`, `tools/scene_replay/scene_replay_run.hpp` (`setBotInput`, `placeAgent`), the merged `tools/route_search/route_run.hpp`.
- **Premises to verify or probe:**
  - The scene runner's world equals `rollRoute`'s world for the same route (team, flags, constraint, spawn hold), so the video shows the scored run. Check with a `scene_trace` digest against the route's TSV.
  - `scene_replay` runs a `GameHost` with match rules, a warm-up 0 and a spawn orb: the spawn hold must not delay the route.
- **Edges:** `tools/scene_viewer -> tools/route_search` and/or `tools/scene_replay -> tools/route_search`, new in `scripts/dependency_rules.txt`.
- **Pair:** normal; the art critic only if camera framing is in scope.
- **Cost:** a scene_viewer run is outside the sandbox and a lone command.

### RR-2 Bot route follower

- **Trigger:** RR-1 merged, or the developer asks for bots first.
- **What it is:** session bots (`server/bot_roster.hpp`, per-tick bot input) run a route file on a CTF map, for training and practice.
- **First step:** move `Route` / `LegPolicy` / `HumanLimits` (data) and `followRoute` out of the testonly tool into a library a `src/` package may depend on (e.g. a new `src/unbound/route/`, deps state/kinematics/world only). That is an architecture decision for the developer; name it in the plan.
- **Premises:**
  - A bot runs under the server's spawn rules, the spawn hold and other agents.
  - The follower is closed-loop, so it tolerates perturbation, but unmeasured. Robustness (RR-6) may become a prerequisite.
- **Open issues nearby:** 26-11-03-18 (bots never respawn), 26-11-05-10 (batched mode change may seat a bot on a missing team), 26-09-07-19 (view yaw of bots in side view).
- **Pair:** high if the follower moves into `src/` across the sim boundary; normal otherwise.

### RR-3 More propulsion

- **Trigger:** RR-2 merged (developer order), or earlier on request.
- **What it is:** impact and impulse grenades (arm throws), the thumper, and rubber-grenade bounce routes ("advanced"), as further `LegPolicy` actions with their own gates. A rubber patch is a `WorldState::rubber_patches` entry; `rubberBounce` is in `physics/rubber_patch.hpp`.
- **Premises to probe:** per weapon, the best self-propulsion timing on `course_dims`' probe map, the same way `disc_plan` was found (fire tick, jump tick, aim offset). Then whether a seed family with the new action captures on a map where disc-only does not.
- **Pair:** normal.

### RR-4 Elevated stands; raindance_t1 and the next maps

- **Trigger:** `PLAN-route-search` merged. First run the CLI on raindance_t1, dangerous_crossing_t2 and arx_novena_ta and record each map's best tier here. Plan only for the maps that stay below tier 5.
- **What it is:** a final-approach rule for stands on terraces or towers: arrive from above and brake at the stand's edge, instead of jetting up from below. The probe evidence is raindance_t1 (above). It may also need return-leg seeds (one return waypoint) and a vertical waypoint target.
- **Premises:** the touch cylinder is 1500 mm radius and 3000 mm half height (`unbound/game/flag.hpp`). The stand height comes from `initialFlags`; the terrace edge is unknown and needs a geometry query (`spawnSurfaceHeight` around the stand) in the probe.
- **Pair:** normal.

### RR-5 Rollout checkpoints

- **Trigger:** part 1's search wall time matters to the developer (more maps, more starts), or RR-3 widens the parameter vector.
- **What it is:** keep the incumbent's (`WorldState`, `FollowerState`, score accumulators) at each leg start. A neighbour that changes only leg k and later re-simulates from leg k's start. The contract: a resumed rollout equals the full rollout bit for bit.
- **Pair:** low once the merged `rollRoute` is read.

### RR-6 Robustness

- **Trigger:** RR-2 needs it (bots in live matches), or videos show routes that only work with tick-exact input.
- **What it is:** accept a route only if it still meets its tier under a few perturbed rollouts: timing jitter of a few ticks and aim jitter of about 1 degree. This is deterministic jitter from a seeded generator in the tool, never in the sim. The developer declined it for part 1.
- **Pair:** normal.

### RR-7 Search breadth

- **Trigger:** the developer judges part 1's routes too narrow (P-MOV-34), or RR-4 needs it.
- **What it is:** add and remove waypoints in the pattern search, return-leg seeds, a wider lateral or behind family, and spawn-yaw tricks.
- **Pair:** normal.

### RR-8 Map-design report

- **Trigger:** routes exist for at least three maps.
- **What it is:** per map, the best route's exit time (grab to safe distance) against the gametypes "routes" row (approx 20 s), its return time, peak speed against the movement row (>300 km/h), whether a back-to-front route exists (the row wants none, or only highly visible ones), and the setup time. Output as a table the developer reads when editing maps.
- **Pair:** low.

### RR-9 Reference routes from the classic games

- **Trigger:** the developer supplies references.
- **What it is:** the developer mentioned route videos of the classic maps. Agents cannot watch video, so the developer (or a transcription) gives a reference route as spawn plus waypoints in a route JSON. The search then starts from it as an extra seed and reports the tier and return time against our physics. `parseRouteJson` already accepts any valid route, so this may need no code beyond a `--seed FILE` flag.
- **Pair:** low.

## Open decisions for the developer

- RR-2: where the follower lives once a `src/` package needs it (a new `src/unbound/route/` or an existing package).
- Whether the armor budget (50 %) stays the default after P-MOV-34.
- Whether "hidden or short-setup" routes (the competitive preference the developer described) become a scored objective later, and how they would be measured (visibility from the enemy base, setup time).

## Open issues touching this work

None filed for routes. Bot issues listed under RR-2.

## Probe lessons

- Check the spawn against `spawnPickAllowed` before trusting any capture count.
- Fix the decision rule before the run, and give a sanity line that reproduces the previous round's numbers; patches stack.
- A stall or stuck rule must not fire during a hover at a stand.
- The touch is a cylinder: measure the vertical gap, not the plan distance.
- Seed grids of about 1800 rollouts per map take about 4-5 min of one-thread time; size briefs by that.

## For the orchestrator

Run nothing from this file as a task.

When `PLAN-route-search` merges:
1. Record its stdout line (tier, return time) in `docs/status/maps.md`'s tools bullet.
2. Copy P-MOV-34 into PLAYTEST.md.
3. Tell the developer that RR-1 (video) is next and RR-4's map runs are due.
4. Wake the planner when the developer picks one.

Later:
- When P-MOV-34 comes back, bring its verdict to the next planner session; it may reorder RR-6 and RR-7.
- Offer RR-5 only if the developer complains about search time.
- Offer RR-8 once three maps have routes.
