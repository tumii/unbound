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
- **Next (developer, 2026-12-02): RR-10, the terrain-aware leg controller, before RR-2.** Bots and videos run the same controller, so a bot built on today's controller would fly the same way.

## Decisions that still bind (developer, 2026-12-01)

- **Closed-loop routes.** A route is a spawn plus legs: a plan-view waypoint and a per-leg policy (jet hysteresis, disc jump, arrival height at stands). One controller reads the agent state each tick. No open-loop per-tick input lists are stored; videos and bots both run the controller.
- **Objective, lexicographic.** First the tier (hard requirements: alive, grab, capture, armor lost <= 50 % of start armor). Then return ticks, then total ticks, then armor lost. A run that dies after a grab still ranks above one that never grabbed. Giving up is never cheaper than meeting a requirement.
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

### RR-10 Terrain-aware leg controller (next)

- **Trigger:** now (developer, 2026-12-02). It comes before RR-2.
- **Why:** P-MOV-34 (see State). Today's `followRoute` always holds ski and forward with pitch 0. It jets only by energy hysteresis, with thrust (0, 1, 1), whatever the slope or height. Its disc is a `bool` per leg, fired at the leg start whenever the feet are within 3 m of the ground. The search only tunes those numbers, so terrain use cannot emerge from it.
- **Design (developer, 2026-12-02):**
  - A leg is the stretch from the previous leg's end (or the spawn) to the leg's target (a waypoint or a stand). `LegPolicy` gets two enums in place of `disc`:
    - `LegJump`: what happens at the leg start. Values: `k_none` and `k_disc_45_behind`: jump, flick to look behind (pitched 45° down along -yaw), fire the disc, flick back. Values added later: flat behind the ego, grenade jumps (RR-3). The flick is exempt from `HumanLimits::max_yaw_step`, because a human does the flick in under 300 ms (developer). The view yaw the follower carries does not change; only `aim_target` does.
    - `LegMode`: `k_low` or `k_high`.
  - **Low:** ski, and jet forward (thrust (0, 1, 0)) only while energy is above the reserve the next leg needs. When the next leg is high, the low leg tries to end with more than 80 % of maximum energy. Otherwise no reserve.
  - **High:** gain as much height as possible. Jet forward and up (thrust (0, 1, 1)). When the leg is short in plan, drop the forward key (thrust (0, 0, 1)) so that the descent lands on the leg's target. Premise: the end of a leg is on the ground, and the runner hits that ground and does not overshoot it.
  - Thrust direction premise, read from the code: `jetThrust` (`src/unbound/physics/agent_drive.cpp`) accelerates along normalized (move_x, move_f, thrust_z). With no move key and `thrust_z == 0` it hovers (`jetHovers`). Jetting sets the gravity bearing to 0 (`gravityBearing`).
  - The search's neighbours flip mode and step jump through the enum, in place of today's disc flip. Seeds cover both modes.
- **Questions for the probe (settle before the plan):**
  - The low leg's reserve rule: what energy at leg end is predicted from remaining plan distance, current speed and the suit's `energy_regen_per_s`? How far off is the prediction on katabatic_ta?
  - The high leg's switch to (0, 0, 1): is a ballistic landing estimate (gravity only) close enough to where the runner actually lands, or does it overshoot?
  - Jump order: jump then fire, or fire then jump (today it fires, then jumps 2 ticks later), and the aim point that `k_disc_45_behind` means on flat ground.
  - Leg advance: today a leg advances within 30 m (plan) of its waypoint (`k_leg_radius_mm`). A high leg that should land at its target may need a smaller radius or a "grounded" condition.
  - Does a slope rule in low mode (cut the jet on downslopes, let the ski carry) beat the plain reserve rule? This is a variant to measure. The developer did not ask for it.
  - Acceptance yardstick: kata_high's return 23.6 s and peak 53.6 m/s (193 km/h, `high_katabatic_ta.json`). The concept row wants >300 km/h.
- **Probe route-leg-modes-1** (`generated/probe/route-leg-modes-1/`, BASE `625a734`, both sanity lines passed). Default search, team 1, light. The modes run used mode seeds only, no legacy seeds:

  | Map | Legacy | Modes | Winning modes per leg |
  |---|---|---|---|
  | katabatic_ta | t5, return 23.62 s | t5, 24.89 s | high on all 4 legs (z peaks at 162 m on leg 1) |
  | raindance_t1 | t5, 21.72 s | t5, 20.87 s | low, low, legacy |
  | arx_novena_ta | t5, 30.05 s | **t4**, 34.12 s | high, low, legacy |
  | dangerous_crossing_t2 | t3 | **t4, first capture**, 30.61 s | high, low, low |

  - The decision rule passes only on dangerous_crossing's capture. The return-time criterion fails, and arx got worse.
  - Cause: the mode seeds replaced the legacy seeds, so the local search started from other basins.
  - Peak speed did not rise on any map (best 56.5 m/s).
  - Disc: today's disc (fire at the ground 1 m behind the feet, jump 2 ticks later) gives +17 m/s horizontal and +22 m/s vertical, at shield 500 -> 94. On kata_high's leg 0 it breaks the route (timeout).
  - The flick variant is inconclusive: no hit, and the shield stayed at 500. Its gate fired while the runner was still falling after the spawn settle (vz -8.7 m/s), so the jump did nothing and the 45° disc landed outside its splash. Round 2 gates the flick on grounded.
  - No winning route kept a disc.
- **Probe route-leg-modes-2** (`generated/probe/route-leg-modes-2/`, BASE `625a734` plus round 1, both sanity lines passed). One search with legacy and mode seeds together ("union"):
  - kata t5, 24.89 s (legacy 23.62 s). raindance t4, 31.02 s (legacy t5, 21.72 s). arx t5, 33.60 s with mode 0 on every leg (legacy 30.05 s). dangerous_crossing t4, 28.62 s, its winner uses low legs and disc+flick on both end legs.
  - The pre-set rule fails: the union lost on 3 maps, although it contains every legacy seed. The cause is the search, not the controller. It refines only the best-ranked seeds within a rollout cap, and mode seeds outrank the legacy seeds that refine best (the runway already notes that seed rank predicts the final result poorly).
  - Keeping the better of two separate searches (legacy seeds, mode seeds; the same pattern as `searchRouteGrids`) cannot lose by construction. From rounds 1 and 2 that gives: kata 23.62 s, raindance 20.87 s, arx 30.05 s, dangerous_crossing t4 at 28.62 s (first capture).
  - **Flick disc, grounded gate** (kata_high, leg 0, fired at tick 60). Horizontal speed gain at +100 ticks: 45° +37.9 m/s, 60° +37.4, 75° +33.4, against today's disc +17.3. Peak horizontal speed about 51 m/s within 20 ticks. Every pitch takes the shield from 500 to 0. The flick is one tick (10 ms) long in the probe.
- **Developer decisions after round 2 (2026-12-02):**
  - Two searches (plain seeds, mode seeds), keep the better.
  - LegMode keeps today's behaviour as `k_default`, beside `k_low` and `k_high`.
  - The old fire-then-jump disc is dropped.
  - The flick takes 5 ticks: yaw offsets 90/180/180/90/0°, pitch -22.5/-45/-45/-22.5/0°, fire on the third tick.
- **Probe route-leg-modes-3** (`generated/probe/route-leg-modes-3/`, both sanity lines passed). The 5-tick flick keeps the gain:
  - Move keys and jet held during the flick: +37.4 m/s. Released: **+39.3 m/s**. Both empty the shield.
  - The plan releases them.
  - dangerous_crossing's union search moved to t4, 32.18 s (from 28.62 s), with no flick in the winner. The search is sensitive to small controller changes.
- **Probe route-leg-modes-4** (planned design): kept results are kata 23.58 s (flick on 3 legs, peak 68.7 m/s), raindance 20.74 s, arx 33.60 s (developer accepted the 3.55 s loss), dangerous_crossing t5 at 24.60 s.
- **Planned as `PLAN-route-leg-modes.md` (ready, pair normal).** The notes below are the original ones.
- **Derived data:** the route JSON format (policy keys `mode` and `jump` replace `disc`). Route files exist only in `generated/` and in test fixtures, so the plan decides whether `parseRouteJson` still reads `disc` or rejects it. Old probe routes will not replay unchanged.
- **Scope:** `src/unbound/route/` (`route.hpp`, `route_follow.*`, `route_file.*`), plus `tools/route_search/route_search.cpp` (neighbours, seeds). Count `rdeps` of `//src/unbound/route:route` and `:follow` when planning. If the controller and the search together exceed the size rule, split them.
- **Pair:** normal.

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

Now:
- Record P-MOV-34's verdict in PLAYTEST.md (see State: plausible, no disc jumps, bowls unused; follow-up RR-10).
- RR-10 is planned: `PLAN-route-leg-modes.md` (ready). After it merges, update the maps status from its commit message and copy P-MOV-36 into PLAYTEST.md. RR-2 (bots) is next.

Later:
- Offer RR-5 only if the developer complains about search time.
- Offer RR-8 once three maps have routes.
