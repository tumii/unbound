/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

namespace unbound {

/// \file
/// How far ahead of the newest server snapshot a networked client stamps its inputs, and the
/// smoothed round trip that rule follows. Shared by the app session and the stress client.
/// Terms: the stamp lead is stampTicksAfterSnapshot(round trip), the least number of ticks the
/// predicted tick leads the newest applied snapshot's tick; the actual lead is the predicted
/// target's distance to that snapshot after anchoredLeadTargetNs, never below the stamp lead; the
/// excess lead is the actual lead minus the stamp lead.

/// \brief The stamp lead, in ticks, before the first round-trip sample.
inline constexpr std::int64_t k_initial_lead_ticks = 6;
/// \brief The smallest jitter margin, in ticks, added to the round trip.
inline constexpr std::int64_t k_min_lead_margin_ticks = 2;
/// \brief The largest jitter margin, in ticks.
inline constexpr std::int64_t k_max_lead_margin_ticks = 6;
/// \brief The largest lead over the server's tick, in ticks (200 ms one-way: beyond it the link
///   is broken); the stamp lead is capped at twice this.
inline constexpr std::int64_t k_lead_cap_ticks = 20;
/// \brief The actual lead never exceeds max(stamp lead, this), in ticks (runaway clamp against a
///   stall or clock drift).
inline constexpr std::int64_t k_max_lead_ticks = 30;

/// \brief A smoothed round trip and its smoothed mean deviation, in ns.
struct RoundTripNs {
    double srtt_ns = 0.0;
    double rttvar_ns = 0.0;
};

/// \brief The round trip after one more sample: `{sample, 0}` for the first (`previous` empty);
///   otherwise `rttvar = 0.75*rttvar + 0.25*|srtt - sample|` with the previous srtt, then
///   `srtt = 0.875*srtt + 0.125*sample`. Pure.
/// \pre `sample_ns >= 0`; `previous`, when set, holds finite values in [0, 1e18].
[[nodiscard]] RoundTripNs nextRoundTripNs(std::optional<RoundTripNs> previous,
                                          std::int64_t sample_ns);

/// \brief The jitter margin in ticks: `(2*int64(rttvar_ns) + k_physics_tick_ns - 1) /
///   k_physics_tick_ns` clamped to [k_min_lead_margin_ticks, k_max_lead_margin_ticks]. Pure.
/// \pre `round_trip.rttvar_ns` is finite and in [0, 1e18].
/// \detail Non-decreasing in rttvar. rttvar = half a tick gives 1 before the clamp, one tick
///   gives 2, one tick plus 1 ns gives 3.
[[nodiscard]] std::int64_t leadMarginTicks(RoundTripNs round_trip);

/// \brief The stamp lead in ticks: k_initial_lead_ticks while `round_trip` is empty; otherwise
///   `min((int64(srtt_ns) + k_physics_tick_ns - 1) / k_physics_tick_ns +
///   leadMarginTicks(round_trip), 2*k_lead_cap_ticks)`. Pure.
/// \pre `round_trip`, when set, holds finite values in [0, 1e18].
/// \detail The condition it serves: the server applies controls stamped T only when they arrive
///   before it produces T; the snapshot is about half a round trip old on arrival and the input
///   needs about the other half. Let r = int64(srtt_ns). The result lies in
///   [k_min_lead_margin_ticks, 2*k_lead_cap_ticks]. Whenever the uncapped value is at most
///   2*k_lead_cap_ticks, the result times k_physics_tick_ns is at least
///   `r + leadMarginTicks(round_trip) * k_physics_tick_ns`; while r is at most
///   2*k_lead_cap_ticks ticks it is at least r; above that it falls short (a broken link).
///   Non-decreasing in srtt and in rttvar. The round trip is rounded up to whole ticks once:
///   srtt = k ticks exactly with rttvar 0 gives k + 2; k ticks plus 1 ns gives k + 3.
[[nodiscard]] std::int64_t stampTicksAfterSnapshot(std::optional<RoundTripNs> round_trip);

/// \brief The predicted target after a snapshot of `snapshot_ns` is applied:
///   `clamp(target_ns, snapshot_ns + stamp_ticks*tick, snapshot_ns + max(stamp_ticks,
///   k_max_lead_ticks)*tick)`, tick = k_physics_tick_ns. Pure.
/// \pre `stamp_ticks` in [0, 2*k_lead_cap_ticks]; `snapshot_ns` in [0, 2^62]; any `target_ns`.
/// \detail A target below the floor is raised to it (the lead grows at once); one above the
///   ceiling is lowered to it (a stall or drift); anything between is kept, so a stamp lead that
///   fell does not lower the actual lead.
[[nodiscard]] std::int64_t anchoredLeadTargetNs(std::int64_t target_ns, std::int64_t snapshot_ns,
                                                std::int64_t stamp_ticks);

}  // namespace unbound
