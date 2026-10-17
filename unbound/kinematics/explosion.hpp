#pragma once

#include <cassert>
#include <cmath>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/explosion.hpp"

// The blast radius, payload and falloff of an explosion datum, read by the sim and presentation.
namespace unbound {

/// \brief The blast radius of `e`: its source weapon's `weapon::Explosion::radius`.
/// \pre `hasExtension<weapon::Explosion>(e.source_weapon)` (asserted in debug).
[[nodiscard]] inline MilliMeterF64 explosionRadius(Explosion const& e) {
    weapon::Explosion const* const blast = extension<weapon::Explosion>(e.source_weapon);
    assert(blast != nullptr);
    return blast->radius;
}

/// \brief The payload of `e`: `weapon::payload(e.source_weapon)`.
/// \detail `k_none` for a `k_none` source weapon; no precondition, unlike `explosionRadius`.
[[nodiscard]] inline weapon::PayloadType explosionPayload(Explosion const& e) {
    return weapon::payload(e.source_weapon);
}

/// \brief Blast falloff f of `explosion` at `target_position` (mm): 1 for a distance d <= R/2,
///   `(R − d)/(R/2)` for R/2 < d < R, 0 for d >= R, with R = `explosionRadius(explosion)`
///   (0 everywhere when R <= 0).
/// \pre as `explosionRadius`.
/// \detail The one falloff every blast push and every blast damage uses (agents, free projectiles,
///   flying and planted flags, deployables). Strictly decreasing on (R/2, R). Pure.
[[nodiscard]] inline double explosionFalloff(Explosion const& explosion,
                                             Vec3d const& target_position) {
    double const radius_mm = explosionRadius(explosion).numerical_value_in(mm);
    if (radius_mm <= 0.0) return 0.0;
    double const dx =
        target_position.x - static_cast<double>(explosion.position.x.numerical_value_in(mm));
    double const dy =
        target_position.y - static_cast<double>(explosion.position.y.numerical_value_in(mm));
    double const dz =
        target_position.z - static_cast<double>(explosion.position.z.numerical_value_in(mm));
    double const distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (distance >= radius_mm) return 0.0;
    double const half_radius_mm = radius_mm * 0.5;
    if (distance <= half_radius_mm) return 1.0;
    return (radius_mm - distance) / (radius_mm - half_radius_mm);
}

}  // namespace unbound
