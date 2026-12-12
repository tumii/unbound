/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "src/unbound/shell/session_datums.hpp"
#include "tests/loopback/loopback_harness.hpp"

namespace unbound::loopback {

/// \brief The thresholds a SoakTally classifies with.
struct SoakBounds {
    /// A remote stall is a run of at least this many consecutive checked tick pairs ...
    std::int64_t stall_ticks = 10;
    /// ... in each of which the remote moved 0 mm (rounded) while its speed (mm/s) was above this.
    std::int64_t stall_speed_mm_s = 2000;
    /// A freeze is a wall-clock gap between two world-tick advances longer than this.
    std::chrono::milliseconds freeze{250};
    /// An excess step above this (mm) is written to the log.
    std::int64_t log_mm = 100;
    /// The log keeps at most this many lines; later lines are dropped.
    std::size_t max_log_lines = 100;
};

/// \brief The bucket edges of a StepHistogram, mm.
inline constexpr std::array<std::int64_t, 5> k_step_buckets{20, 50, 100, 300, 1000};

/// \brief A distribution of excess steps.
struct StepHistogram {
    std::int64_t samples = 0;            ///< values added
    std::int64_t max_mm = 0;             ///< the largest value added; 0 before the first
    std::array<std::int64_t, 5> over{};  ///< over[i]: values strictly above k_step_buckets[i]
};

/// \brief What a SoakTally counted (rules: SoakTally::add).
struct SoakCounts {
    std::int64_t ticks_seen = 0;    ///< views recorded with a new world tick, the first included
    std::int64_t pairs = 0;         ///< advances of exactly one tick
    std::int64_t missed_ticks = 0;  ///< ticks skipped by advances of more than one tick
    std::int64_t restarts = 0;      ///< advances to a lower tick (reconnect, map change)
    StepHistogram ego_excess;       ///< one value per new tick with an unheld ego body
    StepHistogram remote_excess;    ///< one value per unheld remote per new tick
    std::int64_t remote_stalls = 0;
    std::int64_t longest_remote_stall_ticks =
        0;  ///< longest run that ended in a pair, counted or not; runs dropped by a restart, a
            ///< non-1 advance or a missing or held agent do not count
    std::int64_t freezes = 0;
    std::int64_t longest_gap_ms = 0;
    std::int64_t first_tick_ns = 0;  ///< world tick of the first call
    std::int64_t last_tick_ns = 0;   ///< world tick of the latest new-tick call
    std::int64_t wall_ns = 0;  ///< steady time from the first call to the latest new-tick call
};

/// \brief How far one published state's drawn step in its tick departs from its velocity:
///   |(position - prev_position) - velocity * k_physics_tick_ns|, in mm, rounded to the nearest
///   whole mm (std::llround).
/// \detail Zero for a state whose step equals velocity times one tick (a still state included).
///   A render offset (correction easing) adds its per-tick decay to the step, and so does a
///   collision that changes the velocity within the tick (a few cm at game speeds).
[[nodiscard]] std::int64_t excessStepMm(PlayerState const& state);

/// \brief Counts render snaps, freezes, remote stalls and skipped ticks over a sequence of one
///   player's published views. Pure: the caller supplies each view and the steady time it was read.
class SoakTally {
   public:
    explicit SoakTally(SoakBounds bounds = {});

    /// \brief Adds one read of the view.
    /// \detail "Held" means `live.vitals.spawn_hold_remaining_ns > 0`. Remotes are matched by
    ///   `spawn.agent_id`, first occurrence. The tally keeps the last recorded view and the steady
    ///   time of its last tick advance, the counts, a per-remote stall run and the log.
    ///
    ///   First call: records the view and sets `ticks_seen = 1`, `first_tick_ns = last_tick_ns` =
    ///   its `local.world_tick` in ns, and `wall_ns = 0`, and sets the advance time to `now`.
    ///   Nothing else is counted.
    ///
    ///   Same tick: a call whose `local.world_tick` equals the recorded view's changes nothing.
    ///
    ///   Any other call (the tick differs):
    ///   1. Gap. `gap = now - previous advance time`, in whole ms (truncated).
    ///      `longest_gap_ms = max(longest_gap_ms, gap)`. When `gap > bounds.freeze`,
    ///      `freezes += 1` and a `FREEZE gap_ms=<g> tick_ns=<t>` log line is added. Then the
    ///      advance time becomes `now`, `ticks_seen += 1`, `last_tick_ns` = the tick, and
    ///      `wall_ns` = `now` minus the first call's time.
    ///   2. Excess. One sample (excessStepMm) goes into `ego_excess` when `local.has_body` holds
    ///      and the ego is not held. One sample goes into `remote_excess` for every agent in
    ///      `others` that is not held. A sample above `bounds.log_mm` adds a log line
    ///      `EXCESS ego mm=<v> ...` or `EXCESS remote id=<id> mm=<v> ...`, while the log holds
    ///      fewer than `bounds.max_log_lines` lines.
    ///   3. Restart. When the tick is below the recorded one: `restarts += 1`, every stall run is
    ///      cleared (dropped uncounted: it does not count toward `longest_remote_stall_ticks`),
    ///      the view is recorded, and the call stops here.
    ///   4. Advance. `advance = (tick - recorded tick) / k_physics_tick_ns`, in whole ticks. When
    ///      `advance != 1`: `missed_ticks += advance - 1`, every stall run is cleared (dropped
    ///      uncounted, as in step 3), the view is recorded, and the call stops here.
    ///   5. Pair. `pairs += 1`. For every agent id in `others` of both views, neither of them
    ///      held: the pair is stalled when the agent's position moved 0 mm (the distance rounded
    ///      to whole mm) and its speed in the new view is above `stall_speed_mm_s`. A stalled pair
    ///      extends the agent's run by one. Otherwise the run ends: a run of at least
    ///      `stall_ticks` adds `remote_stalls += 1` and a `STALL` log line (same cap as above),
    ///      `longest_remote_stall_ticks = max(longest_remote_stall_ticks, run)`, then the run is
    ///      reset to 0. An agent missing from the new view, or held in either, loses its run
    ///      uncounted. Then the view is recorded.
    /// \pre `now` does not go back between calls.
    void add(SessionView const& view, std::chrono::steady_clock::time_point now);

    /// \brief The counts so far.
    [[nodiscard]] SoakCounts const& counts() const;

    /// \brief FREEZE, EXCESS and STALL lines in the order they occurred, at most
    ///   bounds.max_log_lines.
    [[nodiscard]] std::vector<std::string> const& log() const;

   private:
    /// \brief Appends `line` to the log unless it already holds bounds.max_log_lines lines.
    void note(std::string line);

    SoakBounds m_bounds;
    SoakCounts m_counts;
    std::vector<std::string> m_log;
    std::optional<SessionView> m_last;
    std::chrono::steady_clock::time_point m_first_time;
    std::chrono::steady_clock::time_point m_last_advance;
    std::map<std::uint64_t, std::int64_t> m_stall_run;
};

/// \brief One line: `SOAK <label> ticks_per_s=<r> ticks=<n> pairs=<n> missed=<n> restarts=<n>
///   ego_max_mm=<n> ego_over300=<n> remote_max_mm=<n> remote_over300=<n> remote_over100=<n>
///   stalls=<n> freezes=<n> longest_gap_ms=<n>`, ticks_per_s with two decimals:
///   (last_tick_ns - first_tick_ns) / k_physics_tick_ns divided by wall_ns in seconds, 0.00 when
///   wall_ns is 0. No trailing newline.
[[nodiscard]] std::string formatSoakCounts(std::string_view label, SoakCounts const& counts);

/// \brief Reads player `who`'s view of a running harness every 1 ms on its own thread and feeds a
///   SoakTally, from construction to destruction.
/// \pre Every addClient call on `harness` has returned (the monitor's thread reads the player list
///   addClient grows); `who <= harness.clientCount()`; `harness` outlives the monitor.
class SoakMonitor {
   public:
    /// \brief Starts the sampler thread.
    SoakMonitor(LoopbackHarness const& harness, std::size_t who, SoakBounds bounds = {});
    /// \brief Stops and joins the thread.
    ~SoakMonitor();
    SoakMonitor(SoakMonitor const&) = delete;
    SoakMonitor& operator=(SoakMonitor const&) = delete;

    /// \brief A copy of the tally's counts so far (thread-safe).
    [[nodiscard]] SoakCounts counts() const;
    /// \brief A copy of the tally's log so far (thread-safe).
    [[nodiscard]] std::vector<std::string> log() const;

   private:
    LoopbackHarness const& m_harness;
    std::size_t m_who;
    mutable std::mutex m_mutex;
    SoakTally m_tally;
    std::jthread m_thread;
};

}  // namespace unbound::loopback
