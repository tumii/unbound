# PLAN-overlay-path-throttle: other agents' predicted paths rebuilt at 20 Hz

Status: ready
Pair: normal
Backlog source: docs/backlog/tidbits.md ("trajectory predictor: use 10ms steps? should suffice and improve performance drastically. If you expect clipping/artifacts, determine reasonable stepsize.")
Concept sources: none (client presentation cost). No deviation touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The predictor already steps at 10 ms: `predictTrajectory` runs the real `step()` once per 100 Hz tick for 2 s, and the own path is cached per tick, so the draft's premise holds already.
The measurable cost is elsewhere: the overlays worker predicts a full 2 s path for every tracked enemy and for the lasered agent on every tick (skatepark bench, 16 agents: overlays about 51 ms p99 against a 16.7 ms budget).
Developer decision: keep the own path per tick, and rebuild other agents' paths every 5th tick (20 Hz), reusing the stored path in between unless the agent has left it.

## Scope

- In:
  - a per-agent path cache (`app/agent_path_cache.hpp`);
  - `buildWorldOverlayParts` takes an optional cache;
  - tracked tubes trim at the agent's current body;
  - `OverlaysWorker` keeps one cache on its thread, reset with the tilt cache on a new epoch;
  - docs, tests, a bench measurement.
- Out:
  - the own path (`PreviewOverlayCache`, unchanged);
  - `predictTrajectory`, its 200 ticks and sampling;
  - the synchronous `buildPreviewOverlays` (scene viewer; unchanged, no cache);
  - the ballistic tilt cache;
  - the knowledge worker.

## Current state

- `src/unbound/preview/trajectory.hpp`: `predictTrajectory(start, held, start_tick, map, constraint, solids, ticks, sample_every)`. Constants `k_trajectory_preview_ticks = 200` and `k_trajectory_sample_ticks = 5`. `centers` holds `ceil(ticks / sample_every) + 1` capsule centres: state 0, every 5th tick, and the last.
- `src/unbound/app/world_overlays.cpp`:
  - `predictAgentPath` calls it with `inferHeldControls`;
  - `buildTrackedTubes` trims each path at the agent's body, measuring the distance from `path.centers.front()` and dropping centres closer than half the suit height plus the capsule radius; it then needs at least 2 centres;
  - `buildWorldOverlayParts` builds `lasered_tube` (untrimmed) and `tracked_tubes`, computing `worldSolids` once.
  It is pure. Its doc promises equality with `buildPreviewOverlays`' geometry.
- `src/unbound/app/overlays_worker.{hpp,cpp}`: `JobWork` owns a `BallisticTiltCache m_tilts`, reset when a job's epoch differs from the last. Each job runs `buildWorldOverlayParts(inputs)` under the scope `"overlays.parts"`. The doc promises "for the same sequence of submitted jobs, the collected parts equal the synchronous calls". Jobs arrive at most once per world tick (`wants(tick)`), but ticks can be skipped, repeated after a reset, or run backwards (replay reverse, live spool rewind).
- `AgentSpawn` has no `operator==`, so a respawn is detected by divergence instead (below).
- Bench: `tools/bench` `scenarios/skatepark_*.sh`, `compare.py A B` (STATUS "Maps, world, editor, tools").

## Design

### New library `//src/unbound/app:agent_path_cache`

`src/unbound/app/agent_path_cache.hpp` (+ `.cpp` for the non-template parts). Deps: `//src/unbound/preview` (`TrajectoryPreview`), `//unbound/state`, `//unbound/common:units`. Allowed (`preview <- app`); no new package edge.

```cpp
/// \brief Every how many world ticks another agent's predicted path is rebuilt: 5 ticks, 20 Hz
///   at the 100 Hz sim (developer decision); equal to k_trajectory_sample_ticks, so between two
///   rebuilds the agent stays inside the stored path's first segment.
inline constexpr std::int64_t k_agent_path_refresh_ticks = 5;

/// \brief How far an agent may stand from where its stored path expects it before the path is
///   rebuilt early (a respawn, a hit, a sharp turn): 1 m, about a capsule's diameter
///   (engineering choice).
inline constexpr double k_agent_path_divergence_mm = 1000.0;

/// \brief Other agents' predicted paths, each rebuilt at most every k_agent_path_refresh_ticks
///   ticks.
/// \detail One entry per agent id: the path, the world tick it was predicted at and a "used"
///   mark. Not thread-safe; one owner thread.
class AgentPathCache {
   public:
    /// \brief `agent`'s path for world tick `tick`: the stored one when it is fresh, else
    ///   `predict()` stored and returned.
    /// \pre `predict` returns a path with at least two centres whose first is `agent`'s capsule
    ///   centre at the tick it is called for (what predictTrajectory gives with
    ///   k_trajectory_sample_ticks == k_agent_path_refresh_ticks).
    /// \detail With `s` the stored tick and `a = (tick - s) / k_physics_tick` (whole ticks), the
    ///   stored path is fresh when an entry for `agent.spawn.agent_id` exists, `0 <= a <
    ///   k_agent_path_refresh_ticks`, and `agent`'s capsule centre (feet plus half the suit
    ///   height) lies within k_agent_path_divergence_mm of `c0 + (c1 - c0) * a /
    ///   k_agent_path_refresh_ticks` (`c0`, `c1` the stored path's first two centres). Otherwise
    ///   (no entry, `a < 0` such as a rewind, `a >= k_agent_path_refresh_ticks`, or diverged) it
    ///   calls `predict()` once, stores the result with `tick`, and counts one prediction. Either
    ///   way the entry is marked used. The reference stays valid until the next call on this
    ///   cache.
    template <class Predict>
    [[nodiscard]] TrajectoryPreview const& pathFor(PlayerState const& agent, TickPoint tick,
                                                   Predict&& predict);

    /// \brief Drops every entry not marked used since the previous prune, then clears the marks.
    void prune();

    /// \brief Forgets every entry (a new map or epoch). The prediction count is kept.
    void reset();

    /// \brief How many times `predict` was called since construction.
    [[nodiscard]] std::uint64_t predictions() const;
};
```

Storage: `std::map<std::uint64_t, Entry>` (ordered; no unordered iteration).

### `buildWorldOverlayParts`

- Signature: `buildWorldOverlayParts(WorldOverlayInputs const& inputs, AgentPathCache* path_cache = nullptr)`.
- With `path_cache == nullptr`: behaviour and geometry exactly as today (the scene viewer path).
- With a cache: every path for `lasered_tube` and `tracked_tubes` comes from `path_cache->pathFor(agent, world->tick, [&] { return predictAgentPath(inputs, agent, solids); })`; at the end, `path_cache->prune()`. A world with neither a lasered nor a tracked agent still calls `prune()`.
- Trimming of tracked tubes (both modes): measure from the agent's current capsule centre (feet plus half the suit height), not from `path.centers.front()`. With a fresh path the two are the same point, so the null-cache result is unchanged.
- The doc's equality promise becomes: "With a null `path_cache` the geometry equals `buildPreviewOverlays`'... With a cache, on a tick where every requested path is rebuilt it equals the null-cache result; otherwise each tube is that agent's path from up to `k_agent_path_refresh_ticks - 1` ticks earlier, trimmed at its current body."

### `OverlaysWorker`

- `JobWork` gains `AgentPathCache m_paths`, reset together with `m_tilts` on an epoch change, and passed to `buildWorldOverlayParts(inputs, &m_paths)`.
- Class doc: "for the same sequence of submitted jobs, the collected parts equal synchronous calls of `buildWorldOverlayParts` with one `AgentPathCache` carried across those calls (reset on an epoch change) and `BallisticTiltCache::update`".
- The `BUILD` dep `:agent_path_cache` goes on `:world_overlays` (and on `:overlays_worker` if it names the type).

No thread change beyond the cache living on the existing worker thread. No sim, wire or snapshot change.

## Acceptance criteria

- `AgentPathCache::pathFor` predicts:
  - once for ticks t, t+1, ..., t+4 of an agent that follows its stored path, and again at t+5;
  - again at once on a tick before the stored one;
  - again at once when the agent stands more than 1 m off the expected point.
- `buildWorldOverlayParts(inputs)` (null cache) gives the same parts as before the change for every existing test.
- Over 50 consecutive ticks of a world with N standing tracked agents, a cached `buildWorldOverlayParts` predicts `N * 10` times (each agent once per 5 ticks), where the null-cache form predicts `N * 50`.
- `OverlaysWorker` resets the path cache on `reset()` (new epoch): the first job after it predicts every requested path.
- Bench: `tools/bench` skatepark scenario with lasers and tracking: `overlays.parts` mean and p99 drop by at least half against the base commit (`compare.py`). The coder reports both runs in the commit message. Not a unit test.
- `bazel build //...`, `tools/run_tests.sh`, and the merge gates (including `unused_deps` and the dependency graph) pass.

## Test contract

- `AgentPathCache` (use a counting `predict` lambda that returns a hand-built two-centre path starting at the agent's capsule centre):
  - fresh window: ages 0..4 give one prediction; age 5 gives a second;
  - negative age (tick before the stored one) re-predicts;
  - divergence: an agent moved more than `k_agent_path_divergence_mm` from the interpolated point re-predicts; one moved less does not;
  - two agents are cached independently;
  - `prune()` drops an agent not requested since the last prune (the next request re-predicts) and keeps one that was requested;
  - `reset()` forces re-prediction and keeps `predictions()`.
- `buildWorldOverlayParts`:
  - the null-cache result equals the previous behaviour (existing tests);
  - with a cache over consecutive ticks of a world stepped by `stepWorld` with standing tracked agents, the prediction counts match the relation above;
  - a tracked tube's first centre is at least the trim distance from the agent's current capsule centre.
- `OverlaysWorker`: after `reset()`, the next job's parts equal a fresh cache's synchronous result.
- Do not test: the bench numbers, the exact values 5 and 1000 except through the named constants, render colours.
- Smoke: `./play --host` on skatepark with bots, a tracking marker turret placed; tracked tubes still follow the bots smoothly.

## Playtest steps

- P-OVL: `./play --host` on `skatepark`, 3D, 8 bots, heavy with a marker turret (tracking lasers on), F3 Profile window.
  - Correct: the "overlays" thread's time drops clearly against main. Tracked enemies' tubes still start at their bodies and follow them without visible stepping at 1280x720.
  - Wrong: tubes lag a body length behind a fast skier, or start behind it.
  - Over-corrected: tubes flicker or vanish between rebuilds.
- P-OVL: hold the marker laser on a moving bot: the lasered tube follows it without a jump when the laser switches targets.

## Sequencing

1. `agent_path_cache.hpp/.cpp`, its BUILD target and tests. Green; nothing uses it yet.
2. `buildWorldOverlayParts` optional cache parameter, trim from the current centre, doc; `:world_overlays` dep. Existing tests green.
3. `OverlaysWorker::JobWork` cache, reset, doc; worker tests.
4. Bench before/after, numbers in the commit message.

Each step builds on its own. Disjoint from the other plans in this batch (app files only).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (5 ticks: developer decision, equal to the sample stride; 1 m: engineering, capsule diameter).
- [x] No new dependency edge violates MAP.md (app -> preview exists); no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (client presentation only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
