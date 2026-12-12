/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/// \file
/// How early a client's inputs reach the server (uplink slack) and how often they were late, per
/// window. Shared by the host's per-joiner tally, the dedicated server's log and the stress tally.

#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <utility>

#include "unbound/common/units.hpp"

namespace unbound {

/// \brief Lowest histogram bin of InputSlackStats, in ticks: a sample below it counts in this bin.
inline constexpr std::int64_t k_slack_bin_min_ticks = -8;
/// \brief Highest histogram bin, in ticks (equals k_max_authored_lead_ticks): a sample above it
///   counts in this bin.
inline constexpr std::int64_t k_slack_bin_max_ticks = 64;
/// \brief inputArrivalSlackTicks never returns a magnitude above this.
inline constexpr std::int64_t k_slack_clamp_ticks = 1024;

/// \brief Uplink slack samples of one window.
/// \detail `count` samples, `late` of them below 0, `min_ticks` the smallest sample (0 while
///   `count == 0`), `bins[i]` the samples whose value clamped to [k_slack_bin_min_ticks,
///   k_slack_bin_max_ticks] is `k_slack_bin_min_ticks + i`.
struct InputSlackStats {
    std::int64_t count = 0;
    std::int64_t late = 0;
    std::int64_t min_ticks = 0;
    std::array<std::int64_t, k_slack_bin_max_ticks - k_slack_bin_min_ticks + 1> bins{};
};

/// \brief One player's input timing over one window.
/// \detail `coasted_ticks`: ticks the server produced for its body without controls tagged for
///   them after the body had been fed (GameServer::lateCoastedTicks); `late_actions`: its actions
///   applied late (`k_applied_late` verdicts); `refused_late`: its actions refused as too late
///   (`k_rejected` with `k_too_late`); `slack`: one sample per input datagram.
struct InputTimingWindow {
    std::int64_t coasted_ticks = 0;
    std::int64_t late_actions = 0;
    std::int64_t refused_late = 0;
    InputSlackStats slack;
};

/// \brief The uplink slack of an input datagram whose newest control is tagged `newest_tag`,
///   arriving while the server's newest produced tick is `world_tick`: `floor((newest_tag −
///   world_tick − 1 tick) / tick)` in whole ticks, clamped to [−k_slack_clamp_ticks,
///   k_slack_clamp_ticks]. Pure.
/// \pre `0 <= toNanos(world_tick) <= 2^62`.
/// \detail 0 means the newest control arrived just in time for the next produced tick; k > 0
///   means k ticks to spare; a negative value means its tick was already produced (the server
///   coasted it). Defined for every `newest_tag`, a hostile one from the wire included, without
///   signed overflow; tags that are not whole ticks round toward the earlier tick.
[[nodiscard]] std::int64_t inputArrivalSlackTicks(TickPoint newest_tag, TickPoint world_tick);

/// \brief Adds one sample: `count` +1, `late` +1 when `slack_ticks < 0`, `min_ticks` becomes the
///   sample when it is the first or smaller, and the sample's clamped bin +1.
/// \pre `stats` is not null.
void addSlackSample(InputSlackStats* stats, std::int64_t slack_ticks);

/// \brief Adds `from` into `into`: counts and bins summed; `min_ticks` the smaller of the two
///   non-empty minima (unchanged when `from` is empty; `from`'s when `into` was empty).
/// \pre `into` is not null.
void mergeSlack(InputSlackStats* into, InputSlackStats const& from);

/// \brief Adds `from` into `into`: the three counters summed and the slack merged (mergeSlack).
/// \pre `into` is not null.
void mergeInputTiming(InputTimingWindow* into, InputTimingWindow const& from);

/// \brief The nearest-rank `q` percentile of the clamped samples: the smallest bin value v such
///   that the samples in bins up to v number at least `ceil(q · count)`. nullopt when
///   `count == 0`. Pure.
/// \pre `0 < q <= 1`.
/// \detail The result lies in [k_slack_bin_min_ticks, k_slack_bin_max_ticks]: a window whose
///   samples are all below the lowest bin reports k_slack_bin_min_ticks (min_ticks keeps the true
///   value). n = 1: every q gives the one sample; n = 2, q = 0.5: the smaller.
[[nodiscard]] std::optional<std::int64_t> slackPercentileTicks(InputSlackStats const& stats,
                                                               double q);

/// \brief Whether `window` shows late input: any of coasted_ticks, late_actions, refused_late or
///   slack.late above 0. Pure.
[[nodiscard]] bool inputTimingLate(InputTimingWindow const& window);

/// \brief How many host ticks of samples an UplinkSlackWindow keeps.
inline constexpr std::int64_t k_uplink_slack_window_ticks = 100;
/// \brief The largest slack magnitude an UplinkSlackWindow reports, in ticks (the i8 wire field).
inline constexpr std::int64_t k_uplink_slack_wire_bound_ticks = 127;

/// \brief The smallest uplink slack (inputArrivalSlackTicks samples) of one joiner over the last
///   k_uplink_slack_window_ticks host ticks: what its snapshot parts report as
///   uplink_slack_ticks.
class UplinkSlackWindow {
   public:
    /// \brief Records `sample_ticks`, clamped to +-k_uplink_slack_wire_bound_ticks, as observed
    ///   at host tick `host_tick`; several samples of one host tick keep their smallest.
    /// \pre `host_tick` is at least every host_tick observed since construction or reset().
    void observe(std::uint64_t host_tick, std::int64_t sample_ticks);
    /// \brief The smallest sample observed at a host tick h with `now_host_tick - h <
    ///   k_uplink_slack_window_ticks`; nullopt when none (nothing observed, everything older, or
    ///   just reset).
    /// \pre `now_host_tick` is at least every observed host_tick.
    [[nodiscard]] std::optional<std::int8_t> minimum(std::uint64_t now_host_tick) const;
    /// \brief Forgets every sample.
    void reset();

   private:
    std::deque<std::pair<std::uint64_t, std::int8_t>> m_per_tick;
};

}  // namespace unbound
