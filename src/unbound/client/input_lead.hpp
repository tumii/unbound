/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {

/// \file
/// How far ahead of the newest server tick a networked client stamps its inputs, and the smoothed
/// round trip that rule follows. Shared by the app session and the stress client.

/// \brief Ticks a networked client leads its inputs by until its first round-trip sample.
inline constexpr std::int64_t k_initial_lead_ticks = 6;
/// \brief Jitter margin, in ticks, over half the round trip.
inline constexpr std::int64_t k_lead_margin_ticks = 2;
/// \brief The smallest lead in ticks.
inline constexpr std::int64_t k_min_lead_ticks = 2;
/// \brief The largest lead in ticks (200 ms one-way: beyond it the link is broken).
inline constexpr std::int64_t k_lead_cap_ticks = 20;

/// \brief The smoothed round trip after one sample: `sample_ns` when `ewma_ns < 0` (no sample
///   yet), else `ewma_ns * 0.875 + sample_ns * 0.125`. Pure.
/// \pre sample_ns >= 0.
[[nodiscard]] double nextRttEwmaNs(double ewma_ns, std::int64_t sample_ns);

/// \brief How old the newest server snapshot is when it arrives, in whole ticks: half the
///   smoothed round trip, rounded up. 0 while `ewma_ns < 0` (no sample yet), else
///   `(int64(ewma_ns) / 2 + k_physics_tick_ns - 1) / k_physics_tick_ns` (the integer half of
///   the truncated round trip, rounded up to whole ticks). Not capped. Pure.
/// \pre `ewma_ns` is finite and at most 1e18.
/// \detail Non-decreasing in `ewma_ns`. For a whole number k of ticks, `ewma_ns = 2·k·tick`
///   gives k, and `2·k·tick + 2` (ns) gives k + 1.
[[nodiscard]] std::int64_t snapshotAgeTicks(double ewma_ns);

/// \brief How many ticks ahead of the newest server tick a client leads its inputs beyond the
///   snapshot's age: k_initial_lead_ticks while `ewma_ns < 0`; otherwise
///   `snapshotAgeTicks(ewma_ns) + k_lead_margin_ticks`, clamped to
///   [k_min_lead_ticks, k_lead_cap_ticks]. Pure.
[[nodiscard]] std::int64_t inputLeadTicks(double ewma_ns);

/// \brief How many ticks ahead of the newest received snapshot's tick a networked client stamps
///   its inputs: `snapshotAgeTicks(ewma_ns) + inputLeadTicks(ewma_ns)`; `k_initial_lead_ticks`
///   while `ewma_ns < 0`. Pure.
/// \pre `ewma_ns` is finite and at most 1e18.
/// \detail The condition it serves: the server applies controls stamped T only when they arrive
///   before it produces T. The snapshot is about half a round trip old on arrival and the input
///   needs about the other half, so the stamp must lead the snapshot's tick by the whole round
///   trip. Let `r = 2 · (int64(ewma_ns) / 2)`, the round trip truncated to whole, even ns. For
///   `0 <= ewma_ns <= 2·(k_lead_cap_ticks − k_lead_margin_ticks)` ticks, the result times
///   `k_physics_tick_ns` is at least `r + k_lead_margin_ticks · k_physics_tick_ns`. Up to
///   `2·k_lead_cap_ticks` ticks it is still at least `r`. Above that it falls short of the round
///   trip, the regime `k_lead_cap_ticks` calls a broken link. Non-decreasing in `ewma_ns`.
[[nodiscard]] std::int64_t stampTicksAfterSnapshot(double ewma_ns);

}  // namespace unbound
