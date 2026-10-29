# PLAN-ski-terminal-speed: what terminal speed skiing reaches on a slope, and what it should reach

Status: draft (cluster from the 10-28 playtest; needs its own planning session, starts as an analysis)
Pair: high (expected if the model changes: sim, kernel hash, every map's feel)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "skiing downhill or down-pipe felt too slow -> double check the math, what are the "terminal" velocities (when we do not accelerate anymore when skiing down a slope of a certain angle), and what SHOULD be the terminal velocities (from physics, assuming no friction/taking the games friction values into account)?"
Concept sources: guidance/unbound - movement.csv skiing rows and guidance/unbound - numbers - armors.csv (mass, drag) (quote in the session); check the guidance/deviation-*.md list for movement rows.
Owner of the plan: planner + developer.

## Goal (draft)

A written answer first. For each suit and each slope angle (and for a half-pipe run), compare the speed at which skiing stops accelerating in the sim today with the speed the game's own drag and friction values predict, and with the frictionless limit. Then decide, with the developer, whether and how to change the model.

## Facts found in planning

- Ski model: `physics/ski_field.hpp` (`skiSurface`, `skiLayerAccel` hover in a 10 cm layer, `skiEdgeCap` edge rules, rate-limited `ski_heading`; STATUS "Movement").
- Surface contacts: `resolveLandingVelocity` keeps the speed^2 fraction `1 - sin^4` (STATUS "Simulation core"), which could bleed speed on every slope change in a pipe.
- `scene_runner` / `scene_trace` (sandbox-runnable, `tools/scene_viewer`) write an integer per-tick trace: usable to measure terminal speed on `--map flat` variants or on `pipe_park`/`skatepark`.
- Related: high-26-10-28-00 (half-pipe bowl exit), low-26-07-19-03 (ski dish geometry and lift), low-26-09-03-03 (jet physics features).

## Open questions

- Deliverable of step 1: a table (suit x slope 10/20/30/45 deg, plus a pipe run) of measured terminal speed vs. analytic speed, from a scripted bench; where does it live (bench scenario, test, or STATUS numbers)?
- Which losses are intended (air drag, ski friction, the landing rule) and which are artefacts?
- The target: a terminal speed per slope, or a feel ("down-pipe gains like Tribes")?
