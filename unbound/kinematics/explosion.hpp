/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cassert>
#include <cmath>

#include "unbound/common/extension.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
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

/// \brief The fraction of a blast's radius out to which its falloff is 1.
inline constexpr double k_explosion_full_falloff_fraction = 0.5;

/// \brief Blast falloff at `distance` from the centre of a blast of `radius`: 1 for
///   distance <= k_explosion_full_falloff_fraction · radius, then linear to 0 at radius, 0 for
///   distance >= radius; 0 everywhere when radius <= 0.
/// \pre distance >= 0.
/// \detail Non-increasing in distance, strictly decreasing between the full-falloff distance and
///   radius. `explosionFalloff` is this at the Euclidean distance. Pure.
[[nodiscard]] inline double explosionFalloffAt(MilliMeterF64 radius, MilliMeterF64 distance) {
    double const radius_mm = radius.numerical_value_in(mm);
    if (radius_mm <= 0.0) return 0.0;
    double const distance_mm = distance.numerical_value_in(mm);
    if (distance_mm >= radius_mm) return 0.0;
    double const full_mm = radius_mm * k_explosion_full_falloff_fraction;
    if (distance_mm <= full_mm) return 1.0;
    return (radius_mm - distance_mm) / (radius_mm - full_mm);
}

/// \brief Blast falloff of `explosion` at `target_position` (mm): `explosionFalloffAt` of
///   `explosionRadius(explosion)` at the Euclidean distance from the blast centre.
/// \pre as `explosionRadius`.
/// \detail The one falloff every blast push and every blast damage uses (agents, free projectiles,
///   flying and planted flags, deployables); its shape, `k_explosion_full_falloff_fraction`
///   included, is `explosionFalloffAt`'s. Pure.
[[nodiscard]] inline double explosionFalloff(Explosion const& explosion,
                                             Vec3d const& target_position) {
    double const dx =
        target_position.x - static_cast<double>(explosion.position.x.numerical_value_in(mm));
    double const dy =
        target_position.y - static_cast<double>(explosion.position.y.numerical_value_in(mm));
    double const dz =
        target_position.z - static_cast<double>(explosion.position.z.numerical_value_in(mm));
    double const distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    return explosionFalloffAt(explosionRadius(explosion), distance * mm);
}

}  // namespace unbound
