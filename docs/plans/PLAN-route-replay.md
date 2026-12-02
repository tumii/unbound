# PLAN-route-replay: a route file to a .ubreplay

Status: ready (starts after PLAN-route-library merges)
Pair: low
Backlog source: none. Developer decision in a planning session, 2026-12-02 (quoted in `PLAN-route-library.md`'s Goal). Series: `docs/plans/PLAN-RUNWAY-flag-run-routes.md` (RR-1 part 2 of 2).
Concept sources: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s); guidance/unbound - movement.csv "achivable speeds?" (>300 km/h on good CTF routes). The human judges a route's video against these rows; the tool itself changes no behaviour.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer wants to judge found routes "in more than text form".
A small testonly tool, `tools/route_replay`, reads a route JSON (the `src/unbound/route` format), runs it through the same run stepper that `rollRoute` scores (`stepRouteRun`), and records every tick as a server `.ubreplay`.
The game's replay player (`./play --replay FILE`) plays that file with free camera and speed control. The existing capture path (`--capture DIR`, then `tools/capture/mux.py`) turns it into an mp4.
The route search stays unaware of replays, and the replay tool stays unaware of the search.

## Scope

- In:
  - Package `tools/route_replay/` (testonly): a library with `parseRouteReplayArgs`, `recordRouteReplay`, `routeReplayLine`, and the binary `route_replay`.
  - Dependency rules for the new package.
- Out:
  - Camera scripts (`.track`) for route videos. The existing `--capture-view third` follow is enough for now.
  - A roster entry or match state in the file (the player shows no name; see Current state).
  - Bots (RR-2).
  - Changes to `route_search` or `src/unbound/route`.
  - Waypoint markers drawn in the video.

## Current state

Read for this plan at `b76425c`, plus `PLAN-route-library.md`'s API (this plan starts after it merges).
- `PLAN-route-library.md` provides:
  - `src/unbound/route/route.hpp` (`Route`, `k_max_rollout_ticks` = 12000, `routeShapeValid`);
  - `route_follow.hpp` (`routeStands`, `RouteRun`, `startRouteRun`, `routeRunner`, `routeSettling`, `RouteStepResult`, `stepRouteRun`);
  - `route_file.hpp` (`parseRouteJson`, `RouteParse`).
- `src/unbound/replay/recording_session.hpp`:
  - `RecordingSession(Role, Settings)`, `beginMap(stem, now_unix_s)`, `setServerViewer(optional<uint64_t>)`, `start(optional<Fidelity>, now_unix_s)` (returns the file name in `Settings::directory`), `serverTick(world, applied_input, messages, presentation)`, `stop()`.
  - The file name is picked by `replayFileName`; the caller cannot choose it.
  - `tools/scene_replay/scene_replay.cpp:50-72` records into the out path's parent directory and then `std::filesystem::rename`s the file to `--out`. This plan does the same.
- Playback with no messages: the replay thread's `SpoolPublisher::publish` (`src/unbound/session/session_feed.cpp:300-345`) does the following:
  - reads `reader.worldAt` and `presentationAt`;
  - applies convergent messages only when present (`applyStreamRules`: session constraint, sim rules);
  - otherwise uses `SessionInfo{}`, an empty roster and `MatchStateData{}`.
  So a file of world records only plays.
  - The default `MovementConstraint` is free heading (`unbound/state/rules.hpp:44`), the same as the run's `freeHeading()`.
  - `ReplayReader` throws only when the file has no `k_world_key` (`reader.hpp:39`). Fidelity `k_high` records a world every tick (`replay_format.hpp:21-23`).
- The viewer: a `k_viewer` record after each world key names the followed agent (`RecordingSession::setServerViewer`; `ReplayReader::viewerAt`). Capture's `--capture-view third` follows it (`docs/status/network.md:25`).
- Presentation: `foldWorldPresentation(prev, before, after, events)` (`unbound/kinematics/presentation_fold.hpp:131`, target `//unbound/kinematics:presentation_fold`) is what `GameServer` folds per tick for its recorder (`game_server.hpp:791-797`). Without it the file has no jet, ski or pose presentation.
- Recording time: the first `serverTick` is recording time 0, and each later one adds one tick (`scene_replay_run.hpp`: "records run from recording time 0 ... to lastSceneTick × k_physics_tick_ns").
- `route_search_main.cpp`:
  - `resolvePath` resolves against `BUILD_WORKING_DIRECTORY` under `bazel run`;
  - `loadMap("maps/" + stem + ".ubdmap")` with data `//maps:all_ubdmaps`;
  - the spawn legality check `spawnPickAllowed(map, team, {}, x, y, {}, 0.0)`.
  This tool copies all three.
- Capture: `./play --replay FILE --capture DIR [--capture-view third]` writes frame PNGs and `audio.wav`; `python3 tools/capture/mux.py DIR OUT.mp4` makes the mp4 (`tools/capture/mux.py:38-43`).
- Labels: `//src/unbound/replay:recording_session`, `:codec` (`decodeReplay`), `:playback` (`ReplayReader`), `//src/unbound/rules:spawn_select`, `//src/unbound/world:map_data`.

## Design

### Package

`tools/route_replay/`, namespace `unbound::route_replay`, every target `testonly = True`:
- `:route_replay_lib`: `route_replay.hpp`/`.cpp`, holding the API below. Deps: `//src/unbound/route:route`, `:follow`, `//src/unbound/replay:recording_session`, `//unbound/kinematics:presentation_fold`, `//src/unbound/world:map_data`, state and common as used.
- `:route_replay` (cc_binary): `route_replay_main.cpp`. Reads the file, `parseRouteJson`, loads the map, checks `routeStands` and `spawnPickAllowed`, calls `recordRouteReplay` into `out`'s parent directory, renames the file to `out`, and prints `routeReplayLine`. Data `//maps:all_ubdmaps`. Deps add `//src/unbound/route:file` and `//src/unbound/rules:spawn_select`.
- Tests (tester): `route_replay_test` (`:route_replay_lib`, plus `//tools/route_search:route_run` for `flatFlagCourse` and `rollRoute`, plus `//src/unbound/replay:codec` and `:playback`).

`scripts/dependency_rules.txt` gets a `# tools/route_replay:` block with one comment line: "a route file run through the route stepper and recorded as a server replay; knows routes and replays, not the search". The edges are exactly what `scripts/dependency-graph.sh --check` requires. Expected: `tools/route_replay -> route`, `replay`, `kinematics`, `world`, `rules`, `state`, plus `tools/route_replay -> tools/route_search` for the test only, if the checker counts test deps.

### Recording loop

`recordRouteReplay`, in order:
1. Create `RecordingSession(Role::k_server, {fidelity k_high, record_on_start false, directory work_dir})`.
2. `beginMap(route.map_name, 0)`, `setServerViewer(k_ego_agent_id)`, `file = work_dir / start(k_high, 0)`.
3. `run = startRouteRun(map, route)`; `presentation = {}`.
4. Loop. Stop before stepping when any of these holds, checked in this order:
   1. `routeRunner(run) == nullptr` gives end `k_lost_body`.
   2. `run.run_ticks == k_max_rollout_ticks` gives `k_timeout`.
   3. A capture happened and `run.run_ticks - capture_tick - 1 == tail_ms / 10` gives `k_captured`.

   Otherwise:
   1. `before = run.world`.
   2. `step = stepRouteRun(map, route, &run)`.
   3. `presentation = foldWorldPresentation(presentation, before, run.world, step.events)`.
   4. `serverTick(run.world, &WorldInput{{step.input}}, {}, presentation)`.
   5. If the step was a run tick, the first runner `k_grabbed` in `step.events.flags` sets `grab_tick = run.run_ticks - 1`, and the first runner `k_captured` sets `capture_tick` the same way.
5. `stop()`. Return file, `settle_ticks`, `run_ticks`, grab, capture and end.

This tick numbering is `RouteScore`'s: run tick t is the t-th `stepRouteRun` after the settle, counted from 0.
The replay has no stall end. Where `rollRoute` stops a stalled run, the replay runs on to the cap. Its first ticks are the scored run tick for tick, because both drive the same stepper from the same start.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_default_tail_ms` | 2000 | engineering: the capture stays on screen 2 s | `route_replay.hpp` |
| `k_max_tail_ms` | 10000 | engineering: a tail longer than 10 s shows nothing new | `route_replay.hpp` |
| recording `now_unix_s` | 0 | the same choice as `k_scene_replay_unix_s`: equal runs give equal bytes | `route_replay.cpp` |

### Public API sketch

`tools/route_replay/route_replay.hpp`:

```cpp
/// \brief Run ticks a replay records after the capture tick by default, as ms (2 s).
inline constexpr std::int32_t k_default_tail_ms = 2000;
/// \brief Largest `--tail-ms`.
inline constexpr std::int32_t k_max_tail_ms = 10000;

/// \brief A parsed route_replay command line.
struct RouteReplayArgs {
    std::string route_file;
    std::string out_file;
    std::int32_t tail_ms = k_default_tail_ms;
    friend bool operator==(RouteReplayArgs const&, RouteReplayArgs const&) = default;
};

/// \brief Parses the CLI (argv without the program name). Grammar:
///   --route FILE (required) --out FILE (required) [--tail-ms N]
/// \detail N is a decimal int32 in [0, k_max_tail_ms] and a multiple of 10, the whole value
///   consumed. Flags may repeat; the last wins. Errors (returned as the string, exactly), checked
///   in this order: per flag left to right "unknown flag '<f>'", "missing value for <f>",
///   "invalid value for --tail-ms: '<v>'"; then "missing --route"; then "missing --out"; then
///   "--out must end in .ubreplay". Pure.
[[nodiscard]] std::variant<RouteReplayArgs, std::string> parseRouteReplayArgs(
    std::span<std::string_view const> args);

/// \brief How a recorded run ended.
enum class RouteReplayEnd : std::uint8_t { k_captured, k_lost_body, k_timeout };

/// \brief What recordRouteReplay wrote and saw.
/// \detail `file`: the recording inside `work_dir`, under RecordingSession's name. `grab_tick` /
///   `capture_tick`: the run tick (0 = the first tick after the settle) of the runner's first
///   k_grabbed / k_captured, -1 when none.
struct RouteReplayResult {
    std::filesystem::path file;
    std::int32_t settle_ticks = 0;
    std::int32_t run_ticks = 0;
    std::int32_t grab_tick = -1;
    std::int32_t capture_tick = -1;
    RouteReplayEnd end = RouteReplayEnd::k_timeout;
};

/// \brief Runs `route` on `map` through startRouteRun/stepRouteRun and records every tick as a
///   server replay in `work_dir`.
/// \pre route::routeShapeValid(route); route::routeStands(map, route.team) has a value; tail_ms in
///   [0, k_max_tail_ms] and a multiple of 10; `work_dir` exists and is writable.
/// \detail Ticks: every settle tick, then run ticks until the first of these holds before a step:
///   the runner is gone (k_lost_body); run_ticks == k_max_rollout_ticks (k_timeout); a capture
///   happened and tail_ms / 10 run ticks followed it (k_captured). There is no stall end. Per
///   tick the file gets the stepped world, the applied one-entry WorldInput and the presentation
///   folded by foldWorldPresentation from the previous one (empty before the first tick), with
///   no messages. File: role server, fidelity k_high, map stem route.map_name, started 0, a
///   k_viewer naming k_ego_agent_id with every key frame group; its worlds run from recording
///   time 0 (the world after the first settle tick) to (settle_ticks + run_ticks - 1) ×
///   k_physics_tick_ns. The world at recording time k × k_physics_tick_ns equals the RouteRun
///   world after its (k+1)-th stepRouteRun. grab_tick and capture_tick equal
///   rollRoute(map, route, any options).score's whenever that rollout did not end k_stalled.
///   Equal arguments give a byte-identical file.
/// \throws std::runtime_error whatever RecordingSession throws when the file cannot be created.
[[nodiscard]] RouteReplayResult recordRouteReplay(GameMap const& map, route::Route const& route,
                                                  std::int32_t tail_ms,
                                                  std::filesystem::path const& work_dir);

/// \brief The binary's stdout line, without a trailing newline:
///   "route_replay map=<stem> team=<t> suit=<suit name> end=<captured|lost_body|timeout>
///   settle_ticks=<n> run_ticks=<n> grab_ms=<g> capture_ms=<c> return_ms=<r> out=<out>", one
///   space between fields, where g = grab_tick × 10, c = capture_tick × 10 (each -1 when its
///   tick is -1) and r = (capture_tick - grab_tick) × 10 when both are >= 0, else -1. return_ms
///   is the same quantity as route_search's stdout `return_ms`. Pure.
[[nodiscard]] std::string routeReplayLine(route::Route const& route,
                                          RouteReplayResult const& result, std::string_view out);
```

Binary exit codes (in `route_replay_main.cpp`, stated here for the playtest; not unit-tested):
- 2: an argument error, as "route_replay: <error>" on stderr.
- 1, each with a "route_replay: ..." stderr line: an unreadable route file, an invalid route file (the `RouteParse::error`), a map that does not load, a map without two stands for the team, a spawn that fails `spawnPickAllowed`, a recording that cannot be created, or a failed rename.
- 0: success, with `routeReplayLine` on stdout.

### Blast radius

- A new package with 0 dependents, plus `scripts/dependency_rules.txt`. No shared header changes.
- Size: 5 files (`BUILD.bazel`, `route_replay.hpp`, `route_replay.cpp`, `route_replay_main.cpp`, rules), one new module. Rough coder turns: 30.

### Derived data

None. No sim, wire, snapshot or map change. The `.ubreplay` format is used as it is.

## Acceptance criteria

1. `tools/route_replay/BUILD.bazel` has `:route_replay_lib` and `:route_replay`, both testonly, with no dep on `//tools/route_search` outside tests.
2. `route_replay.hpp` carries the API above, with its Doxygen.
3. `recordRouteReplay` steps only through `route::stepRouteRun`: no `stepWorld` or `followRoute` call in `tools/route_replay`.
4. `bazel run //tools/route_replay:route_replay -- --route R --out X.ubreplay`, for a route file R written by `route_search --map katabatic_ta --out R`, exits 0. Its stdout `grab_ms`, `capture_ms` and `return_ms` equal route_search's own line for R. The commit message of the last step holds both lines.
5. `bazel run //src/unbound/replay:replay_info -- X.ubreplay` reads that file. The commit message holds its output's first lines.
6. The gate scripts (`unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check`) and `tools/run_tests.sh` pass.

## Test contract

`tools/route_replay/route_replay_test.cc`. Routes come from `flatFlagCourse()` (`//tools/route_search:route_run`).
The capturing route C is the best seed of `searchRoute(flatFlagCourse(), "flat", {team 1, light, max_rollouts_per_start 0})`; dep `//tools/route_search:route_search_lib`. Compute it once per test binary: it is 896 rollouts, about 3 s with 8 jobs.
Probe route-library-1 (`generated/probe/route-library-1/`, BASE `5f2b019`) measured it with both sanity lines passing (seeds = grid × 112 = 896 = rollouts): tier 5, grab and capture both present. Team 2's best seed is its mirror. 892 of 896 seeds per team are tier 5 and 4 are tier 4, so the flat course has no non-grabbing seed.

- `parseRouteReplayArgs`:
  - A valid line with all three flags, in any order.
  - A repeated flag: the last wins.
  - `--tail-ms` at 0 and at `k_max_tail_ms` is accepted. These values are rejected: -10, `k_max_tail_ms` + 10, one that is not a multiple of 10 (e.g. 15), and a non-number or trailing junk ("20x").
  - Each error string exactly, and the order of the checks: an unknown flag before a missing `--route`; a missing `--route` before a missing `--out`; a missing `--out` before the suffix check.
  - "missing value for --out" for a trailing `--out`.
  - An empty argv gives "missing --route".
- `recordRouteReplay` (write into a test temp directory):
  - The file decodes (`replay::decodeReplay`, `ReplayReader`):
    - the header has role server, fidelity high, stem = route.map_name;
    - `reader.end() - reader.start() == (settle_ticks + run_ticks - 1) × k_physics_tick_ns`;
    - `viewerAt(any t)` is `k_ego_agent_id`.
  - World equality: drive a `RouteRun` by hand with the same route. The reader's world at k × tick has the runner at the same position as the hand-run world after step k+1. Check k = 0, the first run tick, the grab tick and the last tick.
  - Grab and capture: on C, `grab_tick`/`capture_tick` equal `rollRoute(map, C, {}).score`'s, and `end == k_captured`.
  - Tail: on C, tail_ms 0 against `k_default_tail_ms` gives run_ticks that differ by exactly `k_default_tail_ms / 10`, and `run_ticks == capture_tick + 1` at tail 0. C captures far below the cap.
  - The `k_timeout` and `k_lost_body` ends are not unit-tested, because no known route reaches them. The reviewer checks them against the loop in the code.
  - Determinism: two calls into two directories give byte-identical files.
  - A precondition violation (shape-invalid route, odd tail) is undefined and not tested.
- `routeReplayLine`: the exact line for a hand-built `RouteReplayResult`, in three cases: with grab and capture; with grab only (capture_ms and return_ms -1); with neither.
- Smoke: acceptance 4 (the katabatic_ta route through the binary) is the end-to-end run, recorded in the commit message. It is not a test, because a search takes about 25 s with 16 jobs.
- Do not test: the file's byte size, record counts beyond the time span, presentation contents, the default tail's value.

## Playtest steps

P-MOV-35 Route replay video: judge a found route as a video.
1. `bazel run //tools/route_search:route_search -- --map katabatic_ta --out generated/routes/katabatic_ta.json`
2. `bazel run //tools/route_replay:route_replay -- --route generated/routes/katabatic_ta.json --out generated/routes/katabatic_ta.ubreplay`. Its `return_ms` equals step 1's.
3. `./play --replay generated/routes/katabatic_ta.ubreplay`. Watch at 100 %, then at 25 % around the grab and the capture.
4. `./play --replay generated/routes/katabatic_ta.ubreplay --capture generated/routes/kata_frames --capture-view third`, then `python3 tools/capture/mux.py generated/routes/kata_frames generated/routes/katabatic_ta.mp4`. Play the mp4.

Results:
- Correct: the replay opens on katabatic_ta with the runner followed from the start. The runner falls briefly onto the spawn (the settle), then skis and jets the route, takes the enemy flag, carries it home and caps. The video lasts about grab plus return plus 2 s. The jet flame and ski pose show.
- Wrong:
  - the replay does not open, opens on another map, or shows a free camera with no runner followed;
  - the runner teleports or stutters, which means a recording gap;
  - the flag is not taken or not carried, although step 1 reports a capture;
  - jet and ski show no presentation, which means a missing fold.
- Also note, for P-MOV-34: whether the route looks humanly flyable (turns, landings), and whether the armor loss is visible.

## Sequencing

Starts after `PLAN-route-library.md` merges.
1. Write `tools/route_replay/BUILD.bazel` and `route_replay.hpp` with the API, plus `route_replay.cpp` with `parseRouteReplayArgs` and `routeReplayLine`. Add the dependency rules.
2. Implement `recordRouteReplay`.
3. Write `route_replay_main.cpp` and the binary target.
4. Run acceptance 4 and 5, and put the output in the commit message.

May run in parallel with a plan that edits only `tools/route_search/route_search.*` (the spawn-height plan).

## Out of scope / follow-ups

- A `.track` camera template for route videos (orbit at the grab, follow on the return).
- Waypoint and stand markers in the replay (needs a render-side overlay; RR-1 follow-up only if P-MOV-35 asks for it).
- Names and team colour for the runner (a roster message in the file).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] Every "Current state" claim is cited from code read at `b76425c` or from the library plan's API.
- [x] Probe route-library-1 decided the test route (tier 5 on the flat course, sanity passed).
- [x] P-MOV-35 is free (PLAYTEST.md ends at P-MOV-34). Scene shot times: none.
- [x] New edges listed; no cycle (`route_search` does not depend on `route_replay`).
- [x] Blast radius filled in.
- [x] Simulation invariants hold: the tool only calls the stepper.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
