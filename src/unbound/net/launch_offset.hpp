/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/net/game_events.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

/// \brief LaunchOffset::back_off units in one tick of flight.
inline constexpr std::int64_t k_launch_units_per_tick = 128;
/// \brief The longest flight, in ticks, a LaunchOffset describes.
inline constexpr std::int64_t k_max_launch_flight_ticks = std::int64_t{1} << 20;

/// \brief Where the round of `fire` ended by the end event `end`.
/// \detail Without end.from_launch: end.position, whatever `fire` is. With it, per axis in whole
///   mm:
///     fire.position + (fire.velocity * u) / (k_launch_units_per_tick * ticks per second)
///       + residual,
///   u = k_launch_units_per_tick * n - back_off, n = (end.tick - fire.tick) in ticks + 1 (a round
///   takes its first step in its fire tick), and the division truncates toward zero. Integers only.
///   nullopt when from_launch is set and: `fire` is no k_fire or has another projectile_id;
///   end.tick is before fire.tick, or their difference is no whole number of ticks; n is above
///   k_max_launch_flight_ticks; back_off is above k_launch_units_per_tick * n; a component of
///   fire.position, residual or the result is beyond +-k_max_wire_coordinate_mm; or one of
///   fire.velocity is beyond +-k_max_wire_speed_mm_s. Defined for every pair of ticks, INT64_MIN
///   and INT64_MAX included (a recording can hold any). Pure.
[[nodiscard]] std::optional<Vec3Point<ExactLength>> endPosition(NetGameEvent const& end,
                                                                NetGameEvent const& fire);

/// \brief The LaunchOffset with which endPosition gives exactly end.position, when it takes fewer
///   bytes in a k_game_events entry than end.position does; else nullopt.
/// \detail nullopt also when `end` is no k_despawn, has from_launch already, or endPosition would
///   refuse the pair with that offset (a residual beyond its bound included, which
///   decodeGameEvents would reject). Which of several fitting offsets it returns is not promised.
///   Pure.
[[nodiscard]] std::optional<LaunchOffset> launchOffset(NetGameEvent const& end,
                                                       NetGameEvent const& fire);

}  // namespace unbound
