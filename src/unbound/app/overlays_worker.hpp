/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "src/unbound/app/agent_path_cache.hpp"
#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/world_overlays.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/sync/background_worker.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

/// \brief One world queued on the overlays worker thread.
struct OverlaysJob {
    WorldState world;
    std::shared_ptr<GameMap const> map;
    MovementConstraint constraint;
    bool ego_has_body = false;
    std::uint64_t ego_id = 0;
    std::shared_ptr<WorldPresentation const> presentation;
    std::optional<TeamKnowledge> knowledge;
    std::optional<std::uint64_t> lasered_agent;
    std::uint64_t epoch = 0;
    std::uint64_t serial = 0;
};

/// \brief What one finished overlays job publishes.
struct OverlaysResult {
    WorldOverlayParts parts;
    std::uint64_t epoch = 0;
    std::uint64_t serial = 0;
    std::uint64_t jobs = 0;
    std::shared_ptr<profile::LiveProfile const> live_profile;
};

/// \brief The world's overlays and tilts, built on their own thread. The frame submits the
///   published world when the held parts are of another tick, and picks finished parts up on a
///   later frame; it never waits.
/// \detail Each job runs `buildWorldOverlayParts` on its inputs (the knowledge and presentation
///   pointers null when the job has none), then `tilts = tiltCache.update(world.tick,
///   world.agents, *map, constraint)` on a `BallisticTiltCache` the worker thread keeps; the
///   parts use an `AgentPathCache` the worker thread keeps (`buildWorldOverlayParts(inputs,
///   &paths)`). Both caches are reset first when the job's epoch differs from the previous
///   job's, so the first job after `reset()` predicts every path it requests. So for the same
///   sequence of submitted jobs, the collected parts equal synchronous calls of
///   `buildWorldOverlayParts` with one `AgentPathCache` carried across those calls (reset on an
///   epoch change) and `BallisticTiltCache::update`.
///   - Profiling: each job is one frame of the worker's own `profile::ThreadProfile` (settings
///     from the constructor), with depth-0 scopes `"overlays.parts"` then `"overlays.tilts"`.
///     The live summary is refreshed after the frame closes.
///   - Threads: every member except the destructor is called from one thread (the frame's).
class OverlaysWorker {
   public:
    /// \brief Starts the worker thread; its profile records with `profile_settings`.
    explicit OverlaysWorker(profile::ThreadProfileSettings profile_settings);
    /// \brief Lets a running job finish, drops a queued one and joins.
    ~OverlaysWorker();
    OverlaysWorker(OverlaysWorker const&) = delete;
    OverlaysWorker& operator=(OverlaysWorker const&) = delete;
    OverlaysWorker(OverlaysWorker&&) = delete;
    OverlaysWorker& operator=(OverlaysWorker&&) = delete;

    /// \brief Picks up the latest finished job of the current epoch; never an earlier epoch's.
    ///   Never blocks.
    void collect();
    /// \brief The parts picked up by `collect` in the current epoch, or nullptr; valid until the
    ///   next `collect` or `reset`.
    [[nodiscard]] WorldOverlayParts const* held() const;
    /// \brief No job queued or running, and `held()` null or `held()->tick != tick`. A submitted
    ///   job counts as queued or running until a `collect` picks its parts up or a `reset` drops
    ///   it, so `wants` is false from `submit` until that job is collected, even when it already
    ///   finished.
    [[nodiscard]] bool wants(TickPoint tick) const;
    /// \brief Queues one job in the current epoch.
    /// \pre `map` non-null and outliving the job (shared ownership, or the caller waits idle
    ///   first); `world` meets `buildWorldOverlayParts`' and `ballisticTilts`' preconditions.
    void submit(WorldState world, std::shared_ptr<GameMap const> map, MovementConstraint constraint,
                bool ego_has_body, std::uint64_t ego_id,
                std::shared_ptr<WorldPresentation const> presentation,
                std::optional<TeamKnowledge> knowledge, std::optional<std::uint64_t> lasered_agent);
    /// \brief New epoch: `held()` becomes nullptr, earlier jobs are never picked up, and the next
    ///   job starts with a fresh tilt cache. Does not block. `jobs()` is kept.
    void reset();
    /// \brief Blocks until no job is queued or running.
    void waitIdle();
    /// \brief Jobs finished since construction, as of the last collect (0 before any).
    [[nodiscard]] std::uint64_t jobs() const;
    /// \brief The worker thread's live profile as of the last collected job, or null.
    [[nodiscard]] std::shared_ptr<profile::LiveProfile const> liveProfile() const;
    /// \brief Waits idle, then the worker profile's `capture()` (thread name from the settings).
    [[nodiscard]] profile::ThreadCapture capture();

   private:
    /// \brief The job body run on the worker thread; keeps the tilt and path caches across jobs.
    class JobWork {
       public:
        /// \brief A fresh tilt cache recording into `profile`.
        /// \pre `profile` outlives this object.
        explicit JobWork(profile::ThreadProfile* profile);
        /// \brief Runs one job: a tilt and path cache reset on a new epoch, one profiled frame of
        ///   parts then tilts, then a live-profile refresh outside the frame.
        /// \pre `job.map` is non-null.
        OverlaysResult operator()(OverlaysJob&& job);

       private:
        BallisticTiltCache m_tilts;
        AgentPathCache m_paths;
        profile::ThreadProfile* m_profile = nullptr;
        LiveProfilePublisher m_publisher;
        std::optional<std::uint64_t> m_last_epoch;
        std::uint64_t m_jobs = 0;
    };

    profile::ThreadProfile m_profile;
    BackgroundWorker<OverlaysJob, JobWork> m_worker;
    std::uint64_t m_epoch = 0;
    std::uint64_t m_submitted = 0;
    bool m_awaiting = false;
    std::shared_ptr<OverlaysResult const> m_collected;
    std::uint64_t m_jobs = 0;
    std::shared_ptr<profile::LiveProfile const> m_live_profile;
};

}  // namespace unbound::app
