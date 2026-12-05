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

- **Part 1, route search: merged** (`f19163c`, docs `9242b73`). Testonly package `tools/route_search/` (`route_run.hpp`, `route_search.hpp`, `route_io.hpp`, CLI `route_search`); the route data moved to `src/unbound/route/` with RR-1.
  - katabatic_ta, team 1 light: full capture, return 25.6 s, armor 500 -> 277, peak 60.1 m/s (216 km/h), 1625 rollouts in about 25 s with 16 jobs (`docs/status/maps.md`).
  - CLI: `--map <stem> [--team 1|2] [--suit light|medium|heavy] [--jobs N] [--starts N] [--max-rollouts-per-start N] [--armor-budget-pct 0..100] [--route FILE] [--out FILE] [--trace FILE]`.
  - Open: ISSUE 26-12-01-13 (stall end untested), ISSUE 26-12-01-14 (seed waypoints not bounds-checked).
  - P-MOV-34 verdict (developer, 2026-12-02, on `generated/probe/route-spawn-height-1/high_katabatic_ta.json`): plausible, but the route uses no disc jumps and does not use the bowls (no smooth landings on downslopes, no high jetting). Cause: the controller does not look at the terrain (see RR-10). More search cannot fix it.
- Orchestrator hand-off done (status line, P-MOV-34).
- **RR-1, video: merged.** Library `dfac64b`, replay `4f6e46e`, docs `868a7e4`.
  - `src/unbound/route/` (`:route`, `:follow` with `stepRouteRun`, `:file`) is not testonly, and nothing in the game links it yet.
  - `tools/route_replay` records a route file as a `.ubreplay`. On katabatic_ta its grab, capture and return times equal the search's (return 25.6 s).
  - P-MOV-35 (route video) and P-MOV-34 are open.
  - Nits filed: ISSUE 26-12-02-01 (stepRouteRun "equal" undefined), ISSUE 26-12-02-02 (trace row position point). Also, a capture within the tail of the 12000-tick cap is labelled timeout (documented in maps status).
- **Spawn-height heuristic and map runs:** probe route-spawn-height-1 (BASE `868a7e4`, sanity passed), full default search, team 1, light:

  | Map | Old 4x2 grid | High grid (top 20 % of 8x8) |
  |---|---|---|
  | katabatic_ta | tier 5, return 25.6 s, armor 500->277 | tier 5, return 23.6 s, armor 500->393 |
  | raindance_t1 | tier 5, return 21.7 s | tier 3 (the winning start is low) |
  | dangerous_crossing_t2 | tier 3 | tier 3 |
  | arx_novena_ta | tier 5, return 33.6 s | tier 5, return 30.05 s |

  - Searches take 24-51 s with 16 jobs. The route JSONs are in `generated/probe/route-spawn-height-1/`.
  - Round 2 (`generated/probe/route-spawn-height-2/`): a union of old and high points was worse than either grid alone (katabatic 26.7 s, raindance tier 3, arx 33.6 s). Seed rank predicts the final result poorly.
  - Decision (developer): **`PLAN-route-spawn-grid.md` (ready, pair low).** It adds `--spawn-grid even|high|both`, default `both`: one search per grid, keep the better. Measured result: katabatic 23.6 s, raindance 21.7 s, arx 30.05 s, dangerous_crossing tier 3.
  - dangerous_crossing_t2 is the only map without a capture, so it is the RR-4 candidate.
- RR-10, the terrain-aware leg controller, is merged; P-MOV-36 judges it.
- **Next: the RR-7 breadth series (developer, 2026-12-03), ahead of RR-2.**
  1. `PLAN-route-spawn-start`: **merged** (`d6e61cf`). No settle; every route starts airborne at the spawn; a pending leg-0 jump holds the jet. P-MOV-37 judges it.
  2. `PLAN-route-site-survey`: **merged** (`a456434`). `tools/route_search/route_site.hpp` (`accessFan`, `accessGates`, `legalSpawnGridDense`, `spawnLaunches`, `surveyLines`), `route_search --survey`. Survey output on the four maps equals the probe (`generated/route-baseline-air/survey-<map>.txt`). P-MOV-38 judges it. Leftover: ISSUE 26-12-03-01 (launch bounds and legality untested; `legalSpawnGridDense` copies `legalSpawnGrid`'s grid code; `spawnLaunches` has an unused `\pre`), a natural fit for the breadth plan, which touches the same code. Review nit for the planner: the survey plan's test contract said a 9-run splits 5 then 4; its own formula gives 4 then 5, which the code and tests follow.
  3. `PLAN-route-search-breadth`: **merged** (`7582842`). Site seed family (launches and grid × enemy gates × side, stage B with exit gates), round-robin start classes, bounds filter on every family (closed ISSUES 26-12-01-14, 26-12-03-01), `--seeds site|all` (default all), progress lines, atomic `--out` checkpoints. P-MOV-39 judges it. Leftovers: ISSUE 26-12-03-03 (final `--out` write not atomic, close errors unchecked), ISSUE 26-12-03-04 (DC smoke case runs a 32 s search it does not need; the route smoke test takes about 4.5 min).
  3a. `PLAN-route-viewer`: **merged** (`653a309`). Configure page record > routes: lists `routes/*.json` over the map overview with filters, on-demand rollout with path, absolute height and height over ground, one slider. Edges `serve -> route`, `serve -> rules`, `serve -> state`. P-CFG-49 judges it; headless shots in `generated/sv/route-viewer/`. Leftover: ISSUE 26-12-03-02 (a late rollout answer can replace a newer one).
  - **Site baseline, measured on main after both merges** (default search, all families, team 1, light, 16 jobs; JSON, stdout, stderr progress and `.ubreplay` in `generated/route-baseline-site/`, JSON also in `routes/`):

    | Map | Air start (plain/modes) | Default with site |
    |---|---|---|
    | katabatic_ta | t5, 24.21 s | t5, 24.21 s (modes/even wins again), 149 s |
    | raindance_t1 | t5, 19.48 s | t5, 19.48 s (modes/even), 373 s |
    | dangerous_crossing_t2 | t4, 28.80 s, armor 500->139 | **t5, 25.31 s**, armor 500->306, site/even, 232 s (equals probe route-breadth-1) |
    | arx_novena_ta | t5, 24.76 s | t5, 24.76 s (modes/even), 382 s |

  4. `PLAN-route-search-depth`: **merged** (`4c518cd`). A depth stage after the variant searches (`--depth-bases N`, default 4): the best N distinct variant results each get one level-0 restart from the route and its best return-leg seeds (exit gates, lateral points) and approach-end seeds (access gates, points behind the enemy stand), three starts; it replaces the result only when it ranks better. Closed ISSUES 26-12-03-03 (atomic final `--out` write) and 26-12-03-04 (DC smoke trimmed; the route smoke test takes about 234 s). Leftovers: ISSUE 26-12-03-05 (depth progress `<n>` is the flag, not the base count), ISSUE 26-12-03-06 (multi-base and failed-write tests). P-MOV-40 judges it.
    - Probes `generated/probe/route-depth-1/` and `route-depth-2/`, BASE `eaf6fe6`: structural neighbours (insert and remove a waypoint) and more than one restart round gave no gain, and structural neighbours made katabatic worse (24.15 s against 23.44 s): greedy path dependence. Spawn-yaw tricks are dropped (developer): the follower turns to leg 0 on its first tick. The developer adopted arm B3 (return + approach-end seeds) over the pre-fixed rule's B1, since B3 dominates it.
  - **Depth baseline, measured on main after the merge** (default search, team 1, light, 16 jobs; JSON, stdout, stderr and `.ubreplay` in `generated/route-baseline-depth/`, the replaced site JSONs in its `site-before/`, JSON also in `routes/`):

    | Map | Site baseline | Depth (default) |
    |---|---|---|
    | katabatic_ta | t5, 24.21 s | **t5, 23.44 s**, armor 500->429, depth base 1 (front-gate return), 180 s |
    | raindance_t1 | t5, 19.48 s | **t5, 18.52 s**, armor 500->360, depth base 1 (270° approach), 416 s |
    | dangerous_crossing_t2 | t5, 25.31 s | t5, 25.31 s, depth base 0, 284 s |
    | arx_novena_ta | t5, 24.76 s | t5, 24.76 s, depth base 0, 488 s |

    The depth stage adds 31-106 s per map, within the plan's ~108 s budget; the results equal probe route-depth-2's arm B3.
  - Probes: `generated/probe/route-survey-1/` and `route-survey-2/`, BASE `b885057`.
    - The DC t2 fan finds exactly the two tunnel sectors. Arx, kata and raindance are open all around (the arx front is tactical, not geometric, per the developer).
    - Under the air start, the default search gives kata 24.21 s and DC tier 4 at 28.8 s. That is the new baseline the breadth plan must beat.
  - **Air-start baseline, measured on main after both merges** (default search, team 1, light, 16 jobs; JSON, stdout and `.ubreplay` in `generated/route-baseline-air/`):

    | Map | Settle start (RR-10) | Air start |
    |---|---|---|
    | katabatic_ta | t5, 23.58 s | t5, return 24.21 s, armor 500->416, peak 52.1 m/s, modes/even, 86 s |
    | raindance_t1 | t5, 20.74 s | t5, return 19.48 s, armor 500->339, peak 61.7 m/s, modes/even, leg-0 jump start, 210 s |
    | dangerous_crossing_t2 | t5, 24.60 s | t4, return 28.80 s, armor 500->139, peak 90.8 m/s, plain/high, 160 s |
    | arx_novena_ta | t5, 33.60 s | t5, return 24.76 s, armor 500->357, peak 49.9 m/s, modes/even, 181 s |

## Decisions that still bind (developer, 2026-12-01)

- **Closed-loop routes.** A route is a spawn plus legs: a plan-view waypoint and a per-leg policy (jet hysteresis, disc jump, arrival height at stands). One controller reads the agent state each tick. No open-loop per-tick input lists are stored; videos and bots both run the controller.
- **Objective, lexicographic**, confirmed 2026-12-03 ("a 40 s setup may be worth it for a 5 s 'no touch ground' return"). First the tier (hard requirements: alive, grab, capture, armor lost <= 50 % of start armor). Then return ticks, then total ticks, then armor lost. A run that dies after a grab still ranks above one that never grabbed. Giving up is never cheaper than meeting a requirement.
- **Propulsion in part 1:** ski, jet, disc S. Impact and impulse grenades, the thumper and rubber-grenade bounces come later. Suit: light by default; medium and heavy selectable; heavy only in edge cases.
- **Human limits:** a turn-rate cap (360 deg/s) and a minimum leg duration (0.5 s). There is no robustness or perturbation check in part 1.
- **Map order:** katabatic_ta and raindance_t1 (the refined postfix variants), then dangerous_crossing_t2 and arx_novena_ta.
- **Plan order after part 1:** video playback, then the terrain-aware leg controller (RR-10, inserted 2026-12-02), then the bot follower, then more propulsion.
- **Route format is game-side (2026-12-02):** "the route search does not need to know about replay format, but the game knows the route format and a small tool makes a replay out of it". The package is `src/unbound/route/` (`:route`, `:follow`, `:file`). It keeps JSON (nlohmann), so a game target that links `:file` later brings json into the binary; the developer approved that.
- **Map runs come after video (2026-12-02):** the developer wants to see results first, then run maps, then steer.
- **Spawn heuristic for the map runs (2026-12-02):** start only from the highest 20 % of spawn points by elevation ("starting higher means more kinetic energy"). Sample each zone on a denser grid (about 8 x 8 legal points), rank by surface height, and keep the top 20 % per zone (rounded up, at least 1).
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

### RR-1 Route video playback: planned

See State. The scene_viewer / scene_replay route was dropped: it re-simulates in a different world (a GameHost with a spawn hold) and would need an equality proof. The stepper design makes the replay equal to the scored run by construction.

### RR-4a Spawn-height heuristic: planned as `PLAN-route-spawn-grid.md`. The text below is the original note.

- **Trigger:** `PLAN-route-library` merged (it touches `tools/route_search/route_search.*` only after that). It can run beside `PLAN-route-replay`.
- **What it is:** `legalSpawnGrid` becomes a dense per-zone grid ranked by `spawnSurfaceHeight`, keeping the top 20 % per zone (decision above). `seedRoutes`' size relation changes with it.
- **Probe first:** on katabatic_ta, a seeds-only search with the new grid must still capture (today's seeds-only smoke test pins tier 5). Also measure the seed count and the wall time with 16 jobs.
- **Pair:** low once the probe is in.

### RR-10 Terrain-aware leg controller (merged)

- Per-leg `LegMode` (default, low, high) and `LegJump` (none, 5-tick flick disc jump); search over plain and mode seed families, keep the better. Results: kata 23.58 s, raindance 20.74 s, arx 33.60 s, dangerous_crossing t5 at 24.60 s (first capture; modes family). Judged by P-MOV-36.
- Follow-ups left out of it: a jump at the grab (first return leg), a slope rule in low mode, more jump kinds (RR-3).

### RR-2 Bot route follower

- **Trigger:** RR-10 merged (developer order 2026-12-02), or the developer asks for bots first.
- **What it is:** session bots (`server/bot_roster.hpp`, per-tick bot input) run a route file on a CTF map, for training and practice.
- **First step: done by `PLAN-route-library`.** The follower and the stepper are in `src/unbound/route/:follow`. RR-2 decides which session target links it, and whether bots step through `stepRouteRun` or call `followRoute` per tick against the server's world (the latter, since the server owns the world).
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

### RR-7 Search breadth: in progress as a four-plan series (see State)

- **Trigger:** the developer judges part 1's routes too narrow (P-MOV-34), or RR-4 needs it. (It triggered on 2026-12-03.)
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

- Whether the armor budget (50 %) stays the default after P-MOV-34. (The ranking itself is settled; see above.)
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

Now:
- The breadth series (parts 1-4) and the viewer have merged; the depth baseline is recorded (State). P-MOV-37 to P-MOV-40 wait for the developer.
- Next by the developer's order: RR-2 (bots). Wake the planner for it when the developer confirms, or for a further breadth piece if P-MOV-39/40 call for one.

Later:
- Offer RR-5 only if the developer complains about search time.
- Offer RR-8 once three maps have routes.
