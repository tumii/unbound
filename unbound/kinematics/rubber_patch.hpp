/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cassert>

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/state/rubber_patch.hpp"

// The activity window and radius of a rubber patch datum, read by the sim and presentation.
namespace unbound {

/// \brief Whether `patch` acts on contacts at tick `now`:
///   `0 < now - patch.spawn_tick < k_rubber_patch_lifetime_ns`. Pure.
[[nodiscard]] inline bool rubberPatchActive(RubberPatch const& patch, TickPoint now) {
    auto const age = now - patch.spawn_tick;
    return age > 0 * ns && age < k_rubber_patch_lifetime_ns;
}

/// \brief The patch radius: the `weapon::Explosion::radius` of `patch.source_weapon`.
/// \pre `patch.source_weapon` has a `weapon::Explosion` (asserted in debug).
[[nodiscard]] inline MilliMeterF64 rubberPatchRadius(RubberPatch const& patch) {
    weapon::Explosion const* const blast = extension<weapon::Explosion>(patch.source_weapon);
    assert(blast != nullptr);
    return blast->radius;
}

}  // namespace unbound
