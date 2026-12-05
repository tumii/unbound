/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"

namespace unbound {
inline namespace game {

/// \brief Shield pool size: 500 hitpoints, the same for
///   all three suits (unlike armor/energy, which differ per suit) -- a true global, not a
///   suit-table field.
inline constexpr std::int32_t k_shield_max_hitpoints = 500;

/// \brief No-damage delay before shield regen starts (3 s).
/// \detail Regen is a hard no-damage gate (this delay), then an exponential hp/s rate -- tuned
///   slow; see physics_world.hpp's shieldRegenRateHpPerSecond.
inline constexpr NanosecondI64 k_shield_regen_delay = 3'000'000'000 * ns;

}  // namespace game
}  // namespace unbound
