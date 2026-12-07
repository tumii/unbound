/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"

// A beam-kind round's straight flight since its fire, forward and back to its fire origin.
namespace unbound {

/// \brief How far a beam-kind round (isBeamProjectile: no gravity, no drag) flies in `ticks`
///   whole ticks at `velocity`.
/// \detail Per axis `llround(static_cast<double>(v_mm_per_s) * (static_cast<double>(n) *
///   static_cast<double>(k_physics_tick_ns) * 1e-9))` mm, with `n = max(ticks, 0)`. So 0 ticks or
///   fewer, or a zero velocity, give a zero vector; each axis is rounded on its own. Pure.
[[nodiscard]] inline Vec3<ExactLength> beamTravel(Vec3<ExactSpeed> const& velocity,
                                                  std::int64_t ticks) {
    std::int64_t const n = std::max<std::int64_t>(ticks, 0);
    double const elapsed_s = static_cast<double>(n) * static_cast<double>(k_physics_tick_ns) * 1e-9;
    auto const axis = [elapsed_s](ExactSpeed speed) {
        return std::llround(static_cast<double>(speed.numerical_value_in(mm / s)) * elapsed_s) * mm;
    };
    return Vec3<ExactLength>{axis(velocity.x), axis(velocity.y), axis(velocity.z)};
}

/// \brief The position a beam-kind round was fired from, recovered from its state as published
///   at tick `at`.
/// \detail `prev_position - beamTravel(velocity, n)` with `n = max(0, (toNanos(at) -
///   toNanos(spawn_tick)) / k_physics_tick_ns)` (integer division: whole ticks; an `at` before
///   `spawn_tick` gives n = 0). The inverse of RemoteProjectileReconstructor's publishing: a
///   round fired at F and published at age n with `prev_position = F + beamTravel(velocity, n)`
///   gives exactly F, and so does a round at age 0 (`prev_position` is F). A round stepWorld
///   spawned late and stepped through n ticks of catch-up rounds its position to whole mm on
///   every tick, so its `prev_position - F` is n times the one-tick rounded travel, not
///   `beamTravel(velocity, n)`: the result is within (n + 1) / 2 mm of F per axis (each tick's
///   rounding differs from the exact per-tick travel by at most 1/2 mm, the single rounding by at
///   most 1/2 mm). Pure.
/// \todo ISSUE 26-12-07-12 beamFireOrigin's contract omits normally stepped rounds, slice
/// projection and a live despawning round
/// \pre The round's kind is a beam kind (its velocity is constant since the fire), it is still in
///   free flight (not `should_despawn`: a round that hit stopped advancing at its hit tick), and
///   `prev_position` follows the spawn-tick convention (one step taken in the spawn tick), as
///   every stepWorld and RemoteProjectileReconstructor round does. Otherwise the result is a
///   point on the round's line, not its origin (no throw).
[[nodiscard]] inline Vec3Point<ExactLength> beamFireOrigin(
    Vec3Point<ExactLength> const& prev_position, Vec3<ExactSpeed> const& velocity,
    TickPoint spawn_tick, TickPoint at) {
    std::int64_t const age_ns = toNanos(at) - toNanos(spawn_tick);
    std::int64_t const n = std::max<std::int64_t>(0, age_ns / k_physics_tick_ns);
    return prev_position + (-beamTravel(velocity, n));
}

}  // namespace unbound
