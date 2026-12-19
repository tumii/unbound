# PLAN-scene-replay-place: re-place an agent mid-run in scene_replay

Status: ready
Pair: low
Backlog source: docs/backlog/advent-19-scoring.md (runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 5b)
Concept sources: none (tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 19's showcase needs a capper that says "Grabbing in 20s" (VR4), then grabs at more than 200 km/h 1, 3 and 5 s before that zero.
No bot can stay ready at that speed for 15–19 s, and `--speed` acts only at tick 0. So `scene_replay` gets `--place <i>=<x>,<y>,<z>,<yaw>,<pitch>,<kmh>@<ms>`, which re-places a living agent at a later scene tick, moving at a given speed. The capture cuts over the jump (developer, 2026-12-19).

## Scope

- In: the option's parse, its run step, and the header Doxygen of `parseSceneReplayArgs` and `runSceneReplay`.
- Out:
  - any change to `GameHost` or `GameServer`;
  - a trace line for the place;
  - placing a dead or absent agent (that is an error, not a respawn);
  - the video's scenes (piece 6a).

## Current state

- `tools/scene_replay/scene_replay_args.hpp`:
  - `SceneReplayOptions` holds the bridge's options.
  - `parseSceneReplayArgs` takes its flags out wherever they stand and runs checks 1–18 in a fixed order. The last one is `--voice` (step 18): its time must be `>= 0`, a multiple of `k_scene_tick_ms` (10) and `<= lastSceneTick(script) * k_scene_tick_ms`.
  - Repeatable flags (`--route-agent`, `--voice`) keep every occurrence in argv order.
  - Step 1 lists the flags that need a value.
- `tools/scene_replay/scene_replay_run.cpp`:
  - The initial placement loop (about line 222) sets `live.body.velocity = sceneStagedVelocity(spec.yaw_deg, spec.pitch_deg, kmh)` and calls `host.placeAgent`.
  - The tick loop (from about line 290) resolves `sceneInputsForTick(script, host.state(), tick)`, sets bot inputs, makes the voice calls for the tick, then steps.
- `GameHost::placeAgent(agent_id, PlayerState)` (`server/game_host.hpp:542`) is `GameServer::resetAgent`. Its `\detail` in `server/game_server.hpp` says: "An in-place reset of an agent that has a body continues its life for the match-stats fold (its LifeRecord: damagers, spotters, carried flag)". It refuses (false) under the spectator, elimination, shootout and `spawnRefusalFor` gates.
- A placed agent keeps its announced grab time: `grabCallZero` is erased only by a grab, `resetWorld` and a live phase start (`game_server.hpp:748`).
- Look:
  - `scene_runner.cpp:252` sets a placed body's look from the spec: `view_yaw = yawToQuantum(spec.yaw_deg·π/180)`, `view_pitch = pitchToQuantum(spec.pitch_deg·π/180)`.
  - Without a `look`/aim action, an agent's input view on every tick is the spec's yaw and pitch (`scene_script.cpp:1330`, `inputForTick`). A placed agent's script therefore needs a `look` at the place time to keep its new heading.
- `sceneStagedVelocity(yaw_deg, pitch_deg, kmh)` (`scene_replay_run.hpp:47`), `\pre 0 <= kmh <= 400; pitch_deg in [-89, 89]`.
- Dependents: `//tools/scene_replay:scene_replay_args` 10, `:scene_replay_run` 8 (runway, 2026-12-19).

## Design

- New `SceneReplayOptions::places`, a vector of `ScenePlaceArg`, in argv order.
- Parse step 19, after `--voice`. `--place` joins step 1's list of flags that need a value.
- Run: before stepping tick k, and before that tick's `sceneInputsForTick`, every `places` entry with `at_ms / k_scene_tick_ms == k` runs in argv order:
  - take agent i's current body from `host.state()`;
  - set `live.body.position` = (x, y, z) mm and `live.body.prev_position` = the same point, so no sweep runs from the old spot (no flag touch, no contact on the way);
  - set `live.body.velocity = sceneStagedVelocity(yaw, pitch, kmh)`;
  - set `live.look.view_yaw = yawToQuantum(yaw·π/180)` and `view_pitch = pitchToQuantum(pitch·π/180)`;
  - call `host.placeAgent(i, body)`.

  Everything else on the body stays as it is: vitals, energy, slots, arm, and a carried flag.

  The run errors:
  - when agent i has no body with armor above 0: `"agent <i>: --place at <ms> ms found no body"`;
  - when `placeAgent` refuses: `"agent <i>: --place at <ms> ms was refused"`.

  Both are `std::runtime_error`, the same exit path as a refused voice.
- Places and voices on the same tick: the places run first, then the voices, as both happen before the inputs are resolved.
- Time 0 is not allowed. The initial placement owns tick 0, and `--speed` with the spec's position covers that case.

### Public API sketch

```cpp
/// \brief One `--place <i>=<x>,<y>,<z>,<yaw>,<pitch>,<kmh>@<ms>`: before scene tick ms / 10,
///   agent `agent`'s body moves to (x, y, z) mm (feet), moving at `kmh` along (yaw, pitch) and
///   looking that way.
struct ScenePlaceArg {
    int agent = 0;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int64_t z_mm = 0;
    double yaw_deg = 0.0;    ///< finite
    double pitch_deg = 0.0;  ///< in [-89, 89]
    int kmh = 0;             ///< in [0, 400]
    std::int64_t at_ms = 0;  ///< a positive multiple of k_scene_tick_ms
    friend bool operator==(ScenePlaceArg const&, ScenePlaceArg const&) = default;
};

// In SceneReplayOptions:
    /// `--place`, repeatable, in argv order.
    std::vector<ScenePlaceArg> places;
```

`parseSceneReplayArgs` `\brief`: add `--place <i>=<x>,<y>,<z>,<yaw>,<pitch>,<km/h>@<ms>` to the list of taken-out flags. Every `--place` is kept, in argv order.
Step 1 adds `--place` to its flag list.
New step:

```
///   19. Each `--place <v>` in argv order: `<v>` not `<int>=` then six comma-separated values
///      and `@<int>` (x, y, z decimal integers in mm; yaw and pitch finite decimal numbers,
///      std::from_chars over the whole part; km/h a decimal integer), or the pitch outside
///      [-89, 89], or the km/h outside 0..400: `"invalid --place '<v>'"`; the index outside
///      [0, agents.size()): `"--place: no agent <i>"`; the index a route agent: `"agent <i>
///      follows a route and takes no --place"`; the time not positive, not a multiple of
///      k_scene_tick_ms or above `lastSceneTick(script) * k_scene_tick_ms`: `"--place: time <ms>
///      is not a scene tick"`; an earlier `--place` with the same agent and time: `"--place: agent
///      <i> is placed twice at <ms> ms"`.
```

`runSceneReplay` `\detail`, after the `--voice` bullet "Before stepping tick k ...":

```
///   - Before stepping tick k, before that tick's inputs and voice calls, every `options.places`
///     entry with `at_ms / k_scene_tick_ms == k`, in argv order: agent i's body in the host's
///     state with position and prev_position = (x_mm, y_mm, z_mm), velocity =
///     sceneStagedVelocity(yaw_deg, pitch_deg, kmh) and view yaw/pitch = yaw_deg/pitch_deg
///     (yawToQuantum/pitchToQuantum of the radians), everything else kept, through placeAgent.
///     No body with armor above 0: `"agent <i>: --place at <ms> ms found no body"`; placeAgent
///     refusing: `"agent <i>: --place at <ms> ms was refused"`. The scene's input for that agent
///     follows the script as before (without a `look` at the same time the view returns to the
///     spec's on the next input).
```

Under "The file": "A place shows in the first recorded world after its tick at the placed position, moved by one tick of the sim. The agent keeps its stats life and its announced grab time."

If `scene_replay.cpp` prints a usage text that lists the flags, it lists `--place`.

### Blast radius

- `//tools/scene_replay:scene_replay_args`: 10 dependents. `:scene_replay_run`: 8. No shared header and no BUILD change: the run already depends on `scene_runner`, where the quantisers come from (if `yawToQuantum` needs its own include, add the header that declares it to the existing deps).
- Size: 4–5 files, 1 module, about 30–50 coder turns.

### Derived data

None. There is no wire, record, kernel or snapshot change.

## Acceptance criteria

- `parseSceneReplayArgs` fills `places` and refuses each class of step 19 with its message (`scene_replay_args_test.cc`).
- A run with `--place` at time t shows the agent within one tick's travel of the placed point in the first recorded world after tick t/10, moving along the placed direction (`scene_replay_run_test.cc`).
- A capper with role capper who says VR4 at 0, is placed at 19000 ms onto the enemy home flag's position (from the map's flag stand, so the touch happens on that tick or the next), moving at 250 km/h, and so grabs within 2 s of the 20 s zero, gets a `score` line whose rise over its previous score is 3 × the stand-grab points × its speed multiplier. The tester computes this from `rules/role_points.hpp`, `grabSpeedMultiplier` and `grabTimingPercent`, not from literals. The run uses `--until 19500`.
- A place of a dead agent ends the run with the message above (run test).

## Test contract

`parseSceneReplayArgs` `--place`:
- Valid: integer and fractional yaw (`90`, `-37.5`); pitch `-89`, `0`, `89`; km/h `0` and `400`; time `10` and `lastSceneTick × 10`. Two places of one agent at different times are kept in argv order. Places of two agents at one time are allowed.
- `"invalid --place '<v>'"`:
  - five or seven values;
  - a missing `@`;
  - a non-integer x;
  - pitch `-89.5` or `89.5` (one unit inside the boundary passes, see Valid; these are just outside);
  - `nan`;
  - km/h `-1` or `401`.
- `"--place: no agent <i>"` for an index of `agents.size()`.
- The route-agent refusal.
- `"--place: time <ms> is not a scene tick"` for `0`, `5`, a negative time and `(lastSceneTick + 1) × 10`.
- The duplicate refusal.
- A missing value (last argument) → `"--place needs a value"`.

`runSceneReplay`:
- The placed position is reached (within one tick of motion).
- Velocity direction: the horizontal velocity's yaw is within 2° of the placed yaw after the place tick, with pitch 0 and a positive km/h.
- prev_position: the agent does not grab a flag it would only have swept through between the old and the new position. Stage the old spot on one side of a stand and the new one on the other.
- The grab-call zero survives a place (the capper case above).
- A dead agent → error.

Smoke: `scene_replay_smoke_test.cc` adds one `--place` case that runs to exit 0.

Do not test exact positions after the tick, exact velocities, or the quantised look values.

## Playtest steps

None.

## Sequencing

1. `ScenePlaceArg`, `places`, the parse and the header docs (args). Builds alone.
2. The run step and its docs. Commit "scene_replay: --place re-places an agent mid-run".

Disjoint from `PLAN-advent-19-scoreboards` except that both edit `tools/scene_replay/scene_replay_args.{hpp,cpp}` and `scene_replay_run.{hpp,cpp}`. Run it after that plan merges, not in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (`sceneStagedVelocity`'s preconditions, `k_scene_tick_ms`).
- [x] "Current state" is cited from code read for this plan.
- [x] No geometric premise of the plan's own; the capper geometry is piece 6a's, probed there.
- [x] Playtest: none.
- [x] No scene shot times; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in.
- [x] No sim change; placement goes through the existing server entry.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
