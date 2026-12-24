/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/// \file
/// \brief End events relative to their round's launch, as a live stream carries them.
#pragma once

#include <cstdint>
#include <limits>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound::testing {

/// \brief `end` with its position given relative to `fire`: endPosition(result, fire) is
///   `end.position`, and the result's own position is zero.
/// \detail The back-off spans the whole flight, so the residual is the way from the muzzle.
/// \pre `end` is a k_despawn without from_launch, a whole number of ticks at or after `fire`, and
///   `fire` is the k_fire of its round.
[[nodiscard]] inline NetGameEvent relativeToLaunch(NetGameEvent end, NetGameEvent const& fire) {
    std::int64_t const steps = (toNanos(end.tick) - toNanos(fire.tick)) / k_test_tick_ns + 1;
    end.from_launch = LaunchOffset{
        static_cast<std::uint32_t>(k_launch_units_per_tick * steps),
        Vec3<ExactLength>{end.position.x - fire.position.x, end.position.y - fire.position.y,
                          end.position.z - fire.position.z}};
    end.position = Vec3Point<ExactLength>{};
    return end;
}

/// \brief `end` relative to a launch no fire matches: its back-off is longer than any flight, so
///   endPosition is empty whatever the fire is.
[[nodiscard]] inline NetGameEvent withoutPlace(NetGameEvent end) {
    end.from_launch = LaunchOffset{std::numeric_limits<std::uint32_t>::max(), {}};
    end.position = Vec3Point<ExactLength>{};
    return end;
}

}  // namespace unbound::testing
