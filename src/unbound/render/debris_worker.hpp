/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "src/unbound/render/debris.hpp"
#include "src/unbound/sync/background_worker.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/explosion.hpp"

namespace unbound::render {

/// \brief One stepping job of a `DebrisWorker`: the stepped pieces at `base_pose_ns`, the new
///   pieces (each at its `born_ns`), the pose time to step them to, and the reset epoch and serial
///   the job was submitted with.
struct DebrisJob {
    std::vector<DebrisPiece> base;
    std::int64_t base_pose_ns = 0;
    std::vector<DebrisPiece> fresh;
    std::int64_t target_pose_ns = 0;
    std::uint64_t epoch = 0;
    std::uint64_t serial = 0;
};

/// \brief What one finished `DebrisJob` publishes: the pieces at `target_pose_ns`, the job's epoch
///   and serial, and the worker thread's live profile after it.
struct DebrisResult {
    std::vector<DebrisPiece> pieces;
    std::int64_t target_pose_ns = 0;
    std::uint64_t epoch = 0;
    std::uint64_t serial = 0;
    std::shared_ptr<profile::LiveProfile const> live_profile;
};

/// \brief A debris field whose stepping runs on its own thread: vanished suits fall apart on the
///   calling thread, the pieces are stepped against the map on the worker, and every frame draws
///   the latest stepped pieces carried forward to its pose time. Never waits for a step.
/// \detail `update(suits, explosions, pose_ns, round_epoch)`, in order:
///   1. Reset when `debrisFieldResets(primed, last round_epoch, last pose, round_epoch,
///      pose_ns)`, the same rule as `updateDebrisField` step 1: not primed (the first call), a
///      `round_epoch` other than the last call's, `pose_ns` more than
///      `k_debris_rewind_tolerance_ns` earlier than the last stored pose, or more than
///      `k_debris_snap_ns` later. Every piece (stepped, pending and in flight) is dropped,
///      results of jobs submitted before are never used, the stepped set becomes empty at `T_r =
///      pose_ns`, `suits` are remembered, `pose_ns` and `round_epoch` stored, and the call returns
///      an empty list.
///   Otherwise a tolerated backward step (`pose_ns` at most `k_debris_rewind_tolerance_ns`
///   before the last stored pose) is handled as a call at the last stored pose: in steps 2 to 6
///   `pose_ns` stands for `max(pose_ns, last stored pose)`, so spawning happens there, nothing is
///   stepped and the stored pose never moves back.
///   2. Spawn: for every remembered suit whose agent id is in no entry of `suits`,
///      `spawnDebris(it, explosions, pose_ns)` is added to the pending pieces (in no specified
///      order across suits).
///   3. Collect: when the last submitted job has finished and its result has not been collected
///      yet (and it was submitted after the last reset), its pieces become the stepped set at its
///      target pose `T_r`, the pieces that job took as new leave the in-flight set, and
///      `collected()` grows by one.
///   4. Submit: when the last submitted job's result has been collected (or none was submitted
///      since the last reset), and there are pending pieces or there are stepped pieces with `T_r
///      != pose_ns`, one job goes to the worker: the stepped set at `T_r`, the pending pieces
///      (which become in flight) and the target `pose_ns`. The worker steps the stepped set by
///      `pose_ns - T_r` (one `stepDebris` call), each run of consecutive new pieces with equal
///      `born_ns` by `pose_ns - born_ns` (one `stepDebris` call per run), appends the new pieces
///      after the stepped set in their order, removes pieces with `pose_ns - born_ns >=
///      k_debris_life_ns`, and then removes the piece with the smallest `born_ns` (the first of
///      equals) while more than `k_debris_max_pieces` remain; the order of the rest is kept.
///   5. The returned list, valid until the next `update`: `debrisAt(p, pose_ns - T_r)` for every
///      stepped piece in order, then `debrisAt(p, pose_ns - p.born_ns)` for every in-flight piece
///      and then every pending piece, in order. Pieces with `pose_ns - born_ns >=
///      k_debris_life_ns` are left out, and then the piece with the smallest `born_ns` (the first
///      of equals) is left out while more than `k_debris_max_pieces` remain; the order of the rest
///      is kept.
///   6. `suits` are remembered (of several entries with one agent id the last is kept), and
///      `pose_ns` and `round_epoch` are stored.
///   With `waitIdle()` between calls, every job submitted by one call is collected by the next.
///   - Profiling: each job is one frame of the worker's own `profile::ThreadProfile` (settings
///     from the constructor) with one depth-0 scope `"debris.step"`. The live summary is
///     refreshed after the frame closes, at most once per `profile::k_live_publish_period_ns`.
///   - Threads: every member except the destructor is called from one thread.
/// \pre `map` outlives this object; as `spawnDebris` for every remembered suit and the
///   explosions.
class DebrisWorker {
   public:
    /// \brief Starts the worker thread over `map`; its profile records with `profile_settings`.
    DebrisWorker(GameMap const& map, profile::ThreadProfileSettings profile_settings);
    /// \brief Lets a running step finish, drops a queued one and joins.
    ~DebrisWorker();
    DebrisWorker(DebrisWorker const&) = delete;
    DebrisWorker& operator=(DebrisWorker const&) = delete;
    DebrisWorker(DebrisWorker&&) = delete;
    DebrisWorker& operator=(DebrisWorker&&) = delete;

    /// \brief Advances the field to `pose_ns` and returns the pieces to draw, as the class detail
    ///   says. Never blocks on a running step.
    [[nodiscard]] std::vector<DebrisPiece> const& update(std::span<DebrisSuit const> suits,
                                                         std::span<Explosion const> explosions,
                                                         std::int64_t pose_ns,
                                                         std::uint64_t round_epoch);
    /// \brief Drops the remembered suits of `agent_ids`, so the next `update` spawns nothing for
    ///   them. Stepped, in-flight and pending pieces are unchanged; an unknown id is ignored.
    void forget(std::span<std::uint64_t const> agent_ids);
    /// \brief Blocks until no job is queued or running (tests, the bench).
    void waitIdle();
    /// \brief Jobs whose result has been collected since construction.
    [[nodiscard]] std::uint64_t collected() const;
    /// \brief The worker thread's live profile as of the last collected job, or null.
    [[nodiscard]] std::shared_ptr<profile::LiveProfile const> liveProfile() const;
    /// \brief Waits idle, then the worker profile's `capture()` (thread name from the settings).
    [[nodiscard]] profile::ThreadCapture capture();

   private:
    /// \brief The job body run on the worker thread.
    class JobWork {
       public:
        /// \brief Steps against `map`, recording into `profile`.
        /// \pre `map` and `profile` outlive this object.
        JobWork(GameMap const* map, profile::ThreadProfile* profile);
        /// \brief Runs one job as the class detail's step 4 says, as one profiled frame, then a
        ///   live-profile refresh outside the frame.
        DebrisResult operator()(DebrisJob&& job);

       private:
        GameMap const* m_map = nullptr;
        profile::ThreadProfile* m_profile = nullptr;
        std::shared_ptr<profile::LiveProfile const> m_live;
        std::optional<std::int64_t> m_last_take_ns;
    };

    /// \brief Drops every piece and every job's result, and starts a new epoch at `pose_ns`.
    void resetAt(std::int64_t pose_ns);

    profile::ThreadProfile m_profile;
    BackgroundWorker<DebrisJob, JobWork> m_worker;
    std::unordered_map<std::uint64_t, DebrisSuit> m_seen;
    std::int64_t m_last_pose_ns = 0;
    std::uint64_t m_round_epoch = 0;
    bool m_primed = false;
    std::uint64_t m_epoch = 0;
    std::uint64_t m_submitted = 0;
    bool m_awaiting = false;
    std::vector<DebrisPiece> m_stepped;
    std::int64_t m_stepped_pose_ns = 0;
    std::vector<DebrisPiece> m_in_flight;
    std::vector<DebrisPiece> m_pending;
    std::vector<DebrisPiece> m_drawn;
    std::uint64_t m_collected = 0;
    std::shared_ptr<profile::LiveProfile const> m_live_profile;
};

}  // namespace unbound::render
