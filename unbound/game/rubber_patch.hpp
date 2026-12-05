/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"

// The rubber payload's own numbers: how long the patch a rubber burst leaves lasts and the least
// contact speed it bounces. A data leaf depending on //unbound/common only, so the state, the
// kinematics queries and the physics kernel can all read them without an extra dependency edge.

namespace unbound {
inline namespace game {

/// \brief How long a rubber patch lasts from the tick its burst happens.
inline constexpr NanosecondI64 k_rubber_patch_lifetime_ns = 5'000'000'000 * ns;

/// \brief The least into-face speed a contact on an active rubber patch needs to bounce
///   elastically; a slower contact resolves as off the patch.
inline constexpr Speed k_rubber_min_bounce_speed = 1.0 * m / s;

}  // namespace game
}  // namespace unbound
