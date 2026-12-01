/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/sync/background_worker.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {

/// \brief One knowledge step queued on the worker thread.
struct KnowledgeJob {
    WorldState world;
    std::shared_ptr<GameMap const> map;
    KnowledgeSide side;
    std::uint64_t epoch = 0;
    std::uint64_t serial = 0;
};

/// \brief What one finished knowledge step publishes.
struct KnowledgeResult {
    TeamKnowledge knowledge;
    std::uint64_t epoch = 0;
    std::uint64_t serial = 0;
    std::uint64_t steps = 0;
    std::shared_ptr<profile::LiveProfile const> live_profile;
};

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
    KnowledgeWorker(KnowledgeWorker const&) = delete;
    KnowledgeWorker& operator=(KnowledgeWorker const&) = delete;
    KnowledgeWorker(KnowledgeWorker&&) = delete;
    KnowledgeWorker& operator=(KnowledgeWorker&&) = delete;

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
    /// \brief Whether to submit a step for `side` at `tick` now: no submitted step is still
    ///   awaiting its pick-up, and `visibility::knowledgeDue(held(), tick, side)`. A step awaits
    ///   its pick-up from its `submit` until a `collect` picks its result up or a `reset` drops it;
    ///   so `wants` is false from `submit` until that step is collected, even when the step has
    ///   already finished.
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

   private:
    /// \brief The job body run on the worker thread; keeps the tracker across jobs.
    class StepWork {
       public:
        /// \brief A fresh tracker recording into `profile`.
        /// \pre `profile` outlives this object.
        explicit StepWork(profile::ThreadProfile* profile);
        /// \brief Runs one job: a tracker reset on a new epoch, one profiled `tracker.update`,
        ///   then a live-profile refresh outside the frame.
        /// \pre `job.map` is non-null.
        KnowledgeResult operator()(KnowledgeJob&& job);

       private:
        visibility::KnowledgeTracker m_tracker;
        profile::ThreadProfile* m_profile = nullptr;
        LiveProfilePublisher m_publisher;
        std::optional<std::uint64_t> m_last_epoch;
    };

    profile::ThreadProfile m_profile;
    BackgroundWorker<KnowledgeJob, StepWork> m_worker;
    std::uint64_t m_epoch = 0;
    std::uint64_t m_submitted = 0;
    bool m_awaiting = false;
    std::shared_ptr<KnowledgeResult const> m_collected;
    std::uint64_t m_steps = 0;
    std::shared_ptr<profile::LiveProfile const> m_live_profile;
    TeamKnowledge m_empty;
};

}  // namespace unbound::app
