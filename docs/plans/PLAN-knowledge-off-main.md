# PLAN-knowledge-off-main: cheaper knowledge rays and the knowledge step on its own thread

Status: ready
Pair: normal (a new thread hand-off plus bit-identical speed-ups in the shared ray march that `stepWorld` also calls; too much for `low`, no rewrite for `high`)
Backlog source: none. The draft is `docs/issues/high-26-10-21-04-knowledge-step-spikes.md`. The developer asked on 2026-10-21: "plan to fix an issue: knowledge-step-spikes; In general, the knowledge shall be cheaper, but also consider in general, what could be parallelized (threads) from the main. recent restructures moved a lot of logic out of sdl context, so I hope we can start using more concurrency where determinism is not endangered".
Developer decisions (2026-10-21):
- D1 Scope: only the knowledge step moves off the main thread. Previews and ballistic tilt (ISSUE 26-10-21-03) get their own follow-up plan, `docs/plans/PLAN-overlays-off-main.md`, which reuses this plan's worker.
- D2 Both ray speed-ups apply to the shared march, so `stepWorld`'s callers also get them: `castLaserRay` stops at the nearest agent and `clearanceAlong` gets a structure broad phase. Results must be bit-identical.
Concept sources: `guidance/unbound - core features.csv` rows ",performance optimization,toasters welcome" and ",private server hosting,competition needs maximal performance". No rule of enemy information changes. No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today the main thread stalls for 8 ms every 100 ms of world time, and for about 50 ms with lasers on, while it steps the local side's enemy knowledge. That is a visible hitch ten times a second.
This plan makes each step cheaper and moves it onto its own thread, so the frame never waits for it.
The thread hand-off is a small generic worker in `sync`. It is the first piece of the multithreaded client TARGET describes ("Native multithreaded client", "Physics on its own fixed 100 Hz thread, independent of rendering"), and the next plan moves previews and ballistic tilt onto it.

## Scope

- In:
  1. `structureBounds`: a conservative world box per structure (`src/unbound/world/structure_bounds.hpp`).
  2. `clearanceAlong` tests per sample only the structures whose box the march can reach. Same results.
  3. `castLaserRay` marches solids only up to the nearest agent entry. Same results.
  4. `knowledgeDue`: the tracker's due rule as a free function. `KnowledgeTracker::due` calls it.
  5. `BackgroundWorker<Job, Work>`: one thread, latest-wins job slot, last result published (`src/unbound/sync/background_worker.hpp`, std only).
  6. `KnowledgeWorker` (`src/unbound/app/knowledge_worker.hpp`): steps a side's knowledge on that thread, records its own `"knowledge"` profile, and never leaves a side without knowledge.
  7. `updateLocalKnowledge` and `main.cpp` drive the knowledge through the `KnowledgeWorker`. `main.cpp` keeps a shared copy of the map for it, resets it on a map change, and writes its capture with `--profile-out`.
  8. F3 Profile window and Player Debug "Timing": one section per worker thread (`HudState::worker_profiles`).
  9. Bench: `ClientFrameWork` uses the `KnowledgeWorker` and settles it after each main frame. `BenchResult` gains a third thread, `"knowledge"`.
  10. Close ISSUE 26-10-21-04.
- Out (a coder must not add these):
  - Moving previews, ballistic tilt, ski-lock face or any render work off the main thread (D1; `PLAN-overlays-off-main.md`).
  - Any change to what knowledge contains: no change to rules, ranges, ray budget, step spacing or period. `stepKnowledge` keeps its contract word for word.
  - Region or terrain speed-ups (`pointInPlanShape`, `solidWorkIntervals`). A map-load-time broad phase stored in `GameMap`.
  - Time-slicing the vision rays over frames. It would sample one step's rays from different ticks.
  - Server-side knowledge. A thread pool or more than one worker thread.
  - Changing the scene viewer: it keeps the synchronous `KnowledgeTracker`.

## Current state (main at `af78ab8`)

- `src/unbound/visibility/knowledge.hpp`: `stepKnowledge(prev, world, map)` (pure). `laserTrackedAgents` casts `castLaserRay` from every sensing agent with `laserShown`, over `k_marker_laser_range_mm` (1 km) at `k_marker_laser_solid_step_mm` (250 mm). Vision rays: `visionRayClear` = `clearanceAlong` at `k_vision_los_step_mm` (500 mm), at most `k_vision_ray_budget` (32) rays per step. `KnowledgeTracker` (`update`, `due`, `held`, `reset`, `steps`) steps once per `k_knowledge_period` (100 ms) of world time.
- `src/unbound/app/local_knowledge.hpp`: `updateLocalKnowledge(KnowledgeTracker&, SessionView const&, GameMap const&, local_agent_id)`. It builds the world with `previewWorld` only when due. It carries `\todo ISSUE 26-10-21-04`.
- `src/unbound/app/main.cpp`:
  - The tracker is declared at line 1039. Line 1394 runs `if (map_changed) knowledge_tracker.reset();`. Line 1395 opens the scope `"main.knowledge"` around `updateLocalKnowledge`.
  - `GameMap map` is loaded at line 603 and reloaded at line 1238 on a server map change.
  - At exit, `--profile-out` writes `std::array<ThreadCapture, 2>{main, session}` (line 1991).
- `src/unbound/physics/laser_ray.cpp`: `castLaserRay` finds the nearest agent entry `agent_t`, then always calls `clearanceAlong(map, origin, dir, range_mm, step, step)` over the full range. A laser that hits an enemy at 150 m still marches 1 km, which is 4000 samples.
- `src/unbound/world/jet_clearance.cpp`: in `clearanceAlong`, each sample calls `pointInSolidColumn` and then `structureContainsPoint` for every `map.structures` entry.
  - Skatepark has 113 structures: 81 boxes, 26 arcs and 6 bends.
  - A box rejects cheaply (`boxClearlyOutside`). An arc or bend pays `cos`, `sin` and `atan2` on every sample.
  - Callgrind on the laser bench puts `pointInPlanShape` at 32 %, `structureContainsPoint` at 13 % and libm at about 30 %.
  - Callers: `physics_world.cpp:878` (jet ground effect, 3 m at 250 mm), `grapple.cpp:173`, `deployable_step.cpp:181`, `laser_ray.cpp`, `knowledge.cpp`, `render/debris.cpp`, `render/contact_shadow.cpp`, `render/entity_effects.cpp:406`.
- `src/unbound/world/structure_footprint.hpp`: `structureFootprint(s)`, a conservative plan quad plus `top_z_mm`. Its `top_z_mm` is **not** conservative for an arc's rounded lips: a lip at a horizontal sweep end rises half a thickness above `R_out * max(-cos θ)`. So the new bounds take only the plan quad from it and set z by their own rule.
- `src/unbound/sync/snapshot_buffer.hpp`: `SnapshotBuffer<T>`, a mutex-guarded latest-wins slot. The `:sync` target has no deps.
- `unbound/profile/thread_profile.hpp`: `ThreadProfile` is "Not thread-safe: one thread records, and another may read only after the recording thread has stopped". So the worker publishes its own live summary, and main reads its capture only after waiting idle.
- `src/unbound/render/view_state.hpp`: `HudState::main_profile` and `session_profile`. `render/hud.cpp`: `drawProfilePanel` draws "main" then "session". The Timing tab prints one header line per thread.
- `tools/bench/client_frame_work.hpp`: `ClientFrameWork::run` records `main.ski_lock_face`, `main.knowledge`, `main.previews` and `main.ballistic_tilt`, and holds a `KnowledgeTracker`. `tools/bench/bench_runner.hpp`: `BenchResult::threads` = {sim, main}.
- STATUS "Bench": "Skatepark, 16 agents: ... knowledge 8-50 ms per 100 ms step, sim ~2 ms/tick".
- Thread safety of the step's call graph: the only mutable static on it is `pointInSolidColumn`'s `thread_local` scratch, which is per thread. `structureContainsPoint`, `castLaserRay`, the kinematics lookups and the `game` and `common` tables are pure or constexpr.
- Issues touched: closes `high-26-10-21-04-knowledge-step-spikes.md`. Leaves `high-26-10-21-03` (previews and tilt), `low-26-07-31-02` (collision cost) and `nit-26-10-21-06` (live profile publishing) open. Their `\todo` links stay.

## Design

### Cheaper rays (bit-identical)

1. `structureBounds(s)`, new file `src/unbound/world/structure_bounds.hpp` and `.cpp`, target `//src/unbound/world:structure_bounds`, deps `:structure_footprint`, `//unbound/structure:structure_primitive`, `//unbound/common:vec3`.
   - Plan box: the min and max over `structureFootprint(s).corners`.
   - z range by kind, with `R_out = radius_mm + (arc_concave ? thickness_mm : 0)`:
     - box and wedge: `center_z ± half_z`.
     - arc: `center_z ± (R_out + |slope| * length_mm / 2)`. This is the full ring, whatever the sweep, so the rounded lips are inside it.
     - frustum: `center_z ± half_z`.
     - sphere: `center_z ± radius_mm`.
     - bend: `center_z ± R_out`.
   - Every face is then pushed out by `k_structure_bounds_slack_mm = 1.0`. This is an engineering choice: `toLocal` rounding at map coordinates (≤ 1e7 mm) is below 1e-6 mm.
2. `clearanceAlong`, in `jet_clearance.cpp`; the BUILD target gains `:structure_bounds`.
   - Let `n = floor(range_mm / step_mm)` and `t_max = max(probe_mm, n * step_mm)`. Every sample lies on the segment `start` to `start + direction * t_max`.
   - When `n + 1 >= k_broad_phase_min_samples` (= 3), first collect the indices of the structures whose `structureBounds` the segment meets (slab test). Each sample then tests `structureContainsPoint` only for those, in map order.
     - The threshold is an engineering choice: one call's bounds cost about two samples of the full structure loop.
     - The slab test must be conservative. A structure is dropped only when the segment provably misses its box. A zero direction component is handled as "start coordinate inside the slab". Any NaN comparison keeps the structure.
   - Below the threshold, every structure is tested as today.
   - Scratch: a `thread_local std::vector<std::size_t>`, the same pattern as `pointInSolidColumn`. No heap allocation per call in steady state.
   - The terrain and region test per sample is unchanged.
3. `castLaserRay`, in `laser_ray.cpp`: when an agent entry `agent_t` exists, the solid march is `clearanceAlong(map, origin, dir, min(range_mm, agent_t), step, step)`.
   - The result is unchanged. A solid sample beyond `agent_t` could never win, because an agent at a distance equal to or nearer than the solid wins.
   - When `agent_t < step`, the probe at `step` still runs. It can only report `solid_t = step > agent_t`, so the agent still wins.
   - The `\pre range_mm > 0` of `clearanceAlong` holds, because `agent_t > 0`.

### The worker

- `src/unbound/sync/background_worker.hpp`, target `//src/unbound/sync:background_worker`, header-only, std only.
  - `BackgroundWorker<Job, Work>` owns one `std::jthread`, started in the constructor, which waits on a condition variable.
  - The job slot is latest-wins and holds one queued job. A running job is never interrupted. The last finished result is published as `std::shared_ptr<Result const>`.
  - `Work` is a template parameter (compile-time dispatch, no `std::function`). It is invoked only on the worker thread and never concurrently with itself, so it may hold mutable state, such as a tracker.
- `src/unbound/app/knowledge_worker.hpp` and `.cpp`, target `//src/unbound/app:knowledge_worker`, deps `//src/unbound/sync:background_worker`, `//src/unbound/visibility:knowledge`, `//src/unbound/world`, `//unbound/profile:thread_profile`, `//unbound/profile:data`, `:live_profile`, `//unbound/state:knowledge`, `//unbound/state:world`, `//unbound/common:units`.
  - The worker's `Work` is a private functor holding:
    - a `visibility::KnowledgeTracker`
    - a pointer to the `KnowledgeWorker`'s `profile::ThreadProfile`
    - a `LiveProfilePublisher`
    - the last epoch it saw.
  - Per job, on the worker thread:
    1. If the job's epoch differs from the last one seen, `tracker.reset()`.
    2. `ProfileInstall` the profile, then run a `profile::FrameScope` with a `profile::Scope("knowledge.step")` around `tracker.update(job.world, *job.map, job.side)`.
    3. After the frame closes, `publisher.refresh(&profile, profile::nowNs())`, so the profiler's own cost stays outside the frame.
    4. Return `KnowledgeResult{knowledge copy, epoch, tracker.steps(), live profile}`.
  - Member order in `KnowledgeWorker`: the `ThreadProfile` is declared **before** the `BackgroundWorker`, so it outlives the thread.
- Ownership of the map: a job holds `std::shared_ptr<GameMap const>`.
  - `main.cpp` keeps `std::shared_ptr<GameMap const> shared_map`, made with `std::make_shared<GameMap const>(map)` after every assignment of `map` (lines 603 and 1238). A step still running on the old map keeps that map alive, so a map change never blocks.
  - The bench passes a non-owning aliasing pointer, `std::shared_ptr<GameMap const>(std::shared_ptr<GameMap const>{}, &map)`. This is valid because it settles the worker after every frame.
- No side is ever left without knowledge. While a side has no result of its own yet (first frames, a team switch, after a map change), `knowledgeFor` returns an empty `TeamKnowledge{side, tick}`. Through `infoFor` every subject then reads `{0, false}`, which means hidden. A null knowledge pointer would mean "draw unrestricted" and would flash every enemy's name and bar for a frame.
- Latency: a step's knowledge reaches the frame one collect after it finishes, so at most one frame plus the step's own cost later than today. The period stays 100 ms of world time.
- Profiles:
  - The worker's settings are `{"knowledge", main's retain_ns, main's warm-up, toNanos(visibility::k_knowledge_period)}`. The budget is the period: a step must end well before the next is due. That is an engineering choice.
  - `HudState::worker_profiles` lists the worker threads' live summaries in a fixed order (today only `knowledge`). It is a list so the overlays worker of the next plan appends to it.
- Main thread per frame: `"main.knowledge"` now covers collect, the due check, the world build and the submit only.

### Public API sketch

```cpp
// src/unbound/world/structure_bounds.hpp
namespace unbound {

/// \brief How far every face of `structureBounds` lies outside the structure's own extent.
inline constexpr double k_structure_bounds_slack_mm = 1.0;

/// \brief An axis-aligned world box in mm, faces inclusive.
struct StructureBounds {
    Vec3<double> min_mm;
    Vec3<double> max_mm;
    friend bool operator==(StructureBounds const&, StructureBounds const&) = default;
};

/// \brief A conservative axis-aligned box around `s`: every point for which
///   `structureContainsPoint(s, point)` holds lies inside it, faces inclusive.
/// \pre as `structureContainsPoint` (a tapered box has `half_z_mm > 0`).
/// \detail x and y: the min and max over the corners of `structureFootprint(s)`. z, with
///   `R_out = radius_mm + (arc_concave ? thickness_mm : 0)`: box and wedge `center_z_mm ±
///   half_z_mm`; arc `center_z_mm ± (R_out + |slope| * length_mm / 2)`, whatever the sweep;
///   frustum `center_z_mm ± half_z_mm`; sphere `center_z_mm ± radius_mm`; bend `center_z_mm ±
///   R_out`. Every min is then lowered and every max raised by `k_structure_bounds_slack_mm`, so
///   `min_mm <= max_mm` on each axis, also for a zero-extent primitive. Yaw rotates only the
///   plan corners. Pure.
[[nodiscard]] StructureBounds structureBounds(StructurePrimitive const& s);

}  // namespace unbound
```

```cpp
// src/unbound/world/jet_clearance.hpp: the contract of clearanceAlong is unchanged; one sentence
// is appended to its \detail:
///   Structures whose `structureBounds` the sampled segment cannot reach are skipped without
///   changing the result. Safe to call from several threads at once.
```

```cpp
// src/unbound/physics/laser_ray.hpp: the contract of castLaserRay is unchanged; one sentence is
// appended to its \detail:
///   The solid march stops at the nearest agent entry when there is one, which never changes the
///   result. Safe to call from several threads at once.
```

```cpp
// src/unbound/visibility/knowledge.hpp
/// \brief Whether a tracker holding `held` (nullptr: none) steps for a world at `tick` and `side`.
/// \detail True when `held` is null, `held->side != side`, `tick < held->updated_at` (each a
///   start-over), or `tick - held->updated_at >= k_knowledge_period`; false otherwise. Pure.
[[nodiscard]] bool knowledgeDue(TeamKnowledge const* held, TickPoint tick, KnowledgeSide side);
// KnowledgeTracker::due(tick, side) becomes `knowledgeDue(held(), tick, side)`; its doc says so.
```

```cpp
// src/unbound/sync/background_worker.hpp
namespace unbound {

/// \brief One background thread that runs `Work` on the latest submitted job and publishes the
///   last finished result.
/// \tparam Job a movable job type.
/// \tparam Work a movable callable `R(Job&&)`, with R not void.
/// \detail The thread starts in the constructor and sleeps while there is nothing to do.
///   - Jobs: there is at most one queued job. `submit` queues a job. A job still queued (not
///     started) is replaced by a newer `submit` and never runs. A running job always runs to its
///     end.
///   - `Work` runs only on the worker thread, never concurrently with itself, and at most once
///     per job, in submission order among the jobs that run, so it may keep state across jobs.
///   - Results: when a job finishes, its result becomes `latest()` and `finished()` grows by one,
///     both visible to any thread after `waitIdle()` returns.
///   Every public member is safe to call from any thread. The type is neither copyable nor
///   movable.
template <typename Job, typename Work>
class BackgroundWorker {
   public:
    using Result = std::invoke_result_t<Work&, Job&&>;

    /// \brief Starts the worker thread with `work`.
    explicit BackgroundWorker(Work work);
    /// \brief Stops the thread: a running job finishes, a queued job never runs, then it joins.
    ~BackgroundWorker();

    /// \brief Queues `job`, replacing a queued job that has not started. Never waits for a
    ///   running job.
    void submit(Job job);
    /// \brief The result of the last finished job, or null before the first one finished.
    [[nodiscard]] std::shared_ptr<Result const> latest() const;
    /// \brief How many jobs finished since construction.
    [[nodiscard]] std::uint64_t finished() const;
    /// \brief Whether no job is queued or running.
    [[nodiscard]] bool idle() const;
    /// \brief Blocks until `idle()`. Returns at once when already idle.
    void waitIdle();
};

}  // namespace unbound
```
`Work` must not throw: an exception on the worker thread ends the program (`std::terminate`). This is part of the header comment.

```cpp
// src/unbound/app/knowledge_worker.hpp
namespace unbound::app {

/// \brief A side's knowledge stepped on its own thread: the frame submits a world when a step is
///   due and picks the finished step up on a later frame; it never waits for a step.
/// \detail The worker thread keeps a `visibility::KnowledgeTracker`. Each job does exactly
///   `tracker.update(world, *map, side)`, after `tracker.reset()` when the job's epoch differs
///   from the previous job's. So, for the same sequence of submitted (world, side) pairs, the
///   collected knowledge equals what a `KnowledgeTracker` updated with those pairs returns.
///   - Profiling: each job is one frame of the worker's own `profile::ThreadProfile` (settings
///     from the constructor) with one depth-0 scope `"knowledge.step"`. After the frame, the
///     worker refreshes its live summary (`LiveProfilePublisher`), which `liveProfile()` hands
///     out once collected.
///   - Threads: every member except the destructor is called from one thread (the frame's).
class KnowledgeWorker {
   public:
    /// \brief Starts the worker thread; its profile records with `profile_settings`.
    explicit KnowledgeWorker(profile::ThreadProfileSettings profile_settings);
    /// \brief Lets a running step finish, drops a queued one and joins.
    ~KnowledgeWorker();

    /// \brief Picks up the latest finished step when its epoch is the current one (see
    ///   `reset`); a result of an earlier epoch is never picked up. Never blocks on a running
    ///   step.
    void collect();
    /// \brief The knowledge picked up by `collect` in the current epoch, or nullptr when there is
    ///   none; valid until the next `collect`, `knowledgeFor` or `reset`.
    [[nodiscard]] TeamKnowledge const* held() const;
    /// \brief What the frame shows for `side` at `tick`: `*held()` when `held()` is non-null,
    ///   `held()->side == side` and `held()->updated_at <= tick`; otherwise an empty knowledge
    ///   `TeamKnowledge{side, tick, {}, 0}` (every subject unknown). Valid until the next
    ///   `collect`, `knowledgeFor` or `reset`.
    [[nodiscard]] TeamKnowledge const& knowledgeFor(KnowledgeSide side, TickPoint tick);
    /// \brief Whether to submit a step for `side` at `tick` now: no step is queued or running,
    ///   and `visibility::knowledgeDue(held(), tick, side)`.
    [[nodiscard]] bool wants(TickPoint tick, KnowledgeSide side) const;
    /// \brief Queues one step of `world` for `side` on `map` in the current epoch.
    /// \pre `map` is non-null and outlives the step (shared ownership, or the caller waits idle
    ///   before the map dies); `world` meets `stepKnowledge`'s preconditions.
    void submit(WorldState world, std::shared_ptr<GameMap const> map, KnowledgeSide side);
    /// \brief Starts a new epoch: `held()` becomes nullptr, earlier steps are never picked up,
    ///   and the next submitted step starts over. Does not block. `steps()` is kept.
    void reset();
    /// \brief Blocks until no step is queued or running.
    void waitIdle();
    /// \brief The worker's `stepKnowledge` count as of the last collected step (0 before any).
    [[nodiscard]] std::uint64_t steps() const;
    /// \brief The worker thread's live profile as of the last collected step, or null.
    [[nodiscard]] std::shared_ptr<profile::LiveProfile const> liveProfile() const;
    /// \brief Waits idle, then the worker profile's `capture()` (thread name from the settings).
    [[nodiscard]] profile::ThreadCapture capture();
};

}  // namespace unbound::app
```

```cpp
// src/unbound/app/local_knowledge.hpp (replaces the tracker overload)
/// \brief The local side's knowledge for this frame, stepped on `worker`.
/// \pre `view.others`, `view.deployables`, `view.flags` and `map` are non-null; `map` is the map
///   `view` plays on.
/// \detail The side is nullopt during a replay (`view.replay_playback.active`), else
///   `knowledgeSideFor(view.local.has_body, local_agent_id, view.local.server_team)`. No side:
///   returns nullptr and leaves `worker` untouched (no collect, no submit). With a side:
///   `worker.collect()`; when `worker.wants(view.world_tick, side)`, submits the world
///   `previewWorld` builds from {tick = view.world_tick, ego_has_body = view.local.has_body, ego =
///   view.local.state, others, deployables and flags of `view`} (built only then); returns
///   `&worker.knowledgeFor(side, view.world_tick)`, which is never null. Never blocks on a running
///   step. A caller that waits idle after every call sees, from the second call on, the knowledge
///   a `KnowledgeTracker` updated with the same worlds returned one call earlier.
[[nodiscard]] TeamKnowledge const* updateLocalKnowledge(KnowledgeWorker& worker,
                                                        SessionView const& view,
                                                        std::shared_ptr<GameMap const> const& map,
                                                        std::uint64_t local_agent_id);
```

```cpp
// src/unbound/render/view_state.hpp, HudState
/// \brief Live profiles of the client's worker threads (today: "knowledge"), in a fixed order;
///   null entries are never stored. Empty when none (tools).
std::vector<std::shared_ptr<profile::LiveProfile const>> worker_profiles;
```
- `drawProfilePanel` (`render/hud.hpp` doc and `hud.cpp`):
  - It draws when `show_debug_panel` and at least one of `main_profile`, `session_profile` or a `worker_profiles` entry is set.
  - Sections: "main", "session", then one per `worker_profiles` entry, labelled with its `summary.thread_name`, each after a separator.
- `drawPlayerDebugPanel` "Timing": one `profileHeader` line per worker entry follows the main and session lines.
- `tools/bench/client_frame_work.hpp`:
  - `ClientFrameWork` holds an `app::KnowledgeWorker` built with `{"knowledge", nullopt, 0, toNanos(k_knowledge_period)}`.
  - "main.knowledge" now covers `collect`, then `wants`, then `submit` of a copy of `world` with the aliasing map pointer, then `knowledgeFor`. The previews get `&knowledgeFor(...)`.
  - New `void settle()` = `waitIdle()`.
  - `knowledge()` returns `app::KnowledgeWorker const&`.
  - New `profile::ThreadCapture knowledgeCapture()`.
- `bench_runner.cpp` calls `work.settle()` after every `mainFrame`, outside its `FrameScope`. `BenchResult::threads` = {sim, main, knowledge}. Its doc and `bench_main.cpp`'s comment say three threads.

## Acceptance criteria

The bench numbers come from `bazel build -c opt //tools/bench` (the scenarios' own build). Each scenario runs once on the base commit and once on the branch, at default `UNTIL_MS`. The hand-off lists every number named below.

- A1 `main.knowledge` p99 < 2 ms in both `skatepark_knowledge.sh` and `skatepark_laser.sh`. This is the issue's done criterion.
- A2 Thread `knowledge`, scope `knowledge.step`, p99 is at most 80 % of the base commit's `main.knowledge` p99 in `skatepark_knowledge.sh`, and at most 50 % in `skatepark_laser.sh`.
  - If the three ray changes (Design §Cheaper rays) do not reach this, the coder does not optimise regions or terrain. It reports the numbers to the orchestrator, which asks the developer.
- A3 `python3 tools/bench/compare.py BASE NEW` shows no REGRESSED row on thread `sim` for `skatepark_baseline.sh` and `skatepark_firefight.sh`.
- A4 Bit-identical results: `//src/unbound/physics:replay_test` and every existing `castLaserRay`, `clearanceAlong`, `stepKnowledge`, `KnowledgeTracker` and `visionRayClear` test pass without edits to their expectations.
- A5 `updateLocalKnowledge` never returns nullptr while a side exists, including the first frame of a side, a team switch and the frames after a map change.
- A6 In 3D and 2D, the F3 Profile window shows sections "main", "session" and "knowledge". The Timing tab shows three header lines.
- A7 `./play --profile-out DIR` writes three threads (main, session, knowledge) to `summary.json` and `trace.json`.
- A8 `structureBounds` holds its conservative contract for every `StructureKind`, including tapered and overhanging boxes, sloped arcs, rounded lips, convex and concave arcs, bowls, corners and yawed primitives.
- A9 `BackgroundWorker` depends on the standard library only, and its target has no deps.
- A10 `docs/issues/high-26-10-21-04-knowledge-step-spikes.md` is deleted, and so is its `\todo` in `local_knowledge.hpp`. `grep -rn 'ISSUE 26-10-21-04'` is empty.
- A11 Gates are green: `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check`.

## Test contract

No test reads wall-clock time, sleeps, or pins a tuning constant (period, slack, threshold, budget). Thread tests synchronise only through `waitIdle()` and their own latches.

- `structureBounds` (`structure_bounds_test.cc`):
  - Property: for each kind, take several shapes (yaw 0 and non-zero, tapered box with positive and negative insets, wedge, convex and concave arc with sweeps under and over π, rounded and plain edges, a sloped arc, frustum, sphere, bend corner and bowl, a zero-extent box). For each, sample a dense grid of points over a box well larger than the shape. Every point where `structureContainsPoint` is true lies within the bounds, faces inclusive.
  - A rounded-lip arc whose sweep ends horizontal: the bounds' top lies above the lip's highest contained point. This is the case `structureFootprint().top_z_mm` misses.
  - `min_mm <= max_mm` on every axis for every shape, also zero-extent.
  - Do not test the exact slack or exact face values.
- `clearanceAlong` (`jet_clearance_test.cc`, new cases):
  - Many structures far off the ray plus one on it: the hit equals the hit with only the on-ray structure in the map.
  - A ray grazing a yawed arc's and a bend's surface: same result as a map holding that one structure.
  - Marches of 1, 2 and 3+ samples (below and above the threshold) all report the first solid sample per the contract.
  - Calls from two threads at once on one map give the single-thread results.
- `castLaserRay` (`laser_ray_test.cc`, new cases):
  - An agent in front of a wall: the agent wins.
  - A wall in front of an agent: the solid wins, at the documented `max(distance, step)`.
  - An agent nearer than one step with a solid at the probe: the agent wins.
  - Equal distance: the agent wins.
  - An agent hit far inside a map whose terrain beyond the agent rises into the ray: still the agent.
- `knowledgeDue`: null; other side; tick before `updated_at`; exactly one period later (true); one tick less (false).
- `BackgroundWorker` (`background_worker_test.cc`):
  - Fresh: `latest()` null, `finished() == 0`, `idle()`.
  - One submit, then `waitIdle`: `latest` is that job's result, `finished() == 1`.
  - Latest-wins: job 1 blocks on a test latch; submit jobs 2 and 3; release; `waitIdle`. Then `finished() == 2`, `latest` is job 3's, and job 2 never ran (Work counts the jobs it saw).
  - Work's state persists across jobs: a counter in Work increments per job.
  - Destruction while a job runs and another is queued: the destructor returns after the running job finishes, and the queued job never runs (observed through a shared counter).
  - `waitIdle` on an idle worker returns.
- `KnowledgeWorker` (`knowledge_worker_test.cc`, map fixtures, worlds built by hand):
  - Before any collect, `held()` is null, and `knowledgeFor(side, t)` is `{side, t, {}, 0}`.
  - `wants` is true at first. After `submit` it is false until `waitIdle` and `collect`.
  - Equivalence: a sequence of worlds submitted whenever `wants`, with `waitIdle` and `collect` between. The collected knowledge equals a `KnowledgeTracker` updated with the same worlds and sides.
  - `reset`, then collect of an older-epoch result: `held()` stays null, and the next step starts over (equal to a fresh tracker's first update).
  - A side change gives the empty knowledge for the new side until its own step is collected.
  - `held()->updated_at > tick` gives the empty knowledge.
  - `steps()` follows the tracker's count.
  - `liveProfile()` is non-null after the first collected step. `capture().thread_name` equals the settings' name, and its frame count equals the steps run (settings with no retention limit and no warm-up).
  - Do not assert durations.
- `updateLocalKnowledge` (`local_knowledge_test.cc`, rewritten to the new signature):
  - Replay: nullptr, worker untouched.
  - No side: nullptr, worker untouched.
  - With a side: non-null on the first call, with no entries.
  - The one-call-lag equivalence of the `\detail` with `waitIdle` between calls.
  - Nothing due: no submit (`finished()` unchanged after `waitIdle`).
- Bench (`client_frame_work_test.cc`, `bench_runner_test.cc`): update the existing knowledge cases to the worker.
  - `steps()` counts after `settle`.
  - The four main scopes are still recorded in order.
  - `runSceneBench` returns three threads named sim, main and knowledge. Every knowledge frame holds exactly one depth-0 `knowledge.step`.
  - Scope names and counts are the same on two runs of one script.
- `drawProfilePanel`: no new unit test (ImGui drawing). Covered by A6 and the playtest.
- Smoke: `bench_runner_test`'s three-thread scene run is the end-to-end path. It goes through the same `KnowledgeWorker` and `updateLocalKnowledge`-equivalent calls that `main.cpp` makes.

## Playtest steps

The orchestrator rewrites P-PERF-01's knowledge sentence and adds P-VIS-08.

- P-PERF-01 (amended): settings unchanged (skatepark, `bots = 8`, 1280x720 then 1920x1080, `./play --play`, F3).
  - Correct: the Profile window shows "main", "session" and "knowledge" with three plots. Near enemies, `main.knowledge` stays under 1 ms max, and the knowledge plot shows one frame per 100 ms. The Timing tab has three header lines.
  - Wrong: no knowledge section, or `main.knowledge` max spiking every 100 ms as before.
  - Over-corrected: knowledge frames at frame rate instead of every 100 ms.
- P-VIS-08 (new) No information flash.
  - Settings: `./play --host`, `game_mode = ctf`, `katabatic_t2`, `bots = 4`, `bot_team = 2`, you on team 1, 3D, 720p.
  - Spawn while an enemy bot is in sight about 150 m away. Switch team with the funnel. Change map with `/map`.
  - Correct: in every case enemies first show no name and no bar, then gain corners as before (P-VIS-01 to 04 timing).
  - Wrong: a full name and bar on every enemy for a frame or more at spawn, team switch or map change.
  - Over-corrected: knowledge that never updates after a map change.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `structure_bounds` header, source, BUILD target and `structure_bounds_test`. Disjoint from everything else.
2. `clearanceAlong` broad phase. Add `:structure_bounds` to `:jet_clearance` deps, plus the new test cases. Run `replay_test`.
3. `castLaserRay` early stop, plus the new test cases. Run `replay_test`.
4. `knowledgeDue` in `visibility/knowledge.hpp`. `KnowledgeTracker::due` delegates to it. Add tests.
5. `sync/background_worker.hpp`, the `:background_worker` target and its tests.
6. `app/knowledge_worker.*`, its target and tests. Built on steps 4 and 5.
7. `updateLocalKnowledge` on `KnowledgeWorker`, and `main.cpp`:
   - `shared_map` at both load sites
   - `knowledge_worker.reset()` on `map_changed`
   - the worker constructed with main's retain and warm-up
   - a three-thread `--profile-out` capture, calling `knowledge_worker.capture()` before writing.
   Also rewrite `local_knowledge_test`, update `:local_knowledge` deps, and delete the issue file and its `\todo` (A10). From here on the frame no longer stalls.
8. `HudState::worker_profiles`, `hud.cpp` and `hud.hpp` docs, and `main.cpp` filling it from `knowledge_worker.liveProfile()`.
9. Bench:
   - `ClientFrameWork` on the worker, with `settle` and `knowledgeCapture`
   - `bench_runner` settling and returning three threads
   - `bench_main` comment and tests
   - the comments of `skatepark_knowledge.sh` and `skatepark_laser.sh` name `knowledge.step` on thread `knowledge` as the per-step cost.
10. Measurements for A1 to A3 (base vs branch), in the hand-off.

Steps 1 to 5 are disjoint from `PLAN-overlays-off-main.md`, which starts only after this plan merges. Steps 7 to 9 touch `main.cpp`, `client_frame_work.*` and `hud.cpp`, so no other plan touching those files may run in parallel.

Docs for the orchestrator on landing:
- MAP: `sync:background_worker`, `world:structure_bounds`, `app:knowledge_worker`, visibility "Only `app` (`local_knowledge`, `knowledge_worker`)", and the bench's three threads.
- STATUS: the "Enemy information" line becomes "stepped every 100 ms on the knowledge thread by `app:knowledge_worker`", plus the Profiling and Bench lines with the new numbers.
- PLAYTEST: P-PERF-01 and P-VIS-08.

## Out of scope / follow-ups

- `PLAN-overlays-off-main.md` (ISSUE 26-10-21-03): previews and ballistic tilt on a second `BackgroundWorker`. Written together with this plan.
- Regions dominate a sample after this plan (`pointInPlanShape` at 32 % before it). A per-ray region candidate list or cheaper polygon tests belong in ISSUE 26-07-31-02 if A2's numbers show the need.
- Other main-thread work that could follow the same pattern later. Each is a pure function of the published view; none is in this plan:
  - `main.ski_lock_face`
  - `buildOverviewFrame` for the minimap
  - per-agent pose building in render (ISSUE 26-09-27-00), which is per frame and wants a small pool rather than one worker
  - the death debris collision (ISSUE 26-07-31-02 (c)).
- Server-side knowledge (one tracker per team) could run each team's step on a pool. The sim itself stays single-threaded: its 2 ms per tick does not justify the determinism risk.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (concept row, issue, measured bench, or stated engineering choice).
- [x] No new dependency edge violates MAP.md. New edges are app -> sync (allowed by `app -> *`), tools/bench -> sync (listed), and world-internal ones. There is no include cycle.
- [x] Simulation invariants hold: `stepWorld` stays pure. Both march changes are bit-identical by construction and guarded by `replay_test` (A4). No state or time representation changes.
- [x] Acceptance criteria and the test contract cover every "In" line.
- [x] Open questions are empty.
