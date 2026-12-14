# PLAN-RUNWAY-flag-run-routes: automated flag-run routes, the series

Status: runway (not implementable; no coder reads this as a task)
Concept rows: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s, fast-route setup can exceed 45 s, no or only highly visible back-to-front routes); guidance/unbound - movement.csv "achivable speeds?" (>300 km/h on good CTF routes, at a cost of health).
Owner: planner + developer.

A piece becomes its own `PLAN-<slug>.md` in the template's shape.

## Goal of the series

Generate fast, humanly executable capture routes from the map geometry and the exact physics, for automated route videos, bots that run flag routes, and map-design evaluation.
Today's objective is pure min-max of the quickest return (grab to capture). Hidden or short-setup routes are not a goal yet.

## State

Route search (`tools/route_search`: spawn grids, plain/modes/site seed families, survey, depth stage), the route library (`src/unbound/route/`: `:route`, `:follow` with `stepRouteRun`, `:file`), `tools/route_replay`, the terrain-aware leg controller (RR-10) and the configure page's route viewer have landed; their current state and the per-map baselines are in `docs/status/maps.md` (tools bullets).
All four maps (katabatic_ta, raindance_t1, dangerous_crossing_t2, arx_novena_ta) capture at tier 5 with the default search; routes are in `routes/`.
P-MOV-34 to P-MOV-40 wait for the developer.
Next by the developer's order: RR-2 (bots).

## Decisions that still bind

- **Closed-loop routes.** A route is a spawn plus legs: a plan-view waypoint and a per-leg policy. One controller reads the agent state each tick; no open-loop per-tick input lists are stored; videos and bots both run the controller.
- **Objective, lexicographic:** tier first (alive, grab, capture, armor lost <= 50 % of start armor), then return ticks, then total ticks, then armor lost. A run that dies after a grab ranks above one that never grabbed. A 40 s setup may be worth it for a fast return.
- **Propulsion so far:** ski, jet, disc S. Grenades, thumper and rubber bounces come later (RR-3). Suit: light by default; medium and heavy selectable.
- **Human limits:** turn-rate cap 360 deg/s, minimum leg duration 0.5 s.
- **Plan order:** bot follower (RR-2), then more propulsion (RR-3).
- **Route format is game-side** (`src/unbound/route/`, JSON via nlohmann; a game target that links `:file` brings json into the binary, approved). The search does not know the replay format.
- **Spawns must be legal:** `spawnPickAllowed` (`rules/spawn_select.hpp`) is the only legality rule.
- Spawn-yaw tricks are dropped: the follower turns to leg 0 on its first tick.

## Measured facts for open pieces

- Engine: a pure `stepWorld` loop is bit-identical to `GameServer::tick()` for a solo agent; about 70-85k ticks/s; a `WorldState` copy about 30 ns; a scored rollout of up to 120 s about 0.15 s.
- Depth probes (`probes/route-depth-1/`, `-2/`, BASE `eaf6fe6`): structural neighbours (insert or remove a waypoint) and more than one restart round gave no gain; structural neighbours made katabatic worse (greedy path dependence).
- Peak speeds stay around 50-90 m/s; the concept row's >300 km/h is not reached.

## Pieces to plan

### RR-2 Bot route follower

- **Trigger:** now (developer order), when the developer confirms.
- **What it is:** session bots (`server/bot_roster.hpp`, per-tick bot input) run a route file on a CTF map, for training and practice. RR-2 decides which session target links `src/unbound/route/:follow`; bots call `followRoute` per tick against the server's world (the server owns the world).
- **Premises:** a bot runs under the server's spawn rules, the spawn hold and other agents. The follower is closed-loop but its tolerance of perturbation is unmeasured; RR-6 may become a prerequisite.
- **Open issue nearby:** 26-09-07-19 (view yaw of bots in side view).
- **Pair:** high if the follower crosses the sim boundary; normal otherwise.

### RR-10 follow-ups

A jump at the grab (first return leg), a slope rule in low mode, more jump kinds (with RR-3).

### RR-3 More propulsion

- **Trigger:** RR-2 merged, or earlier on request.
- **What it is:** impact and impulse grenades (arm throws), the thumper, rubber-grenade bounces as further `LegPolicy` actions. A rubber patch is a `WorldState::rubber_patches` entry; `rubberBounce` is in `physics/rubber_patch.hpp`.
- **Probe first:** per weapon, the best self-propulsion timing on `course_dims`' probe map (as `disc_plan` was found); then whether a seed family with the new action beats disc-only on a map.
- **Pair:** normal.

### RR-4 Elevated stands on new maps

- **Trigger:** a new map stays below tier 5.
- **What it is:** a final-approach rule for stands on terraces or towers: arrive from above and brake at the stand's edge. May need a vertical waypoint target.
- **Premises:** the touch cylinder is 1500 mm radius, 3000 mm half height (`unbound/game/flag.hpp`) and needs a clear line through the map; measure the vertical gap, not the plan distance.
- **Pair:** normal.

### RR-5 Rollout checkpoints

- **Trigger:** search wall time (180-488 s per map) bothers the developer, or RR-3 widens the parameter vector.
- **What it is:** keep the incumbent's state at each leg start; a neighbour changing only leg k re-simulates from leg k's start. Contract: a resumed rollout equals the full rollout bit for bit.
- **Pair:** low.

### RR-6 Robustness

- **Trigger:** RR-2 needs it, or videos show routes that only work with tick-exact input.
- **What it is:** accept a route only if it meets its tier under a few perturbed rollouts (a few ticks of timing jitter, about 1 degree of aim jitter), from a seeded generator in the tool, never in the sim.
- **Pair:** normal.

### RR-8 Map-design report

- **Trigger:** now possible (four maps have routes); offer it when the developer asks.
- **What it is:** per map, the best route's exit time against the gametypes "routes" row, return time, peak speed against the movement row, whether a back-to-front route exists, and setup time, as a table.
- **Pair:** low.

### RR-9 Reference routes from the classic games

- **Trigger:** the developer supplies references as route JSON.
- **What it is:** the search starts from a reference as an extra seed and reports tier and return time; may need only a `--seed FILE` flag (`parseRouteJson` accepts any valid route).
- **Pair:** low.

## Open decisions for the developer

- Whether the armor budget (50 %) stays the default after P-MOV-34.
- Whether hidden or short-setup routes become a scored objective, and how they are measured (visibility from the enemy base, setup time).

## Probe rules

- Check the spawn against `spawnPickAllowed` before trusting any capture count.
- Fix the decision rule before the run, and give a sanity line reproducing the previous round's numbers; patches stack.
- A stall or stuck rule must not fire during a hover at a stand.
- About 1800 rollouts per map take about 4-5 min of one-thread time.

## For the orchestrator

Run nothing from this file as a task. Wake the planner for RR-2 when the developer confirms, or for a further search piece if P-MOV-39/40 call for one. Offer RR-5 only on complaints about search time.
