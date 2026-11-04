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

/// \brief How many ticks ahead of the newest server tick a client stamps its inputs:
///   k_initial_lead_ticks while `ewma_ns < 0`; otherwise half the smoothed round trip rounded up
///   to whole ticks (`(int64(ewma_ns) / 2 + k_physics_tick_ns - 1) / k_physics_tick_ns`), plus
///   k_lead_margin_ticks, clamped to [k_min_lead_ticks, k_lead_cap_ticks]. Pure.
[[nodiscard]] std::int64_t inputLeadTicks(double ewma_ns);

}  // namespace unbound
