/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <utility>

#include "src/unbound/preview/trajectory.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"

// Other agents' predicted paths kept across world ticks, so each is rebuilt at a lower rate than
// the world steps.
namespace unbound::app {

/// \brief Every how many world ticks another agent's predicted path is rebuilt: 5 ticks, 20 Hz
///   at the 100 Hz sim; equal to k_trajectory_sample_ticks, so between two rebuilds the agent
///   stays inside the stored path's first segment.
inline constexpr std::int64_t k_agent_path_refresh_ticks = 5;

/// \brief How far an agent may stand from where its stored path expects it before the path is
///   rebuilt early (a respawn, a hit, a sharp turn): 1 m, about a capsule's diameter.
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
                                                   Predict&& predict) {
        auto found = m_entries.find(agent.spawn.agent_id);
        if (found == m_entries.end() || !isFresh(found->second, agent, tick)) {
            Entry entry{std::forward<Predict>(predict)(), tick, true};
            ++m_predictions;
            found = m_entries.insert_or_assign(agent.spawn.agent_id, std::move(entry)).first;
        }
        found->second.used = true;
        return found->second.path;
    }

    /// \brief Drops every entry not marked used since the previous prune, then clears the marks.
    void prune();

    /// \brief Forgets every entry (a new map or epoch). The prediction count is kept.
    void reset();

    /// \brief How many times `predict` was called since construction.
    [[nodiscard]] std::uint64_t predictions() const;

   private:
    /// \brief One agent's stored path.
    struct Entry {
        TrajectoryPreview path;
        TickPoint tick;
        bool used = false;
    };

    /// \brief Whether `entry` is fresh for `agent` at `tick`, by the rule of `pathFor`.
    [[nodiscard]] static bool isFresh(Entry const& entry, PlayerState const& agent, TickPoint tick);

    std::map<std::uint64_t, Entry> m_entries;
    std::uint64_t m_predictions = 0;
};

}  // namespace unbound::app
